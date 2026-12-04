#include <opendaw/control/CommandService.h>
#include <algorithm>
#include <cmath>
#include <tuple>
#include <limits>

namespace opendaw::control
{
Result CommandService::prepareSynchronizedRecord(model::Tick start,std::uint64_t at)
{
    if(start<0 || start>=model::maxTimelineTicks || at<=engine::AudioEngine::transportMicroseconds())return {Error::invalidPosition};
    synchronizedCapture_=true;synchronizedCaptureTick_=start;synchronizedCaptureUs_=at;engine_.captureNotBefore(at);
    const auto result=audioRecording_.armedTrack?startAudioRecording():startMidiRecording();
    if(!result.ok()){synchronizedCapture_=false;engine_.captureNotBefore(0);}return result;
}
void CommandService::setMidiInputRoute(model::ObjectId track,bool available)
{
    if(midiCapture_ && (track!=midiRoute_ || (midiRecording_.source==1 && !available)))
        (void)finishMidiRecording(true);
    if((track!=midiRoute_ && !history_.current()->keyboard.enabled) || (hardwareMidiAvailable_ && !available))engine_.panicLiveMidi();
    midiRoute_=track;hardwareMidiAvailable_=available;
}
void CommandService::midiInputLost()
{
    if(midiCapture_)(void)finishMidiRecording(true);
    hardwareMidiAvailable_=false;(void)engine_.requestArranger({engine::ArrangerOperation::deviceLost,engine_.arrangerStatus().recording?1:0});engine_.panicLiveMidi();
}
MidiRecordingStatus CommandService::midiRecordingStatus() const noexcept
{
    if(remoteView_ && remoteMidiRecording_)return *remoteMidiRecording_;
    auto status=midiRecording_;const auto telemetry=engine_.telemetry();
    const auto& tracks=history_.current()->tracks;
    const auto track=std::find_if(tracks.begin(),tracks.end(),[&](const auto& t){return t.id==status.armedTrack && t.kind==model::TrackKind::midi;});
    const auto& keyboard=history_.current()->keyboard;
    const bool performanceTarget=!keyboard.enabled || std::any_of(keyboard.zones.begin(),keyboard.zones.end(),[&](const auto& z){return z.enabled && z.trackId==status.armedTrack;});
    status.ready=performanceTarget && track!=tracks.end() && (midiRoute_==status.armedTrack || keyboard.enabled) && (status.source==0 || hardwareMidiAvailable_)
        && telemetry.prepared && telemetry.fault==engine::RenderFault::none && telemetry.activeRevision==revision_
        && engine_.sessionStatus().mode==engine::PlaybackMode::arranger;
    status.recording=bool(midiCapture_);return status;
}
Result CommandService::startMidiRecording()
{
    if(midiCapture_)return {Error::busy};
    if(!midiRecordingStatus().ready)return {Error::engineUnavailable};
    const auto& project=*history_.current();
    if(model::clipCount(project)>=model::maxClips || model::midiEventCount(project)+16>=model::maxSongMidiEvents
        || nextId_>std::numeric_limits<model::ObjectId>::max()-model::maxNotesPerClip-model::maxMidiEventsPerClip-1)return {Error::limitExceeded};
    auto capture=std::make_unique<MidiCapture>();
    capture->noteLimit=std::min(model::maxNotesPerClip,model::maxSongNotes-model::noteCount(project));
    capture->eventLimit=std::min(model::maxMidiEventsPerClip,model::maxSongMidiEvents-model::midiEventCount(project));
    capture->track=midiRecording_.armedTrack;
    capture->start=synchronizedCapture_?synchronizedCaptureTick_:static_cast<model::Tick>(std::llround(engine_.telemetry().positionTicks));capture->last=capture->start;
    if(capture->start>=model::maxTimelineTicks)return {Error::invalidPosition};
    capture->pending.fill(-1);capture->clip.name="MIDI Recording";
    capture->clip.position=model::fromTicks(capture->start,history_.current()->timeSignature);
    capture->clip.notes.reserve(model::maxNotesPerClip);capture->clip.events.reserve(model::maxMidiEventsPerClip);
    if(!engine_.beginMidiCapture(capture->track,midiRecording_.source))return {Error::engineUnavailable};
    midiCapture_=std::move(capture);midiRecording_.clipId=0;midiRecording_.interrupted=false;
    midiRecording_.notes=midiRecording_.events=midiRecording_.lateEvents=0;midiRecording_.result={};
    engine_.suspendLoopForCapture(true);if(!synchronizedCapture_)engine_.setPlaying(true);return {};
}
model::Tick CommandService::captureTick(const engine::MidiInputRecord& record) const noexcept
{
    const auto& p=*history_.current();
    const auto tick=model::secondsToTick(p,model::tickToSeconds(p,record.tick)+record.elapsedSeconds);
    return static_cast<model::Tick>(std::llround(std::clamp(tick,0.0,double(model::maxTimelineTicks-1))));
}
void CommandService::drainMidiRecording()
{
    if(!midiCapture_)return;
    auto& c=*midiCapture_;std::array<engine::MidiInputRecord,256> records;
    std::size_t n=0,budget=8192;
    while(budget && (n=engine_.drainMidiCapture(std::span(records).first(std::min(budget,records.size())))))
    {
        budget-=n;
        for(std::size_t i=0;i<n;++i)
        {
            const auto& r=records[i];auto tick=captureTick(r);
            if(tick<c.last){++midiRecording_.lateEvents;tick=c.last;}
            c.last=tick;const auto local=tick-c.start;const auto kind=r.status&0xf0;const auto channel=(r.status&15)+1;
            auto& pending=c.pending[(channel-1)*128+r.first];const auto order=++c.order;
            if(kind==0x80 || kind==0x90)
            {
                const bool on=kind==0x90 && r.second!=0;
                if(pending>=0)
                {
                    auto& note=c.clip.notes[static_cast<std::size_t>(pending)];
                    note.lengthTicks=std::max(model::Tick{1},local-note.startTick);note.offOrder=order;
                    note.releaseVelocity=on?0:r.second;note.zeroVelocityOff=!on && kind==0x90;pending=-1;
                }
                if(on)
                {
                    if(c.clip.notes.size()>=c.noteLimit){midiRecording_.result={Error::limitExceeded};continue;}
                    model::MidiNote note;note.pitch=r.first;note.startTick=local;note.velocity=r.second;note.channel=channel;note.onOrder=order;
                    pending=static_cast<int>(c.clip.notes.size());c.clip.notes.push_back(note);
                }
                continue;
            }
            if(c.clip.events.size()>=c.eventLimit-16){midiRecording_.result={Error::limitExceeded};continue;}
            model::MidiEvent event;event.tick=local;event.channel=channel;event.number=r.first;event.value=r.second;event.order=order;
            using K=model::MidiEventKind;
            switch(kind)
            {
                case 0xa0:event.kind=K::polyPressure;break;
                case 0xb0:event.kind=K::cc;if(r.first==64)c.sustain[channel-1]=r.second>=64;
                    if(r.first==121)c.sustain[channel-1]=false;
                    if(r.first==120 || r.first==123)for(int key=0;key<128;++key){auto& index=c.pending[(channel-1)*128+key];if(index>=0){auto& note=c.clip.notes[index];note.lengthTicks=std::max(model::Tick{1},local-note.startTick);note.offOrder=order;index=-1;}}break;
                case 0xc0:event.kind=K::programChange;event.number=0;event.value=r.first;break;
                case 0xd0:event.kind=K::channelPressure;event.number=0;event.value=r.first;break;
                case 0xe0:event.kind=K::pitchBend;event.number=0;event.value=r.first+(r.second<<7);break;
                default:continue;
            }
            c.clip.events.push_back(event);
        }
    }
    midiRecording_.notes=c.clip.notes.size();midiRecording_.events=c.clip.events.size();
}
Result CommandService::finishMidiRecording(bool interrupted)
{
    if(!midiCapture_)return {};
    engine_.endMidiCapture();
    synchronizedCapture_=false;engine_.captureNotBefore(0);
    try
    {
    drainMidiRecording();
    engine_.setPlaying(false);engine_.suspendLoopForCapture(false);engine_.panicLiveMidi();
    auto& c=*midiCapture_;
    const auto stop=std::min(model::maxTimelineTicks-1,std::max({c.start,c.last,static_cast<model::Tick>(std::llround(engine_.telemetry().positionTicks))}));
    for(const auto index:c.pending)if(index>=0){auto& note=c.clip.notes[index];note.lengthTicks=std::max(model::Tick{1},stop-c.start-note.startTick);note.offOrder=++c.order;}
    c.pending.fill(-1);
    for(int channel=1;channel<=16;++channel)if(c.sustain[channel-1]){model::MidiEvent e;e.kind=model::MidiEventKind::cc;e.channel=channel;e.number=64;e.tick=stop-c.start;e.order=++c.order;c.clip.events.push_back(e);c.sustain[channel-1]=false;}
    c.clip.lengthTicks=stop-c.start+1;
    for(const auto& note:c.clip.notes)c.clip.lengthTicks=std::max(c.clip.lengthTicks,note.startTick+note.lengthTicks);
    c.clip.endOfTrackTick=c.clip.lengthTicks;
    midiRecording_.interrupted=interrupted || engine_.midiCaptureFailed() || !midiRecording_.result.ok();
    if(engine_.midiCaptureFailed())midiRecording_.result={Error::busy};
    // Keep completed data available if allocation/commit fails; Stop can be retried.
    if(c.clip.notes.empty() && c.clip.events.empty()){midiCapture_.reset();return {};}
    auto candidate=std::make_shared<model::ProjectState>(*history_.current());candidate->nextId=nextId_;
    const auto track=std::find_if(candidate->tracks.begin(),candidate->tracks.end(),[&](const auto& t){return t.id==c.track;});
    if(track==candidate->tracks.end())return {Error::trackNotFound};
    auto clip=c.clip;clip.id=candidate->nextId++;
    for(auto& note:clip.notes)note.id=candidate->nextId++;
    for(auto& e:clip.events)e.id=candidate->nextId++;
    std::sort(clip.notes.begin(),clip.notes.end(),[](const auto& a,const auto& b){return std::tie(a.startTick,a.pitch,a.id)<std::tie(b.startTick,b.pitch,b.id);});
    std::sort(clip.events.begin(),clip.events.end(),[](const auto& a,const auto& b){return std::tie(a.tick,a.order,a.id)<std::tie(b.tick,b.order,b.id);});
    const auto id=clip.id;track->clips.push_back(std::move(clip));
    if(!model::validProject(*candidate))return {Error::limitExceeded};
    history_.commit(candidate);nextId_=candidate->nextId;++revision_;
    midiRecording_.clipId=id;midiCapture_.reset();(void)engine_.submitProject(history_.current(),revision_);
    return {Error::none,id};
    }
    catch(const std::bad_alloc&){midiRecording_.result={Error::allocationFailure};}
    catch(...){midiRecording_.result={Error::internalFailure};}
    engine_.setPlaying(false);engine_.suspendLoopForCapture(false);engine_.panicLiveMidi();
    midiRecording_.interrupted=true;return midiRecording_.result;
}
bool CommandService::pollMidiRecording()
{
    if(!midiCapture_)return false;
    try{drainMidiRecording();}
    catch(const std::bad_alloc&){midiRecording_.result={Error::allocationFailure};}
    catch(...){midiRecording_.result={Error::internalFailure};}
    const auto telemetry=engine_.telemetry();
    const bool waitingForStart=synchronizedCapture_ && engine::AudioEngine::transportMicroseconds()<synchronizedCaptureUs_+100000;
    if(engine_.midiCaptureFailed() || !telemetry.prepared || (!telemetry.playing && !waitingForStart) || telemetry.fault!=engine::RenderFault::none || !midiRecording_.result.ok())
    {const auto result=finishMidiRecording(true);if(!result.ok())midiRecording_.result=result;return true;}
    return false;
}
}
