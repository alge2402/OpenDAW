#include "Phase5aGuiTests.h"
#include "SoundFontFixtures.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/MidiSettings.h>
#include <iostream>
#include <thread>
#include <atomic>
namespace
{
struct QaWindow:juce::DocumentWindow{QaWindow():DocumentWindow("OpenDAW Phase 5A QA",juce::Colours::black,allButtons){setUsingNativeTitleBar(true);}void closeButtonPressed() override{}};
}
bool runPhase5aGuiTests(const juce::StringArray& args)
{
    using namespace opendaw;using namespace control;using namespace model;
    try
    {
        const auto check=[](bool b,const char* m){if(!b)throw std::runtime_error(m);};check(args.size()==2,"phase5a GUI directory");const auto dir=std::filesystem::absolute(std::filesystem::u8path(args[1].unquoted().toStdString()));std::filesystem::create_directories(dir);
        auto audio=std::make_unique<engine::AudioEngine>();check(audio->prepare(48000),"prepare");CommandService c(*audio,dir/"plugins",dir/"samplers");ui::MainComponent main(c,dir/"workspace.pref");check(main.runViewPreferencesSmokeTest(),"production view menus, splitter, persistence and unchanged project history");
        const auto path=dir/"piano.sf2";sfFixtures::write(path,sfFixtures::font(false,{}));auto execute=[&](const Command& command){auto r=c.execute(command);check(r.ok(),errorMessage(r.error));return r.id;};const auto track=execute(AddTrack{TrackKind::midi,"Piano QA"});const auto clip=execute(AddMidiClip{track,{1,1,0},3840});const auto font=execute(SessionTransaction{{LoadSoundFont{path,"QA"}}});execute(SessionTransaction{{AssignInstrument{track,{InstrumentKind::soundFont,font,0,0}}}});check(audio->waitForGraph(c.snapshot().revision),"SF graph");
        std::array<float,256> warmLeft{},warmRight{};audio->render(warmLeft.data(),warmRight.data(),0);
        const auto snapshot=[&](juce::Component& view,const char* name){juce::PNGImageFormat png;const auto path=dir/name;juce::FileOutputStream output(juce::File(juce::String(path.wstring().c_str())));check(png.writeImageToStream(view.createComponentSnapshot(view.getLocalBounds()),output),"GUI snapshot");};
        ui::PianoRollView piano(c);QaWindow window;window.setContentNonOwned(&piano,false);window.centreWithSize(1100,600);window.setVisible(true);check(piano.openClip(clip),"open piano");check(piano.runAuditionSmokeTest(*audio),"actual piano mouse keys at every zoom/MIDI edge produce exact notes without edits");snapshot(piano,"piano.png");window.setVisible(false);window.setContentNonOwned(nullptr,false);
        juce::MidiKeyboardState keys;ui::NamedMidiKeyboard keyboard(keys,c);ui::MidiInputRouter router(c,dir/"midi.profile");router.setTrack(track);
        for(int octave:{3,4}){check(c.setMiddleCOctave(octave),"octave preference");for(int pitch:{0,12,36,48,60,72,96,127}){check(piano.displayedNote(pitch)==keyboard.displayedNote(pitch),"shared keyboard labels");check(router.virtualNote(pitch,100,true),"virtual keyboard on");std::array<float,256> l{},r{};audio->render(l.data(),r.data(),256);std::array<engine::MidiRecord,512> events{};const auto count=audio->drainMidi(events);check(std::any_of(events.begin(),events.begin()+count,[&](const auto& e){return e.on && e.pitch==pitch;}),"virtual key uses identical MIDI pitch");router.virtualNote(pitch,0,false);audio->render(l.data(),r.data(),256);}}
        window.setContentNonOwned(&main,false);window.centreWithSize(1280,1000);window.setVisible(true);
#if JUCE_LINUX
        // Complete the first native-window paint and pending component timers before
        // measuring steady-state GUI/audio concurrency. Keep all timers running.
        juce::Timer::callPendingTimersSynchronously();
        if(auto* peer=window.getPeer())peer->performAnyPendingRepaintsNow();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
#endif
        struct Heartbeat:juce::Timer{unsigned count{};void timerCallback() override{++count;}} heartbeat;heartbeat.startTimer(10);std::atomic<unsigned> blocks{};
        std::jthread render([&](std::stop_token stop){std::array<float,256> l{},r{};while(!stop.stop_requested()){audio->render(l.data(),r.data(),256);++blocks;std::this_thread::sleep_for(std::chrono::milliseconds(5));}});
        juce::MessageManager::getInstance()->runDispatchLoopUntil(500);render.request_stop();render.join();heartbeat.stopTimer();check(heartbeat.count>=20 && blocks>=30,"GUI heartbeat alongside actual audio callback");
        for(auto view:{DawView::arranger,DawView::mixer,DawView::combined}){main.setDawView(view);snapshot(main,view==DawView::arranger?"arranger.png":view==DawView::mixer?"mixer.png":"combined.png");}
        window.setVisible(false);window.setContentNonOwned(nullptr,false);std::cout<<"PASS phase5a GUI heartbeat="<<heartbeat.count<<" audio_blocks="<<blocks<<'\n';return true;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return false;}
}
