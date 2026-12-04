#include "HostPluginResources.h"
#include "ClusterSecurity.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <set>

namespace opendaw::bridge::cluster
{
namespace
{
bool finite(const Json& value,double lo,double hi){return (value.isInt() || value.isInt64() || value.isDouble()) && std::isfinite(double(value)) && double(value)>=lo && double(value)<=hi;}
bool text(const Json& value,std::size_t max=128){return value.isString() && value.toString().getNumBytesAsUTF8()<=max;}
bool uuid(const Json& value){return value.isString() && model::projectUuid(value.toString().toStdString());}
Json failure(const juce::String& error){return object({{"state","failed"},{"error",error}});}
std::optional<std::pair<model::ObjectId,std::string>> parameterScope(const juce::String& type,const char* prefix,bool parameter)
{
    if(!type.startsWith(prefix))return {};const auto tail=type.substring(int(std::strlen(prefix)));
    const auto number=parameter?tail.upToFirstOccurrenceOf(":",false,false):tail;std::uint64_t slot{};
    const auto idText=number.toStdString();if(!unsignedId(Json(number),slot) || !slot || id(slot).toString()!=number)return {};
    const auto name=parameter?tail.fromFirstOccurrenceOf(":",false,false).toStdString():std::string{};
    if(parameter && !model::validName(name))return {};return std::pair{slot,name};
}
std::filesystem::path presetFile(const std::filesystem::path& root,const juce::String& id){return root/(id.toStdString()+".json");}
Json readJson(const std::filesystem::path& path,std::uintmax_t max)
{
    if(!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path)>max)throw std::runtime_error("Presetdatei fehlt oder ist zu groß");
    std::ifstream in(path,std::ios::binary);std::string data(std::istreambuf_iterator<char>(in),{});if(in.bad())throw std::runtime_error("Presetdatei nicht lesbar");
    return juce::JSON::parse(juce::String::fromUTF8(data.data(),int(data.size())));
}
}
bool pluginResourceType(const juce::String& type)
{return type=="plugins" || type=="slots" || type=="plugin-presets" || parameterScope(type,"parameters:",false).has_value() || parameterScope(type,"parameter:",true).has_value() || parameterScope(type,"automation:",true).has_value();}
bool validPluginResourceRow(const juce::String& type,const Json& row,const juce::String& host)
{
    if(row["host"].toString()!=host)return false;
    if(type=="plugins")return text(row["key"],256) && text(row["classId"],64) && text(row["name"],256) && text(row["vendor"],256) && text(row["version"],128) && row["instrument"].isBool() && row["available"].isBool() && text(row["status"],512) && row["format"].toString()=="VST3";
    if(type=="plugin-presets")return uuid(row["id"]) && text(row["name"]) && text(row["key"],256) && text(row["classId"],64);
    std::uint64_t value{};
    if(type=="slots")return unsignedId(row["id"],value) && value && unsignedId(row["channel"],value) && text(row["name"],256) && text(row["key"],256) && row["enabled"].isBool() && row["instrument"].isBool() && row["loaded"].isBool() && text(row["error"],512);
    if(type.startsWith("parameters:") || type.startsWith("parameter:"))return text(row["id"]) && text(row["name"]) && finite(row["value"],0,1) && row["automatable"].isBool();
    return unsignedId(row["id"],value) && value && unsignedId(row["tick"],value) && value<=std::uint64_t(model::maxTimelineTicks) && finite(row["value"],0,1);
}
HostPluginResources::HostPluginResources(control::CommandService& c,juce::String node,std::filesystem::path storage):commands_(c),node_(std::move(node)),storage_(std::move(storage))
{
    try{const auto index=readJson(storage_/"index.json",1024*1024);if(index.isArray() && index.size()<=512)presets_=index;}
    catch(...){}
}
void HostPluginResources::persistPresets() const
{detail::secureDirectory(storage_.parent_path());detail::secureDirectory(storage_);detail::writePrivate(storage_/"index.json",juce::JSON::toString(presets_,true).toStdString());}
Json HostPluginResources::catalog(const juce::String& type) const
{
    auto rows=array();juce::String error;auto generation=commands_.snapshot().revision;
    if(type=="plugins")
    {
        std::uint64_t initial{};
        for(std::size_t at=0;;)
        {
            const auto page=commands_.pluginCatalog(at,128,at?std::optional(initial):std::nullopt);
            if(!page.result.ok()){error=juce::String::fromUTF8(control::errorMessage(page.result.error));rows=array();break;}initial=page.runtimeGeneration;
            for(const auto& e:page.items)rows.append(object({{"host",node_},{"key",juce::String(e.description.key)},{"classId",juce::String(e.classId)},{"name",juce::String(e.description.name)},{"vendor",juce::String(e.description.vendor)},{"format","VST3"},{"instrument",e.description.instrument},{"version",juce::String(e.version)},{"available",e.metadataValidated && e.processValidated},{"status",juce::String(e.status)}}));
            if(!page.nextOffset)break;at=*page.nextOffset;
        }
        generation=commands_.pluginCatalogGeneration();
    }
    else if(type=="slots")
    {
        const auto statuses=commands_.pluginStatuses();
        for(const auto& slot:commands_.clusterProject()->plugins)
        {
            bool loaded=false;juce::String status="loading";
            for(const auto& s:statuses)if(s.slot==slot.id){loaded=s.loaded;status=juce::String(s.message).substring(0,512);}
            rows.append(object({{"host",node_},{"id",id(slot.id)},{"channel",id(slot.channel)},{"name",juce::String(slot.description.name)},{"key",juce::String(slot.description.key)},{"classId",juce::String(slot.classId)},{"instrument",slot.instrument},{"enabled",slot.enabled},{"loaded",loaded},{"error",status},{"stateBytes",int(slot.state.size())},{"stateCrc",id(slot.stateCrc)}}));
        }
    }
    else if(type=="plugin-presets")for(const auto& preset:*presets_.getArray()){auto p=preset.clone();p.getDynamicObject()->setProperty("host",node_);rows.append(p);}
    else if(const auto scope=parameterScope(type,"parameters:",false))
    {
        for(std::size_t at=0;;)
        {
            const auto page=commands_.pluginParameters(scope->first,at,128);
            if(!page.result.ok()){error=juce::String::fromUTF8(control::errorMessage(page.result.error));break;}
            for(const auto& p:page.items)rows.append(object({{"host",node_},{"id",juce::String(p.id)},{"name",juce::String(p.name)},{"value",p.value},{"automatable",p.automatable},{"discrete",p.discrete},{"steps",p.steps}}));
            if(!page.nextOffset)break;at=*page.nextOffset;
        }
    }
    else if(const auto scope=parameterScope(type,"parameter:",true))
    {
        for(std::size_t at=0;;)
        {
            const auto page=commands_.pluginParameters(scope->first,at,128);if(!page.result.ok()){error=juce::String::fromUTF8(control::errorMessage(page.result.error));break;}
            bool found=false;for(const auto& p:page.items)if(p.id==scope->second){rows.append(object({{"host",node_},{"id",juce::String(p.id)},{"name",juce::String(p.name)},{"value",p.value},{"automatable",p.automatable},{"discrete",p.discrete},{"steps",p.steps}}));found=true;break;}
            if(found || !page.nextOffset)break;at=*page.nextOffset;
        }
    }
    else if(const auto scope=parameterScope(type,"automation:",true))
    {
        for(std::size_t at=0;;)
        {
            const auto page=commands_.pluginPoints(scope->first,scope->second,at,128);
            if(!page.result.ok()){if(page.result.error!=control::Error::invalidPluginParameter)error=juce::String::fromUTF8(control::errorMessage(page.result.error));break;}
            for(const auto& p:page.items)rows.append(object({{"host",node_},{"id",id(p.id)},{"tick",id(p.tick)},{"value",p.value},{"curve",int(p.curveType)},{"amount",p.curveAmount}}));
            if(!page.nextOffset)break;at=*page.nextOffset;
        }
    }
    const auto scan=commands_.pluginScanProgress().state;
    return object({{"rows",rows},{"generation",id(generation)},{"error",error},{"scanning",scan==control::PluginOperationState::running || scan==control::PluginOperationState::cancelling}});
}
Json HostPluginResources::execute(const Json& action)
{
    if(busy_)return failure("pluginBusy");
    if(!commands_.pluginsAvailable())return failure("pluginUnavailable");
    struct Guard {bool& flag;Guard(bool& f):flag(f){flag=true;}~Guard(){flag=false;}} guard(busy_);
    const auto op=action["op"].toString();control::Result result;model::ObjectId slot{};
    if(op=="pluginScan")
        result=commands_.execute(control::PluginAction{control::PluginActionKind::scan});
    else if(op=="pluginAdd")
    {
        model::ObjectId channel{};if(!unsignedId(action["channel"],channel) || !text(action["key"],256) || !text(action["classId"],64))return failure("invalidPlugin");
        std::vector<control::PluginEntry> matches;
        for(std::size_t at=0;;)
        {
            const auto page=commands_.pluginCatalog(at,128);if(!page.result.ok())return failure(juce::String::fromUTF8(control::errorMessage(page.result.error)));
            for(const auto& entry:page.items)if(entry.description.key==action["key"].toString().toStdString() && entry.classId==action["classId"].toString().toStdString() && entry.processValidated && entry.metadataValidated)matches.push_back(entry);
            if(!page.nextOffset)break;at=*page.nextOffset;
        }
        if(matches.size()!=1)return failure("pluginUnavailableOrAmbiguous");
        const auto& entry=matches.front();result=commands_.execute(control::PluginTransaction{{control::LoadPlugin{channel,0,entry.description.instrument,entry.description,entry.classId}}});slot=result.id;
    }
    else
    {
        if(!unsignedId(action["slot"],slot) || !slot)return failure("pluginNotFound");
        const auto project=commands_.clusterProject();const auto found=std::find_if(project->plugins.begin(),project->plugins.end(),[&](const auto& s){return s.id==slot;});
        if(found==project->plugins.end())return failure("pluginNotFound");const auto original=*found;
        if(op=="pluginRemove")result=commands_.execute(control::PluginTransaction{{control::RemovePlugin{slot}}});
        else if(op=="pluginBypass")
        {if(!action["enabled"].isBool())return failure("invalidValue");result=commands_.execute(control::PluginTransaction{{control::EnablePlugin{slot,bool(action["enabled"])}}});}
        else if(op=="pluginCapture")result=commands_.execute(control::PluginAction{control::PluginActionKind::capture,slot});
        else if(op=="pluginParameter" || op=="pluginAutomationPut" || op=="pluginAutomationDelete")
        {
            if(!text(action["parameter"]) || !model::validName(action["parameter"].toString().toStdString()))return failure("invalidPluginParameter");
            const auto parameter=action["parameter"].toString().toStdString();std::optional<control::PluginParameterInfo> info;
            for(std::size_t at=0;;){const auto page=commands_.pluginParameters(slot,at,128);if(!page.result.ok())break;for(const auto& p:page.items)if(p.id==parameter)info=p;if(info || !page.nextOffset)break;at=*page.nextOffset;}
            if(!info)return failure("pluginParameterUnavailable");
            if(op=="pluginParameter")
            {if(!finite(action["value"],0,1))return failure("invalidValue");result=commands_.execute(control::PluginTransaction{{control::SetPluginParameter{slot,parameter,info->name,double(action["value"])}}});}
            else
            {
                if(!info->automatable)return failure("parameterNotAutomatable");std::vector<model::AutomationPoint> points;
                for(const auto& p:original.parameters)if(p.id==parameter)points=p.automation.points;
                if(op=="pluginAutomationPut")
                {
                    std::uint64_t tick{};if(!unsignedId(action["tick"],tick) || tick>std::uint64_t(model::maxTimelineTicks) || !finite(action["value"],0,1))return failure("invalidAutomationPoint");
                    auto p=std::find_if(points.begin(),points.end(),[&](const auto& p){return p.tick==std::int64_t(tick);});
                    if(p==points.end())points.push_back({0,std::int64_t(tick),double(action["value"])});else p->value=double(action["value"]);
                    std::sort(points.begin(),points.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});
                }
                else
                {
                    std::uint64_t point{};if(!unsignedId(action["point"],point) || !point || std::none_of(points.begin(),points.end(),[&](const auto& p){return p.id==point;}))return failure("pointNotFound");
                    std::erase_if(points,[&](const auto& p){return p.id==point;});
                }
                control::PluginTransaction tx{{control::SetPluginParameter{slot,parameter,info->name,info->value},control::SetPluginCurve{slot,parameter,true,true,std::move(points)}}};result=commands_.execute(tx);
            }
        }
        else if(op=="pluginPresetSave")
        {
            if(!text(action["name"]) || !model::validName(action["name"].toString().toStdString()) || presets_.size()>=512)return failure("invalidPresetNameOrLimit");
            result=commands_.execute(control::PluginAction{control::PluginActionKind::capture,slot});if(!result.ok())return failure(juce::String::fromUTF8(control::errorMessage(result.error)));
            const auto current=commands_.clusterProject();const auto at=std::find_if(current->plugins.begin(),current->plugins.end(),[&](const auto& s){return s.id==slot;});if(at==current->plugins.end())return failure("pluginNotFound");
            auto values=array();for(std::size_t offset=0;;){const auto page=commands_.pluginParameters(slot,offset,128);if(!page.result.ok())return failure(juce::String::fromUTF8(control::errorMessage(page.result.error)));for(const auto& p:page.items)values.append(object({{"id",juce::String(p.id)},{"name",juce::String(p.name)},{"value",p.value}}));if(!page.nextOffset)break;offset=*page.nextOffset;}
            const auto preset=juce::Uuid().toString();auto metadata=object({{"id",preset},{"name",action["name"]},{"key",juce::String(at->description.key)},{"classId",juce::String(at->classId)},{"instrument",at->instrument},{"bytes",int(at->state.size())},{"crc",id(at->stateCrc)}});
            auto document=metadata.clone();document.getDynamicObject()->setProperty("schema",1);document.getDynamicObject()->setProperty("values",values);document.getDynamicObject()->setProperty("state",juce::Base64::toBase64(at->state.data(),at->state.size()));
            try{detail::secureDirectory(storage_.parent_path());detail::secureDirectory(storage_);detail::writePrivate(presetFile(storage_,preset),juce::JSON::toString(document,true).toStdString());presets_.append(metadata);persistPresets();}
            catch(const std::exception& e){return failure(e.what());}
            return object({{"state","assigned"},{"error",""},{"slot",id(slot)},{"preset",preset},{"revision",id(commands_.snapshot().revision)},{"loadState","preset saved on owner"}});
        }
        else if(op=="pluginPresetLoad")
        {
            if(!uuid(action["preset"]) || std::none_of(presets_.getArray()->begin(),presets_.getArray()->end(),[&](const auto& p){return p["id"].toString()==action["preset"].toString();}))return failure("presetNotFound");
            try
            {
                const auto document=readJson(presetFile(storage_,action["preset"].toString()),6*1024*1024);
                if(int(document["schema"])!=1 || document["key"].toString().toStdString()!=original.description.key || document["classId"].toString().toStdString()!=original.classId || !document["state"].isString() || document["state"].toString().length()>int(model::maxPluginStateBytes*4/3+8) || !document["values"].isArray() || document["values"].size()>int(model::maxPluginParameters))return failure("presetIdentityOrSizeMismatch");
                juce::MemoryOutputStream decoded;if(!juce::Base64::convertFromBase64(decoded,document["state"].toString()) || decoded.getDataSize()>model::maxPluginStateBytes)return failure("invalidPresetState");
                const auto* begin=static_cast<const std::uint8_t*>(decoded.getData());std::vector<std::uint8_t> state(begin,begin+decoded.getDataSize());std::uint64_t crc{};
                if(!unsignedId(document["crc"],crc) || crc!=model::pluginStateCrc(state))return failure("presetChecksum");
                std::vector<control::PluginParameterValue> values;
                for(const auto& old:original.parameters)
                {
                    bool present=false;for(const auto& p:*document["values"].getArray())if(p["id"].toString().toStdString()==old.id && text(p["name"]) && finite(p["value"],0,1)){values.push_back({old.id,p["name"].toString().toStdString(),double(p["value"])});present=true;break;}
                    if(!present)return failure("presetParameterMismatch");
                }
                result=commands_.execute(control::PluginTransaction{{control::SetPluginState{slot,std::move(state)},control::SetPluginParameterValues{slot,std::move(values)}}});
            }
            catch(const std::exception& e){return failure(e.what());}
        }
        else return failure("unsupportedPluginOperation");
    }
    if(!result.ok())return failure(juce::String::fromUTF8(control::errorMessage(result.error)));
    auto response=object({{"state","assigned"},{"error",""},{"slot",id(slot)},{"revision",id(commands_.snapshot().revision)},{"loadState","owner committed; runtime status in slots catalogue"}});
    if(op=="pluginCapture" || op=="pluginPresetLoad")
    {
        const auto project=commands_.clusterProject();
        const auto stored=std::find_if(project->plugins.begin(),project->plugins.end(),[&](const auto& item){return item.id==slot;});
        if(stored!=project->plugins.end())
        {
            auto* fields=response.getDynamicObject();
            fields->setProperty("state_bytes",int(stored->state.size()));
            fields->setProperty("state_crc",id(stored->stateCrc));
            if(op=="pluginCapture")fields->setProperty("state_captured",true);
        }
    }
    return response;
}
}
