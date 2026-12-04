#include "Phase5dGuiTests.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/DjView.h>
#include <opendaw/ui/DjDeckMeter.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/engine/DjAutomix.h>
#include <fstream>
#include <iostream>
#include <numbers>
#include <thread>

namespace
{
using namespace opendaw;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class T,class Predicate>T* find(juce::Component& root,const Predicate& predicate)
{if(auto* result=dynamic_cast<T*>(&root);result && predicate(root))return result;for(auto* child:root.getChildren())if(auto* result=find<T>(*child,predicate))return result;return nullptr;}
juce::TextButton* button(juce::Component& root,const char* key)
{const juce::String label=ui::l10n::tr(key);return find<juce::TextButton>(root,[&](auto& c){return dynamic_cast<juce::TextButton&>(c).getButtonText()==label;});}
std::string bytes(const std::filesystem::path& file)
{std::ifstream in(file,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
struct Window:juce::DocumentWindow
{Window():DocumentWindow("OpenDAW Phase 5D QA",juce::Colours::black,allButtons){setUsingNativeTitleBar(true);}void closeButtonPressed() override{}};
struct Heartbeat:juce::Timer
{double last{juce::Time::getMillisecondCounterHiRes()},maximum{};unsigned beats{};Heartbeat(){startTimer(10);}void timerCallback() override{const auto now=juce::Time::getMillisecondCounterHiRes();maximum=std::max(maximum,now-last);last=now;++beats;}};
void wave(const std::filesystem::path& file,double hz)
{
    juce::WavAudioFormat format;auto output=juce::File(juce::String(file.wstring().c_str())).createOutputStream();require(output && output->setPosition(0) && output->truncate().wasOk(),"GUI generated source");std::unique_ptr<juce::OutputStream> stream=std::move(output);auto writer=format.createWriterFor(stream,juce::AudioFormatWriterOptions{}.withSampleRate(48000).withNumChannels(2).withBitsPerSample(24));require(bool(writer),"GUI source encoder");juce::AudioBuffer<float> pcm(2,512);
    for(unsigned at=0;at<144000;at+=512){const auto count=int(std::min(512u,144000-at));for(int n=0;n<count;++n){const auto phase=2*std::numbers::pi*hz*(at+n)/48000;pcm.setSample(0,n,float(.2*std::sin(phase)));pcm.setSample(1,n,float(.08*std::sin(phase*1.5)));}require(writer->writeFromAudioSampleBuffer(pcm,0,count),"GUI source PCM");}
}
void snapshot(juce::Component& component,const std::filesystem::path& file)
{juce::PNGImageFormat png;juce::FileOutputStream output(juce::File(juce::String(file.wstring().c_str())));require(output.openedOk() && output.setPosition(0) && output.truncate().wasOk() && png.writeImageToStream(component.createComponentSnapshot(component.getLocalBounds()),output),"replace own GUI screenshot");}
}
bool runPhase5dDjGui(const juce::StringArray& args)
{
    try
    {
        require(args.size()==4,"phase5d directory locale");const auto dir=std::filesystem::absolute(std::filesystem::u8path(args[2].unquoted().toStdString()))/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());std::filesystem::create_directories(dir);require(ui::l10n::Localization::instance().setLanguage(args[3]),"choose DJ locale");
        std::vector<std::filesystem::path> sources;std::vector<std::string> originals;for(unsigned n=0;n<4;++n){const auto path=dir/("Own GUI title "+std::to_string(n+1)+".wav");wave(path,220+110*n);sources.push_back(path);originals.push_back(bytes(path));}
        auto audio=std::make_unique<engine::AudioEngine>();require(audio->prepare(48000),"prepare simulated GUI audio");audio->setAudioOutputCount(2,true);control::CommandService commands(*audio,dir/"plugins",dir/"samplers");auto main=std::make_unique<ui::MainComponent>(commands,dir/"view.pref");Window window;window.setContentNonOwned(main.get(),false);window.centreWithSize(1280,1000);window.setVisible(true);require(main->setDjMode(true),"production DJ mode");
        Heartbeat heartbeat;std::jthread render([&](std::stop_token stop){std::array<float,512> left{},right{};auto next=std::chrono::steady_clock::now();while(!stop.stop_requested()){audio->render(left.data(),right.data(),512);next+=std::chrono::nanoseconds(10666667);std::this_thread::sleep_until(next);}});
        auto& workspace=commands.djWorkspace();const auto wait=[&](const auto& predicate,int maximumMs=15000){const auto end=juce::Time::getMillisecondCounterHiRes()+maximumMs;while(!predicate() && juce::Time::getMillisecondCounterHiRes()<end){workspace.tick();juce::MessageManager::getInstance()->runDispatchLoopUntil(5);}require(predicate(),"bounded GUI operation completion");};
        const auto before=commands.snapshot();for(unsigned mode=0;mode<3;++mode){main->djViewForTest()->setLayoutMode(mode);for(auto size:{juce::Point<int>{1000,800},juce::Point<int>{1280,1000},juce::Point<int>{1920,1080}}){main->setSize(size.x,size.y);require(main->djViewForTest()->layoutValid(),"new meters preserve all three DJ layouts");}}main->setSize(1280,1000);main->djViewForTest()->setLayoutMode(0);
        auto* panel=find<juce::FileDragAndDropTarget>(*main,[&](auto& component){return component.getTitle()==juce::String(ui::l10n::tr("dj.library"));});require(panel!=nullptr,"production playlist browser");auto* root=dynamic_cast<juce::Component*>(panel);require(root!=nullptr,"browser component");
        const auto nav=[&]{return find<juce::ComboBox>(*root,[&](auto& c){return c.getTitle()==juce::String(ui::l10n::tr("dj4.playlists"));});};auto* create=button(*root,"dj4.new");require(create && create->onClick,"native New Playlist control");create->onClick();juce::AlertWindow* prompt=nullptr;for(int n=0;n<juce::Component::getNumCurrentlyModalComponents();++n)if(auto* alert=dynamic_cast<juce::AlertWindow*>(juce::Component::getCurrentlyModalComponent(n)))prompt=alert;require(prompt && prompt->getTextEditor("name"),"actual playlist-name dialog");prompt->getTextEditor("name")->setText("Four own GUI titles");prompt->exitModalState(1);wait([&]{return workspace.collections().playlists.size()==1;});require(nav() && nav()->getSelectedId()==100,"new playlist is selected immediately");
        juce::StringArray dropped;for(const auto& path:sources)dropped.add(juce::String(path.wstring().c_str()));panel->filesDropped(dropped,10,10);require(workspace.collections().playlists.front().tracks.size()==4,"actual file-drop handler adds four own titles");
        auto* table=find<juce::TableListBox>(*root,[](auto&){return true;});require(table!=nullptr,"actual playlist table");table->selectRow(3);auto* up=button(*root,"dj4.up");require(up && up->onClick,"reorder control");up->onClick();up->onClick();const std::array<unsigned,4> order{0,3,1,2};for(unsigned n=0;n<4;++n)require(workspace.collections().playlists.front().tracks[n].path==sources[order[n]],"selection survives repeated native reorder actions");
        const auto originalId=workspace.collections().playlists.front().id;const auto file=dir/"GUI.odplaylist";require(workspace.savePlaylist(originalId,file),"initial file association through shared backend");wait([&]{return workspace.status().phase!=engine::DjJobPhase::running;});require(workspace.status().phase==engine::DjJobPhase::complete,"GUI playlist file saved");
        auto* duplicate=button(*root,"dj4.duplicate");require(duplicate && duplicate->onClick,"playlist duplicate control");duplicate->onClick();require(workspace.collections().playlists.size()==2 && nav()->getSelectedId()==101,"duplicate has independent selected identity");require(workspace.playlistFileStatus(workspace.collections().playlists.back().id).path.empty(),"duplicate cannot overwrite original playlist file");auto* remove=find<juce::TextButton>(*root,[](auto& c){return c.getComponentID()=="dj-playlist-delete";});require(remove && remove->onClick,"playlist remove control");remove->onClick();require(workspace.collections().playlists.size()==1,"remove duplicate without deleting source file");nav()->setSelectedId(100,juce::sendNotificationSync);
        auto* save=button(*root,"dj5.save_playlist");require(save && save->onClick,"actual guarded Save control");save->onClick();wait([&]{return workspace.status().phase!=engine::DjJobPhase::running;});require(workspace.status().phase==engine::DjJobPhase::complete,"actual Save button preserves valid checkpoint");require(workspace.openPlaylist(file),"reopen independent playlist through same backend");wait([&]{return workspace.status().phase!=engine::DjJobPhase::running;});wait([&]{return nav()->getSelectedId()==101;});require(workspace.collections().playlists.size()==2 && workspace.collections().queue.empty(),"reopening does not start playback or silently fill queue");
        table->deselectAllRows();auto* useQueue=button(*root,"dj5.use_queue");require(useQueue && useQueue->onClick,"whole-playlist queue control");useQueue->onClick();require(workspace.collections().queue.size()==4,"whole playlist is queued even without selected rows");for(unsigned n=0;n<4;++n)require(workspace.collections().queue[n].path==sources[order[n]],"queue keeps displayed playlist order");
        require(workspace.editCollections([](auto& c){c.automix.profile=engine::DjTransitionProfile::simpleFade;c.automix.secondsMode=true;c.automix.seconds=.3;c.automix.matchTempo=false;c.automix.beatSync=false;return true;}),"GUI simple fade setup");
        auto* start=button(*root,"dj5.start_playlist");require(start && start->onClick,"one explicit Playlist Start control");start->onClick();wait([&]{const auto phase=workspace.automix().status().phase;return phase==engine::DjAutomixPhase::running || phase==engine::DjAutomixPhase::preloading || phase==engine::DjAutomixPhase::analyzing || phase==engine::DjAutomixPhase::armed;});
        wait([&]{return commands.dj().status().decks[0].meters.peak[0]>.05f;});std::vector<ui::DjDeckMeter*> meters;const std::function<void(juce::Component&)> collect=[&](auto& c){if(auto* meter=dynamic_cast<ui::DjDeckMeter*>(&c))meters.push_back(meter);for(auto* child:c.getChildren())collect(*child);};collect(*main);require(meters.size()==2,"two real stereo meters are present");for(auto* meter:meters)require(meter->getHeight()>=60 && meter->getWidth()>=300 && meter->getY()<220,"meter sits above deck waveforms");
        if(args[3]=="de-DE")
        {
            bool captured=false;const auto end=juce::Time::getMillisecondCounterHiRes()+18000;while(workspace.automix().status().phase!=engine::DjAutomixPhase::complete && juce::Time::getMillisecondCounterHiRes()<end)
            {workspace.tick();juce::MessageManager::getInstance()->runDispatchLoopUntil(5);const auto state=commands.dj().status();if(!captured && state.decks[0].meters.peak[0]>.03 && state.decks[1].meters.peak[0]>.03){juce::MessageManager::getInstance()->runDispatchLoopUntil(40);snapshot(*main,dir/"real-stereo-meters.png");captured=true;}}
            require(captured && workspace.automix().status().phase==engine::DjAutomixPhase::complete && workspace.automix().status().completedTransitions==3,"actual GUI start completes three visible metered transitions");
        }
        else{juce::MessageManager::getInstance()->runDispatchLoopUntil(80);snapshot(*main,dir/"real-stereo-meters.png");workspace.automix().stop();}
        require(commands.snapshot().revision==before.revision && commands.snapshot().dirty==before.dirty && commands.snapshot().trackCount==0,"entire playlist, meter and automix flow leaves DAW history untouched");require(heartbeat.beats>5 && heartbeat.maximum<2000,"playlist worker and actual playback preserve GUI heartbeat");for(unsigned n=0;n<4;++n)require(bytes(sources[n])==originals[n],"GUI flow preserves original sample bytes");
        render.request_stop();render.join();window.setVisible(false);window.setContentNonOwned(nullptr,false);main.reset();audio->shutdown();std::ofstream(dir/"result.txt")<<"PASS locale="<<args[3]<<" heartbeat_max_ms="<<heartbeat.maximum<<" simulated_outputs=2 human_listening=false native_file_picker_acceptance_pending=true\n";std::cout<<"PASS phase5d GUI "<<args[3]<<" heartbeat_ms="<<heartbeat.maximum<<'\n';return true;
    }
    catch(const std::exception& e){std::cerr<<"Phase5d GUI: "<<e.what()<<'\n';return false;}
}
