#include <opendaw/bridge/Bridge.h>
#include <opendaw/engine/SampleCatalog.h>
#include "McpPermissions.h"

namespace opendaw::bridge
{
namespace
{
juce::String pathText(const std::filesystem::path& path)
{
    const auto value=path.u8string();
    return juce::String::fromUTF8(reinterpret_cast<const char*>(value.data()),static_cast<int>(value.size()));
}
std::uint64_t libraryId(const std::filesystem::path& path)
{
    const auto value=static_cast<std::uint64_t>(pathText(path).hashCode64());
    return value?value:1;
}
Json sampleInfo(const engine::CatalogSample& sample,const std::filesystem::path& root,bool fullPath)
{
    auto info=object({{"sample_id",id(sample.id)},{"name",juce::String::fromUTF8(sample.name.c_str())},
        {"relative_path",pathText(sample.path.lexically_relative(root)).substring(0,512)},
        {"format",juce::String(sample.format)},{"bytes",id(sample.bytes)},
        {"modified_stamp",juce::String(static_cast<juce::int64>(sample.modified))},
        {"category",juce::String(sample.category)},{"category_estimated",!sample.category.empty()},
        {"likely_vendor_preview",sample.previewFile},{"analysis_state",sample.peak?"complete":"unmeasured"},
        {"frames",sample.frames?id(sample.frames):Json()},{"sample_rate",sample.rate?Json(int(sample.rate)):Json()},
        {"channels",sample.channels?Json(int(sample.channels)):Json()},{"bit_depth",sample.bits?Json(int(sample.bits)):Json()},
        {"seconds",sample.rate?Json(double(sample.frames)/sample.rate):Json()},
        {"peak",sample.peak?Json(*sample.peak):Json()},{"rms",sample.rms?Json(*sample.rms):Json()}});
    if(fullPath)info.getDynamicObject()->setProperty("path",pathText(sample.path));
    return info;
}
Json ok(Json data){return object({{"ok",true},{"data",data}});}
}

engine::SampleCatalog& Bridge::sampleCatalog()
{
    if(!sampleCatalog_)sampleCatalog_=std::make_unique<engine::SampleCatalog>(sampleCatalogPath_);
    return *sampleCatalog_;
}

Json Bridge::dispatchSampleTools(const Request& r)
{
    const auto access=sampleLibraryAccess();
    if(!policy_.allowExternal || !access
        || (policy_.sessionGate && !(unsigned(int(mcpPermissions_->current(r,policy_.writeMode)["groups"]))&McpPermissions::files)))
        return failure("permission_denied","Sample libraries require user-approved external file access");
    const auto& a=r.arguments;
    const auto owner=policy_.sessionGate?mcpPermissions_->observe(r):r.clientId;
    const auto clientAccess=mcpPermissions_->clientContentScope(r);
    if(r.name=="get_sample_index_status" || r.name=="cancel_sample_scan")
    {
        if(sampleOperationOwner_!=owner || owner.isEmpty())return failure("not_found","No index operation for this client");
        if(r.name=="cancel_sample_scan")sampleCatalog().cancel();
        const auto status=sampleCatalog().status();
        return ok(object({{"operation_id",id(status.operation)},{"status",juce::String(status.state)},
            {"visited",id(status.visited)},{"entries",id(status.entries)},{"error",juce::String(status.error)}}));
    }

    const auto accessible=[&](const std::filesystem::path& path)
    {return access->allows(path,true) && (!clientAccess || clientAccess->allows(path,true));};
    const auto describe=[](const std::filesystem::path& path)
    {
        return object({{"library_id",id(libraryId(path))},{"name",pathText(path.filename())},{"path",pathText(path)},
            {"permissions",object({{"read",true},{"search",true},{"analyze",true},{"import",true},
                {"create",false},{"overwrite",false},{"delete",false}})}});
    };
    const auto& roots=access->roots();
    if(r.name=="list_sample_libraries")
    {
        auto items=array();
        for(const auto& path:roots)if(items.size()<16 && accessible(path))items.append(describe(path));
        return ok(object({{"items",items}}));
    }
    std::uint64_t library{};
    unsignedId(a["library_id"],library);
    const auto root=std::find_if(roots.begin(),roots.end(),[&](const auto& path)
        {return libraryId(path)==library && accessible(path);});
    if(root==roots.end())return failure("not_found","Sample library is not available to this session");
    if(r.name=="get_sample_library_info")return ok(describe(*root));
    auto& catalog=sampleCatalog();
    if(r.name=="search_samples")
    {
        const auto offset=static_cast<unsigned>(int(a["offset"]));
        const auto limit=a.hasProperty("limit")?static_cast<unsigned>(int(a["limit"])):32;
        const auto rows=catalog.search(*root,a["query"].toString().toStdString(),a["format"].toString().toStdString(),
            a["category"].toString().toStdString(),offset,limit+1);
        auto items=array();
        for(std::size_t n=0;n<rows.size() && n<limit;++n)items.append(sampleInfo(rows[n],*root,false));
        return ok(object({{"items",items},{"next_offset",rows.size()>limit?Json(int(offset+limit)):Json()}}));
    }
    std::uint64_t operation{};
    if(r.name=="scan_sample_library")operation=catalog.scan(*root,access);
    else
    {
        std::uint64_t sampleId{};
        unsignedId(a["sample_id"],sampleId);
        const auto sample=catalog.get(*root,sampleId);
        if(!sample || !access->allows(sample->path) || (clientAccess && !clientAccess->allows(sample->path)))
            return failure("not_found","Sample is no longer available inside the approved library");
        if(r.name=="get_sample_info")return ok(sampleInfo(*sample,*root,true));
        operation=catalog.analyze(*sample,*root,access);
    }
    if(!operation)return failure("busy","A sample index operation is active");
    sampleOperationOwner_=owner;
    sampleOperationClient_=r.clientId;
    return ok(object({{"operation_id",id(operation)},{"status","pending"}}));
}
}
