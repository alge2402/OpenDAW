#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/AudioExportPanel.h>
#include <opendaw/control/ProjectFile.h>
#include <fstream>
#include <iostream>
namespace opendaw::ui
{
namespace
{
class ExportHeartbeat final:private juce::Timer
{
public:
    ExportHeartbeat(){startTimer(10);}
    int pulses{},maxAt{};double maximumMs{};
private:
    std::chrono::steady_clock::time_point previous_=std::chrono::steady_clock::now();
    void timerCallback() override{const auto now=std::chrono::steady_clock::now();const auto elapsed=std::chrono::duration<double,std::milli>(now-previous_).count();if(elapsed>maximumMs){maximumMs=elapsed;maxAt=pulses;}previous_=now;++pulses;}
};
}
bool MainComponent::runLoopFollowSmokeTest(engine::AudioEngine& engine,const std::string& mode,const std::filesystem::path& dir)
{
    try
    {
        auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        auto send=[&](const control::Command& c){const auto r=dispatch(c);check(r.ok(),control::errorMessage(r.error));return r.id;};
        std::filesystem::create_directories(dir);setSize(1280,1000);
        model::ObjectId clip{};
        for(auto name:{"Piano","Bass","Drums"}){const auto track=send(control::AddTrack{model::TrackKind::midi,name});const auto id=send(control::AddMidiClip{track,{1,1,0},96000,name});if(!clip)clip=id;send(control::CreateNotes{id,{{60,0,1920,100,1},{64,48000,1920,100,1}}});}
        send(control::SetTempoMap{{{0,500000},{48000,750000}}});send(control::SetMeterMap{{{0,{4,4}},{48000,{3,4}}}});send(control::AddMarker{60000,"Seek map"});
        arranger_.selectClip(clip);refresh();
        if(mode=="arranger"){check(arranger_.runFollowSmokeTest(),"Arranger real transforms/follow/zoom/drag");return true;}
        openPiano(clip);check(pianoRoll_.runFollowSmokeTest(),"Piano real transforms/follow/zoom/drag");if(mode=="piano")return true;
        check(mode=="export","Known GUI case");showArranger();send(control::SetLoopRegion{960,2880});send(control::SetLoopEnabled{true});
        check(engine.prepare(48000) && engine.waitForGraph(commands_.snapshot().revision),"Prepare graph");engine.render(nullptr,nullptr,0);
        AudioExportPanel panel(commands_);check(panel.getWidth()==690,"Actual export panel constructed");
        const auto path=dir/"gui-master.wav";std::filesystem::remove(path);engine::AudioExportOptions options;options.path=path;options.region=true;options.encoding=engine::WaveEncoding::float32;options.realtimePacing=true;
        // Flush the workspace construction/zoom test paints before measuring an export action.
        // Keep the same 200ms heartbeat ceiling throughout the actual asynchronous job.
        juce::MessageManager::getInstance()->runDispatchLoopUntil(250);
        const auto started=commands_.startAudioExport(options);check(started.ok(),"Async GUI export start");ExportHeartbeat beat;
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(commands_.audioExportStatus().running && std::chrono::steady_clock::now()<end)juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
        const auto status=commands_.audioExportStatus();check(status.done && status.result.ok && status.result.frames==48000,"Real GUI export exact selected second");
        std::cout<<"export_gui_pulses="<<beat.pulses<<" max_heartbeat_ms="<<beat.maximumMs<<" max_at_pulse="<<beat.maxAt<<std::endl;check(beat.pulses>=20 && beat.maximumMs<200,"GUI heartbeat while exporting");
        const auto wave=engine::readWaveFile(path);check(wave.ok() && wave.audio->frames==48000 && wave.audio->bits==32,"Reopen exported WAV metadata");
        const auto audio=send(control::AddTrack{model::TrackKind::audio,"Export reimport"});send(control::AttachAudioClip{audio,{0,"Export reimport",{1,1,0},0,wave.audio->sampleRate,wave.audio->channels,wave.audio->frames,std::string(reinterpret_cast<const char*>(path.u8string().c_str()))}});
        check(commands_.audioClips(audio).items.size()==1,"Reimport into real arranger");commands_.shutdownAudioExport();return true;
    }
    catch(const std::exception& e){std::cerr<<"Loop/follow GUI: "<<e.what()<<'\n';return false;}
}
}
