#include <opendaw/bridge/Bridge.h>
#include "McpPermissions.h"
#include <charconv>

namespace opendaw::bridge
{
namespace
{
using namespace control;using namespace model;
juce::String escaped(const std::string& value)
{constexpr char hex[]="0123456789ABCDEF";std::string out;for(unsigned char c:value){if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.')out+=char(c);else{out+='%';out+=hex[c>>4];out+=hex[c&15];}}return out;}
juce::String targetId(const AutomationAddress& a)
{
    const char* names[]{"volume","pan","mute"};
    if(a.domain==AutomationDomain::channel)return (a.channel?"track:"+id(a.channel).toString():juce::String("master"))+":"+names[static_cast<unsigned>(a.target)];
    if(a.domain==AutomationDomain::plugin)return "vst3:"+id(a.slot).toString()+":"+escaped(a.parameter);
    return "midi:"+id(a.clip).toString()+(a.domain==AutomationDomain::midiCC?":cc:"+juce::String(a.midiChannel)+":"+juce::String(a.controller):":pitch_bend:"+juce::String(a.midiChannel));
}
bool parseTarget(const juce::String& text,AutomationAddress& a)
{
    const auto parts=juce::StringArray::fromTokens(text,":",{});std::uint64_t idValue{};
    auto number=[&](int n){return n<parts.size() && unsignedId(Json(parts[n]),idValue);};
    if((parts.size()==2 && parts[0]=="master") || (parts.size()==3 && parts[0]=="track" && number(1) && idValue))
    {a.channel=parts[0]=="master"?0:idValue;const auto name=parts[parts.size()-1];if(name=="volume")a.target=AutomationTarget::volume;else if(name=="pan")a.target=AutomationTarget::pan;else if(name=="mute")a.target=AutomationTarget::mute;else return false;}
    else if(parts.size()==3 && parts[0]=="vst3" && number(1) && idValue)
    {
        a.domain=AutomationDomain::plugin;a.slot=idValue;const auto encoded=parts[2].toStdString();
        for(std::size_t i=0;i<encoded.size();++i){if(encoded[i]!='%')a.parameter+=encoded[i];else{if(i+2>=encoded.size())return false;unsigned v{};const auto result=std::from_chars(encoded.data()+i+1,encoded.data()+i+3,v,16);if(result.ec!=std::errc{} || result.ptr!=encoded.data()+i+3)return false;a.parameter+=char(v);i+=2;}}
        if(!juce::CharPointer_UTF8::isValidString(a.parameter.data(),int(a.parameter.size())) || !validName(a.parameter))return false;
    }
    else if((parts.size()==5 || parts.size()==4) && parts[0]=="midi" && number(1) && idValue)
    {a.clip=idValue;if(parts[2]=="cc" && parts.size()==5)a.domain=AutomationDomain::midiCC;else if(parts[2]=="pitch_bend" && parts.size()==4)a.domain=AutomationDomain::midiPitchBend;else return false;if(!number(3) || idValue<1 || idValue>16)return false;a.midiChannel=int(idValue);if(a.domain==AutomationDomain::midiCC){if(!number(4) || idValue>127)return false;a.controller=int(idValue);}}
    else return false;return targetId(a)==text;
}
Json str(const std::string& s){return juce::String::fromUTF8(s.c_str());}
Json ok(Json data){return object({{"ok",true},{"data",data}});}
Json error(Result result){auto out=failure(result.error==Error::staleRevision?"stale_revision":"command_failed",juce::String::fromUTF8(errorMessage(result.error)));out.getDynamicObject()->setProperty("control_code",int(result.error));return out;}
Json pointJson(const AutomationAddress& a,const AutomationPoint& p)
{return object({{"target_id",targetId(a)},{"point_id",id(p.id)},{"tick",double(p.tick)},{"value",p.value},{"curve_type",int(p.curveType)},{"curve_amount",p.curveAmount}});}
Json targetJson(const AutomationTargetInfo& t)
{
    const auto& a=t.address;const char* type=a.domain==AutomationDomain::channel?(a.channel?"track":"master"):a.domain==AutomationDomain::plugin?"vst3":a.domain==AutomationDomain::midiCC?"midi_cc":"midi_pitch_bend";
    auto out=object({{"target_id",targetId(a)},{"track_id",id(a.channel)},{"master",a.channel==0},{"target_type",type},{"name",str(t.name)},{"parameter_name",str(t.parameterName)},{"minimum",t.minimum},{"maximum",t.maximum},{"default_value",t.defaultValue?Json(*t.defaultValue):Json()},{"default_known",t.defaultValue.has_value()},{"base_value",a.domain==AutomationDomain::midiCC||a.domain==AutomationDomain::midiPitchBend?Json():Json(t.current)},{"unit",str(t.unit)},{"value_domain",t.unit=="normalized"?"normalized":t.discrete?"discrete":"native_mixer"},{"discrete",t.discrete},{"step_count",t.steps},{"automatable",t.automatable},{"metadata_known",t.metadataKnown},{"enabled",t.enabled},{"visible",t.visible},{"tick_domain","global_song"}});
    const bool switches=a.domain==AutomationDomain::channel || a.domain==AutomationDomain::plugin;out.getDynamicObject()->setProperty("lane_switches_supported",switches);if(!switches)out.getDynamicObject()->setProperty("visible",Json());
    const char* channelKinds[]{"volume","pan","mute"};out.getDynamicObject()->setProperty("parameter_kind",a.domain==AutomationDomain::channel?juce::String(channelKinds[static_cast<unsigned>(a.target)]):a.domain==AutomationDomain::plugin?juce::String("vst3_parameter"):juce::String(type));
    if(a.domain==AutomationDomain::plugin)out.getDynamicObject()->setProperty("plugin_name",str(t.name));
    if(a.domain==AutomationDomain::channel)out.getDynamicObject()->setProperty("target",int(a.target));
    if(a.domain==AutomationDomain::plugin){out.getDynamicObject()->setProperty("slot_id",id(a.slot));out.getDynamicObject()->setProperty("parameter",str(a.parameter));out.getDynamicObject()->setProperty("plugin_class_id",str(t.pluginClassId));}
    if(a.domain==AutomationDomain::midiCC || a.domain==AutomationDomain::midiPitchBend){out.getDynamicObject()->setProperty("clip_id",id(a.clip));out.getDynamicObject()->setProperty("midi_channel",a.midiChannel);if(a.domain==AutomationDomain::midiCC)out.getDynamicObject()->setProperty("controller",a.controller);}
    return out;
}
template<class T,class F>Json page(const Page<T>& p,F convert,std::size_t offset=0){if(!p.result.ok())return error(p.result);auto a=array();std::size_t bytes=0;bool truncated=false;for(const auto& v:p.items){auto row=convert(v);const auto size=encode(row).getNumBytesAsUTF8();if(bytes+size>maxMessageBytes-2048){truncated=true;break;}bytes+=size;a.append(row);}return ok(object({{"items",a},{"revision",id(p.revision)},{"next_offset",truncated?Json(int(offset+a.size())):p.nextOffset?Json(int(*p.nextOffset)):Json()}}));}
}
Json Bridge::dispatchAutomation(const Request& r)
{
    const auto& a=r.arguments;auto uid=[&](const char* name){std::uint64_t v{};unsignedId(a[name],v);return v;};
    std::optional<std::uint64_t> revision;if(a.hasProperty("revision"))revision=uid("revision");const auto offset=a.hasProperty("offset")?std::size_t(int(a["offset"])):0,limit=a.hasProperty("limit")?std::size_t(int(a["limit"])):maxPageSize;
    if(r.name=="list_automation_targets")
    {std::optional<ObjectId> channel;if(a.hasProperty("track_id"))channel=uid("track_id");auto response=page(commands_.automationTargets(channel,a["target_type"].toString().toStdString(),offset,limit,revision),targetJson,offset);if(bool(response["ok"]))response["data"].getDynamicObject()->setProperty("ticks_per_quarter",double(model::ticksPerQuarter));return response;}
    AutomationAddress address;if(!parseTarget(a["target_id"].toString(),address))return failure("invalid_target","Use an exact target_id returned by list_automation_targets");
    const auto info=commands_.automationTarget(address,revision);if(!info.result.ok())return error(info.result);
    if(r.name=="list_automation_points")
    {std::optional<Tick> first,last;if(a.hasProperty("start_tick"))first=Tick(double(a["start_tick"]));if(a.hasProperty("end_tick"))last=Tick(double(a["end_tick"]));return page(commands_.automationPoints(address,first,last,offset,limit,revision),[&](const auto& p){return pointJson(address,p);},offset);}
    AutomationPointsEdit edit;edit.address=address;const bool insert=r.name=="add_automation_point" || (r.name=="set_automation_points" && a["strategy"].toString()=="insert");
    edit.enabled=a.hasProperty("enabled")?bool(a["enabled"]):insert?true:info.info.enabled;edit.visible=a.hasProperty("visible")?bool(a["visible"]):insert?true:info.info.visible;
    if((address.domain==AutomationDomain::midiCC || address.domain==AutomationDomain::midiPitchBend) && (!edit.enabled || a.hasProperty("visible")))return failure("invalid_arguments","MIDI events have no lane enable switch; remove selected events explicitly");
    auto addRecord=[&](const Json& v){AutomationPointEdit p;if(v.hasProperty("point_id"))unsignedId(v["point_id"],p.id);p.tick=Tick(double(v["tick"]));p.value=double(v["value"]);if(v.hasProperty("curve_type"))p.curve=static_cast<AutomationCurveType>(int(v["curve_type"]));edit.points.push_back(p);};
    if(r.name=="set_automation_points")
    {
        const auto strategy=a["strategy"].toString();if(strategy=="insert")edit.strategy=AutomationEditStrategy::insert;else if(strategy=="update")edit.strategy=AutomationEditStrategy::update;
        else if(strategy=="replace_range")
        {if(!policy_.allowDestructive && !(policy_.sessionGate && policy_.writeMode==2 && mcpPermissions_->profileAutomatic(r,*tool(r.name))))return failure("permission_denied","Explicit range replacement requires an authorized music profile or Destructive permission");if(!a.hasProperty("start_tick") || !a.hasProperty("end_tick"))return failure("invalid_arguments","replace_range requires both inclusive bounds");edit.strategy=AutomationEditStrategy::replaceRange;edit.first=Tick(double(a["start_tick"]));edit.last=Tick(double(a["end_tick"]));}
        else return failure("invalid_arguments","strategy must be insert, update or replace_range");
        if(strategy!="replace_range" && (a.hasProperty("start_tick")||a.hasProperty("end_tick")))return failure("invalid_arguments","Range bounds apply only to replace_range");for(const auto& v:*a["points"].getArray())addRecord(v);
    }
    else if(r.name=="add_automation_point"){edit.strategy=AutomationEditStrategy::insert;addRecord(a);}
    else if(r.name=="remove_automation_point"){edit.strategy=AutomationEditStrategy::remove;AutomationPointEdit p;p.id=uid("point_id");edit.points.push_back(p);}
    else
    {
        edit.strategy=AutomationEditStrategy::update;std::optional<AutomationPoint> old;
        for(std::size_t at=0;;){const auto points=commands_.automationPoints(address,{},{},at,128);if(!points.result.ok())return error(points.result);for(const auto& p:points.items)if(p.id==uid("point_id"))old=p;if(old || !points.nextOffset)break;at=*points.nextOffset;}
        if(!old)return failure("not_found","Point does not belong to the addressed automation target");
        if(!a.hasProperty("tick") && !a.hasProperty("value") && !a.hasProperty("curve_type") && !a.hasProperty("enabled") && !a.hasProperty("visible"))return failure("invalid_arguments","Supply at least one patch field");
        AutomationPointEdit p{old->id,a.hasProperty("tick")?Tick(double(a["tick"])):old->tick,a.hasProperty("value")?double(a["value"]):old->value,{}};if(a.hasProperty("curve_type"))p.curve=static_cast<AutomationCurveType>(int(a["curve_type"]));edit.points.push_back(p);
    }
    const auto result=commands_.execute(edit,r.revision);if(!result.ok())return error(result);
    auto changed=array();if(edit.strategy!=AutomationEditStrategy::remove)for(const auto& wanted:edit.points)
    {const auto page=commands_.automationPoints(address,wanted.tick,wanted.tick,0,128);if(!page.result.ok())return error(page.result);for(const auto& p:page.items){auto row=pointJson(address,p);if(edit.points.size()>1)row.getDynamicObject()->removeProperty("target_id");changed.append(row);}}
    auto data=object({{"id",id(result.id)},{"target_id",targetId(address)},{"points",changed},{"stored_revision",id(commands_.snapshot().revision)}});
    if(edit.strategy==AutomationEditStrategy::remove)data.getDynamicObject()->setProperty("removed_point_id",id(edit.points.front().id));
    if(changed.size()==1)data.getDynamicObject()->setProperty("point",changed[0]);return ok(data);
}
}
