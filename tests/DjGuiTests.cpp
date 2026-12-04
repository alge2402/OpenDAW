#include "DjGuiTests.h"
#include "Phase5dGuiTests.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/DjView.h>
#include <opendaw/ui/DjPanels.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/control/ProjectFile.h>
#include <iostream>
#include <numbers>
#include <fstream>
#include <thread>
namespace
{
class DjHeartbeat final:private juce::Timer
{
public:
    DjHeartbeat(){last=juce::Time::getMillisecondCounterHiRes();startTimer(10);}
    ~DjHeartbeat() override{stopTimer();}
    double maximum{};unsigned count{};
private:
    double last{};
    void timerCallback() override{const auto now=juce::Time::getMillisecondCounterHiRes();maximum=std::max(maximum,now-last);last=now;++count;}
};
class DjQaWindow final:public juce::DocumentWindow
{
public:
    DjQaWindow():DocumentWindow("OpenDAW DJ MCP QA",juce::Colours::black,allButtons){setUsingNativeTitleBar(true);}
    void closeButtonPressed() override{}
};
bool serveDjStdio(const juce::String& directory)
{
    const auto dir=std::filesystem::absolute(std::filesystem::u8path(directory.unquoted().toStdString()));std::filesystem::create_directories(dir);
    auto audio=std::make_unique<opendaw::engine::AudioEngine>();if(!audio->prepare(48000))throw std::runtime_error("DJ stdio audio preparation");
    opendaw::control::CommandService commands(*audio,dir/"plugins",dir/"samplers");
    // Explicit automated capability simulation. This is separate from the
    // real desktop/hardware acceptance and never claims physical four outputs.
    audio->setAudioOutputCount(4,true);DjQaWindow window;auto view=std::make_unique<opendaw::ui::MainComponent>(commands,dir/"view.workspace");window.setContentNonOwned(view.get(),false);window.centreWithSize(1280,1000);window.setVisible(true);
    opendaw::bridge::Bridge bridge(commands);bridge.setPolicy({true,true,true,true,dir});if(!bridge.policy().enabled)throw std::runtime_error("DJ stdio isolated pipe");DjHeartbeat heartbeat;
    std::jthread consumer([&](std::stop_token stop)
    {
        std::array<std::array<float,512>,4> channels{};std::array<float*,4> outputs{};for(unsigned n=0;n<4;++n)outputs[n]=channels[n].data();auto next=std::chrono::steady_clock::now();
        while(!stop.stop_requested()){audio->renderOutputs(outputs.data(),4,512);next+=std::chrono::nanoseconds(10666667);std::this_thread::sleep_until(next);}
    });
    const auto before=commands.snapshot();std::ofstream(dir/"ready.txt")<<"READY simulated_outputs=4 rate=48000\n";
    const auto end=juce::Time::getMillisecondCounterHiRes()+180000;
    while(!std::filesystem::exists(dir/"stop.txt") && juce::Time::getMillisecondCounterHiRes()<end)
    {
        bridge.pump();juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
        if(std::filesystem::exists(dir/"capture.txt") && !std::filesystem::exists(dir/"captured.txt")){const auto begin=juce::Time::getMillisecondCounterHiRes();const auto snapshot=view->createComponentSnapshot(view->getLocalBounds());const auto captured=juce::Time::getMillisecondCounterHiRes();juce::PNGImageFormat format;juce::FileOutputStream out(juce::File(juce::String((dir/L"stdio-dj.png").c_str())));if(!out.openedOk() || !format.writeImageToStream(snapshot,out))throw std::runtime_error("DJ stdio screenshot");std::cout<<"DJ capture_ms="<<captured-begin<<" png_encode_ms="<<juce::Time::getMillisecondCounterHiRes()-captured<<'\n';std::ofstream(dir/"captured.txt")<<"PASS";}
    }
    consumer.request_stop();consumer.join();const bool stopped=std::filesystem::exists(dir/"stop.txt");const auto after=commands.snapshot();window.clearContentComponent();view.reset();bridge.shutdown();audio->shutdown();
    std::cout<<"DJ stdio stopped="<<stopped<<" revision_before="<<before.revision<<" revision_after="<<after.revision<<" dirty_before="<<before.dirty<<" dirty_after="<<after.dirty<<" heartbeat_max_ms="<<heartbeat.maximum<<'\n';
    if(!stopped || before.revision!=after.revision || before.dirty!=after.dirty || heartbeat.maximum>=2000)throw std::runtime_error("DJ stdio transport, DAW state or GUI heartbeat regression");std::ofstream(dir/"finished.txt")<<"PASS heartbeat_ms="<<heartbeat.maximum<<" simulated_hardware=true\n";return true;
}
}
bool runDjGuiTests(const juce::StringArray& args)
{
    try
    {
        if(args.size()==3 && args[1]=="serve")return serveDjStdio(args[2]);
        if(args.size()==4 && args[1]=="phase5d")return runPhase5dDjGui(args);
        auto check=[](bool v,const char* m){if(!v)throw std::runtime_error(m);};
        check(args.size()==3,"DJ GUI directory and locale");const auto dir=juce::File(args[1].unquoted());check(dir.createDirectory().wasOk(),"QA directory");
        opendaw::engine::AudioEngine audio;check(audio.prepare(48000),"prepare engine");
        opendaw::control::CommandService commands(audio,std::filesystem::u8path(dir.getChildFile("plugins").getFullPathName().toStdString()));
        auto main=std::make_unique<opendaw::ui::MainComponent>(commands);main->setSize(1000,800);
        const auto before=commands.snapshot();check(main->setDjMode(true),"enter DJ mode");
        auto& languages=opendaw::ui::l10n::Localization::instance();check(languages.setLanguage(args[2]),"choose DJ GUI locale");juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
        check(main->hasValidLayout() && main->djViewForTest()->layoutValid(),"DJ minimum window and scroll layout");
        for(unsigned mode=0;mode<3;++mode){main->djViewForTest()->setLayoutMode(mode);for(auto size:{juce::Point<int>(1000,800),juce::Point<int>(1280,1000),juce::Point<int>(1920,1080)}){main->setSize(size.x,size.y);check(main->djViewForTest()->layoutValid(),"three DJ layouts keep all controls reachable at minimum and large windows");}main->djViewForTest()->setLayoutSplits(.6,.43,.4);check(main->djViewForTest()->layoutValid(),"split limits preserve nonoverlapping decks and central mixer");}
        main->setSize(1280,1000);main->djViewForTest()->setLayoutMode(0);
        const auto media=dir.getChildFile("gui-performance.wav");
        {juce::WavAudioFormat format;auto stream=media.createOutputStream();check(stream && stream->setPosition(0) && stream->truncate().wasOk(),"generated GUI audio");
            std::unique_ptr<juce::OutputStream> ownedStream=std::move(stream);auto writer=format.createWriterFor(ownedStream,juce::AudioFormatWriterOptions{}.withSampleRate(48000).withNumChannels(2).withBitsPerSample(24));check(writer!=nullptr,"GUI fixture encoder");juce::AudioBuffer<float> pcm(2,512);
            for(unsigned offset=0;offset<48000*20;offset+=512){const int count=int(std::min(512u,48000*20-offset));for(int n=0;n<count;++n){const double t=double(offset+n)/48000,phase=t*2-std::floor(t*2);const float x=float(.2*std::exp(-phase*25)*std::sin(2*std::numbers::pi*73*t));pcm.setSample(0,n,x);pcm.setSample(1,n,x);}check(writer->writeFromAudioSampleBuffer(pcm,0,count),"GUI fixture write");}}
        auto& dj=commands.dj();const auto path=std::filesystem::u8path(media.getFullPathName().toStdString());DjHeartbeat heartbeat;
        check(dj.load(0,path) && dj.load(1,path),"populate both localized DJ decks");
        const auto deadline=juce::Time::getMillisecondCounterHiRes()+10000;
        while(juce::Time::getMillisecondCounterHiRes()<deadline){juce::MessageManager::getInstance()->runDispatchLoopUntil(20);const auto s=dj.status();if(s.decks[0].analysis && s.decks[1].analysis && s.decks[0].phase==opendaw::engine::DjDeckPhase::ready && s.decks[1].phase==opendaw::engine::DjDeckPhase::ready)break;}
        check(dj.status().decks[0].analysis && dj.status().decks[1].analysis,"asynchronous analysis completes with GUI active");
        check(heartbeat.count>=1 && heartbeat.maximum<2000,"BPM/waveform work keeps GUI heartbeat below existing two-second budget");
        std::vector<juce::Slider*> tempos;std::vector<juce::Button*> cues;std::vector<juce::TextEditor*> bpmEditors;
        const std::function<void(juce::Component&)> inspect=[&](juce::Component& c){if(auto* slider=dynamic_cast<juce::Slider*>(&c);slider && slider->getTitle()==juce::String(opendaw::ui::l10n::tr("dj.tempo")))tempos.push_back(slider);if(auto* button=dynamic_cast<juce::Button*>(&c);button && button->getButtonText()=="1")cues.push_back(button);if(auto* editor=dynamic_cast<juce::TextEditor*>(&c);editor && editor->getTitle()==juce::String(opendaw::ui::l10n::tr("dj.manual_bpm")))bpmEditors.push_back(editor);for(auto* child:c.getChildren())inspect(*child);};inspect(*main->djViewForTest());
        check(tempos.size()==2 && cues.size()==2,"two accessible native tempo sliders and hot cue rows");tempos[0]->setValue(12.5,juce::sendNotificationSync);check(std::abs(dj.status().decks[0].speed-1.125)<1e-8 && dj.status().decks[1].speed==1,"native tempo control edits only its own deck");
        check(bpmEditors.size()==2,"two accessible BPM editors");bpmEditors[0]->setText("123,5",false);bpmEditors[0]->onReturnKey();check(dj.status().decks[0].bpm==123.5,"comma decimal manual BPM accepted through native widget");
        const auto beforeInvalid=dj.status().revision;bpmEditors[0]->setText("120.5.6",false);bpmEditors[0]->onReturnKey();check(dj.status().revision==beforeInvalid && dj.status().decks[0].bpm==123.5,"malformed numeric BPM cannot partially edit the deck");
        bpmEditors[0]->setText("120",false);bpmEditors[0]->onReturnKey();
        cues[0]->triggerClick();juce::MessageManager::getInstance()->runDispatchLoopUntil(80);check(dj.status().decks[0].hotCues[0].set,"native hot cue button sets slot");
        check(dj.setBpm(0,120) && dj.setBpm(1,128) && dj.setLoopBeats(0,4),"display populated grid and loop markers");juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
        juce::PNGImageFormat png;juce::FileOutputStream out(dir.getChildFile("dj-"+args[2]+".png"));check(out.openedOk() && out.setPosition(0) && out.truncate().wasOk(),"DJ screenshot output");check(png.writeImageToStream(main->createComponentSnapshot(main->getLocalBounds()),out),"DJ render");
        check(commands.snapshot().revision==before.revision && commands.snapshot().dirty==before.dirty,"DJ mode does not edit DAW project");
        for(auto* child:main->djViewForTest()->getChildren())if(auto* viewport=dynamic_cast<juce::Viewport*>(child)){viewport->setViewPosition(0,10000);juce::FileOutputStream bottom(dir.getChildFile("dj-performance-"+args[2]+".png"));check(bottom.openedOk() && bottom.setPosition(0) && bottom.truncate().wasOk() && png.writeImageToStream(main->createComponentSnapshot(main->getLocalBounds()),bottom),"localized performance controls at viewport bottom");}
        const auto snapshotPanel=[&](juce::Component& panel,const juce::String& name)
        {for(const auto* child:panel.getChildren())check(!child->getBounds().isEmpty() && panel.getLocalBounds().contains(child->getBounds()),"new DJ panel controls fit the dialog");juce::FileOutputStream output(dir.getChildFile(name+"-"+args[2]+".png"));check(output.openedOk() && output.setPosition(0) && output.truncate().wasOk() && png.writeImageToStream(panel.createComponentSnapshot(panel.getLocalBounds()),output),"localized DJ subpanel render");};
        {
            auto& library=commands.djWorkspace().library();check(library.addRoot(std::filesystem::u8path(dir.getFullPathName().toStdString())),"GUI library folder reference");
            const auto end=juce::Time::getMillisecondCounterHiRes()+5000;while(juce::Time::getMillisecondCounterHiRes()<end && (library.snapshot()->scanning || library.snapshot()->rows.empty()))juce::MessageManager::getInstance()->runDispatchLoopUntil(10);check(library.snapshot()->rows.size()==1,"GUI library scans real generated WAV");
            std::unique_ptr<juce::Component> panel(opendaw::ui::createDjLibraryPanel(commands));juce::TextEditor* search=nullptr;juce::TableListBox* table=nullptr;for(auto* child:panel->getChildren()){if(auto* editor=dynamic_cast<juce::TextEditor*>(child))search=editor;if(auto* list=dynamic_cast<juce::TableListBox*>(child))table=list;}check(search && table && table->getModel()->getNumRows()==1,"virtual library table shows indexed row");search->setText("no-matching-track-123",true);juce::MessageManager::getInstance()->runDispatchLoopUntil(30);check(table->getModel()->getNumRows()==0,"library text search filters actual virtual rows");search->setText({},true);juce::MessageManager::getInstance()->runDispatchLoopUntil(30);check(table->getModel()->getNumRows()==1,"cleared search restores rows");table->getHeader().setSortColumnId(4,false);snapshotPanel(*panel,"dj-library");
        }
        {
            std::unique_ptr<juce::Component> panel(opendaw::ui::createDjRoutingPanel(commands));snapshotPanel(*panel,"dj-routing");bool warning=false;for(auto* child:panel->getChildren())if(auto* label=dynamic_cast<juce::Label*>(child);label && label->getText()==juce::String(opendaw::ui::l10n::tr("dj.device_required")))warning=true;check(warning,"routing dialog reports absent hardware instead of claiming independent headphones");
        }
        {
            std::unique_ptr<juce::Component> panel(opendaw::ui::createDjEffectsPanel(commands,0));juce::Button* add=nullptr;for(auto* child:panel->getChildren())if(auto* button=dynamic_cast<juce::Button*>(child);button && button->getButtonText()==juce::String(opendaw::ui::l10n::tr("common.add")))add=button;check(add!=nullptr,"native FX add action");add->triggerClick();const auto end=juce::Time::getMillisecondCounterHiRes()+5000;while(juce::Time::getMillisecondCounterHiRes()<end){juce::MessageManager::getInstance()->runDispatchLoopUntil(20);const auto fx=dj.effects().status();if(fx.decks[0].size()==1 && fx.decks[0][0].available)break;}check(dj.effects().status().decks[0].size()==1 && dj.effects().status().decks[0][0].available,"FX GUI prepares actual native filter through shared plugin graph");juce::MessageManager::getInstance()->runDispatchLoopUntil(300);bool selected=false;for(auto* child:panel->getChildren())if(auto* combo=dynamic_cast<juce::ComboBox*>(child);combo && combo->getNumItems()==1 && combo->getSelectedId()==1)selected=true;check(selected,"prepared FX is selected and exposes its native control panel");snapshotPanel(*panel,"dj-effects");
        }
        check(heartbeat.maximum<2000,"library, routing and FX preparation retain the unchanged GUI heartbeat bound");check(commands.snapshot().revision==before.revision && commands.snapshot().dirty==before.dirty,"new DJ subpanels never dirty DAW state");
        check(main->setDjMode(false) && main->hasValidLayout(),"return to original DAW layout");check(opendaw::control::projectFormatVersion==33,"DAW supports format 33 including legacy conditional cluster format 30");
        main.reset();audio.shutdown();std::cout<<"DJ GUI PASS heartbeat_max_ms="<<heartbeat.maximum<<" ticks="<<heartbeat.count<<"\n";return true;
    }
    catch(const std::exception& e){std::cerr<<"DJ GUI FAILED: "<<e.what()<<"\n";return false;}
}
