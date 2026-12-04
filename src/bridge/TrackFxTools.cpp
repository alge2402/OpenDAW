#include <opendaw/bridge/Bridge.h>
#include <algorithm>

namespace opendaw::bridge
{
namespace
{
using namespace model;using namespace control;
Json str(const std::string& s){return juce::String::fromUTF8(s.c_str());}
Json ok(Json v){return object({{"ok",true},{"data",v}});}
Json error(Result r){auto v=failure(r.error==Error::staleRevision?"stale_revision":"command_failed",juce::String::fromUTF8(errorMessage(r.error)));v.getDynamicObject()->setProperty("control_code",int(r.error));return v;}
bool effect(const PluginEntry& e){const auto& d=e.description;return !d.instrument && d.inputs>=1 && d.inputs<=2 && d.outputs>=1 && d.outputs<=2;}
bool classId(const std::string& s){return s.size()==32 && std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='A'&&c<='F');});}
juce::String escaped(const std::string& s){constexpr char hex[]="0123456789ABCDEF";std::string out;for(unsigned char c:s){if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.')out+=char(c);else{out+='%';out+=hex[c>>4];out+=hex[c&15];}}return out;}
template<class T,class F>Json page(const std::vector<T>& source,std::size_t at,std::size_t limit,std::uint64_t revision,F convert)
{
    if(at>source.size())return error({Error::invalidPage});auto rows=array();std::size_t bytes=0,index=at;
    for(;index<source.size() && rows.size()<int(limit);++index){auto row=convert(source[index],index);const auto size=encode(row).getNumBytesAsUTF8();if(bytes+size>maxMessageBytes-2048)break;bytes+=size;rows.append(row);}
    return ok(object({{"items",rows},{"revision",id(revision)},{"next_offset",index<source.size()?Json(int(index)):Json()}}));
}
}
Json Bridge::dispatchTrackFx(const Request& request)
{
    const auto& a=request.arguments;const auto& name=request.name;auto uid=[&](const char* key){std::uint64_t n{};unsignedId(a[key],n);return n;};
    const auto at=a.hasProperty("offset")?std::size_t(int(a["offset"])):0,limit=a.hasProperty("limit")?std::size_t(int(a["limit"])):maxPageSize;
    const auto revision=commands_.snapshot().revision;
    if(name=="list_available_fx_plugins")
    {
        std::vector<PluginEntry> entries;std::optional<std::uint64_t> generation;if(a.hasProperty("revision"))generation=uid("revision");
        const auto search=a["search"].toString().toLowerCase();
        for(std::size_t offset=0;;){const auto p=commands_.pluginCatalog(offset,128,generation);if(!p.result.ok())return error(p.result);generation=p.revision;for(const auto& e:p.items)if(effect(e) && (str(e.description.name+" "+e.description.vendor).toString().toLowerCase().contains(search)))entries.push_back(e);if(!p.nextOffset)break;offset=*p.nextOffset;}
        return page(entries,at,limit,*generation,[](const auto& e,std::size_t){return object({{"plugin_class_id",str(e.classId)},{"name",str(e.description.name)},{"vendor",str(e.description.vendor)},{"type","VST3 audio effect"},{"inputs",e.description.inputs},{"outputs",e.description.outputs},{"available",e.processValidated && e.status=="OK" && classId(e.classId)},{"status",str(e.status)}});});
    }
    if(a.hasProperty("revision") && uid("revision")!=revision)return error({Error::staleRevision});
    const auto channel=uid("track_id");if(!channel || !track(channel))return error({Error::trackNotFound});
    const auto effects=commands_.channelEffects(channel).items;std::vector<PluginSlot> slots;
    for(std::size_t offset=0;;){const auto p=commands_.pluginSlots(offset,128);for(const auto& s:p.items)if(s.channel==channel)slots.push_back(s);if(!p.nextOffset)break;offset=*p.nextOffset;}
    const auto statuses=commands_.pluginStatuses();
    auto row=[&](const EffectSlot& e,std::size_t index)
    {
        const auto s=std::find_if(slots.begin(),slots.end(),[&](const auto& s){return s.id==e.id && !s.instrument;});const auto status=std::find_if(statuses.begin(),statuses.end(),[&](const auto& s){return s.slot==e.id;});
        return object({{"track_id",id(channel)},{"slot_id",id(e.id)},{"index",int(index)},{"name",str(s==slots.end()?e.name:s->description.name)},{"plugin_class_id",s==slots.end()?Json():str(s->classId)},{"vendor",s==slots.end()?Json():str(s->description.vendor)},{"bypass",e.bypassed || (s!=slots.end() && !s->enabled)},{"assigned",s!=slots.end()},{"loaded",status!=statuses.end() && status->loaded},{"missing",status!=statuses.end() && status->missing},{"runtime_known",status!=statuses.end()},{"status",status==statuses.end()?Json("pending_or_unassigned"):str(status->message)},{"latency_samples",status==statuses.end()?Json():Json(status->latency)},{"state_crc",s==slots.end()?Json():id(s->stateCrc)},{"inputs",s==slots.end()?Json():Json(s->inputs)},{"outputs",s==slots.end()?Json():Json(s->outputs)}});
    };
    if(name=="list_track_fx")
    {
        auto out=page(effects,at,limit,revision,row);if(!bool(out["ok"]))return out;
        int latency=0,instrumentLatency=0;bool known=true;
        for(const auto& e:effects){const auto s=std::find_if(statuses.begin(),statuses.end(),[&](const auto& s){return s.slot==e.id && s.loaded;});if(s==statuses.end())known=false;else latency+=s->latency;}
        for(const auto& slot:slots)if(slot.instrument)for(const auto& s:statuses)if(s.slot==slot.id && s.loaded)instrumentLatency+=s.latency;
        out["data"].getDynamicObject()->setProperty("chain_latency_samples",known?Json(latency):Json());out["data"].getDynamicObject()->setProperty("instrument_latency_samples",instrumentLatency);return out;
    }
    const auto slotId=uid("slot_id");const auto selected=std::find_if(effects.begin(),effects.end(),[&](const auto& e){return e.id==slotId;});
    if(name!="add_track_fx" && selected==effects.end())return error({Error::effectNotFound});
    if(name=="get_track_fx")return ok(row(*selected,std::size_t(selected-effects.begin())));
    if(name=="add_track_fx" || name=="replace_track_fx")
    {
        const auto identity=a["plugin_class_id"].toString().toStdString();if(!classId(identity))return error({Error::pluginIdentityMismatch});std::optional<PluginEntry> match;
        for(std::size_t offset=0;;){const auto p=commands_.pluginCatalog(offset,128);if(!p.result.ok())return error(p.result);for(const auto& e:p.items)if(e.classId==identity && effect(e) && e.processValidated && e.status=="OK"){match=e;break;}if(match || !p.nextOffset)break;offset=*p.nextOffset;}
        if(!match)return error({Error::pluginUnavailable});return execute(PluginTransaction{{LoadPlugin{channel,name=="replace_track_fx"?slotId:0,false,match->description,identity}}},request);
    }
    if(name=="remove_track_fx")return execute(MixerTransaction{{DeleteChannelEffect{channel,slotId}}},request);
    if(name=="move_track_fx")return execute(MixerTransaction{{MoveChannelEffect{channel,slotId,std::size_t(int(a["index"]))}}},request);
    if(name=="set_track_fx_bypass")return execute(MixerTransaction{{EditChannelEffect{channel,slotId,selected->name,selected->identifier,bool(a["bypass"])}}},request);
    const auto slot=std::find_if(slots.begin(),slots.end(),[&](const auto& s){return s.id==slotId && !s.instrument;});if(slot==slots.end())return error({Error::pluginNotFound});
    if(name=="get_track_fx_state")
    {
        const auto p=commands_.pluginState(slotId,at,a.hasProperty("limit")?limit:4096,revision);if(!p.result.ok())return error(p.result);std::string hex;hex.reserve(p.items.size()*2);constexpr char digits[]="0123456789abcdef";for(auto byte:p.items){hex+=digits[byte>>4];hex+=digits[byte&15];}
        std::size_t size=at+p.items.size();if(p.nextOffset){for(std::size_t offset=*p.nextOffset;;){const auto tail=commands_.pluginState(slotId,offset,4096,revision);size=offset+tail.items.size();if(!tail.nextOffset)break;offset=*tail.nextOffset;}}
        return ok(object({{"track_id",id(channel)},{"slot_id",id(slotId)},{"plugin_class_id",str(slot->classId)},{"encoding","hex"},{"source","saved_project_state"},{"offset",int(at)},{"size_bytes",int(size)},{"state_crc",id(slot->stateCrc)},{"bytes",str(hex)},{"next_offset",p.nextOffset?Json(int(*p.nextOffset)):Json()},{"revision",id(revision)}}));
    }
    std::vector<PluginParameterInfo> parameters;const bool loaded=std::any_of(statuses.begin(),statuses.end(),[&](const auto& s){return s.slot==slotId && s.loaded;});
    std::optional<std::size_t> runtimeNext;
    if(loaded){const auto p=commands_.pluginParameters(slotId,at,limit,revision);if(!p.result.ok())return error(p.result);parameters=p.items;runtimeNext=p.nextOffset;}
    else for(const auto& p:slot->parameters)parameters.push_back({p.id,p.name,p.value,false});
    auto out=page(parameters,loaded?0:at,limit,revision,[&](const auto& p,std::size_t){return object({{"track_id",id(channel)},{"slot_id",id(slotId)},{"plugin_class_id",str(slot->classId)},{"parameter",str(p.id)},{"name",str(p.name)},{"value",p.value},{"automatable",p.automatable},{"metadata_known",loaded},{"discrete",p.discrete},{"step_count",p.steps},{"target_id","vst3:"+id(slotId).toString()+":"+escaped(p.id)}});});
    if(loaded && bool(out["ok"])){const auto emitted=std::size_t(out["data"]["items"].size());out["data"].getDynamicObject()->setProperty("next_offset",emitted<parameters.size()?Json(int(at+emitted)):runtimeNext?Json(int(*runtimeNext)):Json());}return out;
}
}
