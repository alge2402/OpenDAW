#include <opendaw/control/CommandService.h>
#include "MasterCommands.h"
#include <algorithm>
#include <cmath>
namespace opendaw::control
{
void CommandService::setControllerChannel(std::optional<model::ObjectId> id)
{
    if(id && *id && std::none_of(history_.current()->tracks.begin(),history_.current()->tracks.end(),[&](const auto& t){return t.id==*id;}))id.reset();
    controllerChannel_=id;
}
std::optional<model::ObjectId> CommandService::controllerPlugin(model::ObjectId channel,const std::string& key,bool instrument) const
{
    std::optional<model::ObjectId> result;for(const auto& p:history_.current()->plugins)if(p.channel==channel && p.instrument==instrument && p.description.key==key){if(result)return {};result=p.id;}return result;
}
ControlValue CommandService::controlValue(const ControlTarget& target) const
{
    for(const auto& edit:controlEdits_)if(edit.target==target)return {{},edit.value,edit.parameterIndex};
    const auto& project=*history_.current();using K=ControlKind;
    if(target.kind==K::masterVolume)return {{},project.master.volume};
    if(target.kind==K::masterPan)return {{},project.master.pan};
    if(target.kind==K::pluginParameter || target.kind==K::pluginBypass)
    {
        const auto slot=std::find_if(project.plugins.begin(),project.plugins.end(),[&](const auto& p){return p.id==target.object;});if(slot==project.plugins.end())return {{Error::pluginNotFound}};
        if(target.kind==K::pluginBypass)
        {
            bool bypass=!slot->enabled;
            const auto effect=[&](const auto& effects){for(const auto& e:effects)if(e.id==slot->id)bypass|=e.bypassed;};
            if(!slot->channel)effect(project.master.effects);else for(const auto& t:project.tracks)if(t.id==slot->channel)effect(t.effects);
            return {{},bypass?1.0:0.0};
        }
        if(!plugins_)return {{Error::pluginUnavailable}};
        const auto info=plugins_->parameterInfo(slot->id,target.parameter);const auto index=plugins_->parameterIndex(slot->id,target.parameter);
        if(info && info->automatable && index>=0){for(const auto& a:slot->parameters)if(a.id==info->id)return {{},a.value,index};return {{},info->value,index};}
        return {{Error::invalidPluginParameter}};
    }
    for(const auto& track:project.tracks)if(track.id==target.object)switch(target.kind)
    {case K::trackVolume:return {{},track.mixer.volume};case K::trackPan:return {{},track.mixer.pan};case K::trackMute:return {{},double(track.mixer.mute)};case K::trackSolo:return {{},double(track.mixer.solo)};default:break;}
    return {{Error::trackNotFound}};
}
Result CommandService::controlGesture(const ControlGesture& command)
{
    using A=ControlGestureAction;using K=ControlKind;
    if(static_cast<unsigned>(command.action)>static_cast<unsigned>(A::cancel))return {Error::invalidMixerParameter};
    if(command.action==A::cancel)
    {
        for(std::size_t i=0;i<controlEdits_.size();++i){const auto& e=controlEdits_[i];if(!engine_.controlPreview({revision_,e.target.object,e.target.kind,e.original,e.parameterIndex,static_cast<std::uint8_t>(i),false}))return {Error::busy};}
        controlEdits_.clear();return {};
    }
    if(command.action==A::update)
    {
        if(instrumentPresetBusy() || writeCapture_)return {Error::busy};
        const auto& target=command.target;const auto value=command.value;
        if(!std::isfinite(value) || static_cast<unsigned>(target.kind)>static_cast<unsigned>(K::pluginBypass))return {Error::invalidMixerParameter};
        const bool pan=target.kind==K::trackPan || target.kind==K::masterPan;
        const bool volume=target.kind==K::trackVolume || target.kind==K::masterVolume;
        const bool binary=target.kind==K::trackMute || target.kind==K::trackSolo || target.kind==K::pluginBypass;
        if(value<(pan?-1.0:0.0) || value>(volume?2.0:1.0) || (binary && value!=0 && value!=1))return {Error::invalidMixerParameter};
        const auto audio=engine_.telemetry();if(!audio.prepared || audio.activeRevision!=revision_)return {Error::engineUnavailable};
        const auto current=controlValue(target);if(!current.result.ok())return current.result;
        model::ObjectId channel=target.object;if(target.kind==K::masterPan || target.kind==K::masterVolume)channel=0;
        if(target.kind==K::pluginParameter || target.kind==K::pluginBypass)for(const auto& p:history_.current()->plugins)if(p.id==target.object)channel=p.channel;
        const auto info=channelAutomation(channel);if(audio.playing && info.result.ok() && info.info.mode==model::AutomationMode::write)return {Error::automationConflict};
        auto found=std::find_if(controlEdits_.begin(),controlEdits_.end(),[&](const auto& e){return e.target==target;});
        const auto index=static_cast<std::size_t>(found-controlEdits_.begin());if(index>=engine::maxControlPreviews)return {Error::limitExceeded};
        const bool newEdit=found==controlEdits_.end();
        if(newEdit && target.kind==K::pluginParameter)
        {
            for(const auto& slot:history_.current()->plugins)if(slot.id==target.object)
            {
                const auto stored=[&](const std::string& id){return std::any_of(slot.parameters.begin(),slot.parameters.end(),[&](const auto& p){return p.id==id;});};
                if(!stored(target.parameter)){auto count=slot.parameters.size();for(const auto& e:controlEdits_)if(e.target.kind==K::pluginParameter && e.target.object==slot.id && !stored(e.target.parameter))++count;if(count>=model::maxStoredPluginParameters)return {Error::limitExceeded};}
            }
        }
        if(newEdit)controlEdits_.push_back({target,current.value,value,current.parameterIndex});
        else found->value=value;
        if(!engine_.controlPreview({revision_,target.object,target.kind,value,current.parameterIndex,static_cast<std::uint8_t>(index),true}))
        {if(newEdit)controlEdits_.pop_back();else controlEdits_[index].value=current.value;return {Error::busy};}
        return {};
    }
    if(controlEdits_.empty())return {};
    if(midiCapture_)return {Error::busy}; // Never interrupt a musical take to commit controller edits.
    auto candidate=std::make_shared<model::ProjectState>(*history_.current());
    for(const auto& edit:controlEdits_)
    {
        const auto& t=edit.target;Result result;
        if(t.kind==K::pluginParameter)
        {
            const auto info=plugins_?plugins_->parameterInfo(t.object,t.parameter):std::nullopt;
            const auto name=info && model::validName(info->name)?info->name:std::string("VST3 Parameter");
            result=applyPluginTransaction(*candidate,PluginTransaction{{SetPluginParameter{t.object,t.parameter,name,edit.value}}});
        }
        else if(t.kind==K::pluginBypass)
        {
            result=applyPluginTransaction(*candidate,PluginTransaction{{EnablePlugin{t.object,edit.value<.5}}});
            const auto apply=[&](auto& effects){for(auto& e:effects)if(e.id==t.object)e.bypassed=edit.value>=.5;};apply(candidate->master.effects);for(auto& track:candidate->tracks)apply(track.effects);
        }
        else if(t.kind==K::masterVolume || t.kind==K::masterPan)result=applyMasterCommand(*candidate,Command{SetMasterParameter{t.kind==K::masterVolume?model::MasterParameter::volume:model::MasterParameter::pan,edit.value}});
        else
        {
            const auto parameter=t.kind==K::trackVolume?model::MixerParameter::volume:t.kind==K::trackPan?model::MixerParameter::pan:t.kind==K::trackMute?model::MixerParameter::mute:model::MixerParameter::solo;
            result=applyMasterCommand(*candidate,Command{SetTrackMixerParameter{t.object,parameter,edit.value}});
        }
        if(!result.ok()){(void)controlGesture({A::cancel});return result;}
    }
    if(!model::validProject(*candidate)){(void)controlGesture({A::cancel});return {Error::invalidProject};}
    if(*candidate==*history_.current())return controlGesture({A::cancel});
    history_.commit(candidate);++revision_;controlEdits_.clear();
    if(plugins_)plugins_->slotsChanged(*candidate);
    (void)engine_.submitProject(history_.current(),revision_);return {};
}
}
