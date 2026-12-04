#include <opendaw/devices/MidiDevices.h>
#include "MidiInputDiagnosticsIntegrationTests.h"
#include <opendaw/ui/MidiSettings.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <thread>

namespace
{
using namespace opendaw;using namespace control;using namespace model;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Sink:engine::MidiSink
{
    std::array<bool,256> statuses{};
    void processMidi(const engine::MidiOutput& e) noexcept override{statuses[e.status]=true;}
};
void recording()
{
    Sink sink;
    auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio);
    check(audio->setMidiSink(&sink),"attach sink before prepare");
    const auto track=commands.execute(AddTrack{TrackKind::midi,"Diagnostic synthetic recording"}).id;
    check(audio->prepare(48000) && audio->waitForGraph(commands.snapshot().revision),"prepare recording");
    ui::MidiInputRouter router(commands);router.setTrack(track);router.diagnostics().setEnabled(true);
    commands.setMidiInputRoute(track,true);check(commands.execute(SetRecordArm{track,1}).ok(),"synthetic hardware arm");
    std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);check(commands.execute(Record{}).ok(),"record start");
    check(!router.setDiagnosticOnly(true),"cannot change input role during recording");
    const std::array<std::array<std::uint8_t,3>,8> data{{{0x92,60,100},{0xb2,64,127},{0xb2,1,66},{0xe2,0,64},{0xd2,49,0},{0xa2,60,38},{0xc2,12,0},{0x82,60,21}}};
    for(const auto& bytes:data){const auto type=bytes[0]&0xf0;juce::MidiMessage m(bytes.data(),type==0xc0 || type==0xd0?2:3,0);router.handleIncomingMidiMessage(nullptr,m);audio->render(l.data(),r.data(),256);}
    // Saturate only the observer while the musical callback keeps recording.
    const std::array<std::uint8_t,3> flood{0xb0,11,10};for(unsigned i=0;i<1000;++i)router.diagnostics().observe(flood,0,MidiDiagnosticRoute::diagnosticOnly,router.diagnostics().generation());
    router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::controllerEvent(3,64,0));audio->render(l.data(),r.data(),256);
    const auto stop=commands.execute(Stop{});check(stop.ok() && stop.id,"recording saved with overflowing monitor");
    router.diagnostics().poll();const auto snapshot=router.diagnostics().snapshot();check(snapshot->received==1009 && snapshot->queueOverflows>0 && snapshot->forwarded==9,"monitor does not consume capture queue");
    const auto notes=commands.notes(stop.id).items;const auto events=commands.midiEvents(stop.id).items;
    check(notes.size()==1 && notes[0].pitch==60 && notes[0].channel==3 && notes[0].releaseVelocity==21,"note recorded unchanged");
    for(const auto kind:{MidiEventKind::cc,MidiEventKind::pitchBend,MidiEventKind::channelPressure,MidiEventKind::polyPressure,MidiEventKind::programChange})
        check(std::any_of(events.begin(),events.end(),[&](const auto& e){return e.kind==kind;}),"controller recorded while monitoring");
    check(audio->waitForGraph(commands.snapshot().revision),"recorded graph");audio->render(l.data(),r.data(),0);sink.statuses={};
    check(commands.execute(Seek{0}).ok() && commands.execute(Play{}).ok(),"recorded playback");for(int i=0;i<30;++i)audio->render(l.data(),r.data(),256);
    for(const auto status:{0x92,0x82,0xb2,0xe2,0xd2,0xa2,0xc2})check(sink.statuses[status],"recorded channel messages replayed");
    check(commands.execute(Stop{}).ok(),"stop playback");check(router.setDiagnosticOnly(true),"diagnostic mode after stop");
    audio->render(l.data(),r.data(),0);std::array<engine::MidiRecord,1024> records{};(void)audio->drainMidi(records);
    router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,100,static_cast<juce::uint8>(120)));audio->render(l.data(),r.data(),256);
    check(audio->drainMidi(records)==0 && !commands.midiRecordingStatus().ready,"diagnostic-only notes never reach song; hardware recording unavailable");
}
juce::ToggleButton* toggle(juce::Component& c,const juce::String& text)
{for(auto* child:c.getChildren())if(auto* b=dynamic_cast<juce::ToggleButton*>(child);b && b->getButtonText()==text)return b;return nullptr;}
void gui(const juce::File& directory)
{
    auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio);ui::MidiInputRouter router(commands);check(router.setDiagnosticOnly(true),"safe GUI diagnostic role");
    juce::DocumentWindow window("OpenDAW MIDI monitor QA",juce::Colours::black,juce::DocumentWindow::closeButton);
    auto* panel=new ui::MidiSettings(commands,router);window.setContentOwned(panel,true);window.centreWithSize(panel->getWidth(),panel->getHeight());window.setVisible(true);
    auto* enabled=toggle(*panel,"MIDI-Diagnosemonitor");check(enabled && !enabled->getToggleState(),"monitor optional and initially off");enabled->setToggleState(true,juce::dontSendNotification);enabled->onClick();
    struct Heartbeat:juce::Timer{unsigned beats{};double last=juce::Time::getMillisecondCounterHiRes(),maxGap{};void timerCallback() override{const auto now=juce::Time::getMillisecondCounterHiRes();maxGap=std::max(maxGap,now-last);last=now;++beats;}} heartbeat;heartbeat.startTimer(10);
    std::atomic<bool> done{};std::jthread producer([&]{for(unsigned i=0;i<300;++i){router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::controllerEvent(2,1,i%128));std::this_thread::sleep_for(std::chrono::milliseconds(1));}done=true;});
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(8),minimum=std::chrono::steady_clock::now()+std::chrono::milliseconds(650);
    // A slow initial paint can consume the minimum observation interval.
    // Await the required beats as well, within the unchanged overall deadline.
    while(std::chrono::steady_clock::now()<until && (!done.load() || std::chrono::steady_clock::now()<minimum || heartbeat.beats<5))juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
    producer.join();router.diagnostics().poll();
    std::cout<<"GUI heartbeat beats="<<heartbeat.beats<<" max_gap_ms="<<heartbeat.maxGap<<" callbacks="<<router.diagnostics().snapshot()->received<<"\n";
    check(heartbeat.beats>=5 && heartbeat.maxGap<500 && router.diagnostics().snapshot()->received==300,"GUI heartbeat remains live during callback input");
    directory.createDirectory();juce::PNGImageFormat png;juce::FileOutputStream out(directory.getChildFile("midi-monitor.png"));check(out.setPosition(0) && out.truncate().wasOk(),"replace previous QA image");check(png.writeImageToStream(panel->createComponentSnapshot(panel->getLocalBounds()),out),"monitor screenshot");
    enabled->setToggleState(false,juce::dontSendNotification);enabled->onClick();check(!router.diagnostics().enabled() && panel->getHeight()==500,"optional monitor collapse");
    std::cout<<"GUI heartbeat beats="<<heartbeat.beats<<" callbacks=300\n";
}
juce::var endpoint(const juce::MidiDeviceInfo& d,const char* direction)
{auto* o=new juce::DynamicObject;o->setProperty("direction",direction);o->setProperty("name",d.name);o->setProperty("identifier",d.identifier);o->setProperty("opened",false);return o;}
void inventory(const juce::File& file)
{
    juce::Array<juce::var> rows;for(const auto& d:opendaw::devices::availableMidiInputs())rows.add(endpoint(d,"input"));for(const auto& d:opendaw::devices::availableMidiOutputs())rows.add(endpoint(d,"output"));
    file.getParentDirectory().createDirectory();check(file.replaceWithText(juce::JSON::toString(juce::var(rows))),"write enumeration");
}
// Explicit read-only diagnostic entry. It opens exactly the selected input,
// never an output, never prepares audio, never changes NI mode or user projects.
void observe(const juce::StringArray& args)
{
    check(args.size()>=4 && args[1].isNotEmpty() && args[1].containsOnly("0123456789") && args[2].isNotEmpty() && args[2].containsOnly("0123456789"),"observe requires numeric input index, duration seconds, output file");const auto index=args[1].getIntValue(),seconds=args[2].getIntValue();
    const auto inputs=opendaw::devices::availableMidiInputs();check(index>=0 && index<inputs.size() && seconds>=1 && seconds<=600,"explicit input/duration range");
    auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio);ui::MidiInputRouter router(commands);check(router.setDiagnosticOnly(true),"diagnostic-only role");router.diagnostics().setEnabled(true);
    const auto opened=router.open(inputs[index].identifier);juce::Array<juce::var> events;std::uint64_t sequence{},discarded{},sequenceGaps{};const auto start=juce::Time::getMillisecondCounterHiRes();
    if(opened)while(juce::Time::getMillisecondCounterHiRes()-start<seconds*1000.0)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(25);router.diagnostics().poll();
        for(const auto& e:router.diagnostics().snapshot()->events)if(e.sequence>sequence)
        {
            sequenceGaps+=e.sequence-sequence-1;sequence=e.sequence;if(events.size()>=8192){++discarded;continue;}
            auto* o=new juce::DynamicObject;o->setProperty("sequence",static_cast<juce::int64>(e.sequence));o->setProperty("timestamp",e.inputTimestamp);o->setProperty("arrivalUs",static_cast<juce::int64>(e.arrivalUs));o->setProperty("kind",midiDiagnosticKindName(e.kind));o->setProperty("status",e.status);o->setProperty("channel",e.channel);o->setProperty("number",e.number);o->setProperty("value",e.value);o->setProperty("bytes",static_cast<int>(e.messageBytes));events.add(o);
        }
    }
    const auto s=router.diagnostics().snapshot();auto* report=new juce::DynamicObject;report->setProperty("input",inputs[index].name);report->setProperty("identifier",inputs[index].identifier);report->setProperty("opened",opened);report->setProperty("diagnosticOnly",true);report->setProperty("seconds",seconds);report->setProperty("received",static_cast<juce::int64>(s->received));report->setProperty("queueOverflows",static_cast<juce::int64>(s->queueOverflows));report->setProperty("producerContention",static_cast<juce::int64>(s->producerContention));report->setProperty("exportDiscarded",static_cast<juce::int64>(discarded));report->setProperty("events",juce::var(events));
    report->setProperty("sequenceGaps",static_cast<juce::int64>(sequenceGaps));
    const juce::File output(args[3].unquoted());output.getParentDirectory().createDirectory();check(output.replaceWithText(juce::JSON::toString(juce::var(report))),"write hardware observation outside callback");
    std::cout<<"Input "<<index<<" opened="<<opened<<" received="<<s->received<<"\n";
}
}
bool runMidiInputDiagnosticsIntegrationTests(const juce::StringArray& args)
{
    try
    {
        if(args[0]=="--midi-input-inventory"){check(args.size()>=2,"inventory output path");inventory(juce::File(args[1].unquoted()));}
        else if(args[0]=="--midi-input-observe")observe(args);
        else {check(args.size()>=3,"diagnostic group/directory");if(args[1]=="recording")recording();else if(args[1]=="gui")gui(juce::File(args[2].unquoted()));else throw std::runtime_error("unknown group");}
        std::cout<<"PASS MIDI input diagnostics (synthetic tests are not hardware evidence)\n";return true;
    }catch(const std::exception& e){std::cerr<<"FAIL MIDI input diagnostics: "<<e.what()<<'\n';return false;}
}
