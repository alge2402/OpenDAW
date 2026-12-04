#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "AutomationCurveGuiTests.h"
#include "WaveFixtures.h"
#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/engine/AudioExport.h>
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/ui/TrackAutomationView.h>
#include <opendaw/ui/MasterTrackView.h>
#include <opendaw/ui/PluginAutomationLane.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <future>
#include <iostream>

namespace
{
using namespace opendaw;using namespace model;using namespace control;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void until(F done,const char* message,int timeout=60000)
{const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeout);do{juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(done())return;}while(std::chrono::steady_clock::now()<end);throw std::runtime_error(message);}
struct Window:juce::DocumentWindow
{Window():DocumentWindow("OpenDAW 0.9.1 - Automationskurven QA",juce::Colour(0xff171a20),allButtons){setUsingNativeTitleBar(true);}void closeButtonPressed()override{setVisible(false);}};
struct Fixture
{
    std::shared_ptr<plugins::Vst3Host> host;std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService api;
    ObjectId track{},slot{};std::string gain;
    explicit Fixture(const std::filesystem::path& dir):api(*audio,dir/"presets",dir/"samplers")
    {
        const auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("OpenDAWPluginScanner.exe");host=std::make_shared<plugins::Vst3Host>(dir/"registry",std::filesystem::u8path(scanner.getFullPathName().toStdString()));host->connect(&api);api.setPluginController(host.get());audio->setPluginFactory(host);check(audio->prepare(48000),"Prepare engine");
    }
    ~Fixture(){host->connect(nullptr);api.setPluginController(nullptr);audio->setPluginFactory({});audio->shutdown();host->drainDisposals();}
    void ready(){const auto revision=api.snapshot().revision;until([&]{const auto s=audio->buildStatus();return s->revision==revision&&!s->building;},"Native curve graph deadline");check(audio->buildStatus()->error.empty(),"Native graph error");std::array<float,128> l{},r{};until([&]{audio->render(l.data(),r.data(),128);return audio->telemetry().activeRevision==revision;},"Native graph adoption");}
    void setup(const std::filesystem::path& dir,const std::filesystem::path& plugin)
    {
        check(api.execute(PluginAction{PluginActionKind::rescan,0,{fixtures::utf8(plugin)}}).ok(),"Scan native effect");until([&]{return host->scanProgress().state==PluginOperationState::completed;},"Native scan completion");const auto catalog=host->catalog();const auto entry=std::find_if(catalog.begin(),catalog.end(),[](const auto& e){return e.processValidated&&!e.description.instrument;});check(entry!=catalog.end(),"Native effect discovered");
        const auto wave=dir/"signal.wav";std::vector<float> pcm(144000);for(std::size_t i=0;i<pcm.size();++i)pcm[i]=float(.1*std::cos(2*3.141592653589793*1000*i/48000));fixtures::wave(wave,48000,1,pcm);
        auto project=std::make_shared<ProjectState>();project->nextId=3;Track t;t.id=1;t.kind=TrackKind::audio;t.name="Automation signal";AudioClip clip;clip.id=2;clip.name="Reference";clip.sourcePath=fixtures::utf8(wave);clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.sourceFrames=pcm.size();clip.lengthTicks=5760;t.audioClips.push_back(clip);project->tracks.push_back(t);
        check(api.installLoadedProject({},project,api.snapshot().revision).ok(),"Install isolated QA project");track=1;slot=api.execute(PluginTransaction{{LoadPlugin{track,0,false,entry->description}}}).id;check(slot!=0,"Native effect assignment");ready();const auto parameters=api.pluginParameters(slot).items;const auto p=std::find_if(parameters.begin(),parameters.end(),[](const auto& a){return a.name=="Gain"&&!a.discrete;});check(p!=parameters.end(),"Continuous Gain parameter");gain=p->id;
    }
    std::vector<float> render(int frames)
    {
        check(api.execute(Stop{}).ok()&&api.execute(Seek{0}).ok(),"Seek native automation");std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);check(api.execute(Play{}).ok(),"Play native automation");std::vector<float> result(frames);for(int at=0;at<frames;){const int count=std::min(256,frames-at);audio->render(l.data(),r.data(),count);std::copy_n(l.begin(),count,result.begin()+at);at+=count;}check(api.execute(Stop{}).ok(),"Stop native automation");return result;
    }
};
void savePng(juce::Component& c,const std::filesystem::path& file)
{juce::PNGImageFormat png;juce::FileOutputStream out(juce::File(juce::String::fromUTF8(fixtures::utf8(file).c_str())));check(out.openedOk()&&png.writeImageToStream(c.createComponentSnapshot(c.getLocalBounds()),out),"GUI evidence image");}
void gui(Fixture& f,const std::filesystem::path& dir)
{
    ui::TrackAutomationView tracks(f.api);ui::MasterTrackView master(f.api);ui::PluginAutomationLane plugins(f.api);
    juce::TabbedComponent tabs(juce::TabbedButtonBar::TabsAtTop);tabs.addTab("Track / Master lanes",juce::Colour(0xff20242c),&tracks,false);tabs.addTab("Master",juce::Colour(0xff20242c),&master,false);tabs.addTab("VST3",juce::Colour(0xff20242c),&plugins,false);
    Window window;window.setContentNonOwned(&tabs,false);window.centreWithSize(1080,560);window.setVisible(true);tracks.setSize(1080,520);check(tracks.runCurveSmokeTest(),"Track: six buttons, segment/point selection, zoom/scroll, exact endpoint preservation");tracks.setSize(1080,520);tabs.setCurrentTabIndex(0);savePng(tracks,dir/"track-curves.png");
    tabs.setCurrentTabIndex(1);master.setSize(1080,520);check(master.runCurveSmokeTest(),"Master: six shapes, selection, resize and zoom");master.setSize(1080,520);savePng(master,dir/"master-curves.png");
    tabs.setCurrentTabIndex(2);plugins.setSize(1080,520);plugins.refresh(f.track,0);check(plugins.runCurveSmokeTest(),"Native VST3 lane: six buttons and stable segment selection");savePng(plugins,dir/"plugin-curves.png");
    f.ready();struct Pulse:juce::Timer{int beats{};double last{},gap{};void timerCallback()override{const auto n=juce::Time::getMillisecondCounterHiRes();if(last)gap=std::max(gap,n-last);last=n;++beats;}} pulse;pulse.startTimer(10);
    std::jthread audio([&](std::stop_token stop){std::array<float,256> l{},r{};while(!stop.stop_requested()){f.audio->render(l.data(),r.data(),256);std::this_thread::sleep_for(std::chrono::milliseconds(4));}});
    juce::MessageManager::getInstance()->runDispatchLoopUntil(600);audio.request_stop();audio.join();check(pulse.beats>=25&&pulse.gap<150,"GUI heartbeat during native audio processing");
}
void native(Fixture& f,const std::filesystem::path& dir)
{
    check(f.api.execute(PluginTransaction{{SetPluginParameter{f.slot,f.gain,"Gain",.5},SetPluginCurve{f.slot,f.gain,true,true,{{0,0,0},{0,960,1}}}}}).ok(),"Native parameter automation");
    const auto points=f.api.pluginPoints(f.slot,f.gain).items;
    for(unsigned i=0;i<6;++i)
    {
        check(f.api.execute(PluginTransaction{{SetPluginSegmentCurve{f.slot,f.gain,points[0].id,points[1].id,static_cast<AutomationCurveType>(i)}}}).ok(),"Native curve change");f.ready();const auto audio=f.render(48000);const auto value=f.host->parameterInfo(f.slot,f.gain);check(value&&std::abs(value->value-1)<.003,"Native parameter movement reaches endpoint");
        // Normal VST3 processing uses 32-frame blocks and 32 frames of adapter
        // latency. Compare the actual signal with the gain used for that block.
        for(int frame:{6032,12032,18032})
        {
            const auto source=frame-32;const auto blockEnd=(source/32)*32+31;const double u=blockEnd/24000.0;
            // The QA plugin's min/max AudioParameterFloat constructor snaps its
            // physical gain to .01 (JUCE NormalisableRange interval), even
            // though the VST3 parameter reports continuous automation.
            const auto nativeGain=std::round(automationShape(static_cast<AutomationCurveType>(i),u)*100)/100;
            const double expected=.2*std::cos(2*3.141592653589793*1000*source/48000)*nativeGain;
            if(std::abs(audio[frame]-expected)>=3e-4)std::cerr<<"native type="<<i<<" frame="<<frame<<" actual="<<audio[frame]<<" expected="<<expected<<" last_parameter="<<value->value<<" latency="<<f.host->statuses().front().latency<<"\n";check(std::abs(audio[frame]-expected)<3e-4,"Native block-accurate VST3 audio follows selected shape");
        }
        ProjectSaveSnapshot snapshot;check(f.api.prepareProjectSave(snapshot).ok(),"Native offline snapshot");
        auto offline=f.host->offlineFactory(false);engine::AudioExportOptions options;options.encoding=engine::WaveEncoding::float32;
        options.path=dir/("native-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(i)+".wav");
        auto job=std::async(std::launch::async,[&]{return engine::exportAudio(*snapshot.project,options,offline.get());});
        until([&]{return job.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;},"Native offline curve deadline");const auto exported=job.get();check(exported.ok,exported.message.c_str());
        juce::WavAudioFormat format;std::unique_ptr<juce::AudioFormatReader> reader(format.createReaderFor(new juce::FileInputStream(juce::File(juce::String::fromUTF8(fixtures::utf8(options.path).c_str()))),true));check(bool(reader),"Read native offline WAV");
        juce::AudioBuffer<float> pcm(2,24000);check(reader->read(&pcm,0,24000,0,true,true),"Decode native offline curve");double error=0;
        for(int n=256;n<23000;++n)error=std::max(error,double(std::abs(pcm.getSample(0,n)-audio[n+32])));
        check(error<2e-6,"Actual offline VST3 audio matches realtime curve after adapter latency compensation");
    }
    const auto parameters=f.api.pluginParameters(f.slot).items;const auto discrete=std::find_if(parameters.begin(),parameters.end(),[](const auto& p){return p.discrete;});check(discrete!=parameters.end(),"Native discrete metadata exposed");const auto before=f.api.snapshot().revision;check(!f.api.execute(PluginTransaction{{SetPluginSegmentCurve{f.slot,discrete->id,points[0].id,points[1].id,AutomationCurveType::sCurve}}}).ok()&&f.api.snapshot().revision==before,"Discrete plugin target cannot be curved");
}
void seed(Fixture& f,const std::filesystem::path& dir)
{
    std::vector<AutomationPoint> points;for(unsigned i=0;i<7;++i)points.push_back({0,Tick(i)*960,i%2?.8:.2,static_cast<AutomationCurveType>(i%6)});
    check(f.api.execute(PluginTransaction{{SetPluginParameter{f.slot,f.gain,"Gain",.5},SetPluginCurve{f.slot,f.gain,true,true,points}}}).ok(),"All six native parameter segments");
    for(unsigned i=0;i<7;++i)check(f.api.execute(MixerTransaction{{AddAutomationPoint{f.track,AutomationTarget::volume,Tick(i)*960,i%2?1.5:.5,static_cast<AutomationCurveType>(i%6)}}}).ok(),"All six track shapes");
    f.ready();check(f.api.execute(SaveProject{dir/"six-curves.opendaw"}).ok(),"Save curve project with actual native state");auto audio=f.render(48000);std::ofstream out(dir/"reference.f32",std::ios::binary);out.write(reinterpret_cast<const char*>(audio.data()),audio.size()*sizeof(float));std::ofstream(dir/"seed-pid.txt")<<GetCurrentProcessId();
}
void reopen(const std::filesystem::path& dir)
{
    unsigned pid{};std::ifstream(dir/"seed-pid.txt")>>pid;check(pid&&pid!=GetCurrentProcessId(),"Fresh application process");
    Fixture f(dir/"new-process");check(f.api.execute(LoadProject{dir/"six-curves.opendaw"}).ok(),"Reopen native curve project");f.track=f.api.tracks().items.front().id;f.slot=f.api.pluginSlots().items.front().id;f.ready();
    const auto statuses=f.host->statuses();check(std::any_of(statuses.begin(),statuses.end(),[&](const auto& s){return s.slot==f.slot&&s.loaded;}),"Recreated VST3 actually loaded");const auto parameters=f.api.pluginSlots().items.front().parameters;check(parameters.size()==1,"Stored native parameter");f.gain=parameters.front().id;
    const auto segments=f.api.automationSegments(f.track,AutomationTarget::volume).items;check(segments.size()==6,"Six restored segments");for(unsigned i=0;i<6;++i)check(unsigned(segments[i].first.curveType)==i,"All segment forms restored");
    auto actual=f.render(48000);std::vector<float> expected(48000);std::ifstream in(dir/"reference.f32",std::ios::binary);check(bool(in.read(reinterpret_cast<char*>(expected.data()),expected.size()*sizeof(float))),"Independent-process audio reference");
    double error=0;for(std::size_t i=128;i<actual.size();++i)error=std::max(error,double(std::abs(actual[i]-expected[i])));check(error<2e-6,"Fresh project/processor instances reproduce curved audio");
}
}
bool runAutomationCurveGuiTests(const juce::StringArray& arguments)
{
    try
    {
        check(arguments.size()>=3,"Curve mode/directory");const auto mode=arguments[1].unquoted();const auto dir=std::filesystem::u8path(arguments[2].unquoted().toStdString());std::filesystem::create_directories(dir);
        if(mode=="reopen")reopen(dir);else{check(arguments.size()==4,"Native QA effect path");Fixture f(dir);f.setup(dir,std::filesystem::u8path(arguments[3].unquoted().toStdString()));if(mode=="gui")gui(f,dir);else if(mode=="native")native(f,dir);else if(mode=="seed")seed(f,dir);else throw std::runtime_error("Unknown curve mode");}
        std::ofstream(dir/(mode.toStdString()+"-result.txt"))<<"PASS process "<<GetCurrentProcessId()<<'\n';return true;
    }
    catch(const std::exception& e){std::cerr<<"Automation curves: "<<e.what()<<'\n';return false;}
}
