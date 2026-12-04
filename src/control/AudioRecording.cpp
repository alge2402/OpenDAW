#include <opendaw/control/CommandService.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <cmath>

namespace opendaw::control
{
AudioRecordingStatus CommandService::audioRecordingStatus() const
{
    if(remoteView_ && remoteAudioRecording_)return *remoteAudioRecording_;
    auto s=audioRecording_;s.capture=engine_.audioRecorder().status();s.peaks=engine_.audioInputPeaks();s.busy=audioBusy_;
    const auto t=engine_.telemetry();const auto& tracks=history_.current()->tracks;
    const bool valid=std::any_of(tracks.begin(),tracks.end(),[&](const auto& track){return track.id==s.armedTrack && track.kind==model::TrackKind::audio;});
    const bool imports=std::any_of(imports_.begin(),imports_.end(),[](const auto& i){return i && i->phase==ImportPhase::queued;});
    s.ready=valid && !s.busy && !imports && !midiCapture_ && !instrumentPresetBusy() && !samplerPresetLoading() && !writeCapture_
        && t.prepared && t.fault==engine::RenderFault::none && t.activeRevision==revision_ && s.first+s.channels<=engine_.audioInputCount()
        && engine_.sessionStatus().mode==engine::PlaybackMode::arranger;
    return s;
}
Result CommandService::configureAudioRecording(model::ObjectId track,unsigned first,unsigned channels,bool monitor)
{
    if(midiCapture_ || (audioBusy_ && (track!=audioRecording_.targetTrack || first!=audioRecording_.first || channels!=audioRecording_.channels)))return {Error::busy};
    if(first>127 || channels<1 || channels>2 || first+channels>128)return {Error::invalidLength};
    if(track && std::none_of(history_.current()->tracks.begin(),history_.current()->tracks.end(),[&](const auto& t){return t.id==track && t.kind==model::TrackKind::audio;}))return {Error::audioTrackRequired};
    audioRecording_.targetTrack=track;audioRecording_.first=first;audioRecording_.channels=channels;audioRecording_.monitor=monitor;
    if(audioRecording_.armedTrack && audioRecording_.armedTrack!=track)audioRecording_.armedTrack=0;
    engine_.setAudioInputRoute(track,first,channels,monitor);return {};
}
Result CommandService::startAudioRecording()
{
    if(!audioRecordingStatus().ready)return {Error::engineUnavailable};
    if(model::clipCount(*history_.current())>=model::maxClips || model::audioClipCount(*history_.current())>=model::maxAudioClips)return {Error::limitExceeded};
    if(engine_.telemetry().positionTicks>=model::maxTimelineTicks-1)return {Error::invalidPosition};
    auto mediaDirectory=filePath_.stem();mediaDirectory+=" Media";
    auto directory=filePath_.empty()?(recordingDirectory_.empty()?std::filesystem::current_path()/"out"/"recordings":recordingDirectory_)
        :filePath_.parent_path()/mediaDirectory/"Recordings";
    const auto path=std::filesystem::absolute(directory/("Audio-"+diagnostics::newOperationId()+".wav")).lexically_normal();
    if(!engine_.audioRecorder().start(path,engine_.telemetry().sampleRate,audioRecording_.first,audioRecording_.channels))return {Error::busy};
    audioRecording_.file=path;audioRecording_.result={};audioRecording_.clipId=0;audioRecording_.message="WAV wird vorbereitet...";
    engine_.suspendLoopForCapture(true);audioBusy_=true;audioStopping_=audioActivated_=false;audioImport_=0;return {};
}
void CommandService::stopAudioRecording()
{
    if(!audioBusy_)return;
    audioStopping_=true;engine_.audioRecorder().stop();engine_.setPlaying(false);
    audioRecording_.message="WAV wird abgeschlossen...";
}
bool CommandService::pollAudioRecording()
{
    if(!audioBusy_)return false;
    const auto status=engine_.audioRecorder().status();
    if(status.phase==engine::RecordingPhase::ready && !audioActivated_ && !audioStopping_)
    {
        const auto t=engine_.telemetry();
        if(!t.prepared || t.fault!=engine::RenderFault::none || audioRecording_.first+audioRecording_.channels>engine_.audioInputCount())
        {engine_.audioRecorder().stop(engine::RecordingError::inputLost);audioStopping_=true;}
        else{if(!synchronizedCapture_)engine_.setPlaying(true);audioActivated_=engine_.audioRecorder().activate();audioRecording_.message="Audioaufnahme läuft";}
    }
    if(status.phase!=engine::RecordingPhase::complete)
    {
        if(status.error!=engine::RecordingError::none){engine_.setPlaying(false);audioStopping_=true;audioRecording_.message=engine::recordingErrorMessage(status.error);}
        return false;
    }
    engine_.setPlaying(false);engine_.suspendLoopForCapture(false);synchronizedCapture_=false;engine_.captureNotBefore(0);
    if(!audioImport_)
    {
        const auto error=status.error;
        if(error!=engine::RecordingError::none){audioRecording_.message=engine::recordingErrorMessage(error);audioRecording_.result={Error::ioFailure};}
        if(!status.writtenFrames || error==engine::RecordingError::finalize)
        {audioBusy_=false;if(error==engine::RecordingError::none)audioRecording_.message="Keine Eingangssamples aufgenommen.";return true;}
        // Decode and build peaks on the existing media worker. Keep edits/saves
        // fenced until the ordinary clip transaction has committed.
        audioCommit_=true;
        const auto r=execute(ImportWav{audioRecording_.armedTrack,audioRecording_.file,model::fromTicks(static_cast<model::Tick>(std::llround(status.startTick)),history_.current()->timeSignature)});
        audioCommit_=false;
        if(!r.ok()){audioBusy_=false;audioRecording_.result=r;audioRecording_.message="WAV erhalten; Clipimport fehlgeschlagen: "+std::string(errorMessage(r.error));return true;}
        audioImport_=r.id;if(error==engine::RecordingError::none)audioRecording_.message="Wellenform wird erstellt...";
    }
    const auto imported=importStatus(audioImport_);
    if(!imported || imported->phase==ImportPhase::queued)return false;
    audioBusy_=false;
    if(imported->phase==ImportPhase::complete)
    {audioRecording_.clipId=imported->result.id;if(status.error==engine::RecordingError::none)audioRecording_.message="Aufnahme als Audioclip eingefügt.";}
    else{audioRecording_.result=imported->result;audioRecording_.message="WAV erhalten; "+imported->message;}
    return true;
}
}
