#include "ArrangerAudioUITests.h"
#include "SamplerFixtures.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/model/Diagnostics.h>
#include <atomic>
#include <thread>
#include <iostream>
namespace
{
using namespace opendaw;using samplerqa::check;
template<class T>T* find(juce::Component& c)
{if(auto* p=dynamic_cast<T*>(&c))return p;for(auto* child:c.getChildren())if(auto* p=find<T>(*child))return p;return nullptr;}
class Session final:public ArrangerAudioTest,private juce::Timer
{
public:
    Session(const juce::StringArray& args,std::function<void(bool)> done):done_(std::move(done))
    {
        check(args.size()>=4,"arranger UI arguments");mode_=args[1].unquoted().toStdString();oggMode_=mode_.starts_with("ogg_");mp3Mode_=oggMode_ || mode_.starts_with("mp3_");if(mp3Mode_)mode_=mode_.substr(4);if(mp3Mode_){check(args.size()>=5,"MP3 GUI source argument");mp3Source_=std::filesystem::u8path(args[4].unquoted().toStdString());}dir_=std::filesystem::u8path(args[2].unquoted().toStdString());std::filesystem::create_directories(dir_);
        audio_=std::make_unique<engine::AudioEngine>(engine::StreamingConfig{8*1024*1024,mode_=="heartbeat"?0u:8*1024*1024});audio_->prepare(48000);
        api_=std::make_unique<control::CommandService>(*audio_,dir_/"plugins",dir_/"presets");
        // Match the application's supported window height (MainWindow min 800):
        // keep both test lanes visible below the input controls and mixer.
        main_=std::make_unique<ui::MainComponent>(*api_,dir_/"workspace");main_->setSize(1200,820);
        window_=std::make_unique<juce::DocumentWindow>("OpenDAW Arranger Audio QA",juce::Colours::black,juce::DocumentWindow::closeButton);
        window_->setContentNonOwned(main_.get(),true);window_->centreWithSize(1200,820);window_->setVisible(true);
        arranger_=find<ui::ArrangerView>(*main_);check(arranger_!=nullptr,"arranger exists");
        source_=mp3Mode_?mp3Source_:dir_/"source.wav";
        fixture_=std::jthread([this](std::stop_token)
        {
            try
            {
                if(mp3Mode_){check(std::filesystem::is_regular_file(source_),"MP3 GUI reference exists");}
                else if(mode_=="heartbeat")
                {
                    std::ofstream file(source_,std::ios::binary|std::ios::trunc);auto put=[&](std::uint64_t v,int bytes){for(int i=0;i<bytes;++i)file.put(static_cast<char>(v>>(i*8)));};
                    constexpr auto bytes=160ull*1024*1024;file.write("RIFF",4);put(36+bytes,4);file.write("WAVEfmt ",8);put(16,4);put(3,2);put(2,2);put(48000,4);put(384000,4);put(8,2);put(32,2);file.write("data",4);put(bytes,4);file.seekp(44+bytes-1);file.put(0);check(bool(file),"large UI fixture");
                }
                else samplerqa::wave(source_,*samplerqa::tone(48000,2,144000));
                fixtureReady_.store(true);
            }catch(...){fixtureFailed_.store(true);}
        });
        render_=std::jthread([this](std::stop_token stop)
        {std::array<float,256> l{},r{};while(!stop.stop_requested()){audio_->render(l.data(),r.data(),256);for(const auto value:l)if(std::abs(value)>.0001f)audible_.store(true);std::this_thread::sleep_for(std::chrono::milliseconds(5));}});
        started_=last_=juce::Time::getMillisecondCounterHiRes();startTimer(10);
    }
    ~Session() override
    {stopTimer();fixture_.request_stop();if(fixture_.joinable())fixture_.join();render_.request_stop();if(render_.joinable())render_.join();if(window_)window_->clearContentComponent();window_.reset();main_.reset();api_.reset();audio_->shutdown();}
private:
    void finish(bool ok,const std::string& reason={})
    {stopTimer();std::cout<<(oggMode_?"OGG_GUI case=":mp3Mode_?"MP3_GUI case=":"ARRANGER_GUI case=")<<mode_<<" heartbeat_max_ms="<<maxGap_<<" callbacks="<<beats_<<" audible="<<audible_.load()<<" error="<<reason<<std::endl;done_(ok);}
    void timerCallback() override
    {
        if(inCallback_)return;
        const juce::ScopedValueSetter<bool> callbackGuard(inCallback_,true);
        try
        {
            const auto now=juce::Time::getMillisecondCounterHiRes();maxGap_=std::max(maxGap_,now-last_);last_=now;++beats_;
            check(now-started_<30000,"arranger UI timeout");check(!fixtureFailed_.load(),"UI fixture failed");
            if(!fixtureReady_.load())return;
            api_->pollImports();
            if(phase_==0)
            {
                track_=api_->execute(control::AddTrack{model::TrackKind::audio,"Dropped audio"}).id;
                api_->execute(control::AddTrack{model::TrackKind::midi,"MIDI drop guard"});arranger_->refresh();
                const auto sourceText=source_.u8string();files_.add(juce::String::fromUTF8(reinterpret_cast<const char*>(sourceText.c_str())));
                check(arranger_->isInterestedInFileDrag(files_),"Explorer audio format accepted");
                if(mode_=="drop")files_.add(files_[0]);
                const auto lane=arranger_->trackLaneBounds(0);
                check(!lane.isEmpty(),"audio lane visible for actual drop");
                arranger_->filesDropped(files_,lane.getX()+56,lane.getCentreY());phase_=1;return;
            }
            const auto clips=api_->audioClips(track_).items;
            if(phase_==1)
            {
                if(clips.size()!=static_cast<std::size_t>(mode_=="drop"?2:1))return;
                if(api_->audioBuildStatus()->building || api_->audioBuildStatus()->revision!=api_->snapshot().revision)return;
                arranger_->refresh(); // This harness also polls imports ahead of MainComponent.
                check(*model::toTicks(clips[0].position,{4,4})==1920,"drop x maps to snapped song tick");
                if(mode_=="drop")check(*model::toTicks(clips[1].position,{4,4})==1920+clips[0].lengthTicks,"multiple files placed consecutively");
                const auto midiLane=arranger_->trackLaneBounds(1);
                check(!midiLane.isEmpty(),"MIDI lane visible for drop guard");
                arranger_->filesDropped(files_,midiLane.getX()+56,midiLane.getCentreY());check(api_->audioClips(track_).items.size()==clips.size(),"MIDI lane rejects audio drop");
                if(mp3Mode_){arranger_->selectClip(clips[0].id);check(arranger_->selectedAudioDescription().contains(oggMode_?"OGG Vorbis":"MP3"),"visible compressed audio metadata");}
                if(mode_=="gestures")check(arranger_->runAudioEditingSmokeTest(clips[0].id),"audio move/copy/trim gesture path");
                if(mode_=="lifetime")
                {arranger_->chooseAudioImport(track_,0);window_->clearContentComponent();main_.reset();arranger_=nullptr;phase_=3;return;}
                if(mode_=="heartbeat"){check(api_->execute(control::Seek{1920}).ok() && api_->execute(control::Play{}).ok(),"GUI streaming playback started");}
                phase_=2;settled_=now;return;
            }
            if(phase_==3){finish(true);return;}
            if(phase_==2 && now-settled_>400)
            {
                check(maxGap_<500,"message thread heartbeat gap >=500 ms");
                if(mode_=="heartbeat")
                {check(audio_->telemetry().playing && audio_->telemetry().positionTicks>1920,"GUI transport advances during import playback");if(mp3Mode_)check(audible_.load(),"packaged MP3 produces nonzero rendered audio");}
                if(arranger_)
                {
                    auto file=juce::File(juce::String(dir_.wstring().c_str())).getChildFile("arranger.png").createOutputStream();juce::PNGImageFormat png;
                    check(file && file->setPosition(0) && file->truncate().wasOk() && png.writeImageToStream(main_->createComponentSnapshot(main_->getLocalBounds()),*file),"arranger waveform screenshot");
                }
                check(engine::samplerIoThreadViolations()==0 && diagnostics::realtimeViolations()==0,"UI import does not perform RT file I/O");finish(true);
            }
        }catch(const std::exception& e){finish(false,e.what());}
    }
    bool inCallback_{};std::function<void(bool)> done_;std::string mode_;std::filesystem::path dir_,source_,mp3Source_;bool mp3Mode_{},oggMode_{};
    std::unique_ptr<engine::AudioEngine> audio_;std::unique_ptr<control::CommandService> api_;
    std::unique_ptr<ui::MainComponent> main_;std::unique_ptr<juce::DocumentWindow> window_;ui::ArrangerView* arranger_{};
    std::jthread fixture_,render_;std::atomic<bool> fixtureReady_{},fixtureFailed_{},audible_{};
    juce::StringArray files_;model::ObjectId track_{};int phase_{},beats_{};double started_{},last_{},maxGap_{},settled_{};
};
}
std::unique_ptr<ArrangerAudioTest> startArrangerAudioTest(const juce::StringArray& args,std::function<void(bool)> done)
{return std::make_unique<Session>(args,std::move(done));}
