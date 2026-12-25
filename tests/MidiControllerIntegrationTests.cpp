#include "PluginTestFixtures.h"
#include "MidiControllerIntegrationTests.h"
#include "WaveFixtures.h"
#include <opendaw/ui/MidiSettings.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/plugins/Vst3Host.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <thread>
namespace
{
using namespace opendaw;using namespace control;using namespace model;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<class F> void until(F done,int ms=30000){const auto end=juce::Time::getMillisecondCounterHiRes()+ms;while(!done() && juce::Time::getMillisecondCounterHiRes()<end)juce::MessageManager::getInstance()->runDispatchLoopUntil(5);check(done(),"message-thread deadline");}
template<class T> T* find(juce::Component& root,const juce::String& id){if(auto* c=dynamic_cast<T*>(&root);c && c->getComponentID()==id)return c;for(auto* child:root.getChildren())if(auto* c=find<T>(*child,id))return c;return nullptr;}
juce::TextButton& button(juce::Component& root,const juce::String& text){if(auto* b=dynamic_cast<juce::TextButton*>(&root);b && b->getButtonText()==text)return *b;for(auto* child:root.getChildren()){try{return button(*child,text);}catch(const std::runtime_error&){}}throw std::runtime_error("button not found: "+text.toStdString());}
juce::ComboBox* musicalTrack(juce::Component& root)
{for(auto* child:root.getChildren()){if(auto* c=dynamic_cast<juce::ComboBox*>(child);c && c->getTitle()==juce::String::fromUTF8("MIDI-Zielspur für virtuelle Tastatur und MIDI-Eingang"))return c;if(auto* c=musicalTrack(*child))return c;}return nullptr;}
juce::DocumentWindow* midiWindow()
{auto& desktop=juce::Desktop::getInstance();for(int i=0;i<desktop.getNumComponents();++i)if(auto* w=dynamic_cast<juce::DocumentWindow*>(desktop.getComponent(i));w && w->getName()=="OpenDAW - MIDI")return w;return nullptr;}
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService commands;ui::MidiInputRouter router;
    ObjectId track{};std::array<float,256> l{},r{};double clock{};
    explicit Fixture(const std::filesystem::path& directory):commands(*audio,directory/"presets"),router(commands,directory/"controller.map")
    {
        std::filesystem::create_directories(directory);track=commands.execute(AddTrack{TrackKind::midi,"Synthetischer S61 MIDI-Learn-Test"}).id;
        check(audio->prepare(48000),"prepare");ready();router.setTrack(track);commands.setControllerChannel(track);
        router.controllers().configure("KOMPLETE KONTROL - 1","qa-synthetic-main-midi11",true,false);check(router.controllers().reset().ok(),"isolated empty defaults");router.controllers().poll(0);
    }
    void ready(){until([&]{const auto b=audio->buildStatus();return !b->building && !b->pluginsPending && b->revision==commands.snapshot().revision;});check(audio->buildStatus()->error.empty(),"graph build");audio->render(l.data(),r.data(),0);}
    void render(int blocks=1){while(blocks--)audio->render(l.data(),r.data(),256);}
    void cc(int number,int value,int channel=1){router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::controllerEvent(channel,number,value));router.controllers().poll(clock=juce::Time::getMillisecondCounterHiRes()*.001);render();}
    void bind(int cc,ControlKind kind,bool consume=false,MidiControlMode mode=MidiControlMode::absolute)
    {MidiControlBinding b;b.cc=static_cast<std::uint8_t>(cc);b.target.kind=kind;b.consume=consume;b.mode=mode;check(router.controllers().assign(b).ok(),"bind synthetic callback");}
};
void routerTest(const std::filesystem::path& directory)
{
    Fixture f(directory);f.bind(14,ControlKind::trackVolume);f.bind(112,ControlKind::trackMute,true,MidiControlMode::toggle);f.router.diagnostics().setEnabled(true);
    check(f.commands.execute(SetTrackMidiTranspose{f.track,12}).ok(),"transpose");f.ready();f.commands.setMidiInputRoute(f.track,true);check(f.commands.execute(SetRecordArm{f.track,1}).ok() && f.commands.execute(Record{}).ok(),"record while controllers active");f.render();
    f.router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,60,static_cast<juce::uint8>(101)));f.cc(64,127);f.cc(14,100);f.cc(112,127);f.cc(112,0);f.render(20);
    check(f.commands.midiRecordingStatus().recording,"controller movement cannot interrupt take");
    f.router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::pitchWheel(1,8192));f.router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::channelPressureChange(1,51));f.router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::aftertouchChange(1,60,38));
    f.router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOff(1,60,static_cast<juce::uint8>(23)));f.cc(64,0);f.render(5);
    std::array<engine::MidiRecord,1024> played{};const auto count=f.audio->drainMidi(played);check(std::any_of(played.begin(),played.begin()+count,[](const auto& r){return r.on && r.pitch==72;}),"one transpose retained");
    const auto stop=f.commands.execute(Stop{});check(stop.ok() && stop.id,"take and controller commit");f.ready();const auto notes=f.commands.notes(stop.id).items;check(notes.size()==1 && notes[0].pitch==60 && notes[0].velocity==101,"untransposed capture");
    const auto events=f.commands.midiEvents(stop.id).items;check(std::none_of(events.begin(),events.end(),[](const auto& e){return e.kind==MidiEventKind::cc && e.number==112;}),"explicitly consumed button not recorded");
    for(const auto kind:{MidiEventKind::cc,MidiEventKind::pitchBend,MidiEventKind::channelPressure,MidiEventKind::polyPressure})check(std::any_of(events.begin(),events.end(),[&](const auto& e){return e.kind==kind;}),"musical controllers preserved");
    f.router.diagnostics().poll();check(std::any_of(f.router.diagnostics().snapshot()->events.begin(),f.router.diagnostics().snapshot()->events.end(),[](const auto& e){return e.route==MidiDiagnosticRoute::controllerConsumed;}),"diagnostic monitor identifies explicit consume route");
}
void gui(const std::filesystem::path& directory)
{
    Fixture f(directory);juce::DocumentWindow window("OpenDAW MIDI Learn - synthetische QA",juce::Colours::black,juce::DocumentWindow::closeButton);auto* panel=new ui::MidiSettings(f.commands,f.router);window.setContentOwned(panel,true);window.setVisible(true);panel->showMidiLearn({ControlKind::trackVolume,f.track});
    f.cc(14,7);until([&]{return f.router.controllers().status().candidate;});juce::MessageManager::getInstance()->runDispatchLoopUntil(120);
    button(*panel,ui::l10n::tr("midi_learn.assign")).onClick();check(f.router.controllers().profile().bindings.size()==1 && f.router.controllers().profile().bindings[0].cc==14,"actual MIDI Learn controls");f.cc(14,100);check(std::abs(f.commands.controlValue({ControlKind::trackVolume,f.track}).value-200.0/127)<1e-5,"learned UI target controls mixer");
    auto* channel=find<juce::ComboBox>(*panel,"midi-learn-channel");auto* cc=find<juce::ComboBox>(*panel,"midi-learn-cc");auto* kind=find<juce::ComboBox>(*panel,"midi-learn-kind");check(channel && cc && kind,"manual fields");channel->setSelectedId(2,juce::dontSendNotification);cc->setSelectedId(23,juce::dontSendNotification);kind->setSelectedId(2,juce::sendNotificationSync);button(*panel,ui::l10n::tr("midi_learn.assign")).onClick();check(f.router.controllers().profile().bindings.size()==2,"manual channel/CC assignment");f.cc(22,127,2);check(f.commands.controlValue({ControlKind::trackPan,f.track}).value==1,"manual binding independent");button(*panel,ui::l10n::tr("common.save")).onClick();MidiControllerProfile profile;check(readMidiControllerProfile(directory/"controller.map",profile).ok() && profile.bindings.size()==2,"UI persists mappings");
    struct Heartbeat:juce::Timer{double last=juce::Time::getMillisecondCounterHiRes(),gap{};unsigned count{};void timerCallback() override{const auto t=juce::Time::getMillisecondCounterHiRes();gap=std::max(gap,t-last);last=t;++count;}} heartbeat;heartbeat.startTimer(5);
    std::atomic<bool> done{};std::jthread audio([&](std::stop_token token){std::array<float,256> l{},r{};auto next=std::chrono::steady_clock::now();while(!token.stop_requested()){f.audio->render(l.data(),r.data(),256);next+=std::chrono::microseconds(5333);std::this_thread::sleep_until(next);}});
    std::jthread producer([&]{for(int i=0;i<600;++i){f.router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::controllerEvent(1,14,i%128));std::this_thread::sleep_for(std::chrono::milliseconds(1));}done=true;});
    const auto start=juce::Time::getMillisecondCounterHiRes();until([&]{return done.load() && juce::Time::getMillisecondCounterHiRes()-start>=1000;},15000);producer.join();audio.request_stop();audio.join();check(heartbeat.count>=5 && heartbeat.gap<1000,"GUI heartbeat under input/audio load");
    std::ofstream metrics(directory/"gui-load.txt");metrics<<"GUI_LOAD beats="<<heartbeat.count<<" max_gap_ms="<<heartbeat.gap<<" received="<<f.router.controllers().status().received<<'\n';std::cout<<"GUI_LOAD beats="<<heartbeat.count<<" max_gap_ms="<<heartbeat.gap<<'\n';
    const auto imageFile=juce::File(juce::String::fromUTF8((directory/"midi-learn.png").string().c_str()));juce::FileOutputStream image(imageFile);check(image.setPosition(0) && image.truncate().wasOk(),"truncate image");juce::PNGImageFormat png;check(png.writeImageToStream(panel->createComponentSnapshot(panel->getLocalBounds()),image),"UI screenshot");
    auto* list=find<juce::ListBox>(*panel,"midi-learn-list");check(list,"mapping list");list->selectRow(0);button(*panel,ui::l10n::tr("common.remove")).onClick();check(f.router.controllers().profile().bindings.size()==1,"single removal");button(*panel,"Standard: leer").onClick();check(f.router.controllers().profile().bindings.empty(),"reset empty defaults");button(*panel,ui::l10n::tr("midi_learn.reload")).onClick();check(f.router.controllers().profile().bindings.size()==2,"reload saved map");
    const auto other=f.commands.execute(AddTrack{TrackKind::midi,"Anderes Mixerziel"}).id;f.ready();
    {
        ui::MainComponent main(f.commands,directory/"routing.preference");auto* arranger=find<ui::ArrangerView>(main,"");auto* mixer=find<ui::MixerView>(main,"");check(arranger && mixer,"production mixer/arranger");arranger->selectTrack(f.track);
        int action{};const auto options=main.getMenuForIndex(8,"Optionen");for(juce::PopupMenu::MenuItemIterator item(options,true);item.next();)if(item.getItem().text=="MIDI...")action=item.getItem().itemID;check(action,"MIDI menu action");main.menuItemSelected(action,8);
        auto* first=midiWindow();check(first && musicalTrack(*first),"initial musical target");const auto original=musicalTrack(*first)->getText();first->closeButtonPressed();
        arranger->selectTrack(other);mixer->onMidiLearnRequested({ControlKind::trackVolume,other});auto* reopened=midiWindow();check(reopened && musicalTrack(*reopened) && musicalTrack(*reopened)->getText()==original,"mixer learn shortcut preserves existing musical input target");check(f.commands.controllerChannel()==other,"learn shortcut chooses separate mixer target");
    }
}
void vst(const juce::String& module,const juce::String& effectModule,const std::filesystem::path& directory)
{
    Fixture f(directory);const auto scanner=fixtures::scannerExecutable();auto host=std::make_shared<plugins::Vst3Host>(directory/"host",std::filesystem::u8path(scanner.getFullPathName().toStdString()));host->connect(&f.commands);f.commands.setPluginController(host.get());f.audio->setPluginFactory(host);
    struct Cleanup{Fixture& f;std::shared_ptr<plugins::Vst3Host>& h;~Cleanup(){f.commands.setPluginController(nullptr);h->connect(nullptr);f.audio->setPluginFactory({});f.audio->shutdown();h->drainDisposals();}} cleanup{f,host};
    check(f.commands.execute(PluginAction{PluginActionKind::scan,0,{module.unquoted().toStdString(),effectModule.unquoted().toStdString()}}).ok(),"QA scan");until([&]{return host->scanProgress().state!=PluginOperationState::running && host->scanProgress().state!=PluginOperationState::cancelling;});
    PluginDescription description;for(const auto& entry:host->catalog())if(entry.processValidated && entry.description.instrument)description=entry.description;check(!description.key.empty(),"validated QA instrument");const auto slot=f.commands.execute(PluginTransaction{{LoadPlugin{f.track,0,true,description}}}).id;check(slot,"load QA");f.ready();
    PluginDescription effectDescription;for(const auto& e:host->catalog())if(e.processValidated && !e.description.instrument)effectDescription=e.description;
    check(!effectDescription.key.empty(),"validated QA effect");const auto effectSlot=f.commands.execute(PluginTransaction{{LoadPlugin{f.track,0,false,effectDescription}}}).id;check(effectSlot,"load QA effect");f.ready();
    PluginParameterInfo gain;for(const auto& p:f.commands.pluginParameters(slot).items)if(p.name=="Gain")gain=p;check(!gain.id.empty(),"stable Gain parameter ID");
    MidiControlBinding binding;binding.cc=14;binding.target={ControlKind::pluginParameter,description.key,gain.id,true};check(f.router.controllers().assign(binding).ok(),"VST3 binding");binding.cc=112;binding.mode=MidiControlMode::toggle;binding.target.kind=ControlKind::pluginBypass;binding.target.parameter.clear();check(f.router.controllers().assign(binding).ok(),"bypass binding");
    f.router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,69,static_cast<juce::uint8>(100)));f.render(20);
    const auto energy=[&]{double e=0;for(int i=0;i<40;++i){f.render();for(const auto v:f.l)e+=v*v;}return e;};
    f.cc(14,32);f.render(10);const auto low=energy();f.cc(14,96);f.render(10);const auto high=energy();check(low>1e-8 && high/low>7 && high/low<11,"real QA PCM changes through VST3 parameter");check(std::abs(host->parameterInfo(slot,gain.id)->value-96.0/127)<1e-5,"actual plugin normalized value");
    f.cc(112,127);f.render(10);check(energy()<1e-9,"preview bypass fades to silence");f.cc(112,0);check(energy()<1e-9,"release does not toggle bypass");f.cc(112,127);f.render(10);check(energy()>low,"second rising edge restores plugin");
    PluginParameterInfo effectGain;for(const auto& p:f.commands.pluginParameters(effectSlot).items)if(p.name=="Gain")effectGain=p;check(!effectGain.id.empty(),"effect Gain ID");
    MidiControlBinding effectBinding;effectBinding.cc=22;effectBinding.target={ControlKind::pluginParameter,effectDescription.key,effectGain.id,false};check(f.router.controllers().assign(effectBinding).ok(),"effect parameter binding");effectBinding.cc=113;effectBinding.mode=MidiControlMode::toggle;effectBinding.target.kind=ControlKind::pluginBypass;effectBinding.target.parameter.clear();check(f.router.controllers().assign(effectBinding).ok(),"effect bypass binding");
    f.cc(22,32);f.render(10);const auto effectLow=energy();f.cc(113,127);f.render(10);const auto effectBypassed=energy();check(effectBypassed>effectLow*3,"actual effect bypass ignores attenuation");f.cc(113,0);check(energy()>effectLow*3,"effect release no second toggle");
    f.router.controllers().poll(f.clock+=1);f.ready();check(f.commands.execute(Undo{}).ok(),"VST3 gesture undo");f.ready();f.render(10);check(std::abs(host->parameterInfo(slot,gain.id)->value-.5)<1e-5,"undo restores real plugin base value");check(f.commands.execute(Redo{}).ok(),"VST3 redo");f.ready();f.render(10);check(std::abs(host->parameterInfo(slot,gain.id)->value-96.0/127)<1e-5,"redo restores native parameter");
    check(!f.commands.pluginSlots().items.back().enabled && f.commands.channelEffects(f.track).items.back().bypassed,"redo preserves slot and effect bypass metadata");
    PluginTransaction fill;for(std::size_t i=1;i<model::maxStoredPluginParameters;++i){fill.edits.push_back(SetPluginParameter{slot,"qa-limit-"+std::to_string(i),"Stored QA parameter",.5});if(fill.edits.size()==64){check(f.commands.execute(fill).ok(),"fill stored capacity in bounded batches");fill.edits.clear();}}
    if(!fill.edits.empty())check(f.commands.execute(fill).ok(),"fill remaining stored capacity");f.ready();
    PluginParameterInfo offset;for(const auto& p:f.commands.pluginParameters(slot).items)if(p.name=="Offset")offset=p;check(!offset.id.empty(),"native offset parameter");
    check(f.commands.execute(ControlGesture{ControlGestureAction::update,{ControlKind::pluginParameter,slot,offset.id},.25}).error==Error::limitExceeded,"reject unpersistable preview before applying it");
    check(!f.commands.controlGesturePending() && f.commands.execute(SetTempo{125}).ok(),"parameter limit cannot strand the command API");f.ready();
    std::ofstream report(directory/"vst3-results.txt");report<<"qa_low_energy="<<low<<" qa_high_energy="<<high<<" ratio="<<high/low<<" effect_low_energy="<<effectLow<<" effect_bypassed_energy="<<effectBypassed<<" stable_parameter_id="<<gain.id<<" bypass_edges=verified undo_redo=verified\n";
}

void dspWorkersVst3(const juce::String& module, const std::filesystem::path& directory, bool effects, bool isolated)
{
    using TestSources = engine::AudioEngine::DspTestSources;
    std::filesystem::create_directories(directory);
    const auto wave = directory / "dsp-worker-input.wav";
    if (effects)
        fixtures::wave(wave, 48000, 2, std::vector<float>(48000, .0625f));
    const auto run = [&](unsigned workers)
    {
        const auto root = directory / std::to_string(workers);
        std::filesystem::create_directories(root);
        auto audio = std::make_unique<engine::AudioEngine>();
        check(audio->configureDspTestWorkers(workers, effects ? TestSources::vst3Effects : TestSources::vst3Instruments),
              "Configure VST3 worker test");
        check(audio->prepare(48000), "Prepare VST3 worker test");
        CommandService commands(*audio, root / "presets");
        auto host = std::make_shared<plugins::Vst3Host>(root / "host",
            std::filesystem::u8path(fixtures::scannerExecutable().getFullPathName().toStdString()));
        host->connect(&commands);
        commands.setPluginController(host.get());
        audio->setPluginFactory(host);
        struct Cleanup
        {
            CommandService& commands;
            engine::AudioEngine& audio;
            plugins::Vst3Host& host;
            ~Cleanup()
            {
                commands.setPluginController(nullptr);
                host.connect(nullptr);
                audio.shutdown();
                audio.setPluginFactory({});
                host.drainDisposals();
            }
        } cleanup{commands, *audio, *host};
        const auto binary = juce::File(module.unquoted());
        if (isolated)
            host->isolatedModules({binary.getFileName().toStdString()});
        check(commands.execute(PluginAction{PluginActionKind::scan, 0, {module.unquoted().toStdString()}}).ok(),
              "Scan private QA VST3 module");
        until([&] { return host->scanProgress().state == PluginOperationState::completed; });
        PluginDescription description;
        for (const auto& entry : host->catalog())
            if (entry.processValidated && entry.description.instrument != effects)
                description = entry.description;
        check(!description.key.empty(), "Validated VST3 fixture");
        const auto send = [&](const Command& command)
        {
            const auto response = commands.execute(command);
            check(response.ok(), "VST3 worker project command");
            return response.id;
        };
        std::array<ObjectId, 2> slots{};
        for (unsigned index = 0; index < slots.size(); ++index)
        {
            const auto track = send(AddTrack{effects ? TrackKind::audio : TrackKind::midi, "DSP worker fixture"});
            if (effects)
                send(AttachAudioClip{track, {0, "Test source", {1, 1, 0}, 0, 48000, 2, 24000, fixtures::utf8(wave)}});
            else
            {
                const auto clip = send(AddMidiClip{track, {1, 1, 0}, 960});
                send(CreateNotes{clip, {{60 + int(index) * 7, 0, 576, 100, 1}}});
            }
            slots[index] = send(PluginTransaction{{LoadPlugin{track, 0, !effects, description}}});
            check(slots[index] != 0, "VST3 fixture instance created");
        }
        const auto ready = [&]
        {
            until([&]
            {
                const auto status = audio->buildStatus();
                return !status->building && !status->pluginsPending && status->revision == commands.snapshot().revision;
            });
            check(audio->buildStatus()->error.empty() && audio->buildStatus()->readiness.ready(), "VST3 render graph ready");
            audio->render(nullptr, nullptr, 0);
        };
        ready();
        const auto status = host->statuses();
        for (const auto id : slots)
            check(std::any_of(status.begin(), status.end(), [&](const auto& info)
                { return info.slot == id && info.loaded && (info.mode == "local_isolated") == isolated; }),
                "Expected VST3 backend mode");
        send(Play{});
        std::array<float, 480> left{}, right{};
        std::vector<float> pcm;
        pcm.reserve(60 * left.size());
        for (unsigned block = 0; block < 60; ++block)
        {
            audio->render(left.data(), right.data(), int(left.size()));
            pcm.insert(pcm.end(), left.begin(), left.end());
            if (isolated)
                juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
        }
        const auto stats = audio->dspTestStats();
        check((!workers || stats.quanta) && !stats.misses && !stats.blockedFrames, "VST3 worker dispatch completed");
        send(Stop{});
        audio->render(left.data(), right.data(), int(left.size()));
        for (const auto id : slots)
            send(PluginTransaction{{RemovePlugin{id}}});
        ready();
        check(commands.pluginSlots().items.empty(), "Unload processed VST3 instances");
        return pcm;
    };
    const auto serial = run(0);
    const auto parallel = run(2);
    double energySerial = 0, energyParallel = 0;
    for (std::size_t n = 0; n < serial.size(); ++n)
    {
        check(std::isfinite(serial[n]) && std::isfinite(parallel[n]), "Finite VST3 output");
        energySerial += serial[n] * serial[n];
        energyParallel += parallel[n] * parallel[n];
    }
    check(energySerial > .01 && energyParallel > .01, "Two actual VST3 fixtures produced audio");
    if (isolated)
        check(energyParallel / energySerial > .9 && energyParallel / energySerial < 1.1,
              "Isolated VST3 energy agrees across helper timing");
    else
        check(serial == parallel, "Deterministic native VST3 matches sample by sample");
    std::ofstream report(directory / "dsp-worker-vst3.txt");
    report << "serial_energy=" << energySerial << " parallel_energy=" << energyParallel
           << " pcm_equal=" << (serial == parallel) << " isolated=" << isolated << '\n';
}
}
bool runMidiControllerIntegrationTests(const juce::StringArray& args)
{
    try
    {
        check(args.size()==5,"mode, QA module, directory, QA effect");
        const auto directory=std::filesystem::u8path(args[3].unquoted().toStdString());
        if(args[1]=="router")routerTest(directory);
        else if(args[1]=="gui")gui(directory);
        else if(args[1]=="vst3")vst(args[2],args[4],directory);
        else if(args[1]=="dsp_vst3_instrument")dspWorkersVst3(args[2],directory,false,false);
        else if(args[1]=="dsp_vst3_effect")dspWorkersVst3(args[4],directory,true,false);
        else if(args[1]=="dsp_vst3_isolated")dspWorkersVst3(args[2],directory,false,true);
        else throw std::runtime_error("unknown mode");
        std::cout<<"PASS "<<args[1].toStdString()<<'\n';
        return true;
    }
    catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return false;}
}
