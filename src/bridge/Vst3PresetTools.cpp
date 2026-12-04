#include <opendaw/bridge/Bridge.h>
#include "McpPermissions.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#elif JUCE_LINUX || JUCE_MAC
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace opendaw::bridge
{
namespace
{
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
constexpr std::size_t maxPresetBytes=model::maxPluginStateBytes+16384;
constexpr auto scanBudget=std::chrono::seconds(20);
constexpr auto fileLifetime=std::chrono::seconds(90);
constexpr auto kontaktClass="5653544E694B386B6F6E74616B742038";

struct PresetFile
{
    fs::path path;
    juce::String id,classId,name,category,description,character;
};

juce::String pathText(const fs::path& path)
{
    const auto text=path.generic_u8string();
    return juce::String::fromUTF8(reinterpret_cast<const char*>(text.data()),static_cast<int>(text.size()));
}

bool classValid(const juce::String& value)
{
    return value.length()==32 && value.containsOnly("0123456789ABCDEF") && value.containsAnyOf("123456789ABCDEF");
}

Json ok(Json data) {return object({{"ok",true},{"data",data}});}

Json pluginFailure(control::Result result)
{
    using control::Error;
    const auto code=[&]
    {
        switch(result.error)
        {
            case Error::busy:return "busy";
            case Error::staleRevision:return "stale_revision";
            case Error::pluginUnavailable:return "vst3_not_ready";
            case Error::pluginProgramUnavailable:return "program_unavailable";
            case Error::pluginPresetRejected:return "preset_rejected";
            case Error::pluginPresetUnconfirmed:return "preset_unconfirmed";
            case Error::pluginPresetRollbackFailed:return "preset_rollback_failed";
            case Error::pluginStateInvalid:return "plugin_state_unavailable";
            case Error::unsupportedPluginBus:return "unsupported_plugin_layout";
            case Error::pluginIdentityMismatch:return "plugin_identity_mismatch";
            case Error::limitExceeded:return "plugin_state_limit";
            default:return "vst3_command_failed";
        }
    }();
    return failure(code,juce::String::fromUTF8(control::errorMessage(result.error)));
}

std::uint64_t unsignedField(const Json& args,const char* name)
{
    std::uint64_t value{};
    unsignedId(args[name],value);
    return value;
}

bool includes(const juce::String& value,const juce::String& query)
{
    return query.isEmpty() || value.containsIgnoreCase(query);
}

juce::String browser(const model::PluginDescription& d,const juce::String& classId)
{
    if(d.vendor!="Native Instruments")return "unknown";
#if JUCE_WINDOWS
    if(d.name=="Kontakt 8" && classId==kontaktClass)
        return "kontakt8_adapter";
#endif
    if(d.name=="FM8" || d.name=="Battery 4" || juce::String(d.name).startsWithIgnoreCase("Kontakt"))
        return "unsupported";
    return "unknown";
}

std::uint64_t little(const std::uint8_t* bytes,unsigned count)
{
    std::uint64_t value{};
    for(unsigned index=0;index<count;++index)value|=std::uint64_t(bytes[index])<<(index*8);
    return value;
}

bool describePreset(std::span<const std::uint8_t> bytes,PresetFile& result)
{
    if(bytes.size()<56 || std::memcmp(bytes.data(),"VST3",4)!=0 || little(bytes.data()+4,4)!=1)return false;
    const auto* rawClass=bytes.data()+8;
    if(!std::all_of(rawClass,rawClass+32,[](auto c){return (c>='0' && c<='9') || (c>='A' && c<='F') || (c>='a' && c<='f');}))
        return false;
    const auto component=juce::String::fromUTF8(reinterpret_cast<const char*>(rawClass),32).toUpperCase();
    if(!classValid(component) || component!=result.classId)return false;
    const auto table=little(bytes.data()+40,8);
    if(table<48 || table>bytes.size()-8 || std::memcmp(bytes.data()+table,"List",4)!=0)return false;
    const auto count=little(bytes.data()+table+4,4);
    if(count==0 || count>128 || count>(bytes.size()-table-8)/20)return false;

    bool componentState{},controllerState{},metadata{};
    std::span<const std::uint8_t> xml;
    std::vector<std::pair<std::uint64_t,std::uint64_t>> ranges;
    for(std::uint64_t index=0;index<count;++index)
    {
        const auto* entry=bytes.data()+table+8+index*20;
        const auto offset=little(entry+4,8),length=little(entry+12,8);
        if(offset<48 || offset>table || length>table-offset)return false;
        if(length)ranges.emplace_back(offset,offset+length);
        if(std::memcmp(entry,"Comp",4)==0)
        {
            if(componentState || !length)return false;
            componentState=true;
        }
        else if(std::memcmp(entry,"Cont",4)==0)
        {
            if(controllerState)return false;
            controllerState=true;
        }
        else if(std::memcmp(entry,"Info",4)==0)
        {
            if(metadata)return false;
            metadata=true;
            if(length<=16384)xml=bytes.subspan(static_cast<std::size_t>(offset),static_cast<std::size_t>(length));
        }
    }
    std::sort(ranges.begin(),ranges.end());
    for(std::size_t index=1;index<ranges.size();++index)
        if(ranges[index].first<ranges[index-1].second)return false;
    if(!componentState)return false;

    result.name=pathText(result.path.stem()).substring(0,128);
    if(xml.empty())return true;
    const auto content=juce::String::fromUTF8(reinterpret_cast<const char*>(xml.data()),static_cast<int>(xml.size()));
    if(content.contains("<!"))return true;
    if(auto doc=juce::parseXML(content);doc && doc->hasTagName("MetaInfo"))
        for(const auto* attribute:doc->getChildIterator())
            if(attribute->hasTagName("Attribute"))
            {
                const auto key=attribute->getStringAttribute("id");
                const auto value=attribute->getStringAttribute("value").trim().substring(0,128);
                if(key=="Name" && value.isNotEmpty())result.name=value;
                if(key=="MusicalInstrument")result.category=value;
                if(key=="MusicalCharacter")result.character=value;
                if(key=="Comment" || key=="Description")result.description=value;
            }
    return true;
}

std::vector<std::uint8_t> readPreset(const fs::path& path)
{
    const auto pin=model::DirectoryAccess::pinRead(path);
    if(!pin)return {};
#if JUCE_WINDOWS
    LARGE_INTEGER size{};
    if(!GetFileSizeEx(pin.get(),&size) || size.QuadPart<56 || size.QuadPart>static_cast<LONGLONG>(maxPresetBytes))return {};
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size.QuadPart));
    DWORD read{};
    if(!ReadFile(pin.get(),bytes.data(),static_cast<DWORD>(bytes.size()),&read,nullptr) || read!=bytes.size())return {};
    return bytes;
#elif JUCE_LINUX || JUCE_MAC
    const auto fd=*static_cast<int*>(pin.get());
    struct stat status{};
    if(fstat(fd,&status)!=0 || status.st_size<56 || status.st_size>static_cast<off_t>(maxPresetBytes))return {};
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(status.st_size));
    std::size_t done{};
    while(done<bytes.size())
    {
        const auto count=pread(fd,bytes.data()+done,bytes.size()-done,static_cast<off_t>(done));
        if(count<=0)return {};
        done+=static_cast<std::size_t>(count);
    }
    return bytes;
#else
    return {};
#endif
}

Json fileSummary(const PresetFile& file)
{
    return object({{"preset_id",file.id},{"name",file.name},{"class_id",file.classId},
        {"format","vstpreset"},{"category",file.category},{"description",file.description},
        {"character",file.character},
        {"category_source",file.category.isNotEmpty()?Json("vst3_metadata"):Json()}});
}
}

struct Bridge::Vst3PresetWork
{
    std::shared_ptr<model::DirectoryAccess> global,client;
    fs::path root;
    juce::String owner,epoch,classId,token;
    Clock::time_point deadline,expires;
    std::atomic<bool> ready{};
    bool failed{},truncated{};
    std::vector<PresetFile> files;
    std::vector<std::uint8_t> bytes;

    bool allows(const fs::path& path,bool directory=false) const
    {
        return global->allows(path,directory) && (!client || client->allows(path,directory));
    }

    void scan()
    {
        model::DirectoryAccess::Scope scope(global);
        std::error_code error;
        std::size_t visited{},readBytes{};
        const auto end=fs::recursive_directory_iterator{};
        for(auto it=fs::recursive_directory_iterator(root,fs::directory_options::skip_permission_denied,error);
            it!=end && !error && global->active();it.increment(error))
        {
            if(++visited>40000 || files.size()>=4096 || readBytes>=128u*1024u*1024u || Clock::now()>deadline)
            {
                truncated=true;
                break;
            }
            const auto path=it->path();
            const auto type=it->symlink_status(error);
            if(error)break;
            if(fs::is_symlink(type) || (fs::is_directory(type) && (it.depth()>=10 || !allows(path,true))))
                it.disable_recursion_pending();
            if(!fs::is_regular_file(type) || !pathText(path.extension()).equalsIgnoreCase(".vstpreset")
                || !allows(path))continue;
            try
            {
                auto source=readPreset(path);
                readBytes+=source.size();
                PresetFile result{path,juce::Uuid().toString(),classId};
                if(describePreset(source,result))files.push_back(std::move(result));
            }
            catch(const std::runtime_error&){continue;}
        }
        failed=bool(error) || !global->active();
        std::sort(files.begin(),files.end(),[](const auto& a,const auto& b)
        {
            const auto byName=a.name.compareIgnoreCase(b.name);
            return byName==0?a.path<b.path:byName<0;
        });
    }

    void prepare()
    {
        auto& file=files.front();
        if(!allows(file.path)){failed=true;return;}
        model::DirectoryAccess::Scope scope(global);
        bytes=readPreset(file.path);
        failed=!global->active() || Clock::now()>deadline || !describePreset(bytes,file);
        if(failed)bytes.clear();
    }
};

Json Bridge::dispatchVst3Presets(const Request& request)
{
    using control::Error;
    const auto& args=request.arguments;
    const auto& name=request.name;
    const auto trackId=unsignedField(args,"track_id");
    const auto slotId=unsignedField(args,"slot_id");
    const auto offset=args.hasProperty("offset")?int(args["offset"]):0;
    const auto limit=args.hasProperty("limit")?int(args["limit"]):32;
    const auto requestedClass=args["class_id"].toString().toUpperCase();
    const auto query=args["query"].toString();
    const auto category=args["category"].toString();
    if(args.hasProperty("class_id") && !classValid(requestedClass))
        return failure("invalid_class_id","Use the 32 hexadecimal digits from the VST3 scanner");
    if(name=="list_vst3_instruments" || name=="attach_vst3_instrument")
    {
        const auto project=commands_.clusterProject();
        const auto target=track(trackId);
        const auto existing=std::find_if(project->plugins.begin(),project->plugins.end(),[&](const auto& slot)
            {return slot.channel==trackId && slot.instrument;});
        const bool attach=name=="attach_vst3_instrument";
        const auto key=args["plugin_key"].toString();
        const auto version=args["version"].toString();
        const auto kind=args.hasProperty("kind")?args["kind"].toString():juce::String("instrument");
        if(kind!="instrument" && kind!="effect" && kind!="all")return failure("invalid_plugin_kind","Use instrument, effect or all");
        if(attach)
        {
            if(commands_.viewingRemoteProject())return failure("host_scope","Select the local project owner first");
            if(!target || target->kind!=model::TrackKind::midi)
                return failure("midi_track_required","Select an existing MIDI track");
            if(existing!=project->plugins.end())
            {
                if(existing->description.key!=key.toStdString()
                    || (!existing->classId.empty() && juce::String(existing->classId).toUpperCase()!=requestedClass))
                    return failure("track_instrument_occupied","The target owns a different instrument");
            }
            else if(target->instrument.kind!=model::InstrumentKind::sine)
                return failure("track_instrument_occupied","The target owns a SoundFont or sampler");
        }
        const auto generation=commands_.pluginRuntimeGeneration();
        const auto catalogGeneration=commands_.pluginCatalogGeneration();
        if(args.hasProperty("revision") && unsignedField(args,"revision")!=catalogGeneration)
            return failure("stale_catalog","Refresh the scanner catalog before requesting another page");
        std::optional<control::PluginEntry> match;
        auto items=array();
        int matches{};
        for(std::size_t at=0;;)
        {
            const auto entries=commands_.pluginCatalog(at,128,generation);
            if(!entries.result.ok())return pluginFailure(entries.result);
            for(const auto& entry:entries.items)
            {
                const auto& d=entry.description;
                const auto classId=juce::String(entry.classId).toUpperCase();
                const bool installed=entry.status!="Datei fehlt";
                const bool available=installed && entry.metadataValidated && entry.processValidated && classValid(classId);
                if((kind=="instrument" && !d.instrument) || (kind=="effect" && (!entry.metadataValidated || d.instrument))
                    || (key.isNotEmpty() && d.key!=key.toStdString()) || (version.isNotEmpty() && entry.version!=version.toStdString())
                    || (requestedClass.isNotEmpty() && classId!=requestedClass)
                    || !includes(juce::String(d.vendor),args["vendor"].toString()) || !includes(juce::String(d.category),category)
                    || (!includes(juce::String(d.name),query) && !includes(juce::String(d.vendor),query))
                    || (args.hasProperty("available") && bool(args["available"])!=available)
                    || (args.hasProperty("installed") && bool(args["installed"])!=installed))continue;
                if(attach)
                {
                    if(!available)continue;
                    if(match)return failure("plugin_ambiguous","Multiple validated installations match the exact scanner identity");
                    match=entry;
                }
                else if(matches++>=offset && items.size()<limit)
                    items.append(object({{"name",juce::String(d.name)},{"vendor",juce::String(d.vendor)},{"class_id",classId},
                        {"plugin_key",juce::String(d.key)},{"version",juce::String(entry.version)},{"category",juce::String(d.category)},
                        {"kind",entry.metadataValidated?(d.instrument?"instrument":"effect"):"unknown"},
                        {"installed",installed},{"available",available},{"scanner_status",juce::String(entry.status)}}));
            }
            if(!entries.nextOffset)break;
            at=*entries.nextOffset;
        }
        if(!attach)return ok(object({{"items",items},{"catalog_generation",id(catalogGeneration)},
            {"next_offset",offset+limit<matches?Json(offset+limit):Json()}}));
        if(!match)return failure("plugin_unavailable","Choose an exact validated instrument entry from the scanner");
        if(existing!=project->plugins.end())
        {
            if(existing->description.path!=match->description.path)
                return failure("track_instrument_occupied","The target uses a different installation");
            return ok(object({{"slot_id",id(existing->id)},{"track_id",id(trackId)},{"state","reused"}}));
        }
        const auto loaded=commands_.execute(control::PluginTransaction{{control::LoadPlugin{trackId,0,true,
            match->description,match->classId}}},request.revision);
        if(!loaded.ok())return pluginFailure(loaded);
        return ok(object({{"slot_id",id(loaded.id)},{"track_id",id(trackId)},{"state","loading"}}));
    }

    const auto [session,principal]=mcpPermissions_->presetOperationOwner(request,false);
    const auto actor=principal.isNotEmpty()?principal:session;
    const auto contentAllowed=[&](const fs::path& path,bool directory)
    {
        return actor.isNotEmpty() && policy_.allowExternal && directoryAccess_ && directoryAccess_->allows(path,directory)
            && mcpPermissions_->canReadKontaktContent(request,path);
    };
    const auto launch=[](const std::shared_ptr<Vst3PresetWork>& work,bool scan)
    {
        std::thread([work,scan]
        {
            try{if(scan)work->scan();else work->prepare();}
            catch(...){work->failed=true;}
            work->ready.store(true,std::memory_order_release);
        }).detach();
    };
    const auto newWork=[&]()
    {
        auto work=std::make_shared<Vst3PresetWork>();
        work->global=directoryAccess_;
        work->client=mcpPermissions_->clientContentScope(request);
        work->owner=actor;
        work->epoch=epoch_;
        work->deadline=Clock::now()+scanBudget;
        return work;
    };

    if(name=="search_vst3_presets")
    {
        const auto root=fs::u8path(args["root"].toString().toStdString());
        if(!contentAllowed(root,true))return failure("path_denied","Select a preset folder inside the approved local directories");
        auto work=vst3Catalog_;
        const auto same=work && work->owner==actor && work->epoch==epoch_ && work->root==root && work->classId==requestedClass;
        if(work && !work->ready.load(std::memory_order_acquire))
            return same?ok(object({{"state","scanning"}})):failure("busy","A preset directory scan is already running");
        if(!same || bool(args["refresh"]))
        {
            work=newWork();
            work->root=root;
            work->classId=requestedClass;
            launch(work,true);
            vst3Catalog_=work;
            return ok(object({{"state","scanning"}}));
        }
        if(work->failed)return failure("preset_scan_failed","The approved directory could not be scanned");
        auto items=array();
        int matches{};
        for(const auto& file:work->files)
            if((includes(file.name,query) || includes(file.description,query) || includes(file.character,query))
                && includes(file.category,category)
                && matches++>=offset && items.size()<limit)
                items.append(fileSummary(file));
        return ok(object({{"state","ready"},{"items",items},{"truncated",work->truncated},
            {"next_offset",offset+limit<matches?Json(offset+limit):Json()}}));
    }
    if(name=="get_vst3_preset_info")
    {
        const auto catalog=vst3Catalog_;
        if(!catalog || catalog->owner!=actor || catalog->epoch!=epoch_ || !catalog->ready.load(std::memory_order_acquire))
            return failure("preset_not_found","Search the approved preset folder first");
        const auto file=std::find_if(catalog->files.begin(),catalog->files.end(),[&](const auto& item)
            {return item.id==args["preset_id"].toString();});
        if(file==catalog->files.end())return failure("preset_not_found","Use a preset ID from your current search");
        if(!contentAllowed(file->path,false))return failure("path_denied","The preset source is outside the approved scope");
        auto work=vst3File_;
        const auto same=work && work->owner==actor && work->epoch==epoch_ && work->files.front().id==file->id;
        if(work && !work->ready.load(std::memory_order_acquire))
            return same?ok(object({{"state","preparing"}})):failure("busy","A preset file is already being validated");
        if(!same || Clock::now()>work->expires)
        {
            work=newWork();
            work->files.push_back(*file);
            work->token=juce::Uuid().toString();
            work->expires=Clock::now()+fileLifetime;
            launch(work,false);
            vst3File_=work;
            return ok(object({{"state","preparing"}}));
        }
        if(work->failed)return failure("preset_invalid","The source changed, could not be read, or no longer matches the component class");
        auto data=fileSummary(work->files.front());
        data.getDynamicObject()->setProperty("state","ready");
        data.getDynamicObject()->setProperty("preset_token",work->token);
        data.getDynamicObject()->setProperty("expires_in_seconds",int(std::chrono::duration_cast<std::chrono::seconds>(work->expires-Clock::now()).count()));
        return ok(data);
    }

    if(commands_.viewingRemoteProject())return failure("host_scope","Select the local project owner first");
    const auto target=track(trackId);
    if(!target || target->kind!=model::TrackKind::midi)return failure("midi_track_required","Select an existing MIDI track");
    const auto project=commands_.clusterProject();
    const auto slot=std::find_if(project->plugins.begin(),project->plugins.end(),[&](const auto& item)
        {return item.id==slotId && item.channel==trackId && item.instrument && item.enabled;});
    if(slot==project->plugins.end())return failure("slot_mismatch","Select the enabled VST3 instrument slot on this MIDI track");

    if(name=="load_vst3_program" || name=="load_vst3_preset")
    {
        if(commands_.engineTelemetry().playing)return failure("transport_running","Stop playback before changing an instrument preset");
        control::Vst3PresetChange change;
        change.slot=slotId;
        change.instance=unsignedField(args,"instance_id");
        if(!change.instance || change.instance!=commands_.vst3Instance(slotId))
            return failure("plugin_identity_mismatch","Refresh capabilities for the current plugin instance");
        const auto work=vst3File_;
        if(name=="load_vst3_program")change.program=int(args["program_index"]);
        else
        {
            if(!work || work->owner!=actor || actor.isEmpty() || work->epoch!=epoch_ || work->token!=args["preset_token"].toString()
                || !work->ready.load(std::memory_order_acquire) || work->failed || Clock::now()>work->expires)
                return failure("preset_token_unavailable","Get a current preset token from your approved file");
            if(!contentAllowed(work->files.front().path,false))return failure("path_denied","The preset source permission changed");
            change.classId=work->files.front().classId.toStdString();
            change.file=work->bytes;
        }
        const auto epoch=epoch_;
        const auto generation=commands_.projectGeneration();
        const auto authority=mcpAuthorityRevision_;
        const auto authorized=[&]
        {
            if(epoch_!=epoch || commands_.projectGeneration()!=generation || mcpAuthorityRevision_!=authority)return false;
            const auto [nowSession,nowPrincipal]=mcpPermissions_->presetOperationOwner(request);
            if((nowPrincipal.isNotEmpty()?nowPrincipal:nowSession)!=actor)return false;
            if(!change.program && (!contentAllowed(work->files.front().path,false) || Clock::now()>work->expires))return false;
            return true;
        };
        control::Vst3PresetResult report;
        const auto changed=commands_.changeVst3Preset(change,*request.revision,report,authorized);
        if(!changed.ok())return pluginFailure(changed);
        return ok(object({{"track_id",id(trackId)},{"slot_id",id(slotId)},{"instance_id",id(change.instance)},
            {"state_captured",true},{"state_changed",report.stateChanged},{"state_crc",id(report.stateCrc)},
            {"program_confirmed",report.programConfirmed},{"program_index",change.program?Json(*change.program):Json()},
            {"preset_name_verified",false},{"verification",report.programConfirmed?"program_index_confirmed":
                report.stateChanged?"native_state_changed":"native_state_unchanged"}}));
    }

    control::Vst3InstrumentView live;
    const auto viewed=commands_.inspectVst3(slotId,live);
    if(!viewed.ok())return pluginFailure(viewed);
    const auto classId=juce::String(slot->classId).toUpperCase();
    if(name=="list_vst3_programs")
    {
        auto items=array();
        int matches{};
        for(const auto& program:live.programs)
            if(includes(juce::String(program.name),query) && matches++>=offset && items.size()<limit)
                items.append(object({{"program_index",program.index},{"name",juce::String(program.name)},
                    {"current",program.index==live.currentProgram}}));
        return ok(object({{"items",items},{"instance_id",id(live.instance)},{"program_lists",!live.programs.empty()},
            {"instrument_browser",browser(slot->description,classId)},{"truncated",live.truncated},
            {"next_offset",offset+limit<matches?Json(offset+limit):Json()}}));
    }

    std::vector<std::uint8_t> captured;
    const auto state=commands_.snapshotNativeInstrument(slotId,captured);
    if(live.instance!=commands_.vst3Instance(slotId))
        return failure("plugin_identity_mismatch","The instance changed during inspection");
    const auto stateAvailable=state.ok() && !captured.empty();
    if(name=="get_vst3_capabilities")
        return ok(object({{"plugin",juce::String(slot->description.name)},{"class_id",classId},
            {"plugin_key",juce::String(slot->description.key)},{"track_id",id(trackId)},{"slot_id",id(slotId)},
            {"instance_id",id(live.instance)},{"program_lists",!live.programs.empty()},
            {"program_change",!live.programs.empty() && stateAvailable},{"program_scope","juce_vst3_program_selector"},
            {"preset_enumeration",!live.programs.empty()},{"preset_file_import",stateAvailable},
            {"internal_preset_enumeration",false},{"state_capture_available",stateAvailable},
            {"state_restore",stateAvailable},{"state_restore_verification","per_operation"},{"parameter_count",int(live.parameterCount)},
            {"editor_available",live.editor},{"instrument_browser",browser(slot->description,classId)}}));

    const auto program=std::find_if(live.programs.begin(),live.programs.end(),[&](const auto& item)
        {return item.index==live.currentProgram;});
    return ok(object({{"track_id",id(trackId)},{"slot_id",id(slotId)},{"instance_id",id(live.instance)},
        {"program_index",program==live.programs.end()?Json():Json(program->index)},
        {"program_name",program==live.programs.end()?Json():Json(juce::String(program->name))},
        {"state_captured",stateAvailable},{"state_crc",stateAvailable?id(model::pluginStateCrc(captured)):Json()},
        {"state_matches_project",stateAvailable?Json(slot->state==captured):Json()},
        {"preset_file_name",Json()},{"instrument_browser",browser(slot->description,classId)}}));
}
}

