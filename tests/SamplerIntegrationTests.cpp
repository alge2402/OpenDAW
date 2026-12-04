#include "SamplerIntegrationTests.h"
#include "SamplerFixtures.h"
#include <opendaw/ui/SamplerEditor.h>
#include <opendaw/ui/MidiSettings.h>
#include <algorithm>
#include <atomic>
#include <iostream>
#include <thread>
namespace
{
using namespace opendaw;using namespace model;using namespace control;using namespace samplerqa;
template<class F> void until(F done,int milliseconds=20000)
{const auto deadline=juce::Time::getMillisecondCounterHiRes()+milliseconds;while(!done() && juce::Time::getMillisecondCounterHiRes()<deadline)juce::MessageManager::getInstance()->runDispatchLoopUntil(5);check(done(),"GUI deadline");}
struct Beat:juce::Timer
{double previous=juce::Time::getMillisecondCounterHiRes(),gap{};int count{};Beat(){startTimer(10);}void timerCallback() override{const auto now=juce::Time::getMillisecondCounterHiRes();gap=std::max(gap,now-previous);previous=now;++count;}};
juce::TextButton* apply(juce::Component& c){for(auto* child:c.getChildren())if(auto* b=dynamic_cast<juce::TextButton*>(child);b && b->getButtonText()=="Einstellungen anwenden")return b;return nullptr;}
void gui(const std::filesystem::path& d)
{
    std::filesystem::create_directories(d);auto a=tone(48000,2,1024*1024);wave(d/"gui-sample.wav",*a);a.reset();
    auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio,d/"presets");const auto track=api.execute(AddTrack{TrackKind::midi,"OpenDAW Sampler GUI QA"}).id;InstrumentState instrument;instrument.kind=InstrumentKind::sampler;check(api.execute(SessionTransaction{{AssignInstrument{track,instrument}}}).ok(),"assign sampler");audio->prepare(48000);
    ui::MidiInputRouter router(api,d/"mappings.map");router.setTrack(track);auto editor=std::make_unique<ui::SamplerEditor>(api,track);editor->addToDesktop(juce::ComponentPeer::windowHasTitleBar);editor->setVisible(true);
    Beat beat;editor->beginFileLoad(d/"gui-sample.wav");until([&]{return !editor->loading() && !api.tracks().items[0].instrument.sampler.path.empty();});
    until([&]{const auto b=audio->buildStatus();return b->revision==api.snapshot().revision && !b->building;});check(audio->buildStatus()->samplers[0].error.empty(),"prepared waveform and sample");
    std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);std::atomic<bool> audible{};
    std::jthread render([&](std::stop_token stop){auto next=std::chrono::steady_clock::now();while(!stop.stop_requested()){audio->render(l.data(),r.data(),256);for(float x:l)if(std::abs(x)>.001)audible=true;next+=std::chrono::microseconds(5333);std::this_thread::sleep_until(next);}});
    router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,60,static_cast<juce::uint8>(101)));router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,67,static_cast<juce::uint8>(80)));router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::controllerEvent(1,64,127));
    const auto start=juce::Time::getMillisecondCounterHiRes();until([&]{return audible && juce::Time::getMillisecondCounterHiRes()-start>1200;});router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOff(1,60));router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOff(1,67));router.handleIncomingMidiMessage(nullptr,juce::MidiMessage::controllerEvent(1,64,0));
    until([&]{return juce::Time::getMillisecondCounterHiRes()-start>1400;});render.request_stop();render.join();check(std::all_of(l.begin(),l.end(),[](float x){return std::abs(x)<1e-6;}),"router noteoff sustain release");check(beat.count>=40 && beat.gap<250,"GUI heartbeat while loading and playing sampler");
    for(auto* child:editor->getChildren())if(auto* slider=dynamic_cast<juce::Slider*>(child);slider && slider->getComponentID()=="sampler-root")slider->setValue(48,juce::dontSendNotification);check(apply(*editor),"apply button");apply(*editor)->onClick();check(api.tracks().items[0].instrument.sampler.rootKey==48,"GUI root command");until([&]{const auto b=audio->buildStatus();return !b->building && b->revision==api.snapshot().revision;});juce::MessageManager::getInstance()->runDispatchLoopUntil(70);
    const auto path=juce::File(juce::String::fromUTF8((d/"sampler-editor.png").string().c_str()));juce::FileOutputStream output(path);check(output.setPosition(0) && output.truncate().wasOk(),"truncate screenshot");juce::PNGImageFormat png;check(png.writeImageToStream(editor->createComponentSnapshot(editor->getLocalBounds()),output),"sampler screenshot");
    const auto saved=api.tracks().items[0].instrument;editor->beginFileLoad(d/"gui-sample.wav");check(api.execute(RenameTrack{track,"Changed while loading"}).ok(),"change target revision");until([&]{return !editor->loading();});check(api.tracks().items[0].instrument==saved,"stale file load cannot mutate project");
    editor->beginFileLoad(d/"gui-sample.wav");editor.reset();juce::MessageManager::getInstance()->runDispatchLoopUntil(100);check(api.tracks().items[0].instrument==saved,"closing pending editor safely cancels load");
    std::ofstream metrics(d/"gui-heartbeat.txt");metrics<<"SAMPLER_GUI beats="<<beat.count<<" max_gap_ms="<<beat.gap<<" synthetic_router_audio=1\n";std::cout<<"SAMPLER_GUI beats="<<beat.count<<" max_gap_ms="<<beat.gap<<" (synthetic MIDI callback, no physical hardware claim)\n";
}
}
bool runSamplerIntegrationTests(const juce::StringArray& args)
{try{check(args.size()>=3,"sampler group/directory");gui(std::filesystem::u8path(args[2].unquoted().toStdString()));std::cout<<"PASS sampler GUI/router\n";return true;}catch(const std::exception& e){std::cerr<<"FAIL sampler GUI: "<<e.what()<<'\n';return false;}}
