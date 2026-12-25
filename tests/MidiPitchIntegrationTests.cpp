#include "PluginTestFixtures.h"
#include "MidiPitchIntegrationTests.h"
#include <opendaw/ui/MidiSettings.h>
#include <opendaw/ui/PianoRollView.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/control/WorkspaceSettings.h>
#include <opendaw/model/Diagnostics.h>
#include <opendaw/plugins/Vst3Host.h>
#include "../src/plugins/PluginDescription.h"
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <thread>
#include <atomic>
#if JUCE_WINDOWS
#include "ArrangerPluginTrace.h"
#include "SoundFontFixtures.h"
#include "SamplerFixtures.h"
#endif

namespace
{
using namespace opendaw;using namespace model;using namespace control;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Capture:engine::MidiSink
{
    std::array<std::array<int,3>,4096> data{};std::array<ObjectId,4096> tracks{},ids{};std::array<std::uint64_t,4096> frames{};std::size_t count{};
    void processMidi(const engine::MidiOutput& m) noexcept override{if(count<data.size() && m.data.size()==2){tracks[count]=m.trackId;ids[count]=m.id;frames[count]=m.sampleFrame;data[count++]={m.status,m.data[0],m.data[1]};}}
    bool note(int pitch) const{for(std::size_t i=0;i<count;++i)if((data[i][0]&0xf0)==0x90 && data[i][1]==pitch && data[i][2])return true;return false;}
    bool off(int pitch) const{for(std::size_t i=0;i<count;++i)if((data[i][0]&0xf0)==0x80 && data[i][1]==pitch)return true;return false;}
};
void arrangerUi(const std::filesystem::path& directory)
{
    auto audio=std::make_unique<engine::AudioEngine>();CommandService c(*audio,directory/"presets",directory/"samplers");const auto styles=c.arrangerStyles();auto pop=std::find_if(styles.begin(),styles.end(),[](const auto& s){return s.id=="pop";});check(pop!=styles.end(),"Shipped style exists");check(c.execute(LoadArrangerStyle{pop->path}).ok()&&c.execute(SetTempo{400}).ok(),"Arranger UI fixture");check(audio->prepare(48000)&&audio->waitForGraph(c.snapshot().revision),"Arranger UI graph");std::array<float,256> left{},right{};audio->render(left.data(),right.data(),0);
    ui::MainComponent main(c,directory/"workspace");juce::DocumentWindow window("OpenDAW Arranger QA",juce::Colour(0xff171a20),juce::DocumentWindow::allButtons);window.setUsingNativeTitleBar(true);window.setContentNonOwned(&main,false);window.centreWithSize(1280,980);main.setBounds(0,0,1280,940);window.setVisible(true);
    ui::KeyboardArrangerView* view=nullptr;for(auto* child:main.getChildren())if(auto* found=dynamic_cast<ui::KeyboardArrangerView*>(child))view=found;check(view&&view->runSmokeTest(),"Scrollable arranger and pinned keyboard");main.resized();
    std::function<juce::TextButton*(juce::Component&,const juce::String&)> button=[&](juce::Component& parent,const juce::String& name)->juce::TextButton*{if(auto* b=dynamic_cast<juce::TextButton*>(&parent);b&&b->getButtonText()==name)return b;for(auto* child:parent.getChildren())if(auto* b=button(*child,name))return b;return nullptr;};
    // Match the production catalog rather than an obsolete ASCII spelling.
    // A missing/changed control must fail the assertion, never dereference null.
    const auto click=[&](const char* key)
    {
        auto* control=button(*view,ui::l10n::tr(key));
        if(!control || !control->onClick)throw std::runtime_error(std::string("Arranger control missing: ")+key);
        check(control->isEnabled(),"Arranger action is enabled");
        control->onClick();
    };
    ui::MidiInputRouter router(c,directory/"midi.map");for(int pitch:{48,52,55})router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,pitch,juce::uint8(100)));audio->render(left.data(),right.data(),256);
    click("common.start");
    struct Heartbeat:juce::Timer
    {
        int beats{};
        double last=juce::Time::getMillisecondCounterHiRes(),maximum{},maxGapStarted{};
        std::array<double,100> arrivals{};
        void timerCallback() override
        {
            const auto now=juce::Time::getMillisecondCounterHiRes(),gap=now-last;
            if(gap>maximum){maximum=gap;maxGapStarted=last;}
            if(std::size_t(beats)<arrivals.size())arrivals[std::size_t(beats)]=now;
            last=now;++beats;
        }
    } heartbeat;
    heartbeat.startTimer(10);std::atomic<int> blocks{};
    std::jthread render([&](std::stop_token stop){std::array<float,256> l{},r{};while(!stop.stop_requested()){audio->render(l.data(),r.data(),256);++blocks;std::this_thread::sleep_for(std::chrono::milliseconds(5));}});
    const auto measureStart=juce::Time::getMillisecondCounterHiRes();
    const auto diagnosticStart=diagnostics::monotonicMicroseconds();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(700);
    std::cout<<"ARRANGER_PROGRESS elapsed_ms="<<juce::Time::getMillisecondCounterHiRes()-measureStart<<" heartbeat_ticks="<<heartbeat.beats<<" heartbeat_max_ms="<<heartbeat.maximum<<" audio_blocks="<<blocks.load()<<" foreground="<<juce::Process::isForegroundProcess()<<std::endl;
    std::cout<<"ARRANGER_HEARTBEAT_TRACE window_start_us="<<diagnosticStart
             <<" maximum_gap_offset_ms="<<heartbeat.maxGapStarted-measureStart<<" offsets_ms=";
    for(std::size_t i=0;i<std::min(std::size_t(heartbeat.beats),heartbeat.arrivals.size());++i)
        std::cout<<(i?",":"")<<heartbeat.arrivals[i]-measureStart;
    std::cout<<std::endl;
    check(heartbeat.beats>=30&&blocks>=80,"Arranger GUI heartbeat alongside render");check(c.arrangerStatus().chord.valid&&c.arrangerStatus().running,"GUI live chord and accompaniment status");
    click("keyboard.record_performance");juce::MessageManager::getInstance()->runDispatchLoopUntil(700);click("keyboard.stop_recording");juce::MessageManager::getInstance()->runDispatchLoopUntil(120);check(c.arrangerStatus().takeReady,"GUI take ready");
    auto image=main.createComponentSnapshot(main.getLocalBounds());juce::PNGImageFormat png;juce::FileOutputStream out(juce::File(juce::String((directory/"keyboard-arranger.png").string())));out.setPosition(0);out.truncate();check(png.writeImageToStream(image,out),"Arranger GUI snapshot");
    click("keyboard.commit_take");juce::MessageManager::getInstance()->runDispatchLoopUntil(120);check(c.arrangerCommitInfo().generatedNotes>0&&!c.arrangerSettings().enabled,"GUI commit is editable DAW MIDI");
    render.request_stop();render.join();heartbeat.stopTimer();window.setVisible(false);window.setContentNonOwned(nullptr,false);
    std::ofstream report(directory/"gui-results.txt");report<<"gui_heartbeat="<<heartbeat.beats<<" audio_blocks="<<blocks<<" committed_generated_notes="<<c.arrangerCommitInfo().generatedNotes<<" simulated_input=1\n";
}
void keyboardUi(const std::filesystem::path& directory)
{
    auto audio=std::make_unique<engine::AudioEngine>();CommandService c(*audio,directory/"instruments",directory/"samplers");
    KeyboardCommand zone;zone.action=KeyboardCommand::Action::create;zone.zone.name="Piano";check(c.execute(zone).ok(),"Keyboard GUI zone");
    zone.zone.name="Strings";check(c.execute(zone).ok(),"Keyboard GUI layer");KeyboardCommand mode;mode.enabled=true;check(c.execute(mode).ok(),"Keyboard GUI mode");
    check(audio->prepare(48000) && audio->waitForGraph(c.snapshot().revision),"Keyboard GUI graph");std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);
    ui::MidiInputRouter router(c);ui::KeyboardPerformanceView panel(c,router);check(panel.runSmokeTest(),"Scrollable layout across sizes");
    router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,60,juce::uint8(100)));audio->render(l.data(),r.data(),256);check(c.keyboardKeyDown(60) && c.keyboardZoneActivity(0)==1 && c.keyboardZoneActivity(1)==1,"Real router callback fans out to layers");
    router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOff(1,60));audio->render(l.data(),r.data(),256);check(!c.keyboardKeyDown(60),"Input note display clears");
    ui::MainComponent main(c,directory/"workspace");for(auto size:{juce::Point<int>{900,700},juce::Point<int>{1280,900}}){main.setSize(size.x,size.y);check(main.hasValidLayout(),"Production performance layout");}
    auto image=main.createComponentSnapshot(main.getLocalBounds());juce::PNGImageFormat png;juce::FileOutputStream out(juce::File(juce::String((directory/"keyboard-performance.png").string())));out.setPosition(0);out.truncate();check(png.writeImageToStream(image,out),"Keyboard screenshot");
    std::function<juce::TextButton*(juce::Component&)> findSampler=[&](juce::Component& root)->juce::TextButton*{if(auto* b=dynamic_cast<juce::TextButton*>(&root);b && b->getButtonText()=="Sampler")return b;for(auto* child:root.getChildren())if(auto* result=findSampler(*child))return result;return nullptr;};
    auto* samplerButton=findSampler(main);check(samplerButton && samplerButton->onClick,"Sampler assignment UI exists");samplerButton->onClick();check(c.tracks().items.front().instrument.kind==InstrumentKind::sampler,"Performance Sampler button assigns a real editable sampler before opening");
    auto menu=main.getMenuForIndex(10,"Modus");int daw{};for(juce::PopupMenu::MenuItemIterator i(menu,true);i.next();)if(i.getItem().text=="DAW")daw=i.getItem().itemID;
    check(daw!=0,"Mode menu exists");main.menuItemSelected(daw,10);check(!c.keyboardPerformance().enabled && c.tracks().items.size()==2 && main.hasValidLayout(),"DAW return preserves instruments and layout");
}
void testUi(const std::filesystem::path& directory)
{
    auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio);
    auto track=commands.execute(AddTrack{TrackKind::midi,"MIDI pitch QA"}).id;
    const auto clip=commands.execute(AddMidiClip{track,{1,1,0},3840}).id;
    check(commands.execute(CreateNotes{clip,{{60,0,960,100,1}}}).ok(),"Create UI note 60");
    check(audio->prepare(48000) && audio->waitForGraph(commands.snapshot().revision),"Initial UI live graph");
    ui::MidiInputRouter router(commands);router.setTrack(track);ui::MidiSettings panel(commands,router);
    panel.onDisplayChanged=[&]{check(writeWorkspacePreference(directory/"midi.preference",Workspace::classic,commands.middleCOctave()).ok(),"Persist display from UI");};
    check(panel.runSmokeTest(),"MIDI options / virtual keyboard / transpose controls");
    ui::PianoRollView piano(commands);check(piano.openClip(clip),"Open piano roll");
    const auto revision=commands.snapshot().revision;
    for(int octave:{3,4}){commands.setMiddleCOctave(octave);piano.refresh();check(piano.displayedNote(60)==(octave==3?"C3":"C4") && commands.notes(clip).items[0].pitch==60,"Piano and virtual keyboard convention");}
    check(commands.snapshot().revision==revision,"Display-only piano changes preserve revision");
    check(audio->waitForGraph(commands.snapshot().revision),"UI live graph ready");
    std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);
    std::array<engine::MidiRecord,64> records{};const auto virtualCount=audio->drainMidi(records);int virtualOns=0;for(std::size_t i=0;i<virtualCount;++i)if(records[i].on && records[i].pitch==60 && records[i].channel==1)++virtualOns;check(virtualOns==2,"Virtual keyboard dispatches raw note 60 under both conventions");
    router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(2,60,static_cast<juce::uint8>(100)));
    audio->render(l.data(),r.data(),256);const auto n=audio->drainMidi(records);bool sixty=false;for(std::size_t i=0;i<n;++i)sixty|=records[i].on && records[i].pitch==60 && records[i].channel==2;check(sixty,"Actual hardware callback entry routes raw MIDI 60");
    router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOff(2,60));audio->render(l.data(),r.data(),256);
    check(commands.execute(Play{}).ok(),"Start for MIDI transport stop");
    audio->render(l.data(),r.data(),256);check(audio->telemetry().peakLeft>.01f,"MIDI transport fixture audible");
    router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::midiStop());
    juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
    audio->render(l.data(),r.data(),256);
    check(!audio->isPlaying() && audio->telemetry().peakLeft==0,"MIDI realtime Stop uses the normal PCM stop");
    check(commands.execute(Play{}).ok(),"Restart for MMC Stop");
    audio->render(l.data(),r.data(),256);
    router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::midiMachineControlCommand(juce::MidiMessage::mmc_stop));
    juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
    audio->render(l.data(),r.data(),256);
    check(!audio->isPlaying() && audio->telemetry().peakLeft==0,"MIDI Machine Control Stop uses the same path");
    panel.setSize(780,430);auto screenshot=panel.createComponentSnapshot(panel.getLocalBounds());juce::PNGImageFormat png;const auto screenshotPath=(directory/"midi-options.png").u8string();juce::FileOutputStream out(juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(screenshotPath.c_str()))));check(png.writeImageToStream(screenshot,out),"Save MIDI options snapshot");
    {
        // Exercise the actual Options > MIDI entry and its window lifecycle.
        ui::MainComponent main(commands,directory/"midi.preference");const auto options=main.getMenuForIndex(8,"Optionen");int action{};
        for(juce::PopupMenu::MenuItemIterator item(options,true);item.next();)if(item.getItem().text=="MIDI...")action=item.getItem().itemID;
        check(commands.execute(Seek{0}).ok(),"Prepare keyboard transport check");
        const juce::KeyPress space(juce::KeyPress::spaceKey);
        check(main.keyPressed(space),"Space starts the main transport");
        audio->render(l.data(),r.data(),256);check(audio->telemetry().peakLeft>.01f,"Keyboard transport starts real audio");
        check(main.keyPressed(space),"Space stops the main transport");
        audio->render(l.data(),r.data(),256);
        check(!audio->isPlaying() && audio->telemetry().peakLeft==0,"Keyboard Stop silences PCM");
        check(action!=0,"Production Options MIDI entry");main.menuItemSelected(action,8);juce::DocumentWindow* midiWindow=nullptr;
        auto& desktop=juce::Desktop::getInstance();for(int i=0;i<desktop.getNumComponents();++i)if(auto* window=dynamic_cast<juce::DocumentWindow*>(desktop.getComponent(i));window && window->getName()=="OpenDAW - MIDI")midiWindow=window;
        check(midiWindow && midiWindow->isVisible() && !midiWindow->isCurrentlyModal(),"Production MIDI utility stays nonmodal beside native editors");
    }
    std::cout<<"PASS MIDI options, shared piano/keyboard names, display preference, UI transpose undo/redo, hardware callback\n";
}
juce::TextButton* button(juce::Component& root,const juce::String& text)
{
    if(auto* b=dynamic_cast<juce::TextButton*>(&root);b && b->getButtonText()==text)return b;
    for(auto* child:root.getChildren())if(auto* b=button(*child,text))return b;
    return nullptr;
}
juce::ToggleButton* recordToggle(juce::Component& root)
{
    if(auto* toggle=dynamic_cast<juce::ToggleButton*>(&root);toggle && toggle->getButtonText()=="R")return toggle;
    for(auto* child:root.getChildren())if(auto* toggle=recordToggle(*child))return toggle;
    return nullptr;
}
void recordingUi(const std::filesystem::path& directory)
{
    auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio);
    const auto track=commands.execute(AddTrack{TrackKind::midi,"Recording GUI"}).id;
    check(commands.execute(SetRecordArm{0,0}).ok(),"Select virtual recording source");
    check(audio->prepare(48000) && audio->waitForGraph(commands.snapshot().revision),"Recording UI engine");
    std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);
    ui::MainComponent main(commands,directory/"recording.preference");main.setSize(1440,1100);
    auto* record=button(main,"Record");auto* arm=button(main,"Arm MIDI");auto* stop=button(main,"Stop");
    check(record && arm && stop && !record->isEnabled() && arm->isEnabled(),"Recording UI initially disarmed");
    arm->onClick();check(record->isEnabled() && commands.midiRecordingStatus().armedTrack==track,"Arm enables actual transport");
    auto* mixerArm=recordToggle(main);check(mixerArm && mixerArm->isEnabled() && mixerArm->getToggleState(),"Existing mixer R shares MIDI readiness");
    mixerArm->onClick();check(!commands.midiRecordingStatus().armedTrack && !record->isEnabled(),"Mixer R disarms transport");arm->onClick();
    record->onClick();check(commands.midiRecordingStatus().recording && record->getButtonText()=="REC" && record->findColour(juce::TextButton::buttonColourId)==juce::Colours::red,"Red recording state");
    {auto snapshot=main.createComponentSnapshot(main.getLocalBounds());juce::PNGImageFormat png;
    juce::FileOutputStream output(juce::File(juce::String((directory/"recording-active.png").string())));check(png.writeImageToStream(snapshot,output),"Red recording artifact");}
    struct Heartbeat:juce::Timer{unsigned beats{};void timerCallback() override{++beats;}} heartbeat;heartbeat.startTimer(10);
    std::atomic<unsigned> blocks{};std::atomic<bool> inputOk{true};
    {
        std::jthread render([&](std::stop_token token)
        {
            std::array<float,256> left{},right{};auto next=std::chrono::steady_clock::now();
            while(!token.stop_requested())
            {
                const auto i=blocks.load();
                if(i%10==0 && !audio->sendLiveMidi(track,0x90,60,100,0))inputOk=false;
                if(i%10==5 && !audio->sendLiveMidi(track,0x90,60,0,0))inputOk=false;
                audio->render(left.data(),right.data(),256);++blocks;next+=std::chrono::microseconds(5333);std::this_thread::sleep_until(next);
            }
        });
        const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(800);
        while(std::chrono::steady_clock::now()<until)juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
        stop->onClick();render.request_stop();
    }
    heartbeat.stopTimer();const auto status=commands.midiRecordingStatus();
    check(inputOk && blocks>=80 && heartbeat.beats>=25,"GUI heartbeat and audio rendering progress simultaneously");
    check(!status.recording && status.clipId && status.notes>=8,"Transport Stop commits concurrent take");
    ui::PianoRollView piano(commands);check(piano.openClip(status.clipId) && commands.notes(status.clipId).items.size()>=8,"Recorded clip opens in piano roll");
    check(commands.execute(Undo{}).ok() && commands.snapshot().clipCount==0 && commands.execute(Redo{}).ok(),"UI take undo/redo");
    auto snapshot=main.createComponentSnapshot(main.getLocalBounds());juce::PNGImageFormat png;
    juce::FileOutputStream output(juce::File(juce::String((directory/"recording-ui.png").string())));check(png.writeImageToStream(snapshot,output),"Recording UI artifact");
    ui::MidiInputRouter stale(commands);stale.setTrack(track);ProjectSaveSnapshot saved;
    check(commands.prepareProjectSave(saved).ok() && commands.installLoadedProject({},saved.project,commands.snapshot().revision).ok(),"Install new project generation");
    check(!stale.virtualNote(60,100,true),"Old router cannot target reused track IDs after project switch");
    stale.setTrack(track);check(stale.virtualNote(60,100,true),"Explicit route selection re-enables new project input");commands.panicLiveMidi();
    std::ofstream report(directory/"recording-ui-results.txt");report<<"gui_heartbeat="<<heartbeat.beats<<" audio_blocks="<<blocks<<" notes="<<status.notes<<"\n";
}
struct HostFixture
{
    Capture capture;std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();
    CommandService commands{*audio};std::shared_ptr<plugins::Vst3Host> host;
    explicit HostFixture(const std::filesystem::path& directory):commands(*audio,directory/"presets",directory/"samplers")
    {
        const auto scanner=fixtures::scannerExecutable();
        audio->setMidiSink(&capture);audio->prepare(48000);host=std::make_shared<plugins::Vst3Host>(directory/"host",std::filesystem::u8path(scanner.getFullPathName().toStdString()));host->connect(&commands);commands.setPluginController(host.get());audio->setPluginFactory(host);
    }
    ~HostFixture(){host->closeEditors();host->connect(nullptr);commands.setPluginController(nullptr);audio->setPlaying(false);std::array<float,32> l{},r{};audio->render(l.data(),r.data(),32);audio->setPluginFactory({});audio->shutdown();host->drainDisposals();}
    ObjectId command(const Command& c){const auto result=commands.execute(c);check(result.ok(),errorMessage(result.error));return result.id;}
    void ready()
    {
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(30);bool ok=false;
        do{juce::MessageManager::getInstance()->runDispatchLoopUntil(2);ok=audio->waitForGraph(commands.snapshot().revision,std::chrono::milliseconds(1));}while(!ok && std::chrono::steady_clock::now()<end);
        check(ok,"Native host graph ready");float l=0,r=0;audio->render(&l,&r,0);
        // Prepared is not adopted: an old native graph may still be completing
        // its bounded release transition. Wait for the actual audio revision.
        std::array<float,64> left{},right{};
        while(audio->telemetry().activeRevision!=commands.snapshot().revision && std::chrono::steady_clock::now()<end)
        {audio->render(left.data(),right.data(),int(left.size()));juce::MessageManager::getInstance()->runDispatchLoopUntil(1);}
        check(audio->telemetry().activeRevision==commands.snapshot().revision,"Native host graph adopted by audio thread");
    }
};
#if JUCE_WINDOWS
#include "ArrangerVst3Cases.h"
#include "Phase5aVst3Case.h"
#include "DynamicVst3Case.h"
#endif
void transportStopVst3(HostFixture& f,const juce::StringArray& args,const std::filesystem::path& directory)
{
    const bool isolated=args[1].endsWith("isolated");
    const auto module=juce::File(args[2].unquoted());
    if(isolated)f.host->isolatedModules({module.getFileName().toStdString()});
    f.command(PluginAction{PluginActionKind::rescan,0,{module.getFullPathName().toStdString()}});
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(25);
    do{juce::MessageManager::getInstance()->runDispatchLoopUntil(2);}
    while((f.host->scanProgress().state==PluginOperationState::running || f.host->scanProgress().state==PluginOperationState::cancelling)
          && std::chrono::steady_clock::now()<deadline);
    std::ofstream report(directory/"stop-pcm.txt");
    report<<"requested_mode="<<(isolated?"local_isolated":"native")<<std::endl;
    model::PluginDescription description;
    for(const auto& entry:f.host->catalog())
        if(entry.processValidated && entry.description.instrument)
        {description=entry.description;break;}
    if(description.key.empty())report<<"blocked=scanner returned no validated instrument"<<std::endl;
    check(!description.key.empty(),"Scanner returned no validated instrument");
    const bool qa=description.vendor=="OpenDAW QA";
    report<<"instrument="<<description.name<<std::endl;
    const auto track=f.command(AddTrack{TrackKind::midi,"Transport stop VST3"});
    const auto clip=f.command(AddMidiClip{track,{1,1,0},3840});
    f.command(CreateNotes{clip,{{60,0,3200,106,1},{60,12,3000,95,1},{64,20,2800,106,1},{67,24,2800,106,2}}});
    const auto slot=f.command(PluginTransaction{{LoadPlugin{track,0,true,description}}});
    f.ready();
    auto status=[&]
    {
        for(const auto& item:f.host->statuses())if(item.slot==slot)return item;
        return PluginStatus{};
    };
    const auto initial=status();
    report<<"mode="<<initial.mode<<" loaded="<<initial.loaded<<" latency="<<initial.latency<<" message="<<initial.message<<std::endl;
    check(initial.loaded && initial.mode==(isolated?"local_isolated":"native"),"Selected VST3 mode loaded");
    auto takeState=[&]
    {
        f.command(PluginAction{PluginActionKind::capture,slot});
        std::vector<std::uint8_t> bytes;
        std::size_t offset=0;
        for(;;)
        {
            const auto part=f.commands.pluginState(slot,offset);
            check(part.result.ok(),"Capture VST3 state for comparison");
            bytes.insert(bytes.end(),part.items.begin(),part.items.end());
            if(!part.nextOffset)return bytes;
            offset=*part.nextOffset;
        }
    };
    const auto stateBefore=qa?takeState():std::vector<std::uint8_t>{};
    if(qa){check(!stateBefore.empty(),"Captured nonempty QA VST3 state");f.ready();}
    struct Pcm {float peak{};double energy{};unsigned nz{},last{};double maxStep{};};
    std::array<float,256> left{},right{};
    float previous{};
    auto measure=[&](const char* phase,int blocks)
    {
        Pcm pcm;auto next=std::chrono::steady_clock::now();
        for(int block=0;block<blocks;++block)
        {
            f.audio->render(left.data(),right.data(),int(left.size()));
            for(unsigned n=0;n<left.size();++n)
            {
                const auto l=left[n],r=right[n];
                check(std::isfinite(l) && std::isfinite(r),"Finite PCM from VST3");
                pcm.peak=std::max({pcm.peak,std::abs(l),std::abs(r)});
                pcm.energy+=double(l)*l+double(r)*r;
                pcm.nz+=unsigned(l!=0)+unsigned(r!=0);
                if(l!=0 || r!=0)pcm.last=block*unsigned(left.size())+n+1;
                pcm.maxStep=std::max(pcm.maxStep,std::abs(double(l)-previous));previous=l;
            }
            if(isolated){next+=std::chrono::microseconds(5333);std::this_thread::sleep_until(next);}
        }
        report<<phase<<" peak="<<pcm.peak<<" rms="<<std::sqrt(pcm.energy/(2*blocks*left.size()))
              <<" nonzero="<<pcm.nz<<" last_ms="<<pcm.last/48.0<<" max_step="<<pcm.maxStep
              <<" active="<<f.audio->telemetry().activeVoices<<" stopped_notes="<<f.audio->stoppedNotes()
              <<" dropped_midi_or_blocks="<<status().droppedMidi<<std::endl;
        return pcm;
    };
    check(f.audio->sendLiveMidi(track,0xb0,64,127,1),"Sustain input queued");
    f.command(Play{});
    const auto before=measure("playing_chord",48);
    if(before.peak<=1e-5)report<<"blocked=instrument or default preset has no audible PCM"<<std::endl;
    check(before.peak>1e-5,"Instrument or default preset has no audible PCM");
    f.command(Stop{});
    const auto stopped=measure("stopped",32);
    check(stopped.last<=4800 && f.audio->telemetry().activeVoices==0,"Stop silences PCM within 100 ms and clears held notes");
    f.command(Stop{});f.command(Stop{});
    check(measure("repeated_stop",20).nz==0,"Repeated stop leaves silence");
    if(qa)
    {
        check(takeState()==stateBefore,"QA component/controller state unchanged by Stop");
        report<<"plugin_state_equal=true bytes="<<stateBefore.size()<<std::endl;
        f.ready();
    }
    check(f.audio->sendLiveMidi(track,0x90,72,100,1),"New live key after stop queued");
    check(measure("live_after_stop",36).peak>1e-5,"Live playing remains audible");
    f.command(Stop{});
    check(measure("live_stopped",32).last<=4800,"Stop also releases a live note");
    f.command(Seek{0});f.command(Play{});
    check(measure("replay",36).peak>1e-5,"Playback restarts successfully");
    f.command(Stop{});f.command(Seek{3800});f.command(Play{});
    check(measure("rapid_stop_play_empty",36).nz==0,"Rapid replay at an empty position has no stale PCM");
    if(!qa)return;
    f.command(SetLoopRegion{0,480});f.command(SetAutoStopAtOut{true});f.ready();
    f.command(Stop{});f.command(Seek{0});f.command(Play{});
    check(measure("before_out_marker",32).peak>1e-5,"OUT-marker playback is audible");
    measure("out_marker_transition",22);
    check(!f.audio->isPlaying() && f.audio->lastStopReason()==engine::TransportStopReason::outMarker
          && measure("after_out_marker",20).nz==0,"OUT marker uses the same PCM stop");
    f.command(SetAutoStopAtOut{false});f.command(Seek{0});f.command(Play{});
    check(measure("before_project_switch",36).peak>1e-5,"Project still audible before switch");
    f.command(NewProject{});f.ready();
    check(measure("after_project_switch",32).last<=4800,"Project switch drops prior instrument audio");
}
void vst(const juce::StringArray& args,const std::filesystem::path& directory)
{
    if(args[1]=="stop_native" || args[1]=="stop_isolated")
    {HostFixture fixture(directory);transportStopVst3(fixture,args,directory);return;}
    const bool recording=args[1]=="recording";const bool arranger=args[1]=="arranger";const bool keyboard=args[1]=="keyboard";const bool traceCase=args[1].startsWith("arranger_trace_");const bool audition=args[1]=="audition";const bool dynamic=args[1]=="dynamic_parts";const bool qa=args[1]=="qa" || recording || keyboard || arranger || traceCase || audition || dynamic;juce::VST3PluginFormat format;juce::OwnedArray<juce::PluginDescription> descriptions;format.findAllTypesForFile(descriptions,args[2].unquoted());
    juce::PluginDescription* selected=nullptr;for(auto* description:descriptions)if(description->isInstrument && (qa || description->name=="FM8")){selected=description;break;}
    check(selected!=nullptr,"Requested VST3 instrument found");auto description=plugins::description(*selected);
    HostFixture f(directory);
    if(qa)
    {
        // Manifest-only discovery has no bus counts for the original QA module.
        // Obtain validated metadata from the real isolated scanner, not a guess.
        f.command(PluginAction{PluginActionKind::rescan,0,{args[2].unquoted().toStdString()}});
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(20);
        do{juce::MessageManager::getInstance()->runDispatchLoopUntil(2);}while((f.host->scanProgress().state==PluginOperationState::running || f.host->scanProgress().state==PluginOperationState::cancelling) && std::chrono::steady_clock::now()<end);
        bool validated=false;for(const auto& entry:f.host->catalog())if(entry.description.key==description.key && entry.processValidated){description=entry.description;validated=true;break;}
        check(validated,"QA scanner supplied validated bus metadata");
    }
#if JUCE_WINDOWS
    if(traceCase){arrangerVst3Cases(f,description,args[1].substring(15).toStdString(),directory);return;}
    if(audition){phase5aNativeAudition(f,description,directory);return;}
    if(dynamic){phase5cNativeParts(f,description,directory);return;}
#endif
    const auto track=f.command(AddTrack{TrackKind::midi,"Pitch instrument"});const auto clip=f.command(AddMidiClip{track,{1,1,0},3840});f.command(CreateNotes{clip,{{60,0,1920,100,1}}});const auto slot=f.command(PluginTransaction{{LoadPlugin{track,0,true,description}}});f.ready();
    bool loaded=false;for(const auto& status:f.host->statuses())if(status.slot==slot)loaded=status.loaded;check(loaded,"Native instrument loaded without modifying installation");
    if(arranger)
    {
        f.command(DeleteMidiClip{clip});const auto styles=f.commands.arrangerStyles();auto pop=std::find_if(styles.begin(),styles.end(),[](const auto& s){return s.id=="pop";});check(pop!=styles.end(),"Native arranger style");f.command(LoadArrangerStyle{pop->path});f.command(SetTempo{400});auto config=f.commands.arrangerSettings();for(auto& part:config.parts)part.enabled=false;config.parts[2].enabled=true;f.command(ArrangerEdit{config});f.command(PluginTransaction{{RemovePlugin{slot}}});auto instrument=f.command(PluginTransaction{{LoadPlugin{config.parts[2].trackId,0,true,description}}});f.ready();
        for(int n:{48,52,55})check(f.audio->sendLiveMidi(0,0x90,n,100,1),"Native arranger chord");f.command(ArrangerAction{engine::ArrangerOperation::start});std::array<float,256> l{},r{};double energy=0;for(int i=0;i<25;++i){f.audio->render(l.data(),r.data(),256);for(float sample:l)energy+=sample*sample;}
        check(energy>0&&f.capture.note(60)&&f.capture.note(64),"Actual VST3 accompaniment PCM and quality-aware notes");f.command(ArrangerAction{engine::ArrangerOperation::captureStart});for(int i=0;i<160;++i)f.audio->render(l.data(),r.data(),256);f.command(ArrangerAction{engine::ArrangerOperation::captureStop});f.audio->render(l.data(),r.data(),256);f.command(CommitArrangerToMidi{});f.ready();check(f.commands.arrangerCommitInfo().generatedNotes>0&&!f.commands.arrangerSettings().enabled,"Native generated MIDI committed without live doubling");
        const auto clips=f.commands.clips(config.parts[2].trackId).items;check(clips.size()==1,"Native accompaniment MIDI clip");const auto expected=f.commands.notes(clips[0].id).items.size();f.capture.count=0;f.command(Seek{0});f.command(Play{});for(int i=0;i<250;++i)f.audio->render(l.data(),r.data(),256);int ons=0;for(std::size_t i=0;i<f.capture.count;++i)if((f.capture.data[i][0]&0xf0)==0x90&&f.capture.data[i][2])++ons;check(ons==int(expected),"Committed VST3 MIDI plays once");f.command(Stop{});f.audio->render(l.data(),r.data(),256);std::cout<<"PASS real arranger VST3 and MIDI commit\n";return;
    }
    if(keyboard)
    {
        f.command(DeleteMidiClip{clip});KeyboardCommand mode;mode.enabled=true;f.command(mode);
        KeyboardCommand zone;zone.action=KeyboardCommand::Action::create;zone.zone.name="Native zone A";zone.zone.trackId=track;zone.zone.transpose=12;f.command(zone);
        const auto second=f.command(AddTrack{TrackKind::midi,"Native layer"});zone.zone.name="Native zone B";zone.zone.trackId=second;zone.zone.transpose=0;f.command(zone);
        f.command(PluginTransaction{{LoadPlugin{second,0,true,description}}});f.ready();
        std::array<float,256> left{},right{};check(f.audio->sendLiveMidi(0,0x90,60,100,1),"Native performance note accepted");f.audio->render(left.data(),right.data(),256);
        const auto presetName="Native Performance "+juce::Uuid().toString().toStdString();f.command(PerformancePreset{PerformancePreset::Action::save,presetName});
        check(f.capture.note(72) && f.capture.note(60),"Both independent native VST3 targets receive mapped notes");double energy=0;for(float sample:left)energy+=sample*sample;check(energy>0,"Native VST3 layers produce PCM");
        check(f.audio->sendLiveMidi(0,0xb0,64,127,1) && f.audio->sendLiveMidi(0,0x80,60,0,1),"Native performance sustain");f.audio->render(left.data(),right.data(),256);
        mode.enabled=false;f.command(mode);f.ready();for(int i=0;i<50;++i)f.audio->render(left.data(),right.data(),256);check(std::all_of(left.begin(),left.end(),[](float s){return std::abs(s)<1e-6f;}),"Mode change releases native layers and pedal");
        f.command(PerformancePreset{PerformancePreset::Action::load,presetName});f.ready();
        check(f.commands.keyboardPerformance().zones.size()==2,"Native preset restores two zones");unsigned loadedLayers=0;for(const auto& s:f.host->statuses())loadedLayers+=s.loaded;check(loadedLayers==2,"Native preset restores both plugin instances and states");
        std::cout<<"PASS keyboard native VST3: two isolated QA sine instances, mapped note and sustain/mode release\n";return;
    }
    if(recording)
    {
        f.command(DeleteMidiClip{clip});f.command(SetTrackMidiTranspose{track,12});f.command(SetPluginMidiTranspose{slot,12});f.ready();
        ui::MidiInputRouter router(f.commands);router.setTrack(track);f.commands.setMidiInputRoute(track,true);f.command(SetRecordArm{track,1});f.command(Record{});
        std::array<float,256> left{},right{};f.audio->render(left.data(),right.data(),0);f.capture.count=0;
        router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,60,static_cast<juce::uint8>(103)));
        double energy=0;for(int i=0;i<20;++i){f.audio->render(left.data(),right.data(),256);for(const auto x:left)energy+=x*x;}
        check(f.capture.note(84) && !f.capture.note(96) && energy>1e-8,"Native recording monitors once-transposed audible VST3");
        router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,60,static_cast<juce::uint8>(0)));
        const auto take=f.command(Stop{});const auto notes=f.commands.notes(take).items;
        check(notes.size()==1 && notes[0].pitch==60 && notes[0].velocity==103 && notes[0].zeroVelocityOff,"Native capture stores original note/velocity/release");
        f.ready();f.capture.count=0;f.command(Seek{0});f.command(Play{});energy=0;
        for(int i=0;i<24;++i){f.audio->render(left.data(),right.data(),256);for(const auto x:left)energy+=x*x;}
        check(f.capture.note(84) && !f.capture.note(96) && energy>1e-8,"Recorded native VST3 playback matches monitor pitch");f.command(Stop{});f.audio->render(left.data(),right.data(),256);
        check(f.commands.execute(SaveProject{directory/"native-recording.opendaw"}).ok(),"Save native take");
        std::ofstream report(directory/"recording-vst3-results.txt");report<<"raw_midi=60 track_offset=12 instrument_offset=12 monitor_midi=84 playback_midi=84 velocity=103 velocity_zero_off=1\n";
        return;
    }
    std::ofstream report(directory/"pitch-results.txt");report<<"plugin="<<description.name<<" plugin_octave_convention=unknown_not_auto_detected\n";
    for(const auto settings:{std::array{4,0,0},std::array{3,0,0},std::array{4,12,0},std::array{3,12,-12}})
    {
        f.commands.setMiddleCOctave(settings[0]);f.command(SetTrackMidiTranspose{track,settings[1]});f.command(SetPluginMidiTranspose{slot,settings[2]});f.ready();f.command(Seek{0});f.command(Play{});f.capture.count=0;
        std::array<float,256> left{},right{};int crossings=0;double energy=0;float previous=0;int frames=0;
        for(int block=0;block<100;++block){f.audio->render(left.data(),right.data(),256);for(auto sample:left){check(std::isfinite(sample),"Finite native PCM");if(frames>2400 && previous<=0 && sample>0)++crossings;if(frames>2400)energy+=sample*sample;previous=sample;++frames;}}
        const auto output=60+settings[1]+settings[2];check(f.capture.note(output),"Native plugin route receives exactly one final transpose");check(energy>1e-8,"Native instrument audible");const auto hz=crossings*48000.0/(frames-2401);
        if(qa)check(std::abs(hz-440*std::pow(2.0,(output-69)/12.0))<4,"QA sine audio confirms actual transposed pitch");
        report<<"display="<<midiNoteName(60,settings[0])<<" source_midi=60 track="<<settings[1]<<" instrument="<<settings[2]<<" output_midi="<<output<<" qa_frequency_hz="<<(qa?hz:-1)<<'\n';
        f.command(Stop{});f.audio->render(left.data(),right.data(),256);
    }
    // Real native runtime: a sustained live note must be released using its OLD
    // output pitch before adopting another transpose, even with transport stopped.
    std::array<float,256> left{},right{};
    check(f.audio->sendLiveMidi(track,0xb0,64,127,1) && f.audio->sendLiveMidi(track,0x90,60,100,1),"Native sustained live input accepted");f.audio->render(left.data(),right.data(),256);
    check(f.audio->sendLiveMidi(track,0x80,60,0,1),"Native live release accepted");f.audio->render(left.data(),right.data(),256);
    const auto writeTrace=[&](const char* phase){std::ofstream out(directory/(std::string("transpose-")+phase+".csv"));out<<"status,first,second,track,id,frame\n";for(std::size_t i=0;i<f.capture.count;++i)out<<f.capture.data[i][0]<<','<<f.capture.data[i][1]<<','<<f.capture.data[i][2]<<','<<f.capture.tracks[i]<<','<<f.capture.ids[i]<<','<<f.capture.frames[i]<<'\n';};
    writeTrace("before");f.capture.count=0;
    f.command(SetTrackMidiTranspose{track,24});f.ready();writeTrace("after");std::ofstream(directory/"transpose-revisions.txt")<<"requested="<<f.commands.snapshot().revision<<" active="<<f.audio->telemetry().activeRevision<<'\n';check(f.capture.off(60),"Transpose change releases old native sustained note");
    for(int i=0;i<20;++i)f.audio->render(left.data(),right.data(),256);
    if(qa)check(std::all_of(left.begin(),left.end(),[](auto sample){return std::abs(sample)<1e-6f;}),"QA native sustain ended without hanging notes");
    f.capture.count=0;check(f.audio->sendLiveMidi(track,0x80,60,0,1) && f.audio->sendLiveMidi(track,0x90,60,100,1),"Old release then new native key");f.audio->render(left.data(),right.data(),256);check(f.capture.note(72),"New live key uses track 24 plus instrument -12 once");
    f.audio->sendLiveMidi(track,0x80,60,0,1);f.audio->render(left.data(),right.data(),256);
    report<<"sustained_live_old_pitch_released=60 new_live_output=72\n";
    std::cout<<"PASS native MIDI pitch "<<description.name<<"; plugin octave convention remains unknown\n";
}
}
bool runMidiPitchIntegrationTests(const juce::StringArray& args)
{
    try
    {
        const bool arrangerMode=args[0]=="--keyboard-arranger-ui-test";const bool keyboardMode=args[0]=="--keyboard-ui-test";const bool recordingMode=args[0]=="--midi-recording-ui-test";const bool uiMode=args[0]=="--midi-pitch-ui-test" || recordingMode || keyboardMode || arrangerMode;check(args.size()==(uiMode?2:4) || (arrangerMode&&args.size()==3),"MIDI pitch integration arguments");
        if(arrangerMode&&args.size()==3)check(ui::l10n::Localization::instance().setLanguage(args[2]),"Requested arranger test language exists");
        const auto directory=std::filesystem::u8path(args[uiMode?1:3].unquoted().toStdString());std::filesystem::create_directories(directory);
        opendaw::diagnostics::configure(directory/"diagnostics");
        if(arrangerMode)arrangerUi(directory);else if(keyboardMode)keyboardUi(directory);else if(recordingMode)recordingUi(directory);else if(uiMode)testUi(directory);else vst(args,directory);return true;
    }catch(const std::exception& error){std::cerr<<"MIDI pitch integration: "<<error.what()<<'\n';return false;}
}
