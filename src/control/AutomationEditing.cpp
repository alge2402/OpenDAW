#include <opendaw/control/CommandService.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace opendaw::control
{
namespace
{
using namespace model;
struct MidiLocation{const MidiClip* clip{};ObjectId track{};Tick origin{},first{},last{};};
MidiLocation midiLocation(const ProjectState& p,ObjectId id)
{for(const auto& t:p.tracks)for(const auto& c:t.clips)if(c.id==id)return {&c,t.id,toTicks(c.position,p.timeSignature).value_or(0)-c.sourceOffsetTicks,toTicks(c.position,p.timeSignature).value_or(0),toTicks(c.position,p.timeSignature).value_or(0)+c.lengthTicks};return {};}
bool midiTarget(const AutomationAddress& a){return a.domain==AutomationDomain::midiCC || a.domain==AutomationDomain::midiPitchBend;}
bool matches(const AutomationAddress& a,const MidiEvent& e)
{return e.channel==a.midiChannel && (a.domain==AutomationDomain::midiCC?e.kind==MidiEventKind::cc && e.number==a.controller:e.kind==MidiEventKind::pitchBend);}
const AutomationCurve* curve(const ProjectState& p,const AutomationAddress& a)
{
    if(a.domain==AutomationDomain::plugin){for(const auto& s:p.plugins)if(s.id==a.slot)for(const auto& param:s.parameters)if(param.id==a.parameter)return &param.automation;return nullptr;}
    if(a.domain!=AutomationDomain::channel)return nullptr;
    const auto n=static_cast<unsigned>(a.target);if(n>=(a.channel?3u:2u))return nullptr;
    if(!a.channel)return &p.master.automation[n];for(const auto& t:p.tracks)if(t.id==a.channel)return &t.automation[n];return nullptr;
}
AutomationTargetResult targetInfo(const ProjectState& p,const AutomationAddress& a,PluginController* plugins)
{
    AutomationTargetResult out;auto& v=out.info;v.address=a;
    if(a.domain==AutomationDomain::channel)
    {
        const auto* c=curve(p,a);if(!c){out.result.error=Error::invalidAutomationPoint;return out;}
        const MixerState* mixer=nullptr;if(a.channel)for(const auto& t:p.tracks)if(t.id==a.channel)mixer=&t.mixer;
        const auto n=static_cast<unsigned>(a.target);const char* names[]{"Volume","Panorama","Mute"};v.name=names[n];v.parameterName=names[n];
        v.minimum=n==1?-1:0;v.maximum=n==0?2:1;v.unit=n==0?"linear_gain":n==1?"balance":"boolean";v.discrete=n==2;v.steps=v.discrete?2:0;
        v.current=mixer?(n==0?mixer->volume:n==1?mixer->pan:double(mixer->mute)):(n==0?p.master.volume:p.master.pan);
        v.defaultValue=n==0?1:0;v.enabled=c->enabled;v.visible=c->visible;return out;
    }
    if(a.domain==AutomationDomain::plugin)
    {
        const PluginSlot* slot=nullptr;for(const auto& s:p.plugins)if(s.id==a.slot)slot=&s;
        if(!slot || (a.channel && a.channel!=slot->channel) || !validName(a.parameter)){out.result.error=Error::invalidPluginParameter;return out;}
        v.pluginClassId=slot->classId;
        const PluginParameter* stored=nullptr;for(const auto& s:slot->parameters)if(s.id==a.parameter)stored=&s;
        const auto metadata=plugins?plugins->parameterInfo(a.slot,a.parameter):std::optional<PluginParameterInfo>{};
        if(!metadata && !stored){out.result.error=Error::invalidPluginParameter;return out;}
        v.address.channel=slot->channel;v.name=slot->description.name;v.parameterName=metadata?metadata->name:stored->name;v.minimum=0;v.maximum=1;v.unit="normalized";
        v.metadataKnown=metadata.has_value();v.automatable=metadata && metadata->automatable;v.discrete=metadata && metadata->discrete;v.steps=metadata && metadata->discrete?metadata->steps:0;
        v.defaultValue=metadata?metadata->defaultValue:std::nullopt;v.current=stored?stored->value:metadata->value;v.enabled=!stored || stored->automation.enabled;v.visible=stored && stored->automation.visible;return out;
    }
    if(midiTarget(a))
    {
        const auto loc=midiLocation(p,a.clip);if(!loc.clip){out.result.error=Error::clipNotFound;return out;}
        if(a.midiChannel<1 || a.midiChannel>16 || a.controller<0 || a.controller>127){out.result.error=Error::invalidMidiEvent;return out;}
        v.address.channel=loc.track;v.name=loc.clip->name;v.parameterName=a.domain==AutomationDomain::midiCC?"MIDI CC "+std::to_string(a.controller):"Pitch Bend";
        v.minimum=0;v.maximum=a.domain==AutomationDomain::midiCC?127:16383;v.discrete=true;v.steps=int(v.maximum)+1;v.unit="midi_integer";v.visible=true;
        if(a.domain==AutomationDomain::midiPitchBend)v.defaultValue=8192;return out;
    }
    out.result.error=Error::invalidAutomationPoint;return out;
}
std::vector<AutomationPoint> pointsFor(const ProjectState& p,const AutomationAddress& a)
{
    if(const auto* c=curve(p,a))return c->points;
    std::vector<AutomationPoint> out;if(midiTarget(a)){const auto loc=midiLocation(p,a.clip);if(loc.clip)for(const auto& e:loc.clip->events)if(matches(a,e) && e.tick>=loc.clip->sourceOffsetTicks && e.tick<loc.clip->sourceOffsetTicks+loc.clip->lengthTicks)out.push_back({e.id,loc.origin+e.tick,double(e.value)});}
    std::sort(out.begin(),out.end(),[](const auto& x,const auto& y){return x.tick!=y.tick?x.tick<y.tick:x.id<y.id;});return out;
}
}
AutomationTargetResult CommandService::automationTarget(const AutomationAddress& a,std::optional<std::uint64_t> expected) const
{if(expected && *expected!=revision_)return {{Error::staleRevision},{},revision_};auto out=targetInfo(*history_.current(),a,plugins_);out.revision=revision_;return out;}
Page<AutomationPoint> CommandService::automationPoints(const AutomationAddress& a,std::optional<Tick> first,std::optional<Tick> last,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    Page<AutomationPoint> out;out.revision=revision_;const auto info=automationTarget(a,expected);out.result=info.result;if(!out.result.ok())return out;
    if(!limit || limit>maxPageSize || (first && (*first<0 || *first>maxTimelineTicks)) || (last && (*last<0 || *last>maxTimelineTicks)) || (first && last && *last<*first)){out.result.error=Error::invalidPage;return out;}
    auto points=pointsFor(*history_.current(),a);std::erase_if(points,[&](const auto& p){return (first && p.tick<*first)||(last && p.tick>*last);});
    if(offset>points.size()){out.result.error=Error::invalidPage;return out;}const auto end=offset+std::min(limit,points.size()-offset);out.items.assign(points.begin()+offset,points.begin()+end);if(end<points.size())out.nextOffset=end;return out;
}
Page<AutomationTargetInfo> CommandService::automationTargets(std::optional<ObjectId> channel,const std::string& type,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    Page<AutomationTargetInfo> out;out.revision=revision_;if(expected && *expected!=revision_){out.result.error=Error::staleRevision;return out;}
    if(!limit || limit>maxPageSize || (type!="" && type!="track" && type!="master" && type!="vst3" && type!="midi_cc" && type!="midi_pitch_bend")){out.result.error=Error::invalidPage;return out;}
    const auto& p=*history_.current();if(channel && *channel && std::none_of(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==*channel;})){out.result.error=Error::trackNotFound;return out;}
    std::size_t index=0;bool full=false;
    auto emit=[&](AutomationAddress a){if(full)return;if(index++<offset)return;if(out.items.size()==limit){out.nextOffset=offset+limit;full=true;return;}auto item=targetInfo(p,a,plugins_);if(item.result.ok())out.items.push_back(std::move(item.info));};
    if((type.empty() || type=="master") && (!channel || !*channel))for(unsigned n=0;n<2;++n){AutomationAddress a;a.target=static_cast<AutomationTarget>(n);emit(a);}
    if(type.empty() || type=="track")for(const auto& t:p.tracks)if(!channel || *channel==t.id)for(unsigned n=0;n<3;++n){AutomationAddress a;a.channel=t.id;a.target=static_cast<AutomationTarget>(n);emit(a);}
    if(type.empty() || type=="vst3")for(const auto& s:p.plugins)
    {
        if(full)break;if(channel && *channel!=s.channel)continue;std::set<std::string> seen;
        if(plugins_)for(std::size_t at=0;at<plugins_->parameterCount(s.id) && !full;at+=128)for(const auto& v:plugins_->parameters(s.id,at,128))
        {seen.insert(v.id);AutomationAddress a;a.domain=AutomationDomain::plugin;a.slot=s.id;a.parameter=v.id;emit(a);}
        for(const auto& v:s.parameters)if(!full && !seen.contains(v.id)){AutomationAddress a;a.domain=AutomationDomain::plugin;a.slot=s.id;a.parameter=v.id;emit(a);}
    }
    if(type.empty() || type=="midi_cc" || type=="midi_pitch_bend")for(const auto& t:p.tracks)if(!channel || *channel==t.id)for(const auto& c:t.clips)
    {
        if(full)break;for(int ch=1;ch<=16 && !full;++ch)
        {
            if(type.empty() || type=="midi_cc")for(int cc=0;cc<128 && !full;++cc){AutomationAddress a;a.domain=AutomationDomain::midiCC;a.clip=c.id;a.midiChannel=ch;a.controller=cc;emit(a);}
            if(type.empty() || type=="midi_pitch_bend"){AutomationAddress a;a.domain=AutomationDomain::midiPitchBend;a.clip=c.id;a.midiChannel=ch;emit(a);}
        }
    }
    if(!full && offset>index)out.result.error=Error::invalidPage;return out;
}
Result applyAutomationPoints(ProjectState& p,const AutomationPointsEdit& edit,PluginController* plugins)
{
    if(static_cast<unsigned>(edit.strategy)>static_cast<unsigned>(AutomationEditStrategy::remove))return {Error::invalidAutomationPoint};
    const auto info=targetInfo(p,edit.address,plugins);if(!info.result.ok())return info.result;
    if(!info.info.automatable)return {Error::invalidPluginParameter};
    if(edit.points.size()>maxAutomationEditPoints)return {Error::batchTooLarge};
    if(edit.strategy!=AutomationEditStrategy::replaceRange && edit.points.empty())return {Error::invalidAutomationPoint};
    if(edit.strategy==AutomationEditStrategy::replaceRange && (edit.first<0 || edit.last<edit.first || edit.last>maxTimelineTicks))return {Error::invalidPosition};
    const auto original=pointsFor(p,edit.address);auto points=original;auto nextId=p.nextId;ObjectId firstId{};std::set<ObjectId> ids;
    if(edit.strategy==AutomationEditStrategy::replaceRange)std::erase_if(points,[&](const auto& v){return v.tick>=edit.first && v.tick<=edit.last;});
    for(const auto& v:edit.points)
    {
        const auto old=std::find_if(original.begin(),original.end(),[&](const auto& x){return x.id==v.id;});
        if(v.id && (!ids.insert(v.id).second || old==original.end()))return {Error::pointNotFound};
        if(edit.strategy==AutomationEditStrategy::remove){if(!v.id)return {Error::pointNotFound};if(!firstId)firstId=v.id;std::erase_if(points,[&](const auto& x){return x.id==v.id;});continue;}
        if(v.tick<0 || v.tick>maxTimelineTicks || !std::isfinite(v.value) || v.value<info.info.minimum || v.value>info.info.maximum)return {Error::invalidAutomationPoint};
        if(v.curve && (!validAutomationShape(*v.curve,1) || (info.info.discrete && *v.curve!=AutomationCurveType::linear)))return {Error::invalidAutomationPoint};
        if(info.info.discrete && info.info.steps>1){const auto step=(v.value-info.info.minimum)*(info.info.steps-1)/(info.info.maximum-info.info.minimum);if(std::abs(step-std::round(step))>1e-5)return {Error::invalidAutomationPoint};}
        if(midiTarget(edit.address)){const auto loc=midiLocation(p,edit.address.clip);if(v.tick<loc.first || v.tick>=loc.last)return {Error::invalidPosition};}
        if(edit.strategy==AutomationEditStrategy::insert && v.id)return {Error::invalidAutomationPoint};
        if(edit.strategy==AutomationEditStrategy::update && !v.id)return {Error::pointNotFound};
        if(edit.strategy==AutomationEditStrategy::replaceRange && (v.tick<edit.first || v.tick>edit.last || (v.id && (old->tick<edit.first || old->tick>edit.last))))return {Error::invalidPosition};
        AutomationPoint result=v.id?*old:AutomationPoint{};if(!v.id){if(nextId==std::numeric_limits<ObjectId>::max())return {Error::idExhausted};result.id=nextId++;}
        result.tick=v.tick;result.value=v.value;if(v.curve)result.curveType=*v.curve;
        if(v.id)std::erase_if(points,[&](const auto& x){return x.id==v.id;});points.push_back(result);if(!firstId)firstId=result.id;
    }
    std::sort(points.begin(),points.end(),[](const auto& x,const auto& y){return x.tick<y.tick;});
    if(points.size()>(midiTarget(edit.address)?maxMidiEventsPerClip:maxAutomationPointsPerCurve))return {Error::limitExceeded};
    for(std::size_t n=1;n<points.size();++n)if(points[n].tick==points[n-1].tick)return {Error::automationConflict};
    if(midiTarget(edit.address))
    {
        const auto loc=midiLocation(p,edit.address.clip);for(auto& t:p.tracks)for(auto& c:t.clips)if(c.id==edit.address.clip)
        {
            auto events=c.events;std::erase_if(events,[&](const auto& e){return matches(edit.address,e) && e.tick>=loc.clip->sourceOffsetTicks && e.tick<loc.clip->sourceOffsetTicks+loc.clip->lengthTicks;});
            for(const auto& point:points){MidiEvent e;auto old=std::find_if(c.events.begin(),c.events.end(),[&](const auto& v){return v.id==point.id;});if(old!=c.events.end())e=*old;e.id=point.id;e.kind=edit.address.domain==AutomationDomain::midiCC?MidiEventKind::cc:MidiEventKind::pitchBend;e.tick=point.tick-loc.origin;e.channel=edit.address.midiChannel;e.number=edit.address.domain==AutomationDomain::midiCC?edit.address.controller:0;e.value=int(point.value);if(!validMidiEvent(e,midiContentTicks(c)))return {Error::invalidMidiEvent};events.push_back(e);}
            std::stable_sort(events.begin(),events.end(),[](const auto& a,const auto& b){return a.tick!=b.tick?a.tick<b.tick:a.order<b.order;});c.events=std::move(events);
        }
    }
    else if(edit.address.domain==AutomationDomain::plugin)
    {
        for(auto& slot:p.plugins)if(slot.id==edit.address.slot)
        {
            auto a=std::find_if(slot.parameters.begin(),slot.parameters.end(),[&](const auto& v){return v.id==edit.address.parameter;});
            if(a==slot.parameters.end()){if(slot.parameters.size()>=maxStoredPluginParameters)return {Error::limitExceeded};slot.parameters.push_back({edit.address.parameter,info.info.parameterName,info.info.current,{}});a=std::prev(slot.parameters.end());}
            a->automation.points=std::move(points);if(edit.strategy!=AutomationEditStrategy::remove){a->automation.enabled=edit.enabled;a->automation.visible=edit.visible;}
        }
    }
    else
    {auto* c=const_cast<AutomationCurve*>(curve(p,edit.address));c->points=std::move(points);if(edit.strategy!=AutomationEditStrategy::remove){c->enabled=edit.enabled;c->visible=edit.visible;}}
    p.nextId=nextId;return {Error::none,firstId};
}
}
