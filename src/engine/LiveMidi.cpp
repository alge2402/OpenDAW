#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/DjEngine.h>
#include "LiveMidi.h"
#include <opendaw/model/MidiPitch.h>
#include <algorithm>
#include <cmath>

namespace opendaw::engine
{
bool AudioEngine::sendLiveMidi(model::ObjectId track,std::uint8_t status,std::uint8_t first,std::uint8_t second,std::uint8_t source,double inputAgeSeconds) noexcept
{
    if(auto* dj=djIfCreated();dj && dj->active())return (status&0xf0)==0xb0 && source<=1 && std::isfinite(inputAgeSeconds) && dj->handleMidiCc((status&15)+1,first,second);
    if(source==1 && instrumentPreviewCapture())return std::isfinite(inputAgeSeconds) && sendInstrumentPreviewMidi(status,first,second,1);
    if(!std::isfinite(inputAgeSeconds) || (!track && !live_->keyboardMode.load()) || status<0x80 || status>=0xf0 || first>127 || second>127 || source>1 || !prepared_.load())return false;
    // MIDI input callbacks must never wait for the GUI or audio thread.
    std::unique_lock lock(live_->producerMutex,std::try_to_lock);
    if(!lock){live_->captureFailed.store(true);panicLiveMidi();return false;}
    if(!live_->keyboardMode.load() && track==live_->captureTrack.load() && source==live_->captureSource.load() && transportMicroseconds()>=captureStartUs_.load(std::memory_order_acquire))
    {
        auto record=midiCapturePosition();record.elapsedSeconds-=std::clamp(inputAgeSeconds,0.0,0.25);record.status=status;record.first=first;record.second=second;
        if(!live_->capture.push(record)){live_->captureFailed.store(true);panicLiveMidi();return false;}
    }
    if(!live_->messages.push({track,livePanic_.load(std::memory_order_acquire),status,first,second,source}))
    {live_->captureFailed.store(true);panicLiveMidi();return false;} // Overflow/lost Note-Off fails closed.
    return true;
}
namespace
{
double inputTime() noexcept {return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
}
void AudioEngine::publishInputClock() noexcept
{
    live_->clockSequence.fetch_add(1,std::memory_order_acq_rel);
    live_->clockTick.store(tick_,std::memory_order_relaxed);
    live_->clockTime.store(inputTime(),std::memory_order_relaxed);
    live_->clockPlaying.store(actualPlaying_,std::memory_order_relaxed);
    live_->clockSequence.fetch_add(1,std::memory_order_release);
}
MidiInputRecord AudioEngine::midiCapturePosition() const noexcept
{
    // Bounded seqlock snapshot: a callback never spins behind the audio thread.
    for(unsigned retry=0;retry<3;++retry)
    {
        const auto sequence=live_->clockSequence.load(std::memory_order_acquire);if(sequence&1)continue;
        const auto tick=live_->clockTick.load(std::memory_order_relaxed),time=live_->clockTime.load(std::memory_order_relaxed);
        const auto running=live_->clockPlaying.load(std::memory_order_relaxed);
        if(sequence==live_->clockSequence.load(std::memory_order_acquire))
            return {tick,running?std::clamp(inputTime()-time,0.0,0.25):0.0};
    }
    return {position_.load(),0};
}
bool AudioEngine::beginMidiCapture(model::ObjectId track,std::uint8_t source) noexcept
{
    std::lock_guard lock(live_->producerMutex);
    if(live_->captureTrack || !prepared_.load() || source>1)return false;
    MidiInputRecord stale;while(live_->capture.pop(stale)){}
    live_->captureFailed.store(false);live_->captureSource=source;live_->captureTrack=track;return true;
}
void AudioEngine::endMidiCapture() noexcept
{
    std::lock_guard lock(live_->producerMutex);live_->captureTrack=0;
}
std::size_t AudioEngine::drainMidiCapture(std::span<MidiInputRecord> out) noexcept
{std::size_t n=0;while(n<out.size() && live_->capture.pop(out[n]))++n;return n;}
bool AudioEngine::midiCaptureFailed() const noexcept {return live_->captureFailed.load();}
void AudioEngine::flushLiveMidi(ResetReason reason) noexcept
{
    if(graph_ && !graph_->clusterLiveTracks.empty() && std::any_of(live_->touchedChannels.begin(),live_->touchedChannels.end(),[](bool v){return v;}))
    {
        // The worker clears its voices and controllers at the wrapped position.
        // Leave the healthy PCM return and pending requests intact.
        if(reason==ResetReason::transport)clusterStream_->failMidi();
        if(clusterStream_->qaTraceEnabled())
            clusterStream_->traceCallback(QaAudioTraceEntry::Stage::midiPanic,transportMicroseconds(),0,0,0,0,unsigned(reason==ResetReason::loopWrap));
    }
    releaseAudition();
    if(graph_)
    {
        auto channels=live_->touchedChannels;
        for(auto& entry:live_->notes)if(entry.active)
        {
            if(entry.note.track<graph_->tracks.size() && graph_->tracks[entry.note.track].id==entry.track)
            {
                emitNote(entry.note,false);noteOff(entry.note.id);
                channels[entry.note.track*16+entry.note.channel-1]=true;
            }
            entry={};
        }
        // Release sustain on the affected host channels; never manipulate UI/cursors.
        for(std::size_t i=0;i<channels.size();++i)if(channels[i])
        {
            RenderMidiEvent pedal;pedal.track=static_cast<std::uint16_t>(i/16);pedal.channel=static_cast<std::uint8_t>(i%16+1);pedal.kind=model::MidiEventKind::cc;pedal.number=64;applyMidi(pedal);
            if(graph_->clusterLiveTracks.empty() && i/16<graph_->tracks.size())if(const auto owner=graph_->tracks[i/16].clusterOwner)
            {clusterStream_->forwardMidi(owner,graph_->tracks[i/16].id,std::uint8_t(0xb0|(i%16)),64,0);clusterStream_->forwardMidi(owner,graph_->tracks[i/16].id,std::uint8_t(0xb0|(i%16)),123,0);}
        }
    }
    else live_->notes={};
    live_->touchedChannels={};live_->held={};live_->controllerRoutes={};live_->inputControllers={};for(auto& k:live_->keys)k.store(false);for(auto& a:live_->activity)a.store(0);
    for(auto& voice:voices_)if(voice.live && voice.active)releaseVoice(voice);
}
void AudioEngine::receiveLiveMidi() noexcept
{
    const auto generation=livePanic_.load(std::memory_order_acquire);
    if(generation!=seenLivePanic_){flushLiveMidi();seenLivePanic_=generation;}
    LiveMessage message;unsigned budget=0;
    while(budget++<1024 && live_->messages.pop(message))
    {
        if(message.generation!=generation || !prepared_.load() || !graph_)continue;
        observeArrangerMidi(message.status,message.first,message.second,message.source);
        if(graph_->keyboard.enabled)routeKeyboardMidi(message);else dispatchLiveMidi(message);
    }
    receiveAudition();
}
bool AudioEngine::auditionNote(model::ObjectId track,int pitch,int velocity,int channel) noexcept
{
    stopAudition();
    if(!prepared_.load() || djActive()){live_->auditionState.store(AuditionState::engineUnavailable);return false;}
    if(!track || pitch<0 || pitch>127 || velocity<1 || velocity>127 || channel<1 || channel>16){live_->auditionState.store(AuditionState::invalidTrack);return false;}
    if(!live_->auditionMessages.push({track,live_->auditionGeneration.load(),livePanic_.load(),activeRevision_.load(),pitch,velocity,channel})){live_->auditionState.store(AuditionState::queueFull);return false;}return true;
}
void AudioEngine::stopAudition() noexcept{live_->auditionGeneration.fetch_add(1,std::memory_order_release);}
AuditionState AudioEngine::auditionState() const noexcept{return live_->auditionState.load();}
void AudioEngine::releaseAudition() noexcept
{
    if(!live_->auditionActive)return;live_->auditionActive=false;
    if(graph_ && live_->audition.track<graph_->tracks.size())
    {
        const auto& t=graph_->tracks[live_->audition.track];
        if(t.clusterOwner)clusterStream_->forwardMidi(t.clusterOwner,t.id,std::uint8_t(0x80|(live_->audition.channel-1)),live_->audition.pitch,0,2);
        else{emitNote(live_->audition,false);noteOff(live_->audition.id);}
    }
    live_->auditionState.store(AuditionState::idle);
}
void AudioEngine::receiveAudition() noexcept
{
    const auto generation=live_->auditionGeneration.load(std::memory_order_acquire);
    if(live_->auditionSeen!=generation || (live_->auditionActive && deviceFrame_>=live_->auditionEnd))releaseAudition();live_->auditionSeen=generation;
    LiveRuntime::AuditionMessage m;unsigned budget=0;
    while(budget++<64 && live_->auditionMessages.pop(m))
    {
        if(m.generation!=generation || m.panicGeneration!=livePanic_.load() || (graph_ && m.revision!=graph_->revision))continue;releaseAudition();
        if(!graph_ || !prepared_.load()){live_->auditionState.store(AuditionState::engineUnavailable);continue;}
        const auto found=std::find_if(graph_->tracks.begin(),graph_->tracks.end(),[&](const auto& t){return t.id==m.track;});
        if(found==graph_->tracks.end()){live_->auditionState.store(AuditionState::invalidTrack);continue;}
        const auto track=static_cast<std::uint16_t>(found-graph_->tracks.begin());
        if(found->clusterOwner)
        {
            if(!clusterStream_->forwardMidi(found->clusterOwner,found->id,std::uint8_t(0x90|(m.channel-1)),std::uint8_t(m.pitch),std::uint8_t(m.velocity),2)){live_->auditionState.store(AuditionState::queueFull);continue;}
            live_->audition={};live_->audition.track=track;live_->audition.pitch=std::uint8_t(m.pitch);live_->audition.channel=std::uint8_t(m.channel);live_->auditionActive=true;live_->auditionEnd=deviceFrame_+std::uint64_t(rate_*2);live_->auditionState=AuditionState::playing;continue;
        }
        if(found->soloMuted || found->base.mute){live_->auditionState.store(AuditionState::muted);continue;}
        if((!found->instrument && !found->pluginInstrument.processor) || (found->pluginInstrument.id && !found->pluginInstrument.processor)){live_->auditionState.store(AuditionState::instrumentUnavailable);continue;}
        if((*channelStates_)[track*16+m.channel-1].cc[64]>=64){live_->auditionState.store(AuditionState::sustainActive);continue;}
        const auto pitch=model::transposedMidiPitch(m.pitch,found->midiTranspose);if(pitch<0){live_->auditionState.store(AuditionState::pitchOutOfRange);continue;}
        if(std::any_of(voices_.begin(),voices_.end(),[&](const auto& v){return v.active && !v.releasing && v.trackId==m.track && v.channel==m.channel && v.pitch==pitch;})){live_->auditionState.store(AuditionState::noteOccupied);continue;}
        RenderNote note;note.id=0xc000000000000000ull | ++nextLiveId_;note.track=track;note.channel=static_cast<std::uint8_t>(m.channel);note.pitch=static_cast<std::uint8_t>(pitch);note.velocity=static_cast<std::uint8_t>(m.velocity);
        if(!noteOn(note,false)){live_->auditionState.store(AuditionState::instrumentUnavailable);continue;}
        live_->audition=note;live_->auditionActive=true;live_->auditionEnd=deviceFrame_+static_cast<std::uint64_t>(rate_*2);live_->auditionState.store(AuditionState::playing);emitNote(note,true);
    }
}
void AudioEngine::discardDjMidi() noexcept
{
    LiveMessage message;unsigned budget=0;
    while(budget++<1024 && live_->messages.pop(message)){}
}
void AudioEngine::dispatchLiveMidi(const LiveMessage& message) noexcept
{
        const auto found=std::find_if(graph_->tracks.begin(),graph_->tracks.end(),[&](const auto& t){return t.id==message.track;});
        if(found==graph_->tracks.end() || !found->midiInput)return;
        const auto track=static_cast<std::uint16_t>(found-graph_->tracks.begin());
        const auto channel=static_cast<std::uint8_t>((message.status&15)+1);const auto kind=message.status&0xf0;
        // The retiring connection already discards its worker MIDI queue.
        // An offline remote destination must not panic still-playing local voices.
        if(found->clusterOwner && !clusterStream_->midiRouteAvailable(found->clusterOwner))
        {live_->captureFailed=true;return;}
        live_->touchedChannels[track*16+channel-1]=true;
        if(found->clusterOwner){if(!clusterStream_->forwardMidi(found->clusterOwner,found->id,message.status,message.first,message.second,message.source)){live_->captureFailed=true;panicLiveMidi();}return;}
        if(kind==0x80 || kind==0x90)
        {
            const bool on=kind==0x90 && message.second;
            auto matching=std::find_if(live_->notes.begin(),live_->notes.end(),[&](const auto& n){return n.active && n.pressed && n.track==message.track && n.source==message.source && n.input==message.first && n.note.channel==channel;});
            if(!on)
            {
                if(matching!=live_->notes.end())
                {
                    matching->note.releaseVelocity=message.second;matching->note.zeroVelocityOff=kind==0x90;
                    emitNote(matching->note,false);noteOff(matching->note.id);matching->pressed=false;
                    if((*channelStates_)[track*16+channel-1].cc[64]<64)matching->active=false;
                }
                return;
            }
            const auto pitch=model::transposedMidiPitch(message.first,found->midiTranspose);
            if(pitch<0)return;
            // Retrigger the same input deterministically; both sources remain independent.
            if(matching!=live_->notes.end()){emitNote(matching->note,false);noteOff(matching->note.id);matching->pressed=false;if((*channelStates_)[track*16+channel-1].cc[64]<64)matching->active=false;}
            const auto free=std::find_if(live_->notes.begin(),live_->notes.end(),[](const auto& n){return !n.active;});
            if(free==live_->notes.end()){live_->captureFailed.store(true);panicLiveMidi();flushLiveMidi();return;}
            RenderNote note;note.id=0x8000000000000000ull | ++nextLiveId_;note.track=track;note.pitch=static_cast<std::uint8_t>(pitch);note.channel=channel;note.velocity=message.second;
            *free={note,message.track,message.first,message.source,true,true};
            emitNote(note,true);noteOn(note);
            for(auto& voice:voices_)if(voice.active && voice.id==note.id)voice.live=true;
            return;
        }
        RenderMidiEvent event;event.track=track;event.channel=channel;event.number=message.first;event.value=message.second;
        using K=model::MidiEventKind;
        switch(kind)
        {
            case 0xa0:{const auto pitch=model::transposedMidiPitch(message.first,found->midiTranspose);if(pitch<0)return;event.kind=K::polyPressure;event.number=static_cast<std::uint8_t>(pitch);break;}
            case 0xb0:event.kind=K::cc;break;
            case 0xc0:event.kind=K::programChange;event.value=message.first;break;
            case 0xd0:event.kind=K::channelPressure;event.value=message.first;break;
            case 0xe0:event.kind=K::pitchBend;event.value=message.first+(message.second<<7);break;
            default:return;
        }
        applyMidi(event);
        if(kind==0xb0 && (message.first==120 || message.first==123))
            for(auto& entry:live_->notes)if(entry.track==message.track && entry.note.channel==channel)entry={};
        if(kind==0xb0 && ((message.first==64 && message.second<64) || message.first==121))
            for(auto& entry:live_->notes)if(entry.track==message.track && entry.note.channel==channel && !entry.pressed)entry.active=false;
}

unsigned AudioEngine::keyboardInputSerial() const noexcept{return live_->inputSerial.load();}
int AudioEngine::keyboardInputNote() const noexcept{return live_->lastInputNote.load();}
bool AudioEngine::keyboardKeyDown(int n) const noexcept{return n>=0 && n<128 && live_->keys[n].load();}
unsigned AudioEngine::keyboardZoneActivity(std::size_t i) const noexcept{return i<model::maxKeyboardZones?live_->activity[i].load():0;}
void AudioEngine::routeKeyboardMidi(const LiveMessage& message) noexcept
{
    if(message.generation!=livePanic_.load(std::memory_order_acquire))return;
    const auto kind=message.status&0xf0;const auto channel=std::uint8_t((message.status&15)+1);
    auto& controls=live_->inputControllers[message.source*16+channel-1];
    if(kind==0xe0)controls.bend=message.first+(message.second<<7);
    if(kind==0xb0){if(message.first==1)controls.modulation=message.second;if(message.first==64)controls.sustain=message.second;if(message.first==121)controls={};}
    const auto send=[&](const LiveRuntime::Target& target,int type,int first,int second)
    {
        LiveMessage out{target.track,message.generation,std::uint8_t(type|(target.channel-1)),std::uint8_t(first),std::uint8_t(second),message.source};
        // In performance mode the audio thread is the sole capture producer.
        // Capture exactly one armed target after zone mapping, before the track offset.
        const auto deliver=[&](const LiveMessage& event)
        {
            if(message.generation!=livePanic_.load(std::memory_order_acquire))return;
            if(target.track==live_->captureTrack.load() && message.source==live_->captureSource.load() && renderSegmentUs_>=captureStartUs_.load(std::memory_order_acquire))
            {
                auto record=midiCapturePosition();record.status=event.status;record.first=event.first;record.second=event.second;
                if(!live_->capture.push(record)){live_->captureFailed.store(true);panicLiveMidi();return;}
            }
            dispatchLiveMidi(event);
        };
        auto endpoint=std::find_if(live_->controllerRoutes.begin(),live_->controllerRoutes.end(),[&](const auto& r){return r.active && r.source==message.source && r.inputChannel==channel && r.target.track==target.track && r.target.channel==target.channel;});
        if(endpoint==live_->controllerRoutes.end())
        {
            endpoint=std::find_if(live_->controllerRoutes.begin(),live_->controllerRoutes.end(),[](const auto& r){return !r.active;});
            if(endpoint==live_->controllerRoutes.end()){panicLiveMidi();return;}
            *endpoint={target,channel,message.source,true};
            // A newly enabled layer inherits the physical wheel/pedal state.
            if(type==0x90)
            {
                auto initial=out;initial.status=std::uint8_t(0xe0|(target.channel-1));initial.first=std::uint8_t(controls.bend&127);initial.second=std::uint8_t(controls.bend>>7);
                if(controls.bend!=8192)deliver(initial);
                initial.status=std::uint8_t(0xb0|(target.channel-1));initial.first=1;initial.second=std::uint8_t(controls.modulation);if(controls.modulation)deliver(initial);
                initial.first=64;initial.second=std::uint8_t(controls.sustain);if(controls.sustain)deliver(initial);
            }
        }
        deliver(out);
    };
    auto held=std::find_if(live_->held.begin(),live_->held.end(),[&](const auto& h){return h.active && h.input==message.first && h.channel==channel && h.source==message.source;});
    if(kind==0x80 || kind==0x90)
    {
        const bool on=kind==0x90 && message.second;
        if(on){live_->lastInputNote.store(message.first);live_->inputSerial.fetch_add(1);}live_->keys[message.first].store(on);
        if(held!=live_->held.end())
        {
            for(unsigned i=0;i<held->count;++i)send(held->targets[i],on?0x80:kind,held->targets[i].pitch,on?0:message.second);
            held->active=false;
        }
        if(!on)return;
        held=std::find_if(live_->held.begin(),live_->held.end(),[](const auto& h){return !h.active;});
        if(held==live_->held.end()){flushLiveMidi();return;}
        *held={};held->active=true;held->input=message.first;held->channel=channel;held->source=message.source;
        for(std::size_t i=0;i<graph_->keyboard.zones.size();++i)
        {
            const auto& z=graph_->keyboard.zones[i];
            if(!z.enabled || (z.inputChannel && z.inputChannel!=channel) || message.first<z.low || message.first>z.high)continue;
            const auto velocity=model::keyboardVelocity(z,message.second);const auto pitch=int(message.first)+z.octave*12+z.transpose;
            if(!velocity || pitch<0 || pitch>127)continue;
            auto& target=held->targets[held->count++];target={z.trackId,std::uint8_t(pitch),std::uint8_t(z.outputChannel?z.outputChannel:channel)};
            send(target,kind,pitch,velocity);live_->activity[i].fetch_add(1);
        }
        return;
    }
    if(kind==0xa0)
    {
        if(held!=live_->held.end())for(unsigned i=0;i<held->count;++i)send(held->targets[i],kind,held->targets[i].pitch,message.second);
        return;
    }
    // Controllers go to all current targets AND original held targets. Sustain
    // release remains routable after an input filter/range/enable change.
    std::array<LiveRuntime::Target,512> targets{};std::size_t count=0;
    auto add=[&](LiveRuntime::Target t){if(count<targets.size() && std::none_of(targets.begin(),targets.begin()+count,[&](const auto& x){return x.track==t.track && x.channel==t.channel;}))targets[count++]=t;};
    for(const auto& z:graph_->keyboard.zones)if(z.enabled && (!z.inputChannel || z.inputChannel==channel))add({z.trackId,0,std::uint8_t(z.outputChannel?z.outputChannel:channel)});
    for(const auto& h:live_->held)if(h.active && h.source==message.source && h.channel==channel)for(unsigned i=0;i<h.count;++i)add(h.targets[i]);
    for(const auto& r:live_->controllerRoutes)if(r.active && r.source==message.source && r.inputChannel==channel)add(r.target);
    for(std::size_t i=0;i<count;++i)send(targets[i],kind,message.first,message.second);
    if(kind==0xb0 && (message.first==120 || message.first==123))
    {for(auto& h:live_->held)if(h.source==message.source && h.channel==channel)h.active=false;for(auto& key:live_->keys)key.store(false);}
}
void AudioEngine::renderStoppedVoices() noexcept
{
    for(std::size_t i=0;i<voiceExtent_;++i)if(auto& voice=voices_[i];voice.active)
    {const auto value=renderVoice(voice);routeMixerSample(voice.trackId,voice.track,value*voice.midiLeft,value*voice.midiRight,voice.left,voice.right);}
    for(const auto& track:graph_->tracks)if(track.instrument)
    {const auto out=track.instrument->render();routeMixerSample(track.id,static_cast<std::size_t>(&track-graph_->tracks.data()),out[0],out[1],track.left,track.right);}
}
}

