#include "ClipEditingGuiTests.h"
#include "WaveFixtures.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/control/ProjectFile.h>
#include <fstream>
#include <iostream>
#include <windows.h>
namespace {
using namespace opendaw;using namespace model;using namespace control;using namespace bridge;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Window:juce::DocumentWindow{Window():DocumentWindow("OpenDAW Clip Editing QA",juce::Colours::black,allButtons){setUsingNativeTitleBar(true);}void closeButtonPressed()override{}};
template<class F>void until(F f,const char* why,int ms=30000){const auto end=juce::Time::getMillisecondCounterHiRes()+ms;do{juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(f())return;}while(juce::Time::getMillisecondCounterHiRes()<end);throw std::runtime_error(why);}
struct Fixture {
 std::unique_ptr<engine::AudioEngine> engine=std::make_unique<engine::AudioEngine>();CommandService api;Bridge bridge;Window window;std::unique_ptr<ui::MainComponent> view;ObjectId m1{},m2{},a1{},a2{},clip{};std::filesystem::path dir;
 Fixture(std::filesystem::path directory):api(*engine,directory/"presets",directory/"samplers"),bridge(api),dir(directory){std::filesystem::create_directories(dir);check(engine->prepare(48000),"Prepare");bridge.setPolicy({true,true,true,true,dir});check(bridge.policy().enabled,"Isolated pipe");view=std::make_unique<ui::MainComponent>(api,dir/"view.workspace");window.setContentNonOwned(view.get(),false);window.centreWithSize(1280,1050);window.setVisible(true);}
 ~Fixture(){bridge.shutdown();window.clearContentComponent();view.reset();}
 ObjectId run(const Command& c){auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
 void setup(){m1=run(AddTrack{TrackKind::midi,"Clip QA MIDI 1"});m2=run(AddTrack{TrackKind::midi,"Clip QA MIDI 2"});a1=run(AddTrack{TrackKind::audio,"Clip QA Audio 1"});a2=run(AddTrack{TrackKind::audio,"Clip QA Audio 2"});clip=run(AddMidiClip{m1,{1,1,0},7680,"Hidden notes retained"});run(CreateNotes{clip,{{60,0,960,100,1},{64,1920,1920,90,1},{67,6000,960,90,1}}});auto second=run(AddMidiClip{m1,{4,1,0},3840,"Second clip"});run(CreateNotes{second,{{72,0,1920,100,1}}});auto path=dir/"source.wav";fixtures::wave(path,48000,1,std::vector<float>(192000,.125));AudioClip c;c.name="Original audio";c.sourcePath=fixtures::utf8(path);c.sourceFrames=192000;c.sourceSampleRate=48000;c.sourceChannels=1;c.gain=.5;run(AttachAudioClip{a1,c});}
 void current(){until([&]{bridge.pump();return view->clipViewCurrentForTest();},"GUI sees MCP revision");}
 void ready(){until([&]{auto s=engine->buildStatus();return !s->building && s->revision==api.snapshot().revision;},"Graph deadline");check(engine->buildStatus()->error.empty(),"Graph ready");engine->render(nullptr,nullptr,0);}
 void screenshot(const char* name){juce::PNGImageFormat png;juce::FileOutputStream stream(juce::File(juce::String::fromUTF8(fixtures::utf8(dir/name).c_str())));check(stream.openedOk() && png.writeImageToStream(view->createComponentSnapshot(view->getLocalBounds()),stream),"Screenshot");}
 std::vector<float> render(){ready();run(Stop{});run(Seek{0});run(Play{});std::vector<float> out(48000);std::array<float,256> l{},r{};for(int at=0;at<48000;){const auto n=std::min(256,48000-at);engine->render(l.data(),r.data(),n);std::copy_n(l.begin(),n,out.begin()+at);at+=n;}run(Stop{});return out;}
};
}
bool runClipEditingGuiTests(const juce::StringArray& args){try{
 check(args.size()==3,"Mode and own directory");const auto mode=args[1].unquoted().toStdString();const auto dir=std::filesystem::u8path(args[2].unquoted().toStdString());if(juce::SystemStats::getEnvironmentVariable("OPENDAW_AI_PIPE_SUFFIX",{}).isEmpty())SetEnvironmentVariableA("OPENDAW_AI_PIPE_SUFFIX",("clip-gui-qa-"+std::to_string(GetCurrentProcessId())).c_str());Fixture f(dir);
 if(mode=="reopen"){
  unsigned pid{};std::ifstream(dir/"seed-pid.txt")>>pid;check(pid && pid!=GetCurrentProcessId(),"Fresh process");f.run(LoadProject{dir/"clips.opendaw"});ProjectState expected;check(readProjectFile(dir/"clips.opendaw",expected).ok(),"Read reference");ProjectSaveSnapshot actual;check(f.api.prepareProjectSave(actual).ok() && *actual.project==expected,"Full clip snapshot survives independent reopen");auto pcm=f.render();std::vector<float> reference(48000);std::ifstream in(dir/"reference.f32",std::ios::binary);check(bool(in.read(reinterpret_cast<char*>(reference.data()),reference.size()*sizeof(float))),"Reference");for(std::size_t i=0;i<pcm.size();++i)check(std::abs(pcm[i]-reference[i])<1e-6,"Reopened clip audio matches");f.current();f.screenshot("reopen.png");
 }else{
  f.setup();f.current();
  if(mode=="interaction"){check(f.view->runClipEditingForTest(),"Real mouse/keyboard paths");f.current();f.screenshot("arranger.png");f.run(ClipTransaction{{{ClipChangeKind::resize,f.clip,0,960,1920,960}}});f.current();f.view->showMcpAutomationForTest(f.m1);until([&]{return f.view->matchesMcpAutomationForTest();},"Piano and automation refresh");check(f.view->clipPianoOriginForTest()==0,"Piano uses global start minus source offset");f.screenshot("piano-window.png");f.run(SaveProject{dir/"interaction.opendaw"});}
  else if(mode=="seed"){f.run(ClipTransaction{{{ClipChangeKind::resize,f.clip,0,960,1920,960}}});f.run(ClipClipboard{ClipClipboardKind::duplicate,{f.clip}});f.run(SaveProject{dir/"clips.opendaw"});auto pcm=f.render();std::ofstream out(dir/"reference.f32",std::ios::binary);out.write(reinterpret_cast<const char*>(pcm.data()),pcm.size()*sizeof(float));std::ofstream(dir/"seed-pid.txt")<<GetCurrentProcessId();}
  else if(mode=="serve"){std::ofstream(dir/"ready.txt")<<"READY";const auto end=juce::Time::getMillisecondCounterHiRes()+110000;while(!std::filesystem::exists(dir/"stop.txt") && juce::Time::getMillisecondCounterHiRes()<end){f.bridge.pump();juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(std::filesystem::exists(dir/"show.txt") && !std::filesystem::exists(dir/"shown.txt")){f.current();f.screenshot("mcp-to-gui.png");std::ofstream(dir/"shown.txt")<<"PASS";}if(std::filesystem::exists(dir/"edit.txt") && !std::filesystem::exists(dir/"edited.txt")){ObjectId id{};check(bool(std::ifstream(dir/"edit.txt")>>id),"Complete clip edit control-file payload");check(f.view->dragClipForTest(id),"Actual GUI drag updates shared clip");std::ofstream(dir/"edited.txt")<<"PASS";}}check(std::filesystem::exists(dir/"stop.txt"),"Host deadline");}
  else throw std::runtime_error("Unknown clip GUI case");
 }
 std::cout<<"PASS clip GUI "<<mode<<'\n';return true;
}catch(const std::exception& e){std::cerr<<"FAIL clip GUI: "<<e.what()<<'\n';return false;}}
