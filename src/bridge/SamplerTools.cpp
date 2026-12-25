#include <opendaw/bridge/Bridge.h>
#include "McpPermissions.h"

namespace opendaw::bridge
{
namespace
{
Json ok(Json data){return object({{"ok",true},{"data",data}});}
std::uint64_t number(const Json& args,const char* key)
{std::uint64_t value{};unsignedId(args[key],value);return value;}
const char* overlapName(model::SamplerOverlap overlap)
{
    switch(overlap)
    {
        case model::SamplerOverlap::layer:return "layer";
        case model::SamplerOverlap::roundRobin:return "round_robin";
        case model::SamplerOverlap::exclusive:return "exclusive";
    }
    return "layer";
}
const char* statusName(control::PluginOperationState state)
{
    using State=control::PluginOperationState;
    switch(state)
    {
        case State::idle:return "idle";
        case State::running:return "running";
        case State::cancelling:return "cancelling";
        case State::completed:return "completed";
        case State::cancelled:return "cancelled";
        case State::failed:return "failed";
    }
    return "failed";
}
Json zoneInfo(const model::SamplerZone& z)
{
    const auto name=std::filesystem::u8path(z.path).filename().u8string();
    return object({{"zone_id",id(z.id)},{"sample_name",juce::String::fromUTF8(reinterpret_cast<const char*>(name.c_str()))},
        {"frames",id(z.frames)},{"sample_rate",int(z.sampleRate)},{"channels",int(z.channels)},{"root_note",z.rootKey},
        {"key_low",z.keyLow},{"key_high",z.keyHigh},{"velocity_low",z.velocityLow},{"velocity_high",z.velocityHigh},
        {"transpose",z.semitones},{"fine_tune",z.fineTune},{"gain",z.gain},{"pan",z.pan},{"enabled",z.enabled},
        {"one_shot",z.mode==model::SamplerMode::oneShot},{"loop",z.loop},{"loop_start",id(z.loopStart)},
        {"loop_end",id(z.loopEnd)},{"round_robin_group",z.roundRobinGroup},{"variant",z.variant},{"priority",z.priority},{"choke_group",z.chokeGroup}});
}
}

Json Bridge::dispatchSamplerTools(const Request& r)
{
    using namespace control;
    using namespace model;
    const auto& a=r.arguments;
    const auto& n=r.name;
    const auto trackId=number(a,"track_id");
    const auto offset=std::size_t(int(a["offset"]));
    const auto limit=a.hasProperty("limit")?std::size_t(int(a["limit"])):maxPageSize;
    if(n=="list_sampler_presets")
    {
        const auto presets=commands_.savedSamplerPresets(offset,limit);
        if(!presets.result.ok())return failure("invalid_page","Sampler preset page is outside the catalog");
        auto items=array();
        for(const auto& item:presets.items)items.append(object({{"preset_id",juce::String(item.id)},
            {"name",juce::String::fromUTF8(item.name.c_str())},{"missing_files",int(item.missingFiles)},{"valid",item.result.ok()}}));
        return ok(object({{"items",items},{"next_offset",presets.nextOffset?Json(int(*presets.nextOffset)):Json()}}));
    }
    if(n=="get_sampler_preset_status")
    {
        commands_.pollSamplerPresets();
        const auto status=commands_.samplerPresetStatus();
        if(samplerPresetClient_!=r.clientId || samplerPresetEpoch_!=epoch_ || samplerPresetOperation_!=status.operationId)
            return failure("not_found","No current preset operation for this client");
        return ok(object({{"operation_id",id(status.operationId)},{"status",statusName(status.state)},
            {"phase",juce::String(status.phase)},{"preset_id",juce::String(status.presetId)},
            {"error_code",int(status.result.error)}}));
    }
    if(n=="refresh_sampler_presets" || n=="save_sampler_preset")
    {
        auto answer=n=="refresh_sampler_presets"?execute(ListSamplerPresets{},r)
            :execute(SaveSamplerPreset{trackId,a["name"].toString().toStdString()},r);
        if(!bool(answer["ok"]))return answer;
        samplerPresetOperation_=commands_.samplerPresetStatus().operationId;
        samplerPresetClient_=r.clientId;samplerPresetEpoch_=epoch_;
        return ok(object({{"operation_id",id(samplerPresetOperation_)},{"status","pending"}}));
    }
    if(n!="get_sampler_info" && n!="list_sampler_zones" && n!="assign_sampler_instrument"
        && n!="set_sampler_settings" && n!="load_sampler_sample" && n!="load_sampler_samples"
        && n!="update_sampler_zone" && n!="duplicate_sampler_zone" && n!="delete_sampler_zone")return {};
    const auto project=commands_.clusterProject();
    const auto found=std::find_if(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.id==trackId;});
    if(found==project->tracks.end() || found->kind!=TrackKind::midi)return failure("not_found","A local MIDI track is required");
    const auto& instrument=found->instrument;
    const auto& settings=instrument.sampler;
    if(n=="assign_sampler_instrument")
    {
        if(instrument.kind==InstrumentKind::sampler)return ok(object({{"track_id",id(trackId)},{"existing",true}}));
        if(instrument.kind!=InstrumentKind::sine || std::any_of(project->plugins.begin(),project->plugins.end(),
            [&](const auto& plugin){return plugin.instrument && plugin.channel==trackId;}))
            return failure("instrument_slot_occupied","Remove the existing instrument before assigning the sampler");
        InstrumentState assigned;assigned.kind=InstrumentKind::sampler;
        return execute(SessionTransaction{{AssignInstrument{trackId,std::move(assigned)}}},r);
    }
    if(instrument.kind!=InstrumentKind::sampler)return failure("sampler_not_assigned","Assign the native sampler first");
    const auto legacy=!samplerHasMapping(settings) && !settings.path.empty();
    const auto entries=legacy?std::vector{legacySamplerZone(settings)}:settings.zones;
    if(n=="get_sampler_info")
    {
        const auto graph=commands_.audioBuildStatus();
        const auto active=commands_.engineTelemetry().activeRevision;
        const auto revision=commands_.snapshot().revision;
        const auto ready=std::find_if(graph->samplers.begin(),graph->samplers.end(),[&](const auto& info){return info.trackId==trackId;});
        const bool current=graph->revision==revision;
        return ok(object({{"track_id",id(trackId)},{"voices",settings.voices},{"zones",int(entries.size())},
            {"drumkit",settings.drumkit},{"overlap",overlapName(settings.overlap)},
            {"graph_pending",!current || graph->building || active!=revision},
            {"ready",current && !graph->building && active==revision && ready!=graph->samplers.end() && ready->error.empty()},
            {"graph_error",current && ready!=graph->samplers.end()?juce::String::fromUTF8(ready->error.c_str()):juce::String{}}}));
    }
    if(n=="list_sampler_zones")
    {
        if(a.hasProperty("revision") && number(a,"revision")!=commands_.snapshot().revision)
            return failure("stale_revision","Refresh the sampler zone page");
        if(offset>entries.size())return failure("invalid_page","Sampler zone page is outside the mapping");
        const auto end=std::min(entries.size(),offset+limit);
        auto items=array();for(auto i=offset;i<end;++i)items.append(zoneInfo(entries[i]));
        return ok(object({{"items",items},{"revision",id(commands_.snapshot().revision)},
            {"next_offset",end<entries.size()?Json(int(end)):Json()}}));
    }
    if(n=="set_sampler_settings")
    {
        auto overlap=settings.overlap;
        if(a.hasProperty("overlap"))
        {
            const auto mode=a["overlap"].toString();
            if(mode=="layer")overlap=SamplerOverlap::layer;
            else if(mode=="round_robin")overlap=SamplerOverlap::roundRobin;
            else if(mode=="exclusive")overlap=SamplerOverlap::exclusive;
            else return failure("invalid_arguments","Unknown sampler overlap mode");
        }
        SessionTransaction changes;
        if(a.hasProperty("voices"))
        {
            auto updated=instrument;updated.sampler.voices=int(a["voices"]);
            changes.edits.emplace_back(AssignInstrument{trackId,std::move(updated)});
        }
        if(a.hasProperty("drumkit") || a.hasProperty("overlap"))
            changes.edits.emplace_back(SetSamplerMapping{trackId,a.hasProperty("drumkit")?bool(a["drumkit"]):settings.drumkit,overlap});
        if(changes.edits.empty())return failure("invalid_arguments","Supply a sampler setting to change");
        return execute(changes,r);
    }
    const auto zoneId=number(a,"zone_id");
    const auto existing=std::find_if(entries.begin(),entries.end(),[&](const auto& zone){return zone.id==zoneId;});
    if((zoneId && existing==entries.end()) || (!zoneId && (n=="update_sampler_zone" || n=="duplicate_sampler_zone" || n=="delete_sampler_zone")))
        return failure("not_found","Sampler zone is absent");
    if(n=="duplicate_sampler_zone")return execute(SessionTransaction{{DuplicateSamplerZone{trackId,zoneId}}},r);
    if(n=="delete_sampler_zone")return execute(SessionTransaction{{RemoveSamplerZone{trackId,zoneId}}},r);
    SamplerZone zone=existing==entries.end()?SamplerZone{}:*existing;
    if(a.hasProperty("one_shot"))
    {
        zone.mode=bool(a["one_shot"])?SamplerMode::oneShot:SamplerMode::gate;
        if(zone.mode==SamplerMode::oneShot)zone.loop=false;
    }
    if(n=="update_sampler_zone")
    {
        for(const auto& [key,value]:std::initializer_list<std::pair<const char*,int*>>{{"root_note",&zone.rootKey},
            {"key_low",&zone.keyLow},{"key_high",&zone.keyHigh},{"velocity_low",&zone.velocityLow},{"velocity_high",&zone.velocityHigh},
            {"transpose",&zone.semitones},{"round_robin_group",&zone.roundRobinGroup},{"variant",&zone.variant},{"priority",&zone.priority},
            {"choke_group",&zone.chokeGroup}})
            if(a.hasProperty(key))*value=int(a[key]);
        if(a.hasProperty("gain"))zone.gain=double(a["gain"]);
        if(a.hasProperty("pan"))zone.pan=double(a["pan"]);
        if(a.hasProperty("fine_tune"))zone.fineTune=double(a["fine_tune"]);
        if(a.hasProperty("enabled"))zone.enabled=bool(a["enabled"]);
        if(a.hasProperty("loop"))zone.loop=bool(a["loop"]);
        if(a.hasProperty("loop_start"))zone.loopStart=number(a,"loop_start");
        if(a.hasProperty("loop_end"))zone.loopEnd=number(a,"loop_end");
        return execute(SessionTransaction{{UpdateSamplerZone{trackId,std::move(zone)}}},r);
    }
    const bool multiple=n=="load_sampler_samples";
    auto paths=multiple?a["paths"]:array();
    if(!multiple)paths.append(a["path"]);
    const auto noteField=multiple?"first_note":"note";
    const auto note=a.hasProperty(noteField)?int(a[noteField]):-1;
    if(note>=0 && note+paths.size()>128)return failure("invalid_arguments","Mapped samples extend beyond MIDI note 127");
    if(!zoneId && settings.drumkit && note<0)return failure("invalid_arguments","A MIDI note is required for new drum zones");
    if(!zoneId && entries.size()+std::size_t(paths.size())>maxSamplerZones)return failure("limit_exceeded","Sampler zone limit reached");
    std::vector<std::pair<std::filesystem::path,SamplerZone>> sources;
    for(int i=0;i<paths.size();++i)
    {
        auto mapped=zone;
        if(note>=0)mapped.rootKey=mapped.keyLow=mapped.keyHigh=note+i;
        sources.emplace_back(std::filesystem::u8path(paths[i].toString().toStdString()),std::move(mapped));
    }
    return beginSamplerLoad(r,std::move(sources));
}
}
