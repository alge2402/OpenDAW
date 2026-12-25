#include <opendaw/engine/RenderGraph.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <cmath>
namespace opendaw::engine
{
void RenderPlugin::note(std::uint64_t id,std::uint8_t status,std::span<const std::uint8_t> data) const noexcept
{
    if((status&0xf0)==0x90 && data.size()==2 && data[1]){hasNoteInput=true;waitingForInput=false;}
    processor->note(id,status,data);
}
void RenderPlugin::stopTransport(const PluginContext& context) const noexcept
{
    dry.reset();
    if(processor){waitingForInput=true;processor->transportStop(context);}
}
void RenderPlugin::process(float& l,float& r,const PluginContext& context) const noexcept
{
    if(!processor)return;
    const auto input=dry.process(l,r);
    if(processor->runtimeUnavailable())
    {
        l=instrument?0.0f:input[0];
        r=instrument?0.0f:input[1];
        return;
    }
    for(const auto& a:parameters)processor->parameter(a.index,mode==model::AutomationMode::off?a.base:model::automationValue(a.curve,processor->parameterIsDiscrete(a.index)?model::AutomationTarget::mute:model::AutomationTarget::volume,context.tick,a.base));
    for(std::size_t i=0;i<controlCount;++i)processor->parameter(controlParameters[i].index,controlParameters[i].value);
    // A transport-only instrument can restart from its VST3 playhead. For
    // MIDI-driven instruments, a new note opens the output after a stop.
    if(instrument?(context.playing && !hasNoteInput):(l!=0 || r!=0))waitingForInput=false;
    processor->process(l,r,context);
    if(waitingForInput)l=r=0;
    const auto target=(controlEnabled>=0?controlEnabled!=0:enabled && !bypassed)?1.0:0.0;const auto step=1.0/std::max(1.0,context.sampleRate*.005);wet+=std::clamp(target-wet,-step,step);
    l=static_cast<float>(l*wet+(instrument?0:input[0])*(1-wet));r=static_cast<float>(r*wet+(instrument?0:input[1])*(1-wet));
}
void compilePlugins(RenderGraph& graph,const model::ProjectState& p,PluginFactory* factory,double rate,std::stop_token stop,model::ObjectId requiredPlugin,const std::string& classId,const PluginLookup& lookup)
{
    auto hash=[&](std::size_t track,std::uint64_t value){graph.tracks[track].midiFingerprint=(graph.tracks[track].midiFingerprint^value)*1099511628211ull;};
    for(std::size_t t=0;t<graph.tracks.size();++t)hash(t,static_cast<std::uint64_t>(graph.tracks[t].midiTranspose));
    for(const auto& n:graph.notes){for(const auto value:{n.id,std::uint64_t(n.start),std::uint64_t(n.end),std::uint64_t(n.pitch),std::uint64_t(n.velocity),std::uint64_t(n.channel),std::uint64_t(n.onOrder),std::uint64_t(n.offOrder)})hash(n.track,value);}
    for(const auto& e:graph.midi){for(const auto value:{e.id,std::uint64_t(e.tick),std::uint64_t(e.kind),std::uint64_t(e.channel),std::uint64_t(e.number),std::uint64_t(e.value),std::uint64_t(e.order)})hash(e.track,value);for(std::size_t i=0;i<e.length;++i)hash(e.track,graph.midiBytes[e.offset+i]);}
    for(const auto& source:graph.sessionSources)for(std::size_t i=0;i<graph.tracks.size();++i)if(graph.tracks[i].id==source.trackId)hash(i,source.fingerprint);
    auto prepare=[&](const model::PluginSlot& slot,model::AutomationMode mode,bool bypass)
    {
        RenderPlugin out;out.id=slot.id;out.instrument=slot.instrument;out.enabled=slot.enabled;out.bypassed=bypass;out.mode=mode;out.wet=slot.enabled && !bypass?1:0;
        std::string error;
        if(lookup)
        {
            auto prepared=lookup(slot.id);
            if(prepared.pending)
            {
                graph.readiness.add(slot.channel,slot.id,"plugin",slot.description.name,"pluginPending",true);
                return out;
            }
            out.processor=std::move(prepared.processor);error=std::move(prepared.error);
        }
        else
        {
            if(stop.stop_requested())return out;
            try{if(factory)out.processor=slot.id==requiredPlugin?factory->createVerified(slot,rate,error,stop,classId):factory->create(slot,rate,error,stop);else error="VST3-Host nicht verfügbar";}
            catch(const std::bad_alloc&){throw;}
            catch(...){error="Plugin-Initialisierung hat eine Ausnahme gemeldet";}
        }
        const auto track=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==slot.channel;});
        const auto context=(track==p.tracks.end()?std::string("Master"):track->name)+" / "+slot.description.name+" [slot="+std::to_string(slot.id)+"]";
        if(!lookup && !stop.stop_requested())
            diagnostics::record("project_restore",out.processor?"PLUGIN_RESTORED":"PLUGIN_RESTORE_FAILED",context+(out.processor?"":": "+error),slot.description.key);
        if(!out.processor){graph.readiness.add(slot.channel,slot.id,"plugin",slot.description.name,"pluginInitialization",true);if(slot.id==requiredPlugin && !stop.stop_requested())throw std::runtime_error(context+": "+error);graph.warnings.push_back(context+": "+error);return out;}
        const auto latency=out.processor->latency();if(latency<0 || latency>65536){graph.readiness.add(slot.channel,slot.id,"plugin",slot.description.name,"pluginLatency",true);out.processor.reset();graph.warnings.push_back(slot.description.name+": Latenz außerhalb 0..65536 Samples");return out;}
        out.dry.prepare(static_cast<std::size_t>(latency));for(const auto& a:slot.parameters){const auto index=out.processor->parameterIndex(a.id);if(index<0){graph.readiness.add(slot.channel,slot.id,"plugin",slot.description.name,"pluginParameterMissing",true);graph.warnings.push_back(slot.description.name+": Parameter fehlt: "+a.id);continue;}out.parameters.push_back({index,a.value,a.automation});}return out;
    };
    auto effects=[&](const auto& slots,model::AutomationMode mode,auto& target)
    {for(const auto& e:slots){const auto s=std::find_if(p.plugins.begin(),p.plugins.end(),[&](const auto& a){return a.id==e.id && !a.instrument;});if(s!=p.plugins.end())target.push_back(prepare(*s,mode,e.bypassed));}};
    int maxLatency=0;
    for(auto& t:graph.tracks)
    {
        const auto source=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& a){return a.id==t.id;});
        const auto s=std::find_if(p.plugins.begin(),p.plugins.end(),[&](const auto& a){return a.channel==t.id && a.instrument;});
        if(s!=p.plugins.end()){t.pluginInstrument=prepare(*s,t.mode,false);t.instrument.reset();}
        effects(source->effects,t.mode,t.plugins);t.pluginLatency=t.pluginInstrument.processor?t.pluginInstrument.processor->latency():0;
        for(const auto& e:t.plugins)if(e.processor)t.pluginLatency+=e.processor->latency();
    }
    // Align members before group FX, then align complete group/direct paths before master.
    std::array<int,model::maxTracks> inputLatency{};
    for(const auto i:graph.mixerOrder){const auto& t=graph.tracks[i];if(t.output<graph.tracks.size())inputLatency[t.output]=std::max(inputLatency[t.output],inputLatency[i]+t.pluginLatency);}
    for(std::size_t i=0;i<graph.tracks.size();++i)if(graph.tracks[i].output>=graph.tracks.size())maxLatency=std::max(maxLatency,inputLatency[i]+graph.tracks[i].pluginLatency);
    const auto setInsertLatencies=[](auto& inserts,int latency)
    {
        for(auto& insert:inserts)
        {
            insert.inputLatency=latency;
            if(insert.processor)latency+=insert.processor->latency();
        }
        return latency;
    };
    std::size_t delayFrames=0;
    for(std::size_t i=0;i<graph.tracks.size();++i)
    {
        auto& track=graph.tracks[i];
        const auto instrumentLatency=track.pluginInstrument.processor?track.pluginInstrument.processor->latency():0;
        const auto outputLatency=setInsertLatencies(track.plugins,inputLatency[i]+instrumentLatency);
        track.mixerLatency=track.output<graph.tracks.size()?inputLatency[track.output]:maxLatency;
        const auto count=static_cast<std::size_t>(track.mixerLatency-outputLatency);
        delayFrames+=count;
        if(delayFrames>16*1024*1024)throw std::runtime_error("Plugin-Latenzausgleich überschreitet 128 MiB");
        track.compensation.prepare(count);
    }
    if(!graph.clusterLiveTracks.empty())graph.clusterCompensation.prepare(maxLatency);
    effects(p.master.effects,p.master.automationMode,graph.masterPlugins);
    graph.pluginLatency=setInsertLatencies(graph.masterPlugins,maxLatency);
    graph.unsupportedBySynth=0;for(const auto& e:graph.midi)if(!((graph.tracks[e.track].instrument?graph.tracks[e.track].instrument->handles(e.kind,e.number):synthHandles(e.kind,e.number)) || (graph.tracks[e.track].pluginInstrument.processor && e.kind!=model::MidiEventKind::meta && e.kind!=model::MidiEventKind::rawChannel && !(e.kind==model::MidiEventKind::sysEx && e.number==0xf7))))++graph.unsupportedBySynth;
    graph.hasPlugins=std::any_of(graph.tracks.begin(),graph.tracks.end(),[](const auto& t){return t.pluginInstrument.processor || !t.plugins.empty();}) || !graph.masterPlugins.empty();
}
}
