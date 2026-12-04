#include <opendaw/control/PluginCommands.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
namespace opendaw::control
{
std::string pluginStateSizeMessage(std::size_t bytes)
{
    return "Plugin state is "+std::to_string(bytes)+" bytes. The per-plugin limit is "
        +std::to_string(model::maxPluginStateBytes/(1024*1024))+" MiB.";
}
Result describePluginStateFailure(const model::ProjectState& project,const model::PluginSlot& slot,Result result)
{
    const auto track=std::find_if(project.tracks.begin(),project.tracks.end(),
        [&](const auto& t){return t.id==slot.channel;});
    const auto channel=slot.channel==0?"Master":track!=project.tracks.end()?track->name:"Track "+std::to_string(slot.channel);
    if(result.message.empty())result.message=errorMessage(result.error);
    result.message=channel+" / "+slot.description.name+". "+result.message;
    return result;
}
Result countPluginStateBytes(const model::ProjectState& project,const model::PluginSlot& slot,std::size_t size,std::size_t& total)
{
    if(size>model::maxPluginStateBytes)
        return describePluginStateFailure(project,slot,{Error::limitExceeded,0,pluginStateSizeMessage(size)});
    if(size>model::maxSongPluginStateBytes-total)
        return describePluginStateFailure(project,slot,{Error::limitExceeded,0,
            "This state is "+std::to_string(size)+" bytes. Total plugin state would be "+std::to_string(total+size)
            +" bytes. The project limit for plugin states is "+std::to_string(model::maxSongPluginStateBytes/(1024*1024))+" MiB."});
    total+=size;
    return {};
}
void removeOrphanPlugins(model::ProjectState& p)
{
    std::erase_if(p.plugins,[&](const auto& s){const auto t=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==s.channel;});if(s.channel && t==p.tracks.end())return true;if(s.instrument)return false;const auto& effects=s.channel?t->effects:p.master.effects;return std::none_of(effects.begin(),effects.end(),[&](const auto& e){return e.id==s.id;});});
}
Result applyPluginTransaction(model::ProjectState& p,const PluginTransaction& tx)
{
    if(tx.edits.empty() || tx.edits.size()>64)return {Error::batchTooLarge};
    std::size_t bytes=0;
    for(const auto& edit:tx.edits)if(const auto* state=std::get_if<SetPluginState>(&edit))
    {
        const auto slot=std::find_if(p.plugins.begin(),p.plugins.end(),[&](const auto& s){return s.id==state->slot;});
        if(slot==p.plugins.end())
        {
            if(state->bytes.size()>model::maxPluginStateBytes || state->bytes.size()>model::maxSongPluginStateBytes-bytes)
                return {Error::limitExceeded};
            bytes+=state->bytes.size();
        }
        else if(auto bound=countPluginStateBytes(p,*slot,state->bytes.size(),bytes);!bound.ok())return bound;
    }
    Result result;
    for(const auto& edit:tx.edits)
    {
        result=std::visit([&](const auto& c)->Result
        {
            using T=std::decay_t<decltype(c)>;
            if constexpr(std::is_same_v<T,LoadPlugin>)
            {
                if(!model::validPluginDescription(c.description) || c.instrument!=c.description.instrument)return {Error::invalidPlugin};
                auto t=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==c.channel;});
                if(c.channel && t==p.tracks.end())return {Error::trackNotFound};
                if(c.instrument && (!c.channel || t->kind!=model::TrackKind::midi))return {Error::midiTrackRequired};
                if(c.description.outputs<1 || c.description.outputs>2 || (!c.instrument && (c.description.inputs<1 || c.description.inputs>2)))return {Error::unsupportedPluginBus};
                model::PluginSlot s;s.channel=c.channel;s.instrument=c.instrument;s.description=c.description;s.classId=c.classId;s.inputs=c.instrument?0:c.description.inputs;s.outputs=c.description.outputs;
                auto& effects=c.channel?t->effects:p.master.effects;
                if(c.instrument)std::erase_if(p.plugins,[&](const auto& a){return a.instrument && a.channel==c.channel;});
                if(!c.instrument && c.effect)
                {
                    auto e=std::find_if(effects.begin(),effects.end(),[&](const auto& a){return a.id==c.effect;});if(e==effects.end())return {Error::effectNotFound};
                    // A replacement is a new instance. Never let an old automation
                    // address bind to a different class (or a second copy of it).
                    if(p.nextId==std::numeric_limits<model::ObjectId>::max())return {Error::idExhausted};
                    s.id=p.nextId++;e->id=s.id;e->name=c.description.name;e->identifier="vst3";s.enabled=!e->bypassed;
                    std::erase_if(p.plugins,[&](const auto& a){return a.id==c.effect;});
                }
                else{if(p.nextId==std::numeric_limits<model::ObjectId>::max())return {Error::idExhausted};s.id=p.nextId++;if(!c.instrument){if(effects.size()>=model::maxMasterEffects)return {Error::limitExceeded};effects.push_back({s.id,c.description.name,"vst3",false});}}
                if(p.plugins.size()>=model::maxPluginSlots)return {Error::limitExceeded};
                const auto id=s.id;p.plugins.push_back(std::move(s));return {Error::none,id};
            }
            else
            {
                auto s=std::find_if(p.plugins.begin(),p.plugins.end(),[&](const auto& a){return a.id==c.slot;});if(s==p.plugins.end())return {Error::pluginNotFound};
                if constexpr(std::is_same_v<T,RemovePlugin>){if(!s->instrument && !c.keepMetadata){if(!s->channel)std::erase_if(p.master.effects,[&](const auto& e){return e.id==s->id;});else for(auto& t:p.tracks)if(t.id==s->channel)std::erase_if(t.effects,[&](const auto& e){return e.id==s->id;});}p.plugins.erase(s);return {Error::none,c.slot};}
                else if constexpr(std::is_same_v<T,RelinkPlugin>){if(!model::validPluginDescription(c.description) || c.description.instrument!=s->instrument || c.description.key!=s->description.key)return {Error::invalidPlugin};s->description=c.description;}
                else if constexpr(std::is_same_v<T,EnablePlugin>)
                {
                    s->enabled=c.enabled;
                    if(!s->instrument){auto& list=s->channel?std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==s->channel;})->effects:p.master.effects;for(auto& e:list)if(e.id==s->id)e.bypassed=!c.enabled;}
                }
                else if constexpr(std::is_same_v<T,SetPluginState>){s->state=c.bytes;s->stateCrc=model::pluginStateCrc(s->state);}
                else if constexpr(std::is_same_v<T,SetPluginParameterValues>)
                {
                    if(c.values.size()>model::maxStoredPluginParameters)return {Error::limitExceeded};
                    std::set<std::string> unique;
                    for(const auto& value:c.values)
                    {
                        if(!model::validName(value.id) || !model::validName(value.name) || !std::isfinite(value.value) || value.value<0 || value.value>1 || !unique.insert(value.id).second)return {Error::invalidPluginParameter};
                        const auto at=std::find_if(s->parameters.begin(),s->parameters.end(),[&](const auto& p){return p.id==value.id;});
                        if(at==s->parameters.end())return {Error::invalidPluginParameter};at->name=value.name;at->value=value.value;
                    }
                }
                else
                {
                    if(!model::validName(c.parameter))return {Error::invalidPluginParameter};
                    auto a=std::find_if(s->parameters.begin(),s->parameters.end(),[&](const auto& a){return a.id==c.parameter;});
                    if constexpr(std::is_same_v<T,SetPluginSegmentCurve>)
                    {
                        if(a==s->parameters.end() || !model::validAutomationShape(c.type,c.amount))return {Error::invalidAutomationPoint};
                        auto point=std::find_if(a->automation.points.begin(),a->automation.points.end(),[&](const auto& p){return p.id==c.first;});
                        if(point==a->automation.points.end())return {Error::pointNotFound};
                        if(std::next(point)==a->automation.points.end() || std::next(point)->id!=c.last)return {Error::automationConflict};
                        point->curveType=c.type;point->curveAmount=c.amount;
                    }
                    else if constexpr(std::is_same_v<T,SetPluginParameter>)
                    {
                        if(!std::isfinite(c.value) || c.value<0 || c.value>1 || !model::validName(c.name))return {Error::invalidPluginParameter};
                        if(a==s->parameters.end()){if(s->parameters.size()>=model::maxStoredPluginParameters)return {Error::limitExceeded};s->parameters.push_back({c.parameter,c.name,c.value,{}});}else a->value=c.value;
                    }
                    else
                    {
                        if(a==s->parameters.end())return {Error::invalidPluginParameter};
                        if(c.points.size()>model::maxAutomationPointsPerCurve)return {Error::limitExceeded};
                        auto points=c.points;model::Tick previous=-1;
                        for(auto& pt:points){if(!model::validAutomationShape(pt.curveType,pt.curveAmount) || pt.tick<=previous || pt.tick>model::maxTimelineTicks || !std::isfinite(pt.value) || pt.value<0 || pt.value>1)return {Error::invalidAutomationPoint};previous=pt.tick;if(pt.id && std::none_of(a->automation.points.begin(),a->automation.points.end(),[&](const auto& old){return old.id==pt.id;}))return {Error::pointNotFound};if(!pt.id){if(p.nextId==std::numeric_limits<model::ObjectId>::max())return {Error::idExhausted};pt.id=p.nextId++;}}
                        a->automation={c.enabled,std::move(points),c.visible};
                    }
                }
                return {Error::none,c.slot};
            }
        },edit);
        if(!result.ok())return result;
    }
    bytes=0;
    for(const auto& slot:p.plugins)
        if(auto bound=countPluginStateBytes(p,slot,slot.state.size(),bytes);!bound.ok())return bound;
    return result;
}
}
