#include "MixerRuntime.h"
#include <opendaw/engine/SignalDiagnosis.h>
#include "ControlRuntime.h"
#include "DspAudioRuntime.h"
#include "DspProfiler.h"
#include <algorithm>
#include <cmath>
namespace opendaw::engine
{
bool AudioEngine::mixerGesture(const AutomationGesture& g) noexcept{return mixer_->gestures.push(g);}
void AudioEngine::cancelAutomationThrough(std::uint64_t token) noexcept{mixer_->cancelThrough.store(token,std::memory_order_release);}
std::size_t AudioEngine::drainAutomationWrites(std::span<AutomationWriteRecord> out) noexcept
{std::size_t n=0;while(n<out.size() && mixer_->records.pop(out[n]))++n;return n;}
std::uint64_t AudioEngine::droppedAutomationWrites() const noexcept{return mixer_->dropped.load();}
std::uint64_t AudioEngine::mixerGeneration() const noexcept{return mixer_->generation.load(std::memory_order_acquire);}
std::size_t AudioEngine::mixerChannelCount() const noexcept{return mixer_->count.load();}
bool AudioEngine::mixerChannel(std::size_t index,MixerChannelState& out) const noexcept
{
    const auto g=mixerGeneration();if((g&1) || index>=mixerChannelCount())return false;
    const auto& p=mixer_->published[index];out.id=p.id.load();out.revision=p.revision.load();out.sampleFrame=p.frame.load();out.tick=p.tick.load();out.volume=p.volume.load();out.pan=p.pan.load();out.mute=p.mute.load();out.mode=p.mode.load();
    for(unsigned n=0;n<2;++n){out.meter.peak[n]=p.peak[n].load();out.meter.rms[n]=p.rms[n].load();out.meter.hold[n]=p.hold[n].load();out.meter.clipping[n]=p.clip[n].load();}
    return g==mixerGeneration();
}
void AudioEngine::prepareMixer() noexcept
{
    auto& m=*mixer_;m.smoothing=1-std::exp(-1/(std::max(1.0,rate_)*.005));m.muteStep=1/std::max(1.0,rate_*.005);
    m.decay=std::pow(10.0,-20.0/(20*std::max(1.0,rate_)));m.rmsFrames=static_cast<std::uint32_t>(std::max(1.0,std::round(rate_*.1)));m.holdLength=static_cast<std::uint32_t>(std::max(1.0,rate_));
    for(auto& s:m.states){const auto id=s.id;s={};s.id=id;}cancelMixerWrite();
}
void AudioEngine::remapMixer() noexcept
{
    auto& m=*mixer_;m.scratch=m.states;
    for(std::size_t i=0;i<=graph_->tracks.size();++i)
    {
        const auto id=i<graph_->tracks.size()?graph_->tracks[i].id:0;m.states[i]={};m.states[i].id=id;
        for(const auto& old:m.scratch)if(old.id==id && (id || old.initialized)){m.states[i]=old;break;}
    }
    if(m.active && m.write.revision!=graph_->revision){m.active=false;m.holding=false;}
}
void AudioEngine::resetMixerParameters() noexcept{for(auto& s:mixer_->states)s.initialized=false;}
void AudioEngine::writeRecord(WritePhase phase) noexcept
{
    auto& m=*mixer_;AutomationWriteRecord record;static_cast<AutomationGesture&>(record)=m.write;record.phase=phase;record.tick=tick_;record.sampleFrame=deviceFrame_;
    if(!m.records.push(record)){m.dropped.fetch_add(1);m.active=false;m.holding=false;}
}
void AudioEngine::cancelMixerWrite(bool finish) noexcept
{
    auto& m=*mixer_;if(!m.active)return;
    if(!m.holding)writeRecord(finish?WritePhase::end:WritePhase::cancel);
    m.active=finish;m.holding=finish;
}
void AudioEngine::receiveMixerGestures() noexcept
{
    auto& m=*mixer_;AutomationGesture g;
    if(m.active && m.write.token<=m.cancelThrough.load(std::memory_order_acquire)){cancelMixerWrite();m.active=false;m.holding=false;}
    while(m.gestures.pop(g))
    {
        if(g.phase==WritePhase::clearClip){for(auto& s:m.states)if(s.id==g.channel){s.clip={};s.hold={};s.holdFrames={};}continue;}
        if(g.phase==WritePhase::cancel){if(!g.token || g.token==m.write.token){cancelMixerWrite();m.active=false;m.holding=false;}continue;}
        if(g.phase==WritePhase::begin)
        {
            if(g.token<=m.cancelThrough.load(std::memory_order_acquire))continue;
            cancelMixerWrite();m.write=g;m.active=true;m.holding=false;m.writeStartFrame=deviceFrame_;
            bool found=false;
            if(graph_ && prepared_.load() && actualPlaying_ && g.revision==graph_->revision && g.revision==latestRequestedRevision_.load())
            {
                if(!g.channel)found=graph_->masterMode==model::AutomationMode::write && static_cast<unsigned>(g.target)<2;
                else for(const auto& t:graph_->tracks)if(t.id==g.channel)found=t.mode==model::AutomationMode::write;
            }
            if(found)writeRecord(WritePhase::begin);else cancelMixerWrite();
        }
        else if(m.active && !m.holding && g.token==m.write.token)
        {
            if(g.phase==WritePhase::update){m.write.value=g.value;writeRecord(WritePhase::update);}
            else if(g.phase==WritePhase::end){writeRecord(WritePhase::end);m.holding=m.active && (g.value!=0 || deviceFrame_==m.writeStartFrame);m.active=m.holding;}
        }
    }
}
void AudioEngine::beginMixerSample() noexcept
{
    auto& m=*mixer_;m.orphanLeft=m.orphanRight=0;
    for(std::size_t i=0;i<=graph_->tracks.size();++i)
    {
        auto& s=m.states[i];const auto master=i==graph_->tracks.size();
        const bool external=!master && graph_->tracks[i].clusterExternal;
        const auto* offlineMix=offlineMixer_.get();
        if(master || (offlineMix && graph_->tracks[i].id!=offlineMix->track))offlineMix=nullptr;
        const auto* base=master?nullptr:offlineMix?&offlineMix->mix:&graph_->tracks[i].base;
        double volume=master?graph_->masterVolume:base->volume,pan=master?graph_->masterPan:base->pan;
        bool mute=base && base->mute;
        const auto mode=master?graph_->masterMode:graph_->tracks[i].mode;
        const auto* automation=master?graph_->automation.data():offlineMix?offlineMix->automation.data():graph_->tracks[i].automation.data();
        const auto& curves=automation[0];
        const auto& panCurve=automation[1];
        const bool read=mode!=model::AutomationMode::off;
        const bool remoteControl=external || (!master && graph_->tracks[i].clusterLive);
        auto controlTick=tick_;
        if(read && actualPlaying_ && (!curves.points.empty() || !panCurve.points.empty() || (!master && !automation[2].points.empty())))
        {
            auto latency=master?graph_->pluginLatency:remoteControl?0:graph_->tracks[i].mixerLatency;
            if((master || remoteControl) && !graph_->clusterLiveTracks.empty())latency+=clusterStream_->latencyFrames();
            if(latency)controlTick=graphSecondsTick(*graph_,std::max(0.,graphTickSeconds(*graph_,tick_)-latency/rate_));
        }
        if(read){volume=model::automationValue(curves,model::AutomationTarget::volume,controlTick,volume);pan=model::automationValue(panCurve,model::AutomationTarget::pan,controlTick,pan);if(!master)mute=model::automationValue(automation[2],model::AutomationTarget::mute,controlTick,double(mute))>=.5;}
        const auto& control=controls_->mixer[i];
        if(control.flags&1)volume=control.volume;if(control.flags&2)pan=control.pan;if(control.flags&4)mute=control.mute;
        const auto override=m.active && m.write.channel==s.id;
        if(override)switch(m.write.target){case model::AutomationTarget::volume:volume=m.write.value;break;case model::AutomationTarget::pan:pan=m.write.value;break;case model::AutomationTarget::mute:mute=m.write.value>=.5;break;}
        const bool smoothVolume=(!master && graph_->tracks[i].clusterGain) || (control.flags&1) || (!master || mode==model::AutomationMode::write) && ((read && curves.enabled && !curves.points.empty()) || override);
        const bool smoothPan=(!master && graph_->tracks[i].clusterGain) || (control.flags&2) || (!master || mode==model::AutomationMode::write) && ((read && panCurve.enabled && !panCurve.points.empty()) || override);
        s.volume=!s.initialized || !smoothVolume?volume:s.volume+(volume-s.volume)*m.smoothing;
        s.pan=!s.initialized || !smoothPan?pan:s.pan+(pan-s.pan)*m.smoothing;s.mute=mute;
        // Routing suppression never changes the published user/automation mute.
        // finishMixerSample also skips external DSP, so unmuting cannot double it.
        const auto muteTarget=(mute || external)?0.0:1.0;
        const auto smoothMute=!master && (graph_->tracks[i].clusterGain || (control.flags&4) || (read && !automation[2].points.empty()) || (override && m.write.target==model::AutomationTarget::mute));
        s.muteGain=!s.initialized || !smoothMute?muteTarget:s.muteGain+std::clamp(muteTarget-s.muteGain,-m.muteStep,m.muteStep);
        if(!master){const auto soloTarget=controls_->soloMuted[i]?0.0:1.0;s.soloGain=!s.initialized || !controls_->soloPreview?soloTarget:s.soloGain+std::clamp(soloTarget-s.soloGain,-m.muteStep,m.muteStep);}
        s.initialized=true;if(!master)m.left[i]=m.right[i]=0;
    }
}
void AudioEngine::routeMixerSample(model::ObjectId id,std::size_t hint,double l,double r,double fallbackL,double fallbackR) noexcept
{
    if(hint>=graph_->tracks.size() || graph_->tracks[hint].id!=id){hint=0;while(hint<graph_->tracks.size() && graph_->tracks[hint].id!=id)++hint;}
    if(hint<graph_->tracks.size()){mixer_->left[hint]+=l;mixer_->right[hint]+=r;}
    else{mixer_->orphanLeft+=l*fallbackL;mixer_->orphanRight+=r*fallbackR;}
}
PluginContext AudioEngine::mixerPluginContext(double tick, std::uint64_t frame) const noexcept
{
    PluginContext context{tick,graph_->tempo,rate_,graph_->baseMeter,frame,actualPlaying_};
    context.looping=context.playing && graph_->songRegion.loop && !captureLoopSuspended_.load(std::memory_order_relaxed) && !sessionMode_;context.loopStartTick=double(graph_->songRegion.in);context.loopEndTick=double(graph_->songRegion.out);
    context.songSeconds=graphTickSeconds(*graph_,tick);context.revision=graph_->revision;
    applyPluginTempoAndMeter(*graph_,context);
    return context;
}

std::array<float,2> AudioEngine::finishMixerSample(int dspFrame) noexcept
{
    auto* profile = DspProfiler::current();
    if (profile && deviceFrame_ % dspQuantumFrames != 0)
        profile = nullptr;
    if (profile)
        ++profile->sampledFrames;
    auto& m=*mixer_;
    auto measure=[&](MixerRuntime::State& s,double left,double right)
    {
        const std::array<double,2> values{left,right};++s.frames;
        for(unsigned n=0;n<2;++n)
        {
            const auto v=std::abs(values[n]);s.clip[n]=s.clip[n] || v>=1;s.energy[n]+=values[n]*values[n];s.peak[n]=std::max(static_cast<float>(v),static_cast<float>(s.peak[n]*m.decay));
            if(v>=s.hold[n]){s.hold[n]=static_cast<float>(v);s.holdFrames[n]=m.holdLength;}else if(s.holdFrames[n])--s.holdFrames[n];else s.hold[n]=std::max(s.peak[n],static_cast<float>(s.hold[n]*m.decay));
            if(s.frames>=m.rmsFrames){s.rms[n]=static_cast<float>(std::sqrt(s.energy[n]/s.frames));s.energy[n]=0;}
        }
        if(s.frames>=m.rmsFrames)s.frames=0;
    };
    auto context=mixerPluginContext(tick_,deviceFrame_);
    double l=m.orphanLeft,r=m.orphanRight;
    for(const auto i:graph_->mixerOrder)
    {
        if(graph_->tracks[i].clusterExternal || graph_->tracks[i].clusterLive)continue; // Live root DSP/gain is already in the returned worker bus.
        if(graph_->tracks[i].clusterGain)
        {
            const auto output=workerAudioOutput_.load(std::memory_order_relaxed);
            if(output==2 || output==0 && graph_->tracks[i].workerReturn)continue;
        }
        const auto& s=m.states[i];const auto gain=panGains(s.volume,s.pan);const auto gate=s.soloGain*s.muteGain;
        auto inputL=static_cast<float>(m.left[i]),inputR=static_cast<float>(m.right[i]);
        const auto& track=graph_->tracks[i];if(track.pluginInstrument.processor)
        {
            float a=0,b=0;
            const auto ready=dspFrame>=0 ? dspRuntime_->sources[i].instrument : std::span<const DspFrame>{};
            if(!ready.empty())
            {
                const auto& out=ready[static_cast<std::size_t>(dspFrame)];
                a=static_cast<float>(out[0]);b=static_cast<float>(out[1]);
            }
            else track.pluginInstrument.process(a,b,context);
            const auto fading=transitionGraph_ && transitionRemaining_ && std::none_of(transitionGraph_->tracks.begin(),transitionGraph_->tracks.end(),[&](const auto& old){return old.pluginInstrument.processor==track.pluginInstrument.processor;});
            const auto fade=fading?1-double(transitionRemaining_)/releaseFrames_:1;inputL+=static_cast<float>(a*fade);inputR+=static_cast<float>(b*fade);
        }
        if(signalProbe_)signalProbe_->tracks[i].instrument.add(inputL,inputR);
        const auto effects=dspFrame>=0 ? dspRuntime_->sources[i].effects : std::span<const DspFrame>{};
        if(effects.empty())
        {
            DspProfiler::Measure inserts(track.plugins.empty() ? nullptr : profile, &DspProfiler::Callback::trackInsertSampleNs);
            for(const auto& effect:track.plugins)
                effect.process(inputL,inputR,compensatedPluginContext(*graph_,context,effect.inputLatency));
        }
        else
        {
            const auto& out=effects[static_cast<std::size_t>(dspFrame)];
            inputL=static_cast<float>(out[0]);inputR=static_cast<float>(out[1]);
        }
        if(signalProbe_)signalProbe_->tracks[i].effects.add(inputL,inputR);
        const auto delayed=track.compensation.process(inputL,inputR);inputL=delayed[0];inputR=delayed[1];
        const auto tl=(graph_->hasPlugins?inputL:m.left[i])*gain[0]*gate,tr=(graph_->hasPlugins?inputR:m.right[i])*gain[1]*gate;if(!track.clusterLive)measure(m.states[i],tl,tr);
        if(signalProbe_)signalProbe_->tracks[i].mixer.add(tl,tr);
        if(track.output<graph_->tracks.size())
        {
            // Scheduled bus inserts already consumed this contribution. The
            // signal probe still needs the original pre-insert mix for diagnosis.
            if (dspFrame < 0 || signalProbe_ || dspRuntime_->sources[track.output].effects.empty())
            {
                DspProfiler::Measure route(profile, &DspProfiler::Callback::busRouteSampleNs);
                m.left[track.output]+=tl;m.right[track.output]+=tr;
            }
        }
        else{l+=tl;r+=tr;}
    }
    const auto preview=renderInstrumentPreview();l+=preview[0];r+=preview[1];
    std::array<double,clusterStreamSlots> remoteSolo{};unsigned remoteIndex{};
    for(std::size_t i=0;i<graph_->tracks.size();++i)if(graph_->tracks[i].clusterLive && remoteIndex<remoteSolo.size())remoteSolo[remoteIndex++]=m.states[i].soloGain;
    const auto clustered=clusterStream_->mix(*graph_,tick_,actualPlaying_,{static_cast<float>(l),static_cast<float>(r)},std::span(remoteSolo).first(remoteIndex));
    for(std::size_t i=0;i<graph_->tracks.size();++i)if(graph_->tracks[i].clusterLive){const auto audio=clusterStream_->sample(graph_->tracks[i].id);measure(m.states[i],audio[0],audio[1]);}
    if(!graph_->clusterLiveTracks.empty())
        context=compensatedPluginContext(*graph_,context,clusterStream_->latencyFrames());
    if(signalProbe_)signalProbe_->master.instrument.add(clustered[0],clustered[1]);
    float masterL=clustered[0],masterR=clustered[1];
    DspProfiler::Measure masterInserts(graph_->masterPlugins.empty() ? nullptr : profile, &DspProfiler::Callback::masterSampleNs);
    for(const auto& effect:graph_->masterPlugins)
        effect.process(masterL,masterR,compensatedPluginContext(*graph_,context,effect.inputLatency));
    masterInserts.finish();
    l=masterL;r=masterR;
    if(signalProbe_)signalProbe_->master.effects.add(l,r);
    auto& master=m.states[graph_->tracks.size()];const auto gain=panGains(master.volume,master.pan);l*=gain[0];r*=gain[1];measure(master,l,r);
    if(signalProbe_)signalProbe_->master.mixer.add(l,r);
    if(offlineOutput_)return {static_cast<float>(l),static_cast<float>(r)};
    return {static_cast<float>(std::clamp(l,-1.0,1.0)),static_cast<float>(std::clamp(r,-1.0,1.0))};
}
void AudioEngine::publishMixer() noexcept
{
    auto& m=*mixer_;m.generation.fetch_add(1,std::memory_order_acq_rel);
    const auto count=graph_?graph_->tracks.size()+1:0;
    for(std::size_t i=0;i<count;++i)
    {
        const auto& s=m.states[i];auto& p=m.published[i];p.id.store(s.id);p.revision.store(graph_->revision);p.frame.store(deviceFrame_);p.tick.store(tick_);p.volume.store(s.volume);p.pan.store(s.pan);p.mute.store(s.mute);p.mode.store(i<graph_->tracks.size()?graph_->tracks[i].mode:graph_->masterMode);
        for(unsigned n=0;n<2;++n){p.peak[n].store(s.peak[n]);p.rms[n].store(s.rms[n]);p.hold[n].store(s.hold[n]);p.clip[n].store(s.clip[n]);}
    }
    m.count.store(count);m.generation.fetch_add(1,std::memory_order_release);
}
}
