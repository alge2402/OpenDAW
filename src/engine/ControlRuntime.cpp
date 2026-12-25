#include "ControlRuntime.h"
#include <algorithm>
namespace opendaw::engine
{
bool AudioEngine::controlPreview(const ControlPreview& value) noexcept{return controls_->queue.push(value);}
void AudioEngine::receiveControlPreviews() noexcept
{
    auto& state=*controls_;
    if(!graph_)return;
    if(state.revision!=graph_->revision){for(auto& v:state.values)v.active=false;state.revision=graph_->revision;}
    ControlPreview value;unsigned budget=256;
    while(budget-- && state.queue.pop(value))
    {
        if(value.revision!=graph_->revision || value.slot>=state.values.size())continue;
        if(!value.active && value.kind==ControlKind::pluginParameter)
        {
            const auto restore=[&](const RenderPlugin& p){if(p.id==value.object && p.processor)p.processor->parameter(value.parameterIndex,value.value);};
            for(const auto& t:graph_->tracks){restore(t.pluginInstrument);for(const auto& p:t.plugins)restore(p);}for(const auto& p:graph_->masterPlugins)restore(p);
        }
        state.values[value.slot]=value;
    }
    state.soloPreview=false;for(auto& m:state.mixer)m.flags=0;
    const auto clear=[](const RenderPlugin& p){p.controlCount=0;p.controlEnabled=-1;};
    for(const auto& t:graph_->tracks){clear(t.pluginInstrument);for(const auto& p:t.plugins)clear(p);}for(const auto& p:graph_->masterPlugins)clear(p);
    for(const auto& v:state.values)if(v.active)
    {
        if(v.kind==ControlKind::pluginParameter || v.kind==ControlKind::pluginBypass)
        {
            const auto apply=[&](const RenderPlugin& p){if(p.id!=v.object)return;if(v.kind==ControlKind::pluginBypass)p.controlEnabled=v.value>=.5?0:1;else if(p.controlCount<p.controlParameters.size())p.controlParameters[p.controlCount++]={v.parameterIndex,v.value};};
            for(const auto& t:graph_->tracks){apply(t.pluginInstrument);for(const auto& p:t.plugins)apply(p);}for(const auto& p:graph_->masterPlugins)apply(p);
        }
        else
        {
            const bool master=v.kind==ControlKind::masterVolume || v.kind==ControlKind::masterPan;
            std::size_t i=graph_->tracks.size();if(!master){i=0;while(i<graph_->tracks.size() && graph_->tracks[i].id!=v.object)++i;if(i==graph_->tracks.size())continue;}
            auto& m=state.mixer[i];switch(v.kind){case ControlKind::trackVolume:case ControlKind::masterVolume:m.volume=v.value;m.flags|=1;break;case ControlKind::trackPan:case ControlKind::masterPan:m.pan=v.value;m.flags|=2;break;case ControlKind::trackMute:m.mute=v.value>=.5;m.flags|=4;break;case ControlKind::trackSolo:if(graph_->tracks[i].clusterExternal)break;m.solo=v.value>=.5;m.flags|=8;state.soloPreview=true;break;default:break;}
        }
    }
    bool solo=false;for(std::size_t i=0;i<graph_->tracks.size();++i)solo|=(state.mixer[i].flags&8)?state.mixer[i].solo:graph_->tracks[i].base.solo;
    const auto selected=[&](std::size_t i){return (state.mixer[i].flags&8)?state.mixer[i].solo:graph_->tracks[i].base.solo;};
    for(std::size_t i=0;i<graph_->tracks.size();++i)
    {
        const auto& t=graph_->tracks[i];bool audible=selected(i);
        for(const auto peer:t.soloPeers)audible|=selected(peer);
        state.soloMuted[i]=solo && !audible;
    }
}
}
