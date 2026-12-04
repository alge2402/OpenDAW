#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include "WaveFixtures.h"
#include <iostream>
#include <thread>

using namespace opendaw;
using namespace opendaw::control;
using namespace opendaw::model;
namespace
{
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
ImportStatus wait(CommandService& api,std::uint64_t job)
{
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    do
    {
        api.pollImports();const auto status=api.importStatus(job);check(status.has_value(),"Import status exists");
        if(status->phase!=ImportPhase::queued)return *status;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }while(std::chrono::steady_clock::now()<deadline);
    throw std::runtime_error("Import timed out");
}
struct FakeDevice final : engine::DeviceController
{
    bool accept=true;int calls{};engine::DeviceAction action{};engine::DeviceConfig config;
    bool request(engine::DeviceAction a,const engine::DeviceConfig& c) override{++calls;action=a;config=c;return accept;}
    std::shared_ptr<const engine::DeviceState> state() const override{return std::make_shared<engine::DeviceState>();}
};
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==2,"Fixture directory required");const auto dir=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(dir);
        const auto wav=dir/std::filesystem::u8path(u8"Audio-ä.wav");fixtures::wave(wav,48000,1,std::vector<float>(4800,0.25f));
        engine::AudioEngine engine;CommandService api(engine);
        const auto track=api.execute(AddTrack{TrackKind::audio,"Audio"}).id;
        const auto other=api.execute(AddTrack{TrackKind::audio,"Other"}).id;
        const auto midi=api.execute(AddTrack{TrackKind::midi,"MIDI"}).id;
        check(api.execute(ImportWav{midi,wav,{1,1,0}}).error==Error::audioTrackRequired,"Reject import on MIDI");
        check(api.execute(ImportWav{999,wav,{1,1,0}}).error==Error::trackNotFound,"Reject missing track");
        const auto revision=api.snapshot().revision;
        auto request=api.execute(ImportWav{track,wav,{2,1,0}});check(request.ok(),"Queue import");
        check(api.snapshot().revision==revision,"Import submission does not mutate song");
        auto status=wait(api,request.id);check(status.phase==ImportPhase::complete && status.result.ok(),"Async decode and command commit");
        auto clip=api.audioClips(track).items.at(0);const auto id=clip.id;
        check(clip.position==MusicalPosition{2,1,0} && clip.sourceFrames==4800 && clip.sourceChannels==1 && clip.sourceSampleRate==48000 && clip.lengthTicks==192,"Audio metadata from actual WAV");
        check(api.snapshot().revision==revision+1 && api.tracks().items[0].clipCount==1,"Exactly one import Undo transaction");
        check(api.execute(Undo{}).ok() && api.audioClips(track).items.empty(),"Undo import");
        check(api.execute(Redo{}).ok() && api.audioClips(track).items[0]==clip,"Redo exact import");
        check(api.execute(MoveAudioClip{id,midi,{1,1,0}}).error==Error::audioTrackRequired,"Audio move target validation");
        check(api.execute(MoveAudioClip{id,other,{3,1,5}}).ok() && api.audioClips(track).items.empty() && api.audioClips(other).items[0].id==id,"Audio move retains stable ID across tracks");
        check(api.execute(Undo{}).ok() && api.audioClips(track).items[0]==clip,"Undo audio move");
        check(api.execute(SetTempo{60}).ok() && api.audioClips(track).items[0].lengthTicks==96,"Natural WAV duration recalculated for new tempo");
        check(api.execute(SetTimeSignature{{7,8}}).ok() && toTicks(api.audioClips(track).items[0].position,{7,8})==3840,"Meter edit preserves audio absolute tick");
        const auto path=dir/"song-v4.opendaw";check(api.execute(SaveProject{path}).ok(),"Save audio project");
        ProjectState loaded;check(readProjectFile(path,loaded).ok() && loaded.tracks[0].audioClips[0]==api.audioClips(track).items[0],"Audio clip and path exact roundtrip");
        check(api.execute(DeleteAudioClip{id}).ok() && api.snapshot().clipCount==0,"Delete audio clip");
        check(api.execute(Undo{}).ok() && api.snapshot().clipCount==1,"Undo audio deletion");
        check(api.execute(LoadProject{path}).ok() && !api.snapshot().canUndo,"Load replaces history");
        check(api.audioClips(track,0,129).result.error==Error::invalidPage && api.audioClips(track,0,1,0).result.error==Error::staleRevision,"Bounded revision-checked audio queries");

        request=api.execute(ImportWav{track,dir/"missing.wav",{1,1,0}});status=wait(api,request.id);
        check(status.phase==ImportPhase::failed && status.result.error==Error::invalidAudioFile && api.snapshot().clipCount==1,"Failed import leaves song unchanged");
        // Eight pending jobs are a hard limit even if the worker has finished decoding.
        std::vector<std::uint64_t> jobs;
        for(int i=0;i<8;++i){auto job=api.execute(ImportWav{track,wav,{1,1,0}});check(job.ok(),"Bounded import queue accepts eight");jobs.push_back(job.id);}
        check(api.execute(ImportWav{track,wav,{1,1,0}}).error==Error::busy,"Ninth unconsumed job rejected");
        check(api.execute(LoadProject{path}).ok(),"Replace song while jobs run");
        for(const auto job:jobs)check(wait(api,job).result.error==Error::staleRevision,"Stale song generation cannot receive imported clip");
        request=api.execute(ImportWav{other,wav,{1,1,0}});check(api.execute(DeleteTrack{other}).ok(),"Delete import target while worker runs");
        check(wait(api,request.id).result.error==Error::trackNotFound,"Deleted track rejects completed import");

        check(api.execute(StartAudioEngine{}).error==Error::engineUnavailable,"Missing device service is structured error");
        FakeDevice device;api.setDeviceController(&device);
        check(api.execute(StartAudioEngine{}).ok() && device.action==engine::DeviceAction::start,"Start routed via common API");
        check(api.execute(ConfigureAudioDevice{{"WASAPI","Test",48000,256,2}}).ok() && device.config.outputStart==2,"Device settings routed via API");
        const auto count=device.calls;check(api.execute(ConfigureAudioDevice{{"","",-1,256,0}}).error==Error::invalidLength && device.calls==count,"Invalid device config never dispatched");
        device.accept=false;check(api.execute(RescanAudioDevices{}).error==Error::busy,"Device queue backpressure");device.accept=true;
        check(api.execute(Play{}).ok() && api.execute(StopAudioEngine{}).ok() && !engine.isPlaying(),"Device stop also stops transport");
        check(api.execute(Seek{12345}).ok() && api.engineTelemetry().positionTicks==12345 && api.execute(Seek{-1}).error==Error::invalidPosition,"Transport seeks and updates editor position even without an audio device");
        api.setDeviceController(nullptr);

        // Version 3 contains genuine note data and must still load unchanged.
        const auto legacy=dir/"legacy3.opendaw";
        {std::ofstream out(legacy);out<<"OPENDAW_PROJECT 3\nPPQ 960\nNAME \"Legacy\"\nTEMPO 120\nMETER 4 4\nNEXT_ID 4\nMASTER 1 0 1\nEFFECTS 0\nAUTOMATION 2\nCURVE 0 1 0\nEND_CURVE\nCURVE 1 1 0\nEND_CURVE\nEND_MASTER\nTRACKS 1\nTRACK 1 1 \"Keys\" 1\nMIXER 1 0 0 0\nCLIP 2 \"Notes\" 1 1 0 3840\nNOTES 1\nNOTE 3 69 0 960 100 16\nEND_TRACK\nEND_PROJECT\n";}
        check(api.execute(LoadProject{legacy}).ok() && api.notes(2).items[0].channel==16 && api.audioClips(1).items.empty(),"Format 3 backwards compatibility with notes");
        const auto importTrack=api.execute(AddTrack{TrackKind::audio,"Late meter"}).id;
        request=api.execute(ImportWav{importTrack,wav,{2,1,0}});
        check(api.execute(SetTimeSignature{{7,8}}).ok() && wait(api,request.id).phase==ImportPhase::complete
            && toTicks(api.audioClips(importTrack).items[0].position,{7,8})==3840,"Meter change during import preserves requested absolute tick");
        std::cout<<"Audio commands, asynchronous import, devices, format 4: passed\n";return 0;
    }
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
