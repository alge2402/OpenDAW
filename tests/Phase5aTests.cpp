#include "SoundFontFixtures.h"
#include "SamplerFixtures.h"
#include <opendaw/control/CommandService.h>
#include <opendaw/model/MidiPitch.h>
#include <array>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <atomic>
#include <cstdlib>
#include <chrono>
thread_local bool auditionRealtime{};
std::atomic<unsigned> auditionHeapCalls{};
void* operator new(std::size_t n){if(auditionRealtime)++auditionHeapCalls;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{if(auditionRealtime && p)++auditionHeapCalls;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
using namespace opendaw;using namespace control;using namespace model;
namespace
{
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Spy final:engine::PluginProcessor
{
    std::array<bool,2048> held{};std::array<std::array<int,3>,512> messages{};unsigned count{};
    int parameterIndex(const std::string&) const override{return -1;}void parameter(int,double) noexcept override{}
    void midi(std::uint8_t status,std::span<const std::uint8_t> data) noexcept override
    {if(data.size()<2)return;const auto kind=status&0xf0;if(count<messages.size())messages[count++]={status,data[0],data[1]};if(kind==0x90 || kind==0x80)held[(status&15)*128+data[0]]=kind==0x90 && data[1]!=0;}
    void process(float& l,float& r,const engine::PluginContext&) noexcept override{l=r=std::any_of(held.begin(),held.end(),[](bool b){return b;})?.1f:0;}
    void stop() noexcept override{held={};}int latency() const noexcept override{return 0;}
    bool has(int status,int pitch) const{for(unsigned i=0;i<count;++i)if(messages[i][0]==status && messages[i][1]==pitch)return true;return false;}
};
struct Factory final:engine::PluginFactory
{
    std::shared_ptr<Spy> spy=std::make_shared<Spy>();
    std::shared_ptr<engine::PluginProcessor> create(const PluginSlot&,double,std::string&,std::stop_token) override{return spy;}
};
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();std::shared_ptr<Factory> factory=std::make_shared<Factory>();std::unique_ptr<CommandService> c;
    ObjectId track{},clip{},slot{};std::array<float,256> l{},r{};
    Fixture(bool plugin=true){audio->setPluginFactory(factory);check(audio->prepare(48000),"prepare");c=std::make_unique<CommandService>(*audio);track=edit(AddTrack{TrackKind::midi,"Audition QA"});clip=edit(AddMidiClip{track,{1,1,0},3840});if(plugin){PluginDescription d{"vst3:preview-qa","Preview QA","OpenDAW QA","preview-qa.vst3","Instrument",1,true,0,2};slot=edit(PluginTransaction{{LoadPlugin{track,0,true,d}}});}ready();}
    ObjectId edit(const Command& command){const auto r=c->execute(command);check(r.ok(),errorMessage(r.error));return r.id;}
    void ready(){check(audio->waitForGraph(c->snapshot().revision),"ready");audio->render(l.data(),r.data(),0);}
    double render(int frames=1024){double energy=0;while(frames){const auto n=std::min(256,frames);audio->render(l.data(),r.data(),n);for(int i=0;i<n;++i)energy+=l[i]*l[i]+r[i]*r[i];frames-=n;}return energy;}
    void on(int pitch=60,int channel=1){check(c->auditionNote(track,pitch,100,channel),"preview queued");render();check(c->auditionState()==engine::AuditionState::playing,"preview actually playing");}
    void off(){c->stopAudition();render();check(c->auditionState()==engine::AuditionState::idle,"preview released");}
};
void mapping()
{
    Fixture f;const auto revision=f.c->snapshot().revision;
    constexpr std::array pitches{0,12,36,48,60,72,96,127};constexpr std::array names{"C-1","C0","C2","C3","C4","C5","C7","G9"};
    for(std::size_t i=0;i<pitches.size();++i){check(midiNoteName(pitches[i],4)==names[i],"shared C4 label");f.on(pitches[i],3);check(f.factory->spy->has(0x92,pitches[i]),"plugin receives exact MIDI note and channel");f.off();check(f.factory->spy->has(0x82,pitches[i]),"plugin receives matching release");}
    check(f.c->setMiddleCOctave(3),"C3 preference");f.on(60);check(midiNoteName(60,f.c->middleCOctave())=="C3" && f.factory->spy->has(0x90,60),"label preference never shifts MIDI");f.off();
    f.edit(SetTrackMidiTranspose{f.track,12});f.edit(SetPluginMidiTranspose{f.slot,12});f.ready();f.on(60);check(f.factory->spy->has(0x90,84),"track and plugin transpose once");f.off();check(f.c->notes(f.clip).items.empty(),"audition writes no notes");check(revision+2==f.c->snapshot().revision,"only explicit transpose edits change revision");
}
void isolation()
{
    Fixture f;f.c->setMidiInputRoute(f.track,false);f.edit(SetRecordArm{f.track,0});f.edit(Record{});f.ready();const auto revision=f.c->snapshot().revision;f.on();check(f.render()>0.01,"actual preview PCM");f.off();check(!f.c->pollMidiRecording(),"preview never enters capture");check(f.c->snapshot().revision==revision && f.c->notes(f.clip).items.empty(),"capture and project unchanged");f.edit(Stop{});
    KeyboardCommand mode;mode.action=KeyboardCommand::Action::mode;mode.enabled=true;f.edit(mode);f.ready();f.on(72);check(f.factory->spy->has(0x90,72),"preview bypasses performance split");f.off();
}
void overlap()
{
    Fixture f;f.edit(CreateNotes{f.clip,{{60,0,1920,100,1}}});f.ready();f.on(60);f.edit(Play{});f.render();check(f.factory->spy->has(0x80,60) && f.factory->spy->held[60],"song retrigger releases preview before its own note-on");f.c->stopAudition();f.render();check(f.factory->spy->held[60],"mouse-up cannot cut song note");
    check(f.c->auditionNote(f.track,60,100),"occupied queued");f.render();check(f.c->auditionState()==engine::AuditionState::noteOccupied,"shared pitch conflict explicit");f.on(67);f.off();check(f.factory->spy->held[60],"other pitch preview leaves song held");f.edit(Stop{});f.render();
    check(f.audio->sendLiveMidi(f.track,0xb0,64,127),"sustain input");f.render();check(f.c->auditionNote(f.track,60,100),"pedal preview queued");f.render();check(f.c->auditionState()==engine::AuditionState::sustainActive,"held sustain rejected without changing pedal");
}
void lifecycle()
{
    Fixture f;f.on();f.render(97000);check(f.c->auditionState()==engine::AuditionState::idle && f.render()==0,"lost mouse-up watchdog releases");f.on();f.edit(SetTrackMidiTranspose{f.track,12});f.ready();check(f.c->auditionState()==engine::AuditionState::idle && !f.factory->spy->held[60],"graph edit releases original key");
    f.edit(SetTrackMixerParameter{f.track,MixerParameter::mute,1});f.ready();check(f.c->auditionNote(f.track,60,100),"mute request");f.render();check(f.c->auditionState()==engine::AuditionState::muted && f.render()==0,"mute respected");
    Fixture missing(false);check(missing.c->auditionNote(missing.track,60,100),"missing instrument request");missing.render();check(missing.c->auditionState()==engine::AuditionState::instrumentUnavailable && missing.render()==0 && missing.audio->telemetry().fontFallbackStarts==0,"no sine fallback");
    for(int i=0;i<256;++i)missing.c->auditionNote(missing.track,60,100);missing.c->stopAudition();missing.render();check(missing.render()==0,"queue overflow and cancellation fail closed");
}
void pcm(const std::filesystem::path& dir,bool sampler)
{
    Fixture f(false);if(sampler){const auto path=dir/"sample.wav";const auto data=samplerqa::tone();samplerqa::wave(path,*data);InstrumentState state;state.kind=InstrumentKind::sampler;state.sampler=samplerqa::settings(*data,path);f.edit(SessionTransaction{{AssignInstrument{f.track,state}}});}
    else{const auto path=dir/"generated.sf2";sfFixtures::write(path,sfFixtures::font(false,{}));const auto loaded=f.edit(SessionTransaction{{LoadSoundFont{path}}});f.edit(SessionTransaction{{AssignInstrument{f.track,{InstrumentKind::soundFont,loaded,0,0}}}});}
    f.ready();f.on();check(f.render(4096)>.0001,"assigned internal instrument nonzero PCM");f.off();f.render(48000);check(f.render(4096)<1e-8,"internal preview releases without stuck voice");check(f.audio->telemetry().fontFallbackStarts==0,"internal preview never falls back");
}
void storage(const std::filesystem::path& dir)
{
    const auto path=dir/"view.pref";DawViewPreferences p;p.overrideLayout=true;p.view=DawView::mixer;p.channelWidth=228;p.mixerHeight=640;p.mixerScroll=321;p.noteRowHeight=27;p.auditionSelect=true;p.auditionVelocity=73;check(writeDawViewPreferences(path,p).ok(),"save preferences");DawViewPreferences loaded;check(readDawViewPreferences(path,loaded).ok() && loaded==p,"preferences round trip");
    p.channelWidth=999;const auto before=sfFixtures::read(path);check(!writeDawViewPreferences(path,p).ok() && sfFixtures::read(path)==before,"invalid preferences leave file unchanged");
    {std::ofstream file(path);file<<"OPENDAW_DAW_VIEW 1 2 2 640 156 0 14 1 1 1 1 0 100\n";}const auto keep=loaded;check(!readDawViewPreferences(path,loaded).ok() && loaded==keep,"malformed boolean rejected atomically");
    Fixture f;const auto state=f.c->snapshot();p=keep;check(f.c->setDawViewPreferences(p),"apply UI preference");check(f.c->snapshot().revision==state.revision && f.c->snapshot().dirty==state.dirty && f.c->snapshot().canUndo==state.canUndo,"UI state outside history");
}
void realtime()
{
    Fixture f;f.on();f.off();auditionHeapCalls=0;double worst=0;
    for(int n=0;n<256;++n)
    {
        check(f.c->auditionNote(f.track,n%128,100,n%16+1),"realtime queued");const auto start=std::chrono::steady_clock::now();auditionRealtime=true;f.audio->render(f.l.data(),f.r.data(),256);auditionRealtime=false;
        worst=std::max(worst,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());f.c->stopAudition();auditionRealtime=true;f.audio->render(f.l.data(),f.r.data(),256);auditionRealtime=false;
    }
    check(auditionHeapCalls==0,"audition audio callback allocates/frees no heap objects");check(worst<50,"bounded preview callback budget");std::cout<<"worst_callback_ms="<<worst<<'\n';
}
}
int main(int argc,char** argv)
{
    try{check(argc==3,"case directory");const auto dir=std::filesystem::absolute(argv[2]);std::filesystem::create_directories(dir);const std::string name=argv[1];if(name=="mapping")mapping();else if(name=="isolation")isolation();else if(name=="overlap")overlap();else if(name=="lifecycle")lifecycle();else if(name=="soundfont")pcm(dir,false);else if(name=="sampler")pcm(dir,true);else if(name=="storage")storage(dir);else if(name=="realtime")realtime();else throw std::runtime_error("unknown case");std::cout<<"PASS phase5a "<<name<<'\n';return 0;}catch(const std::exception& e){auditionRealtime=false;std::cerr<<e.what()<<'\n';return 1;}
}
