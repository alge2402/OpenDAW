#include "SessionRuntime.h"
#include <algorithm>
#include <cmath>
namespace opendaw::engine
{
namespace
{
std::uint64_t mix(std::uint64_t x) noexcept{x+=0x9e3779b97f4a7c15ull;x=(x^(x>>30))*0xbf58476d1ce4e5b9ull;x=(x^(x>>27))*0x94d049bb133111ebull;return x^(x>>31);}
model::ObjectId liveId(model::ObjectId slot,model::ObjectId note,std::uint64_t cycle,std::uint64_t epoch) noexcept{return (mix(slot)^mix(note)^mix(cycle)^mix(epoch+0x123456789ull))|0x4000000000000000ull;}
double quantized(const RenderGraph& g,double tick,model::LaunchQuantization q) noexcept
{
    if(q==model::LaunchQuantization::immediate)return tick;
    if(q==model::LaunchQuantization::quarter)return std::ceil((tick-1e-7)/960)*960;
    double origin=0;auto meter=g.baseMeter;double next=model::maxTimelineTicks;
    for(const auto& m:g.meters){if(m.tick<=tick+1e-7){origin=double(m.tick);meter=m.meter;}else{next=double(m.tick);break;}}
    const auto unit=q==model::LaunchQuantization::quarter?960:model::ticksPerBeat(meter)*(q==model::LaunchQuantization::bar?meter.numerator:1);
    if(q==model::LaunchQuantization::quarter)origin=0;
    return std::min(next,origin+std::ceil((tick-origin-1e-7)/unit)*unit);
}
}
std::uint64_t AudioEngine::launch(LaunchAction action,model::ObjectId target,std::uint64_t revision,model::LaunchQuantization quantization) noexcept
{
    if(static_cast<unsigned>(quantization)>3 || !prepared_.load())return 0;
    const auto id=session_->sequence.fetch_add(1)+1;if(!id)return 0;
    if(!session_->requests.push({id,revision,action,target,quantization}))return 0;
    session_->lastId.store(id);session_->lastRevision.store(revision);session_->phase.store(LaunchPhase::queued,std::memory_order_release);return id;
}
SessionStatus AudioEngine::sessionStatus() const noexcept
{return {resetArranger_.load()?PlaybackMode::arranger:session_->mode.load(),{session_->lastId.load(),session_->lastRevision.load(),session_->lastFrame.load(),session_->phase.load(std::memory_order_acquire),session_->lastTick.load()},session_->dropped.load()};}
std::uint64_t AudioEngine::sessionGeneration() const noexcept{return session_->publishedGeneration.load(std::memory_order_acquire);}
LiveTrackState AudioEngine::liveTrack(std::size_t index) const noexcept
{
    const auto generation=sessionGeneration();if(index>=model::maxTracks || (generation&1) || resetArranger_.load())return {};
    const auto& s=session_->published[index];const LiveTrackState result{s.track.load(),s.slot.load(),s.pending.load(),s.stop.load(),s.tick.load()};return generation==sessionGeneration()?result:LiveTrackState{};
}
void AudioEngine::publishSession() noexcept
{
    session_->publishedGeneration.fetch_add(1,std::memory_order_acq_rel);
    session_->mode.store(sessionMode_?PlaybackMode::session:PlaybackMode::arranger);
    for(std::size_t t=0;t<model::maxTracks;++t)
    {
        auto& out=session_->published[t];model::ObjectId slot=0,pending=0;bool stop=false;double target=0;const auto id=graph_ && t<graph_->tracks.size()?graph_->tracks[t].id:0;
        for(const auto& c:session_->cursors)if(c.trackId==id && id){slot=c.slot;if(c.pending){pending=c.pendingSlot;stop=c.stop;target=c.pendingTick;}break;}
        out.slot.store(slot);out.pending.store(pending);out.stop.store(stop);out.tick.store(target);out.track.store(id,std::memory_order_release);
    }
    session_->publishedGeneration.fetch_add(1,std::memory_order_release);
}
void AudioEngine::cancelSession(bool discardRequests) noexcept
{
    for(auto& c:session_->cursors)c={};session_->modePending=false;
    if(discardRequests){session_->hasHeld=false;LaunchRequest r;for(unsigned n=0;n<32 && session_->requests.pop(r);++n){};if(session_->phase.load()==LaunchPhase::queued){session_->lastTick.store(tick_);session_->phase.store(LaunchPhase::rejected);}}
    publishSession();
}
void AudioEngine::receiveLaunches() noexcept
{
    if(!graph_)return;
    auto status=[&](const LaunchRequest& r,LaunchPhase phase,double tick){session_->lastId.store(r.id);session_->lastRevision.store(r.revision);session_->lastFrame.store(deviceFrame_);session_->lastTick.store(tick);session_->phase.store(phase,std::memory_order_release);};
    auto getCursor=[&](model::ObjectId id)->SessionRuntime::Cursor*
    {for(auto& c:session_->cursors)if(c.trackId==id)return &c;for(auto& c:session_->cursors)if(!c.slot && !c.pending){c={};c.trackId=id;return &c;}return nullptr;};
    bool received=false;
    for(unsigned n=0;n<32;++n)
    {
        LaunchRequest r;if(session_->hasHeld){r=session_->held;session_->hasHeld=false;}else if(!session_->requests.pop(r))break;
        if(r.revision!=latestRequestedRevision_.load(std::memory_order_acquire)){status(r,LaunchPhase::rejected,tick_);continue;}
        if(r.revision>graph_->revision){session_->held=r;session_->hasHeld=true;break;}
        if(r.revision!=graph_->revision){status(r,LaunchPhase::rejected,tick_);continue;}
        received=true;
        const auto target=quantized(*graph_,tick_,r.quantization);status(r,LaunchPhase::queued,target);
        if(r.action==LaunchAction::arranger || r.action==LaunchAction::stopAll)
        {for(auto& c:session_->cursors)c.pending=false;session_->modePending=true;session_->modeRequest=r;session_->modeTick=target;continue;}
        if(r.action==LaunchAction::scene)
        {
            if(std::find(graph_->sceneIds.begin(),graph_->sceneIds.end(),r.target)==graph_->sceneIds.end()){status(r,LaunchPhase::rejected,tick_);continue;}
            for(auto& c:session_->cursors){c.pending=c.slot!=0;c.stop=true;c.pendingSlot=0;c.pendingTick=target;c.pendingJob=r.id;c.pendingRevision=r.revision;}
            bool found=false;for(const auto& cell:graph_->sessionCells)if(cell.sceneId==r.target){auto* c=getCursor(cell.trackId);if(!c){status(r,LaunchPhase::rejected,tick_);break;}found=true;c->pending=true;c->stop=false;c->pendingSlot=cell.id;c->pendingTick=target;c->pendingJob=r.id;c->pendingRevision=r.revision;}
            (void)found;session_->modePending=true;session_->modeRequest=r;session_->modeTick=target;continue;
        }
        if(session_->modePending && session_->modeRequest.action==LaunchAction::scene){for(auto& c:session_->cursors)c.pending=false;session_->modePending=false;}
        const auto cell=std::find_if(graph_->sessionCells.begin(),graph_->sessionCells.end(),[&](const auto& c){return c.id==r.target;});
        if(cell==graph_->sessionCells.end()){status(r,LaunchPhase::rejected,tick_);continue;}
        auto* c=getCursor(cell->trackId);if(!c){status(r,LaunchPhase::rejected,tick_);continue;}
        if(r.action==LaunchAction::stopClip)
        {
            if(c->slot!=r.target){if(c->pendingSlot==r.target)c->pending=false;status(r,LaunchPhase::applied,tick_);continue;}
            c->pending=true;c->stop=true;c->pendingSlot=0;c->pendingTick=target;c->pendingJob=r.id;c->pendingRevision=r.revision;
        }
        else
        {
            std::size_t routes=0;for(const auto& cursor:session_->cursors)if(cursor.slot || (cursor.pending && !cursor.stop))++routes;
            if(!c->slot && !c->pending && routes>=model::maxSceneSlots){status(r,LaunchPhase::rejected,tick_);continue;}
            c->pending=true;c->stop=false;c->pendingSlot=r.target;c->pendingTick=target;c->pendingJob=r.id;c->pendingRevision=r.revision;
            if(!session_->modePending || session_->modeRequest.action==LaunchAction::arranger || session_->modeRequest.action==LaunchAction::stopAll || target<session_->modeTick){session_->modePending=true;session_->modeRequest=r;session_->modeTick=target;}
        }
    }
    if(received)publishSession();
}
void AudioEngine::stopSessionTrack(std::size_t t) noexcept
{
    if(!graph_ || t>=graph_->tracks.size())return;const auto id=graph_->tracks[t].id;
    for(auto& v:voices_)if(v.active && !v.releasing && v.trackId==id)releaseVoice(v);
    if(auto* instrument=graph_->tracks[t].instrument.get()){for(int ch=1;ch<=16;++ch){instrument->midi(model::MidiEventKind::cc,ch,64,0);instrument->midi(model::MidiEventKind::cc,ch,123,0);}}
    for(int ch=1;ch<=16;++ch)
    {
        if(sink_){const std::array<std::uint8_t,2> pedal{64,0},off{123,0};sink_->processMidi({deviceFrame_,0,id,static_cast<std::uint8_t>(0xb0+ch-1),true,pedal});sink_->processMidi({deviceFrame_,0,id,static_cast<std::uint8_t>(0xb0+ch-1),true,off});}
        auto& state=(*channelStates_)[t*16+ch-1];state=ChannelState{};const auto bank=ch==10 && graph_->tracks[t].baseInstrument.kind==model::InstrumentKind::soundFont?128:graph_->tracks[t].baseInstrument.bank;state.cc[0]=static_cast<std::uint8_t>(bank/128);state.cc[32]=static_cast<std::uint8_t>(bank%128);
    }
}
void AudioEngine::applyLaunches() noexcept
{
    bool changed=false;
    if(session_->modePending && session_->modeTick<=tick_+1e-7)
    {
        const auto r=session_->modeRequest;session_->modePending=false;
        if(r.revision!=graph_->revision || r.revision!=latestRequestedRevision_.load(std::memory_order_acquire)){session_->phase.store(LaunchPhase::rejected);for(auto& c:session_->cursors)c.pending=false;publishSession();return;}
        const auto toArranger=r.action==LaunchAction::arranger;
        if(toArranger || r.action==LaunchAction::stopAll || !sessionMode_)
        {
            for(std::size_t t=0;t<graph_->tracks.size();++t)stopSessionTrack(t);
            for(auto& c:session_->cursors)c.slot=0;
        }
        sessionMode_=!toArranger;
        if(toArranger){for(auto& c:session_->cursors)c.pending=false;resetEvents(true,true);}
        if(r.action==LaunchAction::stopAll)for(auto& c:session_->cursors)c={};
        changed=true;session_->lastId.store(r.id);session_->lastRevision.store(r.revision);session_->lastFrame.store(deviceFrame_);session_->lastTick.store(tick_);session_->phase.store(LaunchPhase::applied);
    }
    for(auto& c:session_->cursors)if(c.pending && (c.pendingRevision!=graph_->revision || c.pendingRevision!=latestRequestedRevision_.load(std::memory_order_acquire))){c.pending=false;changed=true;session_->phase.store(LaunchPhase::rejected);}
    for(auto& c:session_->cursors)if(c.pending && c.pendingTick<=tick_+1e-7 && c.slot){stopSessionTrack(c.track);c.slot=0;}
    for(auto& c:session_->cursors)if(c.pending && c.pendingTick<=tick_+1e-7)
    {
        c.pending=false;const auto found=std::find_if(graph_->sessionCells.begin(),graph_->sessionCells.end(),[&](const auto& s){return s.id==c.pendingSlot;});
        c.slot=0;
        if(!c.stop && found!=graph_->sessionCells.end())
        {
            const auto active=std::count_if(session_->cursors.begin(),session_->cursors.end(),[](const auto& v){return v.slot!=0;});
            if(active>=static_cast<int>(model::maxSceneSlots)){session_->lastId.store(c.pendingJob);session_->phase.store(LaunchPhase::rejected);changed=true;continue;}
            c.slot=found->id;c.source=found->source;c.track=found->track;c.fingerprint=graph_->sessionSources[c.source].fingerprint;c.origin=c.pendingTick;c.cycle=0;c.next=0;c.epoch=c.pendingJob;
            channelTrackIds_[c.track]=c.trackId;if(auto* host=graph_->tracks[c.track].instrument.get())host->defaults();
        }
        changed=true;session_->lastId.store(c.pendingJob);session_->lastRevision.store(graph_->revision);session_->lastFrame.store(deviceFrame_);session_->lastTick.store(tick_);session_->phase.store(LaunchPhase::applied);
    }
    if(changed)publishSession();
}
void AudioEngine::remapSession() noexcept
{
    if(!sessionMode_){publishSession();return;}
    for(std::size_t t=0;t<graph_->tracks.size();++t)
    {
        const auto old=std::find(channelTrackIds_.begin(),channelTrackIds_.end(),graph_->tracks[t].id);
        for(int ch=0;ch<16;++ch)session_->scratch[t*16+ch]=old==channelTrackIds_.end()?ChannelState{}:(*channelStates_)[static_cast<std::size_t>(old-channelTrackIds_.begin())*16+ch];
    }
    *channelStates_=session_->scratch;channelTrackIds_={};for(std::size_t t=0;t<graph_->tracks.size();++t)channelTrackIds_[t]=graph_->tracks[t].id;
    for(auto& c:session_->cursors)
    {
        if(c.pending && c.pendingRevision!=graph_->revision){c.pending=false;session_->phase.store(LaunchPhase::rejected);}
        if(!c.slot)continue;const auto cell=std::find_if(graph_->sessionCells.begin(),graph_->sessionCells.end(),[&](const auto& s){return s.id==c.slot;});
        if(cell==graph_->sessionCells.end()){for(std::size_t t=0;t<graph_->tracks.size();++t)if(graph_->tracks[t].id==c.trackId)stopSessionTrack(t);for(auto& v:voices_)if(v.active && v.sessionSlot==c.slot)releaseVoice(v);c={};continue;}
        const auto& source=graph_->sessionSources[cell->source];
        if(source.fingerprint!=c.fingerprint){stopSessionTrack(cell->track);const auto cycles=std::max(0.0,std::floor((tick_-c.origin)/source.length));c.origin+=cycles*source.length;c.cycle+=static_cast<std::uint64_t>(cycles);c.next=static_cast<std::size_t>(std::upper_bound(source.data->events.begin(),source.data->events.end(),tick_-c.origin,[](double tick,const auto& e){return tick<e.tick;})-source.data->events.begin());}
        c.source=cell->source;c.track=cell->track;c.fingerprint=source.fingerprint;
        for(auto& v:voices_)if(v.active && v.sessionSlot==c.slot)v.track=c.track;
    }
    if(session_->modePending && session_->modeRequest.revision!=graph_->revision)session_->modePending=false;restoreInstruments();for(auto& v:voices_)if(v.active && !v.releasing && v.sessionSlot){auto* host=graph_->tracks[v.track].instrument.get();v.external=bool(graph_->tracks[v.track].pluginInstrument.id) || (host && host->noteOn(v.id,v.channel,v.pitch,v.velocity));if(host && v.external && v.sustained)host->noteOff(v.id);RenderNote chased;chased.id=v.id;chased.track=v.track;chased.pitch=v.pitch;chased.velocity=v.velocity;chased.channel=v.channel;emitNote(chased,true,true);if(v.sustained)emitNote(chased,false,true);}publishSession();
}
bool AudioEngine::dispatchEvent(const RenderGraph& source,const ScheduledEvent& e,std::size_t& events,std::size_t& bytes,model::ObjectId slot,std::uint64_t cycle) noexcept
{
    if(++events>maxEventsPerBlock)return false;
    if(e.control)
    {
        auto event=source.midi[e.noteIndex];bytes+=(event.kind==model::MidiEventKind::meta?0:event.length)+3;if(bytes>maxMidiBytesPerBlock)return false;
        if(slot)event.id=liveId(slot,event.id,cycle,currentSessionEpoch_);applyMidi(event,false,&source);
    }
    else
    {
        auto note=source.notes[e.noteIndex];if(slot)note.id=liveId(slot,note.id,cycle,currentSessionEpoch_);currentSessionSlot_=slot;emitNote(note,e.on);if(e.on)noteOn(note);else noteOff(note.id);currentSessionSlot_=0;
    }
    return true;
}
void AudioEngine::renderSession(std::size_t& events,std::size_t& bytes) noexcept
{
    for(auto& c:session_->cursors)if(c.slot)
    {
        const auto& source=graph_->sessionSources[c.source];const auto& data=*source.data;
        for(unsigned turn=0;turn<2;++turn)
        {
            while(c.next<data.events.size() && c.origin+data.events[c.next].tick<=tick_+1e-7)
            {currentSessionEpoch_=c.epoch;if(!dispatchEvent(data,data.events[c.next++],events,bytes,c.slot,c.cycle)){currentSessionSlot_=0;fault_.store(RenderFault::eventOverload);setPlaying(false);actualPlaying_=false;panic();cancelSession();return;}currentSessionSlot_=0;}
            if(tick_+1e-7<c.origin+source.length)break;
            const auto passed=std::max(1.0,std::floor((tick_-c.origin+1e-7)/source.length));if(passed>1 && !data.events.empty()){fault_.store(RenderFault::eventOverload);setPlaying(false);actualPlaying_=false;panic();cancelSession();return;}c.origin+=passed*source.length;c.cycle+=static_cast<std::uint64_t>(passed);c.next=0;
        }
    }
}
}
