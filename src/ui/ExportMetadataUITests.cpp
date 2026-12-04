#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/AudioExportPanel.h>
#include <opendaw/ui/SongMetadataPanel.h>
#include <iostream>
namespace opendaw::ui
{
namespace
{
class MetadataHeartbeat final:private juce::Timer
{
public:
    MetadataHeartbeat(){startTimer(10);}
    int pulses{};double maximumMs{};
private:
    std::chrono::steady_clock::time_point previous_=std::chrono::steady_clock::now();
    void timerCallback() override{const auto now=std::chrono::steady_clock::now();maximumMs=std::max(maximumMs,std::chrono::duration<double,std::milli>(now-previous_).count());previous_=now;++pulses;}
};
}
bool MainComponent::runExportMetadataSmokeTest(engine::AudioEngine& engine,const std::string& mode,const std::filesystem::path& dir)
{
    try
    {
        auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
        std::filesystem::create_directories(dir);setSize(1280,1000);
        SongMetadataPanel metadata(commands_);metadata.addToDesktop(0);metadata.setVisible(true);
        check(metadata.runSmokeTest(std::filesystem::u8path(OPENDAW_TEST_FIXTURES)/"metadata-cover.png"),"Actual metadata editors, cover worker, preview and one undo step");
        (void)commands_.execute(control::Undo{});check(model::emptySongMetadata(commands_.songMetadata()),"Metadata GUI undo");(void)commands_.execute(control::Redo{});
        metadata.setVisible(false);if(mode=="metadata")return true;
        AudioExportPanel panel(commands_);panel.addToDesktop(0);panel.setVisible(true);check(panel.getWidth()==690,"Actual extended export panel");
        for(auto name:{"Piano","Bass","Drums"}){const auto t=commands_.execute(control::AddTrack{model::TrackKind::midi,name});check(t.ok(),"Track");const auto c=commands_.execute(control::AddMidiClip{t.id,{1,1,0},3840,name});check(c.ok(),"Clip");check(commands_.execute(control::CreateNotes{c.id,{{60,0,960,100,1}}}).ok(),"Notes");}
        check(engine.prepare(48000) && engine.waitForGraph(commands_.snapshot().revision),"Prepare");engine.render(nullptr,nullptr,0);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(250);
        for(auto format:{engine::AudioExportFormat::flac,engine::AudioExportFormat::mp3})
        {
            engine::AudioExportOptions options;options.format=format;options.path=dir/(juce::Uuid().toString().toStdString()+engine::exportExtension(format));options.realtimePacing=true;options.stems=mode=="stems";if(options.stems)options.path.replace_extension();
            check(commands_.startAudioExport(options).ok(),"GUI async format start");MetadataHeartbeat beat;
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
            while(commands_.audioExportStatus().running && std::chrono::steady_clock::now()<deadline)juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
            const auto status=commands_.audioExportStatus();check(status.done && status.result.ok && status.result.frames==96000,"GUI actual encoded job completes");
            std::cout<<"metadata_export_gui pulses="<<beat.pulses<<" maximum_ms="<<beat.maximumMs<<std::endl;
            check(beat.pulses>=20 && beat.maximumMs<200,"GUI heartbeat below 200ms while encoding");commands_.shutdownAudioExport();
        }
        return true;
    }
    catch(const std::exception& e){std::cerr<<"Export metadata GUI: "<<e.what()<<std::endl;return false;}
}
}
