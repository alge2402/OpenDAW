#include "TestPlatform.h"
#include <opendaw/engine/DjEngine.h>
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/SampleStreaming.h>
#include <opendaw/engine/DjLibrary.h>
#include <opendaw/engine/DjMixExport.h>
#include <opendaw/engine/DjSession.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/model/Diagnostics.h>
#include "../src/engine/AudioFileEncoder.h"
#include "../src/engine/AudioFileDecoder.h"
#include "../src/engine/AudioTags.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#include <numbers>
#include <thread>
#include <functional>
#include <numeric>
#include <set>

namespace {std::atomic<std::uint64_t> realtimeAllocations{};}
void* operator new(std::size_t count)
{if(opendaw::diagnostics::isRealtimeThread())++realtimeAllocations;if(auto* p=std::malloc(std::max(count,std::size_t{1})))return p;throw std::bad_alloc();}
void* operator new[](std::size_t count){return ::operator new(count);}
void operator delete(void* p) noexcept{std::free(p);}
void operator delete[](void* p) noexcept{std::free(p);}
void operator delete(void* p,std::size_t) noexcept{std::free(p);}
void operator delete[](void* p,std::size_t) noexcept{std::free(p);}

namespace
{
using namespace opendaw;using namespace engine;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void tone(const std::filesystem::path& path,double frequency,double duration=3,AudioExportFormat format=AudioExportFormat::wave,unsigned rate=48000)
{
    auto* file=opendaw::test_platform::openFile(path,"w+b");check(file!=nullptr,"create generated audio fixture");
    try
    {
        auto output=fileEncoderOutput(file);AudioExportOptions options;options.sampleRate=rate;options.encoding=WaveEncoding::float32;options.format=format;options.mp3Bitrate=320;
        const auto total=std::uint64_t(duration*rate);auto encoder=makeAudioFileEncoder(*output,options,{},total);AudioExportResult result;
        std::array<float,256> l{},r{};
        for(std::uint64_t n=0;n<total;n+=256)
        {
            const auto count=int(std::min<std::uint64_t>(256,total-n));for(int i=0;i<count;++i)l[i]=r[i]=float(.2*std::sin(2*std::numbers::pi*frequency*(n+i)/rate));
            check(encoder->write(l.data(),r.data(),count,result),"encode generated fixture");
        }
        check(encoder->finish(result),"finalize generated fixture");encoder.reset();output.reset();std::fclose(file);
    }catch(...){std::fclose(file);throw;}
}
struct Fixture
{
    std::filesystem::path dir;AudioEngine engine;DjEngine& dj;std::array<float,512> l{},r{};
    explicit Fixture(const std::filesystem::path& p,unsigned rate=48000):dir(p),dj(engine.dj())
    {check(engine.prepare(rate),"prepare common audio engine");dj.setActive(true);check(dj.setMasterVolume(1),"master gain");}
    void load(unsigned deck,const std::filesystem::path& p){check(dj.load(deck,p),"queue deck load");check(dj.waitForBuffered(deck,1024),"buffer deck asynchronously");}
    void block(bool wait=true)
    {
        if(wait){const auto status=dj.status();for(unsigned i=0;i<2;++i)if(status.decks[i].playing && !status.decks[i].ended && status.decks[i].track && status.decks[i].positionSeconds<status.decks[i].track->duration-.1)check(dj.waitForBuffered(i,512),"producer maintains deck buffer");}
        engine.render(l.data(),r.data(),int(l.size()));for(unsigned n=0;n<l.size();++n)check(std::isfinite(l[n]) && std::isfinite(r[n]),"finite DJ output");
    }
    void blocks(unsigned count){for(unsigned n=0;n<count;++n)block();}
    double rms() const{double sum=0;for(float x:l)sum+=double(x)*x;return std::sqrt(sum/l.size());}
    void relocate(unsigned deck,double seconds)
    {check(dj.play(deck,false),"pause for seek");check(dj.seek(deck,seconds),"seek request");block(false);check(dj.waitForBuffered(deck,1024),"seek prebuffer");}
};
void generated(const std::filesystem::path& path,double duration,const std::function<std::array<float,2>(double)>& sample)
{
    auto* file=opendaw::test_platform::openFile(path,"w+b");check(file!=nullptr,"create performance fixture");
    try
    {
        auto output=fileEncoderOutput(file);AudioExportOptions options;options.sampleRate=48000;options.encoding=WaveEncoding::float32;
        const auto frames=std::uint64_t(duration*48000);auto encoder=makeAudioFileEncoder(*output,options,{},frames);AudioExportResult result;std::array<float,256> l{},r{};
        for(std::uint64_t n=0;n<frames;n+=256){const int count=int(std::min<std::uint64_t>(256,frames-n));for(int i=0;i<count;++i){const auto x=sample(double(n+i)/48000);l[i]=x[0];r[i]=x[1];}check(encoder->write(l.data(),r.data(),count,result),"write performance fixture");}
        check(encoder->finish(result),"finish performance fixture");encoder.reset();output.reset();std::fclose(file);
    }catch(...){std::fclose(file);throw;}
}
double measuredPitch(const std::vector<float>& samples,unsigned rate=48000)
{
    const auto first=std::min(samples.size()/4,std::size_t(rate/4)),end=samples.size()-first;
    double initial=0,last=0;unsigned crossings=0;
    for(auto n=std::max(first,std::size_t{1});n<end;++n)if(samples[n-1]<=0 && samples[n]>0)
    {const double at=double(n-1)-samples[n-1]/double(samples[n]-samples[n-1]);if(!crossings)initial=at;last=at;++crossings;}
    check(crossings>10 && last>initial,"sufficient stable pitch crossings");return (crossings-1)*rate/(last-initial);
}
std::array<std::vector<float>,2> collect(Fixture& f,unsigned deck=0)
{
    std::array<std::vector<float>,2> output;const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    while(!f.dj.status().decks[deck].ended && std::chrono::steady_clock::now()<deadline)
    {
        const auto state=f.dj.status().decks[deck];check(state.phase!=DjDeckPhase::failed,"DSP preparation remains healthy");
        if(state.bufferedFrames<512 && !state.sourceEof){std::this_thread::sleep_for(std::chrono::milliseconds(1));continue;}
        f.block(false);output[0].insert(output[0].end(),f.l.begin(),f.l.end());output[1].insert(output[1].end(),f.r.begin(),f.r.end());
    }
    check(f.dj.status().decks[deck].ended,"bounded performance playback completes");return output;
}
void profileTests(const std::string& mode,const std::filesystem::path& dir)
{
    Fixture f(dir);tone(dir/"a.wav",440,8);tone(dir/"b.wav",880,8,AudioExportFormat::wave,44100);f.load(0,dir/"a.wav");f.load(1,dir/"b.wav");f.engine.setAudioOutputCount(4,true);check(f.dj.setHeadphoneCue(0,true),"profile actual independent cue routing");
    for(unsigned deck=0;deck<2;++deck){DjEffectSlot slot;slot.id=deck+1;slot.kind=DjEffectKind::filter;slot.plugin.parameters={{"cutoff","cutoff",.95,{}},{"mix","mix",.25,{}}};check(f.dj.setEffects(deck,{slot}),"profile shared FX graph");}
    for(unsigned n=0;n<5000 && !f.dj.effects().ready();++n){f.block(false);std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(f.dj.effects().ready(),"profile prepared effects");f.block(false);
    if(mode=="rt_acquire")
    {
        check(f.dj.setBpm(0,120) && f.dj.setBpm(1,128) && f.dj.setTempoMode(1,DjTempoMode::preservePitch),"profile independent sample rates with neutral stretch");check(f.dj.play(0,true) && f.dj.play(1,true),"profile simultaneous sources");check(f.dj.setSync(1,0,true),"profile initial sync acquisition");
        std::array<std::array<float,128>,4> channels{};std::array<float*,4> outputs{};for(unsigned n=0;n<4;++n)outputs[n]=channels[n].data();const auto allocations=realtimeAllocations.load(),io=samplerIoThreadViolations(),tags=audioTagIoThreadViolations(),recordIo=audioRecordingIoThreadViolations();double maximum=0;auto next=std::chrono::steady_clock::now();
        for(unsigned n=0;n<600;++n){const auto start=std::chrono::steady_clock::now();f.engine.renderOutputs(outputs.data(),4,128);maximum=std::max(maximum,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());next+=std::chrono::nanoseconds(2666667);std::this_thread::sleep_until(next);}
        const auto status=f.dj.status();check(maximum<128000./48000,"initial sync acquisition and FX stay within 128-frame callback deadline");check(realtimeAllocations.load()==allocations && samplerIoThreadViolations()==io && audioTagIoThreadViolations()==tags && audioRecordingIoThreadViolations()==recordIo,"sync acquisition performs no callback allocations, decoding, tags or recording I/O");check(!status.decks[1].syncAcquiring && status.decks[0].underruns==0 && status.decks[1].underruns==0,"sync acquires with no actual-paced starvation");std::cout<<"SYNC ACQUISITION callback_max_ms="<<maximum<<" frames=128 outputs=4 fx=2\n";return;
    }
    check(f.dj.setCrossfader(0) && f.dj.setQuantize(0,false) && f.dj.setBpm(0,120),"nonquantized loop quality setup");check(f.dj.setLoop(0,.17003,.43137,true) && f.dj.play(0,true),"deliberately nonperiodic loop boundaries");float previous=0;double maximum=0,energy=0;
    for(unsigned n=0;n<160;++n)
    {
        if(n==35)check(f.dj.setTempoMode(0,DjTempoMode::preservePitch) && f.dj.setSpeed(0,1.25),"live neutral stretch change");if(n==75)check(f.dj.setTempoMode(0,DjTempoMode::varispeed) && f.dj.setSpeed(0,.9),"live varispeed switch");if(n==110){check(f.dj.setHotCue(0,0,.54321) && f.dj.triggerHotCue(0,0),"nonzero-phase cue transition");}
        f.block();for(auto value:f.l){maximum=std::max(maximum,double(std::abs(value-previous)));energy+=double(value)*value;previous=value;}
    }
    check(maximum<.05 && energy>1,"nonperiodic loops, cue jumps and tempo/mode switches have bounded derivatives and real output");std::cout<<"TRANSITION max_sample_delta="<<maximum<<"\n";
}
void sessionTests(const std::string& mode,const std::filesystem::path& dir)
{
    const auto media=dir/"session-source.wav",file=dir/L"Prüfung 雨.odj";tone(media,440,3);Fixture f(dir);f.load(0,media);
    for(unsigned n=0;n<5000 && !f.dj.status().decks[0].analysis;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(bool(f.dj.status().decks[0].analysis),"session fixture analysis settles before revision assertions");
    check(f.dj.setBpm(0,123.4) && f.dj.setFirstBeat(0,.17) && f.dj.setQuantize(0,false),"session manual grid");check(f.dj.setHotCue(0,7,1.333,"Grüße 雨",0xff123456),"session named cue");check(f.dj.setLoop(0,.25,1.25,true),"session loop");check(f.dj.setTempoMode(0,DjTempoMode::preservePitch) && f.dj.setSpeed(0,1.1),"session pitch-preserving tempo");check(f.dj.setGain(0,.75) && f.dj.setVolume(0,.6) && f.dj.setEq(0,1,.2) && f.dj.setCrossfader(.23),"session mixer");
    std::string error;DjSessionData original;
    for(unsigned n=0;n<5000 && !f.dj.effects().ready();++n){f.block(false);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    check(f.dj.captureSession(original,error),"capture paused DJ session");original.libraryRoots={dir/"missing-library"};original.decks[0].position=.75;
    if(mode=="session_async" || mode=="session_policy" || mode=="session_cancel" || mode=="session_midi")
    {
        if(mode=="session_midi")
        {
            check(f.dj.setMidiCrossfader(2,10),"prepare isolated DJ crossfader mapping");const auto before=realtimeAllocations.load();{diagnostics::RealtimeScope scope;check(!f.engine.sendLiveMidi(0,0xb0,10,127),"other MIDI channel ignored");check(f.engine.sendLiveMidi(0,0xb1,10,127),"mapped CC consumed through shared MIDI ingress");check(!f.engine.sendLiveMidi(0,0x91,60,100),"DJ never forwards notes into DAW");}check(realtimeAllocations.load()==before && f.dj.status().crossfader==1,"mapped callback allocates nothing and reaches endpoint");check(f.dj.captureSession(original,error) && original.midiController==10 && original.midiChannel==2,"MIDI binding included in session snapshot");check(f.dj.setMidiCrossfader(0,10,true) && f.engine.sendLiveMidi(0,0xbf,10,127) && f.dj.status().crossfader==0,"omni and inverted CC mapping");return;
        }
        DjWorkspace workspace(f.dj);const auto wait=[&]{for(unsigned n=0;n<5000 && workspace.status().phase==DjJobPhase::running;++n){workspace.tick();f.block(false);std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(workspace.status().phase!=DjJobPhase::running,"bounded worker completion");};
        check(workspace.save(file,true),"queue session disk save after native owner snapshot");check(!workspace.save(file,true),"single bounded session job");check(f.dj.setCrossfader(.7),"edit while snapshot writes");wait();check(workspace.status().phase==DjJobPhase::complete && workspace.status().dirty,"successful older snapshot does not mark intervening edit saved");
        const auto before=f.dj.status().revision;
        if(mode=="session_policy"){bool invoked=false;check(workspace.open(file,[&](const DjSessionData&,std::string& error){invoked=true;error="policy_denied";return false;}),"queue guarded open");wait();check(invoked && workspace.status().phase==DjJobPhase::failed && f.dj.status().revision==before,"policy is rechecked on owner before any live mutation");return;}
        check(workspace.open(file),"queue session parsing off GUI");if(mode=="session_cancel"){workspace.cancel();wait();check(workspace.status().phase==DjJobPhase::cancelled && f.dj.status().revision==before,"cancelled parsed session never commits");return;}
        wait();check(workspace.status().phase==DjJobPhase::complete && !workspace.status().dirty && workspace.status().sessionPath==file && f.dj.status().crossfader==.23,"owner applies parsed session and marks only restored revision saved");return;
    }
    if(mode=="session_state_bounds")
    {
        for(unsigned n=0;n<4;++n){DjEffectSlot slot;slot.id=n+1;slot.kind=DjEffectKind::vst3;slot.plugin.description={"dj-state-"+std::to_string(n),"State bound QA","OpenDAW QA",(dir/"missing-state.vst3").string(),"Fx",1,false,2,2};slot.plugin.state.resize(model::maxPluginStateBytes,std::uint8_t(n+1));slot.plugin.stateCrc=model::pluginStateCrc(slot.plugin.state);original.effects[0].push_back(std::move(slot));}
        check(writeDjSession(file,original,true,error),"actual eight-MiB aggregate state serializes below sixteen-MiB JSON cap");const auto saved=readDjSession(file,error);check(saved && saved->effects[0].size()==4 && saved->effects[0][3].plugin.state==original.effects[0][3].plugin.state,"full bounded binary state and CRC roundtrip");
        auto extra=original;extra.effects[0][0].plugin.state.push_back(0);extra.effects[0][0].plugin.stateCrc=model::pluginStateCrc(extra.effects[0][0].plugin.state);check(!validateDjSession(extra,error),"per-plugin state cannot exceed two MiB");extra=original;auto slot=original.effects[0][0];slot.id=99;slot.plugin.state={7};slot.plugin.stateCrc=model::pluginStateCrc(slot.plugin.state);extra.effects[1]={std::move(slot)};check(!validateDjSession(extra,error),"aggregate state cannot exceed eight MiB");extra=original;extra.effects[0][0].plugin.state[0]^=1;check(!validateDjSession(extra,error),"tampered binary state fails CRC before restoration");return;
    }
    if(mode=="session_invalid")
    {
        const auto revision=f.dj.status().revision;auto invalid=original;invalid.crossfader=2;check(!f.dj.restoreSession(invalid,error) && f.dj.status().revision==revision,"invalid session never partially mutates engine");invalid=original;invalid.decks[0].cues[0].name=std::string(257,'x');check(!validateDjSession(invalid,error),"session bounded cue text");invalid=original;invalid.decks[0].tempoMode=DjTempoMode::preservePitch;invalid.decks[0].speed=2;check(!validateDjSession(invalid,error),"session tempo respects actual stretch range");invalid=original;invalid.decks[0].syncMaster=1;invalid.decks[1].syncMaster=0;check(!validateDjSession(invalid,error),"session refuses sync cycle");return;
    }
    if(mode=="session_fx")
    {
        DjEffectSlot slot;slot.id=42;slot.kind=DjEffectKind::delay;slot.plugin.parameters={{"mix","Mix",.4,{}},{"time","Time",.2,{}}};original.effects[0]={slot};
    }
    if(mode=="session_fx_missing")
    {
        DjEffectSlot slot;slot.id=41;slot.kind=DjEffectKind::vst3;slot.plugin.description={"dj-session-missing","Missing effect","OpenDAW QA",(dir/"absent.vst3").string(),"Fx",1,false,2,2};slot.plugin.parameters={{"gain","Gain",.3,{}}};slot.plugin.state={1,2,3,4};slot.plugin.stateCrc=model::pluginStateCrc(slot.plugin.state);original.effects[0]={slot};
    }
    if(mode=="session_missing" || mode=="session_relink")original.decks[0].path=dir/"missing-source.wav";
    if(mode=="session_bounds")original.decks[0].cues[7].seconds=30;
    check(writeDjSession(file,original,true,error),"write separate versioned DJ session");
    if(mode=="session_overwrite")
    {
        std::ifstream before(file,std::ios::binary);const std::string bytes((std::istreambuf_iterator<char>(before)),{});check(!writeDjSession(file,original,false,error),"session requires explicit overwrite");std::ifstream after(file,std::ios::binary);check(std::string((std::istreambuf_iterator<char>(after)),{})==bytes,"refused save preserves exact existing session");check(!writeDjSession(dir/"project.odaw",original,true,error),"DJ save cannot overwrite DAW project extension");return;
    }
    if(mode=="session_cancel_save")
    {std::stop_source stop;stop.request_stop();const auto cancelled=dir/"cancelled.odj";std::error_code ec;std::filesystem::remove(cancelled,ec);check(!writeDjSession(cancelled,original,false,error,stop.get_token()) && !std::filesystem::exists(cancelled),"cancelled save never publishes a file");return;}
    if(mode=="session_duplicate")
    {std::ifstream input(file,std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(input)),{});bytes.insert(bytes.find('{')+1,"\"version\":1,");std::ofstream output(file,std::ios::binary);output<<bytes;output.close();check(!readDjSession(file,error),"duplicate JSON keys are rejected before JUCE can silently replace a value");return;}
    if(mode=="session_corrupt")
    {
        for(const auto& invalid:std::vector<std::string>{"{}","[]","{\"version\":2}",std::string(40,'[')+std::string(40,']'),"{\"version\":1,\"unknown\":true}",std::string("\xff\xfe",2)}){std::ofstream out(file,std::ios::binary);out<<invalid;out.close();check(!readDjSession(file,error),"strict session schema, UTF8 and nesting reject malformed input");}return;
    }
    auto loaded=readDjSession(file,error);if(!loaded)std::cerr<<error<<'\n';check(bool(loaded),"read complete session schema");check(loaded->decks[0].cues[7].name==original.decks[0].cues[7].name && loaded->decks[0].cues[7].colour==0xff123456 && loaded->decks[0].cues[7].seconds==original.decks[0].cues[7].seconds,"Unicode cue and source-frame position roundtrip");check(loaded->libraryRoots==original.libraryRoots,"missing library references retained");
    Fixture restored(dir/"restore");check(restored.dj.restoreSession(*loaded,error),"commit validated session while paused");restored.block(false);
    if(mode=="session_missing" || mode=="session_bounds" || mode=="session_relink")
    {
        for(unsigned n=0;n<5000 && restored.dj.status().decks[0].phase==DjDeckPhase::loading;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));const auto status=restored.dj.status().decks[0];check(status.phase==DjDeckPhase::failed && !status.playing && status.sourcePath==original.decks[0].path && status.hotCues[7].name==original.decks[0].cues[7].name,"missing/replaced media reports failure while preserving relink reference and settings");check(!restored.dj.play(0,true),"failed media never pretends playback");if(mode=="session_relink"){check(restored.dj.relink(0,media),"relink preserves failed session settings");check(restored.dj.waitForBuffered(0,1024),"relinked source prepares");const auto linked=restored.dj.status().decks[0];check(linked.sourcePath==media && linked.hotCues[7].name==status.hotCues[7].name && linked.bpm==123.4 && linked.positionSeconds==.75 && linked.loop.enabled,"relink restores cues, grid, source position and loop before Ready");}return;
    }
    check(restored.dj.waitForBuffered(0,1024),"restored media prepares asynchronously");const auto actual=restored.dj.status();check(!actual.decks[0].playing && actual.decks[0].positionSeconds==.75 && actual.decks[0].bpm==123.4 && actual.decks[0].manualBpm && actual.decks[0].manualGrid && actual.decks[0].firstBeatSeconds==.17 && actual.decks[0].loop.enabled && actual.crossfader==.23,"session restores paused independent transport, grid, loops and mixer before Ready");
    if(mode=="session_fx")
    {
        for(unsigned n=0;n<5000 && !restored.dj.effects().ready();++n){restored.block(false);std::this_thread::sleep_for(std::chrono::milliseconds(1));}const auto effects=restored.dj.effects().status();check(effects.decks[0].size()==1 && effects.decks[0][0].slot.kind==DjEffectKind::delay && effects.decks[0][0].available,"native FX assignment and controls restored through existing graph");
    }
    if(mode=="session_fx_missing")
    {
        for(unsigned n=0;n<5000 && restored.dj.effects().status().error.empty();++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(!restored.dj.effects().status().error.empty() && !restored.dj.play(0,true),"missing FX never pretends to be ready");DjSessionData saved;check(restored.dj.captureSession(saved,error),"failed FX remains a saveable session placeholder");check(saved.effects[0].size()==1 && saved.effects[0][0].plugin.state==original.effects[0][0].plugin.state && saved.effects[0][0].plugin.parameters[0].value==.3,"missing effect identity, binary state and parameters survive resave");
    }
    if(mode=="session_revision")
    {
        const auto revision=restored.dj.dataRevision();check(restored.dj.play(0,true) && restored.dj.play(0,false),"transport after saved session");restored.dj.setActive(false);restored.dj.setActive(true);check(restored.dj.dataRevision()==revision,"play/pause/mode do not dirty persisted settings");check(restored.dj.setCrossfader(.9) && restored.dj.dataRevision()>revision,"actual mixer edit advances persistent revision");
    }
}
void exportTests(const std::string& mode,const std::filesystem::path& dir)
{
    const auto source=dir/"actual-master.wav";const unsigned rate=mode=="export_resample" || mode=="export_alias"?96000:48000;
    tone(source,mode=="export_alias"?30000:440,1,AudioExportFormat::wave,rate);const auto originalTime=std::filesystem::last_write_time(source);
    AudioExportOptions options;options.format=mode=="export_flac"?AudioExportFormat::flac:AudioExportFormat::mp3;options.path=dir/(options.format==AudioExportFormat::flac?"mix.flac":"mix.mp3");
    if(mode=="export_unicode")options.path=dir/L"Prüfung 雨.mp3";
    std::error_code ec;std::filesystem::remove(options.path,ec); // Only this test's generated destination.
    if(mode=="export_overwrite"){std::ofstream(options.path)<<"preserve-existing";const auto result=exportDjMix(source,options);check(!result.ok,"export refuses overwrite");std::ifstream file(options.path);std::string text;file>>text;check(text=="preserve-existing","existing destination bytes preserved");return;}
    if(mode=="export_cancel"){std::stop_source stop;stop.request_stop();const auto result=exportDjMix(source,options,stop.get_token());if(!result.cancelled)std::cerr<<result.message<<'\n';check(!result.ok && result.cancelled && !std::filesystem::exists(options.path),"cancel never publishes partial output");return;}
    double progress=0;const auto result=exportDjMix(source,options,{},[&](double x){check(x>=progress && x<=1,"monotonic export progress");progress=x;});if(!result.ok)std::cerr<<result.message<<'\n';check(result.ok && progress==1,"completed master converts on worker");
    auto opened=openAudioFile(options.path,{});check(bool(opened.decoder),"decode exported file with existing decoder");const auto& info=opened.decoder->info;check(info.sampleRate==48000 && info.channels==2,"export declares actual encoded rate and channels");
    std::vector<float> stereo(std::size_t(info.frames)*info.channels);for(std::uint64_t first=0;first<info.frames;first+=8192)check(opened.decoder->read(first,std::size_t(std::min<std::uint64_t>(8192,info.frames-first)),stereo.data()+first*info.channels,{}),"decode complete mix export in bounded existing decoder chunks");std::vector<float> mono;for(std::size_t i=0;i<info.frames;++i)mono.push_back(stereo[i*2]);if(mode=="export_alias"){double energy=0;for(std::size_t n=4800;n<mono.size()-4800;++n)energy+=double(mono[n])*mono[n];const auto rms=std::sqrt(energy/(mono.size()-9600));std::cout<<"SRC alias_rms="<<rms<<" input_hz=30000 input_rate=96000 output_rate=48000\n";check(rms<.001,"high-rate MP3 downsampling suppresses above-Nyquist source energy instead of aliasing it");return;}const auto frequency=measuredPitch(mono,info.sampleRate);check(std::abs(frequency-440)<1,"export preserves pitch with actual high-rate SRC");
    double energy=0;for(auto x:mono)energy+=double(x)*x;check(std::sqrt(energy/mono.size())>.12 && std::sqrt(energy/mono.size())<.15,"export preserves measured master level");check(std::abs(double(info.frames)/info.sampleRate-1)<.06,"export preserves real duration including codec padding");check(std::filesystem::last_write_time(source)==originalTime,"conversion never edits master WAV");
}
void libraryTests(const std::string& mode,const std::filesystem::path& dir)
{
    const auto collection=std::filesystem::absolute(dir/"collection");std::filesystem::create_directories(collection/"sub");
    const auto a=collection/"A.wav",b=collection/"sub"/"B.flac",c=collection/"C.mp3";tone(a,440,.03);tone(b,880,.03,AudioExportFormat::flac);tone(c,660,.03,AudioExportFormat::mp3);
    {std::ofstream ignored(collection/"notes.txt");ignored<<"not music";}
    const auto before=std::filesystem::last_write_time(a);DjLibrary library;
    if(mode=="lib_limits"){
        check(!library.setRoots(std::vector<std::filesystem::path>(65,collection)) && !library.setRoots({"relative"}) && !library.setRoots({a}),"root count, absolute paths and directory types are enforced before mutation");return;
    }
    const auto wait=[&](std::uint64_t previous,const std::vector<std::filesystem::path>& roots,bool cancelled=false){const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);std::shared_ptr<const DjLibrarySnapshot> value;do{value=library.snapshot();if(value->revision>previous && value->roots==roots && !value->scanning && (!cancelled || value->cancelled))return value;std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(std::chrono::steady_clock::now()<deadline);throw std::runtime_error("library worker did not publish expected bounded result");};
    if(mode=="lib_case"){
#ifdef _WIN32
        check(library.setRoots({collection,dir/"COLLECTION"}),"case-insensitive Windows root selection");const auto result=wait(0,{collection});check(result->rows.size()==3 && result->roots.size()==1,"Windows path casing cannot duplicate roots or indexed audio");
#else
        const auto own=dir/("posix-case-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        check(std::filesystem::create_directory(own),"Fresh case-sensitive fixture directory");const auto lowerRoot=own/"collection",upperRoot=own/"COLLECTION";
        std::filesystem::create_directory(lowerRoot);check(!library.setRoots({lowerRoot,upperRoot}),"Missing differently cased POSIX root is rejected");
        std::filesystem::create_directory(upperRoot);tone(upperRoot/"distinct.wav",330,.02);
        tone(lowerRoot/"A.wav",440,.02);tone(lowerRoot/"A.WAV",550,.02);tone(lowerRoot/"a.wav",660,.02);
        check(library.setRoots({lowerRoot,upperRoot}),"Distinct existing POSIX roots are accepted");const auto result=wait(0,{lowerRoot,upperRoot});
        check(result->rows.size()==4 && result->roots.size()==2,"Case-sensitive roots and filenames retain every indexed audio file");
        std::set<std::uint64_t> ids;for(const auto& row:result->rows)check(ids.insert(row.id).second,"Distinct case-sensitive paths have distinct stable row IDs");
#endif
        return;
    }
    if(mode=="lib_missing"){
        const auto missing=collection/"missing-root";check(!library.setRoots({missing}),"ordinary folder selection rejects missing root");check(library.setRoots({missing},true),"session may retain missing library reference");const auto result=wait(0,{missing});check(result->rows.empty() && result->unreadable>0,"missing reference is reported without invented tracks");return;
    }
    if(mode=="lib_cancel"){
        check(library.setRoots({collection}),"queue root scan");library.cancel();const auto result=wait(0,{collection},true);check(result->cancelled,"cancel works even before worker picks up the request");return;
    }
    if(mode=="lib_cache"){
        Fixture f(dir);check(f.dj.setStorageDirectory(dir/"tempo-cache"),"isolated tempo cache");f.load(0,a);check(f.dj.setBpm(0,123.4) && f.dj.flushTrackSettings(),"persist manually corrected BPM");library.setTrackCacheDirectory(dir/"tempo-cache");
        check(library.setRoots({collection}),"library reads tiny tempo summaries");const auto result=wait(0,{collection});const auto row=std::find_if(result->rows.begin(),result->rows.end(),[&](const auto& r){return r.path==a;});
        check(row!=result->rows.end() && row->bpm==123.4 && row->manualBpm && !row->taggedBpm,"library distinguishes stored manual BPM from unverified tags");
        tone(a,990,.04);library.rescan();const auto changed=wait(result->revision,{collection});const auto current=std::find_if(changed->rows.begin(),changed->rows.end(),[&](const auto& r){return r.path==a;});check(current!=changed->rows.end() && !current->manualBpm && current->bpm==0,"replaced media never inherit stale library BPM");return;
    }
    if(mode=="lib_depth"){
        auto deep=collection;for(unsigned n=0;n<18;++n)deep/="level";std::filesystem::create_directories(deep);tone(deep/"too-deep.wav",440,.02);
    }
    if(mode=="lib_reparse"){
        check(std::filesystem::exists(collection/"link-out") && std::filesystem::exists(collection/"link-loop"),"actual junction fixture was prepared");const auto outside=std::filesystem::absolute(dir/"outside");std::filesystem::create_directories(outside);tone(outside/"private.wav",330,.02);
    }
    const auto roots=mode=="lib_nested"?std::vector<std::filesystem::path>{collection,collection/"sub"}:std::vector<std::filesystem::path>{collection};
    check(library.setRoots(roots),"add actual read-only folders");const auto result=wait(0,roots);check(result->error.empty() && result->rows.size()==3,"WAV/FLAC/MP3 referenced exactly once, nonmusic and excluded directories omitted");
    std::set<std::uint64_t> ids;for(const auto& row:result->rows)check(ids.insert(row.id).second && row.duration>0 && !row.title.empty() && !row.format.empty() && row.key.empty() && row.bpm==0,"stable unique rows, actual metadata, unknown unanalysed key/BPM");
    check(std::filesystem::last_write_time(a)==before,"library never writes source media");if(mode=="lib_depth")check(result->limited,"depth limit is visible instead of silently claiming a complete index");
    check(library.removeRoot(0),"remove library reference only");const auto remaining=mode=="lib_nested"?std::vector<std::filesystem::path>{collection/"sub"}:std::vector<std::filesystem::path>{};const auto removed=wait(result->revision,remaining);check(removed->rows.size()==(mode=="lib_nested"?1:0) && std::filesystem::exists(a),"removing folder never deletes media");
}
void tagTests(const std::string& mode,const std::filesystem::path& dir)
{
    const auto path=dir/(mode=="tags_flac"?"metadata.flac":mode=="tags_mp3"?"metadata.mp3":"metadata.wav");
    if(mode=="tags_realtime"){
        const auto before=audioTagIoThreadViolations();{diagnostics::RealtimeScope realtime;const auto tags=readAudioTags(path);check(tags.title.empty(),"metadata cannot open files on the audio thread");}check(audioTagIoThreadViolations()==before+1,"attempted RT metadata I/O is detected and prevented");return;
    }
    if(mode=="tags_bounds"){
        std::ofstream out(path,std::ios::binary|std::ios::trunc);const std::array<unsigned char,12> huge{'I','D','3',4,0,0,127,127,127,127,0,0};out.write(reinterpret_cast<const char*>(huge.data()),huge.size());out.close();
        const auto start=std::chrono::steady_clock::now();const auto tags=readAudioTags(path);check(tags.limited && tags.title.empty() && std::chrono::steady_clock::now()-start<std::chrono::seconds(1),"oversized ID3 is rejected without reading or allocating its declared size");return;
    }
    if(mode=="tags_id3_utf16" || mode=="tags_id3_v24")
    {
        const bool utf16=mode=="tags_id3_utf16";std::vector<unsigned char> frames;
        const auto frame=[&](const char* id,std::vector<unsigned char> value){frames.insert(frames.end(),id,id+4);const auto size=value.size();if(utf16)for(int shift=24;shift>=0;shift-=8)frames.push_back(static_cast<unsigned char>(size>>shift));else for(int shift=21;shift>=0;shift-=7)frames.push_back(static_cast<unsigned char>((size>>shift)&127));frames.push_back(0);frames.push_back(0);frames.insert(frames.end(),value.begin(),value.end());};
        if(utf16)frame("TIT2",{1,255,254,'G',0,'r',0,252,0,223,0,'e',0,0,0});else frame("TIT2",{3,'G','r',195,188,195,159,'e',0});frame("TBPM",{0,'1','2','8',0});frame("TKEY",{0,'A','m',0});
        std::ofstream out(path,std::ios::binary|std::ios::trunc);const std::array<unsigned char,6> header{'I','D','3',static_cast<unsigned char>(utf16?3:4),0,0};out.write(reinterpret_cast<const char*>(header.data()),header.size());for(int shift=21;shift>=0;shift-=7)out.put(char((frames.size()>>shift)&127));out.write(reinterpret_cast<const char*>(frames.data()),std::streamsize(frames.size()));out.close();
        const auto tags=readAudioTags(path);check(tags.title==reinterpret_cast<const char*>(u8"Grüße") && tags.bpm==128 && tags.key=="Am","ID3 text encoding, exact tag BPM and tagged key");return;
    }
    model::SongMetadata metadata;metadata.title=reinterpret_cast<const char*>(u8"Prüfung – 雨 · DJ");metadata.artist=reinterpret_cast<const char*>(u8"Änne & João");metadata.album=reinterpret_cast<const char*>(u8"Musik – Nächte");
    auto* file=opendaw::test_platform::openFile(path,"w+b");check(file!=nullptr,"create own tagged fixture");auto output=fileEncoderOutput(file);AudioExportOptions options;options.encoding=WaveEncoding::pcm24;options.format=mode=="tags_flac"?AudioExportFormat::flac:mode=="tags_mp3"?AudioExportFormat::mp3:AudioExportFormat::wave;
    auto encoder=makeAudioFileEncoder(*output,options,metadata,24000);AudioExportResult result;std::array<float,256> l{},r{};
    for(unsigned offset=0;offset<24000;offset+=256){const unsigned count=std::min(256u,24000-offset);for(unsigned n=0;n<count;++n)l[n]=r[n]=float(.1*std::sin(2*std::numbers::pi*440*(offset+n)/48000));check(encoder->write(l.data(),r.data(),count,result),"write tagged fixture PCM");}
    check(encoder->finish(result),"finish tagged audio");encoder.reset();output.reset();std::fclose(file);
    const auto bytes=[&]{std::ifstream input(path,std::ios::binary);return std::string((std::istreambuf_iterator<char>(input)),{});};const auto before=bytes();const auto tags=readAudioTags(path);
    check(tags.title==metadata.title && tags.artist==metadata.artist && tags.album==metadata.album,"actual encoder Unicode title/artist/album round-trip through bounded tag reader");check(before==bytes(),"metadata reading never modifies the source media");
    Fixture f(dir);f.load(0,path);const auto track=f.dj.status().decks[0].track;check(track->title==metadata.title && track->artist==metadata.artist && track->album==metadata.album,"deck displays actual media metadata instead of just filename");
}
class DjLatencyProcessor final:public PluginProcessor
{
public:
    explicit DjLatencyProcessor(int latency):latency_(latency){delay_.prepare(std::size_t(std::min(latency,65536)));}
    int parameterIndex(const std::string& id) const override{return id=="gain"?0:-1;}
    void parameter(int index,double value) noexcept override{if(index==0)gain_=value;}
    void midi(std::uint8_t,std::span<const std::uint8_t>) noexcept override{}
    void stop() noexcept override{}
    int latency() const noexcept override{return latency_;}
    void process(float& l,float& r,const PluginContext&) noexcept override{const auto out=delay_.process(l,r);l=float(out[0]*gain_);r=float(out[1]*gain_);}
    std::vector<DjEffectParameter> effectParameters(std::size_t offset,std::size_t limit) const override{return !offset && limit?std::vector<DjEffectParameter>{{"gain","Gain",1,1,false,0}}:std::vector<DjEffectParameter>{};}
private:int latency_{};double gain_{1};StereoDelay delay_;
};
class DjLatencyFactory final:public PluginFactory
{
public:
    int latency{480};unsigned independentCreates{},dawCreates{};
    std::shared_ptr<PluginProcessor> create(const model::PluginSlot&,double,std::string&,std::stop_token) override{++dawCreates;return std::make_shared<DjLatencyProcessor>(latency);}
    std::shared_ptr<PluginProcessor> createIndependentEffect(const model::PluginSlot&,double,std::string&,std::stop_token) override{++independentCreates;return std::make_shared<DjLatencyProcessor>(latency);}
};
void effectPerformance(const std::string& mode,const std::filesystem::path& dir)
{
    Fixture f(dir);const auto a=dir/"fx-A.wav",b=dir/"fx-B.wav";
    tone(a,mode=="fx_filter"?6000:440,4);tone(b,880,4);f.load(0,a);f.load(1,b);check(f.dj.setCrossfader(0),"FX measured deck A");
    const auto wait=[&]{const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(!f.dj.effects().ready() && std::chrono::steady_clock::now()<deadline){f.block(false);std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(f.dj.effects().ready(),"FX worker prepares bounded graph");f.block(false);};
    const auto native=[](std::uint64_t id,DjEffectKind kind,std::initializer_list<std::pair<const char*,double>> values){DjEffectSlot slot;slot.id=id;slot.kind=kind;for(const auto& [key,value]:values)slot.plugin.parameters.push_back({key,key,value,{}});return slot;};
    if(mode=="fx_filter" || mode=="fx_bypass" || mode=="fx_smoothing")
    {
        auto slot=native(1,DjEffectKind::filter,{{"cutoff",0},{"highpass",0},{"mix",1}});check(f.dj.setEffects(0,{slot}),"prepare native filter through shared RenderPlugin path");wait();check(f.dj.play(0,true),"play prepared filter");f.blocks(40);const auto filtered=f.rms();check(filtered<.015,"low-pass filter measurably attenuates higher input frequency");
        check(!f.dj.setEffects(0,{}),"FX graph/latency changes require paused decks");check(f.dj.setEffectBypassed(0,1,true),"smooth live bypass");f.blocks(30);check(f.rms()>.09,"bypassed filter restores dry signal");
        if(mode=="fx_smoothing"){
            float previous=f.l.back();double maxDifference=0;for(unsigned n=0;n<80;++n){if(n%10==0){check(f.dj.setEffectBypassed(0,1,n%20==0),"live bypass toggle");check(f.dj.setEffectParameter(0,1,"cutoff",n%20==0?0:1),"live native parameter");}f.block();for(auto x:f.l){maxDifference=std::max(maxDifference,double(std::abs(x-previous)));previous=x;}}
            std::cout<<"FX smoothing_max_delta="<<maxDifference<<"\n";check(maxDifference<.05,"parameter and bypass transitions do not introduce uncontrolled jumps");}
        return;
    }
    if(mode=="fx_delay" || mode=="fx_reverb")
    {
        generated(a,.5,[](double t){const float pulse=t>=.1 && t<.1+1./48000?.5f:0;return std::array<float,2>{pulse,pulse};});f.load(0,a);
        auto slot=mode=="fx_delay"?native(1,DjEffectKind::delay,{{"time",(.2-.001)/1.499},{"feedback",0},{"mix",1}}):native(1,DjEffectKind::reverb,{{"room",.6},{"damping",.5},{"mix",1}});
        check(f.dj.setEffects(0,{slot}),"native time-domain effect");wait();check(f.dj.play(0,true),"impulse FX playback");auto output=collect(f);
        for(unsigned n=0;n<180;++n){f.block();output[0].insert(output[0].end(),f.l.begin(),f.l.end());}
        if(mode=="fx_delay"){
            const auto peak=std::max_element(output[0].begin(),output[0].end(),[](float a,float b){return std::abs(a)<std::abs(b);});const double seconds=double(peak-output[0].begin())/48000;
            std::cout<<"FX_DELAY peak_seconds="<<seconds<<" peak="<<*peak<<"\n";check(std::abs(seconds-.3)<2./48000 && std::abs(*peak)>.45,"actual delay impulse arrives after configured 200 ms");
        }else{
            const auto energy=[&](double first,double last){double sum=0;for(auto n=std::size_t(first*48000);n<std::min(output[0].size(),std::size_t(last*48000));++n)sum+=double(output[0][n])*output[0][n];return sum;};
            const auto early=energy(.55,1.05),late=energy(1.5,2.);std::cout<<"FX_REVERB tail_energy="<<early<<" later_energy="<<late<<"\n";check(early>1e-7 && late<early,"reverb continues and decays after deck reaches EOF");}
        return;
    }
    if(mode=="fx_latency" || mode=="fx_bypass_latency" || mode=="fx_limit")
    {
        auto factory=std::make_shared<DjLatencyFactory>();f.engine.setPluginFactory(factory);DjEffectSlot slot;slot.id=1;slot.kind=DjEffectKind::vst3;
        slot.plugin.description={"dj-qa-latency","DJ QA latency","OpenDAW QA",(dir/"QA.vst3").string(),"Fx",1,false,2,2};slot.plugin.inputs=slot.plugin.outputs=2;
        if(mode=="fx_limit"){
            factory->latency=8193;check(f.dj.setEffects(0,{slot}),"queue excessive-latency fixture");const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(f.dj.effects().status().error.empty() && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));
            check(!f.dj.effects().ready() && !f.dj.effects().status().error.empty() && !f.dj.play(0,true),"excessive latency is explicitly rejected, no pretend-ready effect");return;
        }
        const auto pulse=[](double t){return t>=.1 && t<.1+1./48000?.5f:0.f;};generated(a,.5,[&](double t){return std::array<float,2>{pulse(t),0};});generated(b,.5,[&](double t){return std::array<float,2>{0,pulse(t)};});f.load(0,a);f.load(1,b);
        check(f.dj.setEffects(0,{slot}),"independent latency fixture insert");wait();if(mode=="fx_bypass_latency")check(f.dj.setEffectBypassed(0,1,true),"bypass retains latency");
        check(f.dj.setCrossfader(.5) && f.dj.play(0,true) && f.dj.play(1,true),"aligned two-deck pulse playback");const auto output=collect(f);
        const auto peak=[&](unsigned c){return std::max_element(output[c].begin(),output[c].end(),[](float a,float b){return std::abs(a)<std::abs(b);})-output[c].begin();};
        check(peak(0)==peak(1) && std::abs(double(peak(0))/48000-.11)<2./48000,"deck latency compensation aligns actual impulse outputs, including bypass");
        check(factory->independentCreates==1 && factory->dawCreates==0,"DJ FX never reuse a DAW processor namespace");return;
    }
    if(mode=="fx_realtime")
    {
        std::vector<DjEffectSlot> slots{native(1,DjEffectKind::filter,{}),native(2,DjEffectKind::delay,{}),native(3,DjEffectKind::reverb,{}),native(4,DjEffectKind::filter,{})};
        check(f.dj.setEffects(0,slots) && f.dj.setEffects(1,slots),"maximum native DJ chains on both decks");wait();check(f.dj.play(0,true) && f.dj.play(1,true),"two four-insert decks play");f.blocks(20);
        // The unpaced DSP warmup may consume the final prepared source block.
        // Use the same readiness condition as Fixture::block before starting
        // the paced callbacks; their work, count and deadline stay unchanged.
        check(f.dj.waitForBuffered(0,512) && f.dj.waitForBuffered(1,512),"First paced FX callback has a complete prepared source block");
        const auto allocations=realtimeAllocations.load(),io=samplerIoThreadViolations(),recordIo=audioRecordingIoThreadViolations();const auto before=f.dj.status();auto next=std::chrono::steady_clock::now();double maxMs=0;
        for(unsigned n=0;n<120;++n){next+=std::chrono::microseconds(10667);const auto start=std::chrono::steady_clock::now();f.engine.render(f.l.data(),f.r.data(),512);maxMs=std::max(maxMs,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());std::this_thread::sleep_until(next);}
        const auto after=f.dj.status();check(realtimeAllocations.load()==allocations && samplerIoThreadViolations()==io && audioRecordingIoThreadViolations()==recordIo,"eight FX have no callback allocations or file I/O");
        std::cout<<"FX_REALTIME max_ms="<<maxMs<<" underruns_before="<<before.decks[0].underruns+before.decks[1].underruns<<" underruns_after="<<after.decks[0].underruns+after.decks[1].underruns<<" initial_buffer_a="<<before.decks[0].bufferedFrames<<" initial_buffer_b="<<before.decks[1].bufferedFrames<<std::endl;
        check(after.decks[0].underruns+after.decks[1].underruns==before.decks[0].underruns+before.decks[1].underruns && maxMs<512000./48000,"eight-FX callback stays inside actual block budget without starvation");return;
    }
    check(false,"unknown effect test mode");
}
void professional(const std::string& mode,const std::filesystem::path& dir)
{
    Fixture f(dir);const auto a=dir/"source-A.wav",b=dir/"source-B.wav";tone(a,440,4);tone(b,880,4);f.load(0,a);f.load(1,b);
    if(mode=="pro_stereo")
    {
        check(!f.dj.routing().deviceReady && !f.dj.startRecording(dir/"no-device.wav"),"prepare alone never proves an audio device is running");
        f.engine.setAudioOutputCount(2,true);check(!f.dj.routing().cueAvailable && !f.dj.setHeadphoneCue(0,true) && !f.dj.setOutputRouting(0,1),"ordinary stereo does not claim independent cue");
        check(!f.dj.setOutputRouting(0,0,true) && !f.dj.setHeadphoneVolume(std::nan("")),"overlapping output pairs and invalid phones gain rejected");return;
    }
    const bool mono=mode=="pro_mono",sparse=mode=="pro_sparse";
    const unsigned count=mono?1:mode=="pro_unused"?6:4;
    f.engine.setAudioOutputCount(count,true);
    std::array<std::array<float,512>,8> channels{};std::array<float*,8> pointers{};for(unsigned n=0;n<pointers.size();++n)pointers[n]=channels[n].data();
    if(sparse)for(unsigned n:{0u,1u,4u,5u})pointers[n]=nullptr;
    const auto block=[&]{for(unsigned d=0;d<2;++d)if(f.dj.status().decks[d].playing)check(f.dj.waitForBuffered(d,512),"routed sources remain prepared");f.engine.renderOutputs(pointers.data(),int(sparse?8:count),512);};
    const auto rms=[](const auto& data){double sum=0;for(auto x:data)sum+=double(x)*x;return std::sqrt(sum/data.size());};
    check(f.dj.setCrossfader(1),"master selects B");
    if(!mono)check(f.dj.setHeadphoneCue(0,true) && f.dj.setHeadphoneVolume(1) && f.dj.setVolume(0,0),"cue before channel fader and crossfader");
    if(mode!="pro_record_silence")check(f.dj.play(0,true) && f.dj.play(1,true),"routed independent playback");
    if(mode=="pro_record_cue")check(f.dj.setVolume(1,0),"both channel faders silent in master");
    for(unsigned n=0;n<24;++n)block();
    if(mode=="pro_mono"){check(rms(channels[0])>.08 && !f.dj.routing().cueAvailable,"mono preserves actual downmixed master and disables independent cue");return;}
    if(mode=="pro_routes" || mode=="pro_swap" || mode=="pro_sparse" || mode=="pro_unused")
    {
        if(mode=="pro_swap")check(f.dj.setOutputRouting(1,0),"user swaps distinct master and cue pairs");
        std::vector<float> master,cue;for(unsigned n=0;n<40;++n){block();const unsigned m=mode=="pro_swap"?2:sparse?2:0,c=mode=="pro_swap"?0:sparse?6:2;master.insert(master.end(),channels[m].begin(),channels[m].end());cue.insert(cue.end(),channels[c].begin(),channels[c].end());if(mode=="pro_unused")check(rms(channels[4])==0 && rms(channels[5])==0,"unassigned active outputs are cleared");}
        check(std::abs(measuredPitch(master)-880)<1 && std::abs(measuredPitch(cue)-440)<1,"master and pre-fader cue contain different actual deck signals");
        if(sparse){const std::array<float*,2> lost{};f.engine.renderOutputs(lost.data(),2,512);const auto s=f.dj.status();check(!s.routing.deviceReady && s.headphonePeakLeft==0 && !s.decks[0].playing,"missing driver buffers stop playback and clear stale cue meters");}
        const std::array<float*,2> stereo{channels[0].data(),channels[1].data()};f.engine.setAudioOutputCount(2,true);f.engine.renderOutputs(stereo.data(),2,512);check(!f.dj.routing().cueAvailable && f.dj.status().headphonePeakLeft==0,"device downgrade never folds cue into master");return;
    }
    if(mode=="pro_record_overwrite")
    {
        const auto protectedPath=dir/"existing.wav";{std::ofstream out(protectedPath,std::ios::binary|std::ios::trunc);out<<"protected QA sentinel";}
        check(!f.dj.startRecording(protectedPath),"recording never overwrites an existing file");std::ifstream in(protectedPath,std::ios::binary);const std::string text((std::istreambuf_iterator<char>(in)),{});check(text=="protected QA sentinel","existing file is byte-identical");return;
    }
    const auto record=dir/("mix-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".wav");
    check(f.dj.startRecording(record),"queue exclusive post-master recording");const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(f.dj.recordingStatus().phase==RecordingPhase::opening && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    check(f.dj.recordingStatus().phase==RecordingPhase::ready,"writer opened WAV asynchronously");std::vector<float> reference;double cuePeak=0;
    for(unsigned n=0;n<90;++n)
    {
        if(mode=="pro_record_master"){if(n==0){f.dj.setVolume(0,1);f.dj.setCrossfader(0);}if(n==30)f.dj.setCrossfader(.5);if(n==60)f.dj.setCrossfader(1);}
        block();for(unsigned frame=0;frame<512;++frame){reference.push_back(channels[0][frame]);reference.push_back(channels[1][frame]);cuePeak=std::max(cuePeak,double(std::abs(channels[2][frame])));}
    }
    if(mode=="pro_record_device")check(f.engine.prepare(44100),"device rate change safely closes old-rate recording");else f.dj.stopRecording();
    f.dj.waitForRecording();const auto captured=f.dj.recordingStatus();
    check(captured.phase==RecordingPhase::complete && captured.writtenFrames==90*512 && captured.capturedFrames==captured.writtenFrames,"complete WAV contains every rendered master frame");
    check(captured.error==(mode=="pro_record_device"?RecordingError::inputLost:RecordingError::none),"recording reports real device changes");
    const auto decoded=openAudioFile(record,{});check(decoded.decoder && decoded.decoder->info.sampleRate==48000 && decoded.decoder->info.frames==captured.writtenFrames,"recording reopens through actual audio decoder at original device rate");
    std::vector<float> actual(reference.size());check(decoded.decoder->read(0,captured.writtenFrames,actual.data(),{}),"decode recorded master for signal comparison");
    double peak=0;for(std::size_t n=0;n<actual.size();++n){check(actual[n]==reference[n],"recorded float WAV exactly matches actual post-crossfader/post-master output");peak=std::max(peak,double(std::abs(actual[n])));}
    if(mode=="pro_record_cue")check(peak<1e-7 && cuePeak>.08,"audible independent headphones are excluded from silent master recording");
    else if(mode=="pro_record_silence")check(peak==0,"mix recording intentionally continues silence with both decks paused");
    else check(peak>.08,"recording contains actual master audio");
    std::cout<<"MASTER_RECORD frames="<<captured.writtenFrames<<" peak="<<peak<<" cue_peak="<<cuePeak<<"\n";
}
void performance(const std::string& mode,const std::filesystem::path& dir)
{
    if(mode.starts_with("bpm_"))
    {
        const double bpm=mode=="bpm_rock"?96:mode=="bpm_dance"?128:mode=="bpm_waltz"?108:120;
        DjTempoAnalyzer analysis(48000);std::array<float,512*2> pcm{};
        for(unsigned offset=0;offset<48000*20;offset+=512)
        {
            const auto count=std::min(512u,48000*20-offset);
            for(unsigned n=0;n<count;++n)
            {
                const double t=double(offset+n)/48000;
                const double beats=mode=="bpm_variable"?(t<10?t*2:20+(t-10)*2.45):t*bpm/60;
                const double phase=beats-std::floor(beats);
                double value=.18*std::exp(-phase*25)*std::sin(2*std::numbers::pi*73*t)+.04*std::sin(2*std::numbers::pi*220*t);
                if(mode=="bpm_rock")value+=.12*std::exp(-phase*38)*std::sin(2*std::numbers::pi*1900*t);
                if(mode=="bpm_waltz")value*=int(beats)%3==0?1:.65;
                if(mode=="bpm_ambient")value=.15*std::sin(2*std::numbers::pi*440*t)*std::min(1.,t/5);
                if(mode=="bpm_silence")value=0;
                pcm[n*2]=pcm[n*2+1]=float(value);
            }
            analysis.add(pcm.data(),count,2);
        }
        const auto result=analysis.finish();std::cout<<"BPM estimate="<<result.bpm<<" confidence="<<result.confidence<<" first="<<result.firstBeatSeconds<<" candidates="<<result.candidates[0]<<","<<result.candidates[1]<<","<<result.candidates[2]<<"\n";
        if(mode=="bpm_silence" || mode=="bpm_ambient")check(result.uncertain && result.confidence<.55,"rhythmically free input remains uncertain");
        else if(mode=="bpm_variable")check(result.uncertain,"variable tempo is not certified as one exact grid");
        else {check(std::any_of(result.candidates.begin(),result.candidates.end(),[&](double value){return std::abs(value-bpm)<.8;}),"correct tempo or half/double candidate");check(result.confidence>.4,"periodic genre-shaped fixture has evidence");}
        return;
    }
    Fixture f(dir);const auto a=dir/"performance.wav";
    tone(a,440,mode=="perf_cues"?6:mode.starts_with("perf_sync") || mode=="perf_live"?8:3,AudioExportFormat::wave,mode=="perf_sync_startup"?44100:48000);
    if(mode.starts_with("perf_persist"))check(f.dj.setStorageDirectory(dir/"cache"),"isolated track cache configuration");
    f.load(0,a);check(f.dj.setCrossfader(0),"select measured deck");
    if(mode.starts_with("perf_persist"))
    {
        if(mode=="perf_persist_shared")
        {
            f.load(1,a);check(f.dj.setQuantize(0,false) && f.dj.setQuantize(1,false),"independent cue-edit sources");
            check(f.dj.setHotCue(0,0,.333,"A") && f.dj.setHotCue(1,1,.555,"B") && f.dj.setBpm(0,123) && f.dj.setFirstBeat(1,.125),"different fields edited in both copies of one track");
            check(f.dj.flushTrackSettings() && f.dj.setHotCue(1,0,.777,"Newer B") && f.dj.flushTrackSettings(),"latest conflicting cue wins");
            const auto other=dir/"other.wav";tone(other,660);f.load(1,other);
            check(f.dj.setHotCue(0,1,.9,"Newer A") && f.dj.flushTrackSettings(),"stale deck snapshot edits another cue without erasing newer saved fields");f.dj.shutdown();
            Fixture restored(dir);check(restored.dj.setStorageDirectory(dir/"cache"),"shared fixture cache");restored.load(0,a);const auto s=restored.dj.status().decks[0];
            check(s.hotCues[0].set && s.hotCues[0].name=="Newer B" && std::abs(s.hotCues[0].seconds-.777)<1./48000 && s.hotCues[1].set && s.hotCues[1].name=="Newer A" && std::abs(s.hotCues[1].seconds-.9)<1./48000,"per-slot merges survive unloading either deck");
            check(s.bpm==123 && s.manualBpm && s.firstBeatSeconds==.125 && !s.quantize,"grid edits from either deck persist without overwriting each other");return;
        }
        if(mode=="perf_persist_removed")
        {
            check(f.dj.setHotCue(0,0,1,"Removed source") && f.dj.flushTrackSettings(),"cache before unplug simulation");check(std::filesystem::remove(a),"remove only this generated fixture");
            const auto other=dir/"replacement.wav";tone(other,660);f.load(0,other);check(!f.dj.status().storageError && f.dj.status().decks[0].track->path==other,"missing previous media does not prevent loading a new track");return;
        }
        check(f.dj.setBpm(0,123.45) && f.dj.setFirstBeat(0,.125) && f.dj.setQuantize(0,false),"manual persistent grid");
        check(f.dj.setHotCue(0,7,1.23456,"Named cue",0xffbb0088) && f.dj.setLoop(0,1,2,true),"persistent cue and loop");
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!f.dj.status().decks[0].analysis && std::chrono::steady_clock::now()<until)std::this_thread::sleep_for(std::chrono::milliseconds(1));
        check(f.dj.flushTrackSettings() && !f.dj.status().storageError,"atomic track cache save");const auto saved=f.dj.status().decks[0];f.dj.shutdown();
        if(mode=="perf_persist_corrupt")for(const auto& file:std::filesystem::directory_iterator(dir/"cache")){std::ofstream bad(file.path(),std::ios::binary|std::ios::trunc);bad<<std::string(100,'[');}
        if(mode=="perf_persist_changed")tone(a,990,3.1);
        Fixture restored(dir);check(restored.dj.setStorageDirectory(dir/"cache"),"new engine uses same cache");restored.load(0,a);const auto s=restored.dj.status().decks[0];
        if(mode=="perf_persist_corrupt"){check(!s.manualBpm && !s.hotCues[7].set && !s.loop.enabled,"malformed cache cannot mutate loaded deck");return;}
        if(mode=="perf_persist_changed"){check(!s.manualBpm && !s.hotCues[7].set && !s.loop.enabled && s.track->duration>3.09,"changed media never inherits stale cues or manual grid");return;}
        check(s.manualBpm && s.bpm==123.45 && s.firstBeatSeconds==.125 && !s.quantize,"manual grid restored across engine lifetime");
        check(s.hotCues[7].set && s.hotCues[7].seconds==saved.hotCues[7].seconds && s.hotCues[7].name=="Named cue" && s.hotCues[7].colour==0xffbb0088,"all cue fields preserved exactly");
        check(s.loop.enabled && s.loop.inSeconds==1 && s.loop.outSeconds==2 && s.analysis && s.peaks,"loop, offline BPM result and bounded waveform cache restored");return;
    }
    if(mode=="perf_loop_interaction")
    {
        check(f.dj.setQuantize(0,false) && f.dj.setLoop(0,1,2,true),"loop away from track start");
        check(f.dj.cue(0),"main cue exits loop");f.block(false);check(f.dj.waitForBuffered(0,1024),"main cue rebuffer");
        auto s=f.dj.status().decks[0];check(!s.loop.enabled && !s.playing && s.positionSeconds==0,"main cue remains at zero paused");
        check(f.dj.setLoopEnabled(0,true) && f.dj.seek(0,.25),"navigation outside loop");check(!f.dj.status().decks[0].loop.enabled,"outside seek exits loop");
        check(f.dj.setHotCue(0,0,.375) && f.dj.setLoopEnabled(0,true) && f.dj.triggerHotCue(0,0),"hot cue exits loop");f.block(false);check(f.dj.waitForBuffered(0,1024),"hot cue prebuffer");f.block();s=f.dj.status().decks[0];
        check(!s.loop.enabled && s.playing && std::abs(s.positionSeconds-.375)<.012,"hot cue begins at stored location");
        f.dj.setActive(false);const auto revision=f.dj.status().revision;check(!f.dj.triggerHotCue(0,0) && f.dj.status().revision==revision,"rejected hot cue has no partial mutation");return;
    }
    if(mode=="perf_live")
    {
        check(f.dj.play(0,true),"live tempo fixture");f.blocks(20);auto generation=f.dj.status().decks[0].generation;
        for(unsigned step=0;step<4;++step){check(f.dj.setSpeed(0,step%2?.85:1.25),"live speed adjustment");check(f.dj.setTempoMode(0,step%2?DjTempoMode::varispeed:DjTempoMode::preservePitch),"live mode adjustment");
            double previous=f.dj.status().decks[0].positionSeconds;for(unsigned n=0;n<35;++n){f.block();const auto s=f.dj.status().decks[0];check(s.generation==generation && s.positionSeconds>previous && s.positionSeconds-previous<.015,"live tempo/mode changes never seek or reverse");previous=s.positionSeconds;}}
        check(f.dj.status().decks[0].underruns==0,"live mode transition stays buffered");return;
    }
    if(mode=="perf_polyphonic" || mode=="perf_transients")
    {
        const auto complex=dir/"quality.wav";
        generated(complex,3,[&](double t){if(mode=="perf_transients"){const double age=t-.5-std::floor((t-.5)/.5)*.5;const float x=float(t>=.5?.3*std::exp(-age*140)*std::sin(2*std::numbers::pi*1500*t):0);return std::array<float,2>{x,x};}
            return std::array<float,2>{float(.12*std::sin(2*std::numbers::pi*440*t)+.08*std::sin(2*std::numbers::pi*660*t)),float(.16*std::sin(2*std::numbers::pi*880*t))};});
        f.load(0,complex);check(f.dj.setTempoMode(0,DjTempoMode::preservePitch) && f.dj.setSpeed(0,1.25),"quality neutral tempo");f.block(false);check(f.dj.waitForBuffered(0,1024),"quality preparation");check(f.dj.play(0,true),"quality playback");const auto audio=collect(f);
        if(mode=="perf_polyphonic"){
            const auto amplitude=[&](unsigned channel,double hz){double real=0,imag=0;const auto& data=audio[channel];const std::size_t begin=14400,end=data.size()-14400;for(auto n=begin;n<end;++n){const auto p=2*std::numbers::pi*hz*n/48000;real+=data[n]*std::cos(p);imag+=data[n]*std::sin(p);}return 2*std::hypot(real,imag)/(end-begin);};
            const auto l440=amplitude(0,440),l660=amplitude(0,660),r880=amplitude(1,880),cross=amplitude(1,440);
            std::cout<<"POLYPHONIC left440="<<l440<<" left660="<<l660<<" right880="<<r880<<" crosstalk="<<cross<<"\n";
            check(l440>.07 && l660>.04 && r880>.09 && cross<.001,"neutral polyphonic content and stereo separation");check(amplitude(0,550)<.01 && amplitude(1,1100)<.01,"neutral output does not contain resampling-shifted fundamentals");
        }else{double maxError=0;for(unsigned beat=1;beat<=5;++beat){const double expected=beat*.5/1.25;const auto center=std::size_t(expected*48000);double best=0;std::size_t peak=center;
                for(auto n=center-3840;n<center+3840 && n<audio[0].size();++n){const auto value=std::abs(audio[0][n]);if(value>best){best=value;peak=n;}}check(best>.015,"transient remains audible in measured output");maxError=std::max(maxError,std::abs(double(peak)/48000-expected));}
            std::cout<<"TRANSIENT maximum_peak_timing_error_seconds="<<maxError<<"\n";check(maxError<.06,"documented neutral transient timing budget");}return;
    }
    if(mode=="perf_grid" || mode=="perf_cues")
    {
        check(f.dj.setBpm(0,120) && f.dj.setFirstBeat(0,.1),"manual constant beatgrid");
        if(mode=="perf_grid")
        {
            check(!f.dj.setBpm(0,0) && !f.dj.setBpm(0,401) && !f.dj.setFirstBeat(0,100),"grid bounds");
            check(f.dj.analyzeBpm(0),"asynchronous reanalysis");const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
            while(!f.dj.status().decks[0].analysis && std::chrono::steady_clock::now()<until)std::this_thread::sleep_for(std::chrono::milliseconds(1));
            const auto s=f.dj.status().decks[0];check(s.manualBpm && s.bpm==120 && s.firstBeatSeconds==.1,"manual grid survives offline result publication");return;
        }
        for(unsigned n=0;n<8;++n)check(f.dj.setHotCue(0,n,.21+n*.5,"Cue "+std::to_string(n),0xff44bbff+n),"set eight named coloured hot cues");
        auto state=f.dj.status().decks[0];for(unsigned n=0;n<8;++n)check(std::abs(state.hotCues[n].seconds-(.1+n*.5))<1./48000 && state.hotCues[n].set,"hot cue quantized to beat");
        const auto before=state.hotCues[3].seconds;check(f.dj.setFirstBeat(0,.18),"correct beatgrid after cue");
        check(f.dj.renameHotCue(0,3,"User cue") && f.dj.colourHotCue(0,3,0xffff00ff),"rename/recolour independently");
        check(f.dj.status().decks[0].hotCues[3].seconds==before,"renaming does not move stored cue");
        check(f.dj.clearHotCue(0,7) && !f.dj.triggerHotCue(0,7) && !f.dj.setHotCue(0,8,0),"delete and validate hot cue slots");
        check(f.dj.triggerHotCue(0,3),"trigger stored hot cue");check(f.dj.waitForBuffered(0,1024),"cue prepares requested location");f.block();check(std::abs(f.dj.status().decks[0].positionSeconds-before)<.012,"hot cue applied within one output block");return;
    }
    if(mode=="perf_loop" || mode=="perf_loop_neutral")
    {
        check(f.dj.setBpm(0,120),"loop BPM");check(f.dj.setLoopBeats(0,.25),"quarter beat loop");
        check(f.dj.scaleLoop(0,2) && f.dj.scaleLoop(0,.5),"double/halve loop");check(!f.dj.scaleLoop(0,.5),"loop minimum remains quarter beat");
        if(mode=="perf_loop_neutral")check(f.dj.setTempoMode(0,DjTempoMode::preservePitch) && f.dj.setSpeed(0,1.1),"neutral loop processing");
        f.block(false);check(f.dj.waitForBuffered(0,1024),"loop prebuffer");check(f.dj.play(0,true),"loop play");f.blocks(80);
        auto state=f.dj.status().decks[0];check(state.positionSeconds>=0 && state.positionSeconds<.125,"active loop remains in sample range");
        const auto generation=state.generation;check(f.dj.setLoopEnabled(0,false),"exit loop");f.blocks(30);state=f.dj.status().decks[0];
        check(state.positionSeconds>.125 && state.generation==generation,"loop exit continues without a source seek");return;
    }
    if(mode=="perf_loop_inout")
    {
        const auto longTrack=dir/"loop-lengths.wav";tone(longTrack,440,20);f.load(0,longTrack);check(f.dj.setBpm(0,120) && f.dj.setFirstBeat(0,0),"explicit loop test grid");
        for(double beats:{.25,.5,1.,2.,4.,8.,16.,32.}){check(f.dj.setLoopBeats(0,beats),"all documented loop preset lengths");const auto s=f.dj.status().decks[0];check(s.loop.enabled && std::abs((s.loop.outSeconds-s.loop.inSeconds)*2-beats)<1./24000,"preset has exact requested beat length");}
        check(f.dj.setLoopIn(0,.26) && f.dj.setLoopOut(0,1.24),"manual IN/OUT quantized to quarter beats");auto s=f.dj.status().decks[0];check(s.loop.enabled && s.loop.inSeconds==.25 && s.loop.outSeconds==1.25,"manual loop boundaries");
        const auto revision=f.dj.status().revision;check(!f.dj.setLoopOut(0,.2) && f.dj.status().revision==revision,"invalid OUT has no partial mutation");
        check(f.dj.setQuantize(0,false) && f.dj.setLoopIn(0,.123456) && f.dj.setLoopOut(0,.654321),"unquantized manual loop");s=f.dj.status().decks[0];check(std::abs(s.loop.inSeconds-.123456)<=.5/48000 && std::abs(s.loop.outSeconds-.654321)<=.5/48000,"manual loop boundaries use source-frame precision");return;
    }
    if(mode=="perf_sync_audio")
    {
        const auto pulse=[&](const std::filesystem::path& path,double bpm,unsigned channel){generated(path,8,[&](double t){const double phase=t*bpm/60-std::floor(t*bpm/60);std::array<float,2> sample{};sample[channel]=float(.25*std::exp(-phase*70)*std::sin(2*std::numbers::pi*1500*t));return sample;});};
        const auto left=dir/"left-120.wav",right=dir/"right-128.wav";pulse(left,120,0);pulse(right,128,1);f.load(0,left);f.load(1,right);
        check(f.dj.setBpm(0,120) && f.dj.setBpm(1,128) && f.dj.setFirstBeat(0,0) && f.dj.setFirstBeat(1,0) && f.dj.setTempoMode(1,DjTempoMode::preservePitch) && f.dj.setCrossfader(.5),"independent pulse tracks and neutral slave");
        check(f.dj.setSync(1,0,true) && f.dj.play(0,true) && f.dj.play(1,true),"sync pulse audio");f.blocks(100);
        std::array<std::vector<float>,2> audio;for(unsigned n=0;n<300;++n){f.block();audio[0].insert(audio[0].end(),f.l.begin(),f.l.end());audio[1].insert(audio[1].end(),f.r.begin(),f.r.end());}
        // Compare actual 5-ms RMS envelopes rather than inferring audible phase
        // from transport counters. The sources occupy different output channels.
        std::array<std::vector<double>,2> envelope;
        for(unsigned c=0;c<2;++c)for(std::size_t n=0;n+240<=audio[c].size();n+=240){double sum=0;for(unsigned k=0;k<240;++k)sum+=double(audio[c][n+k])*audio[c][n+k];envelope[c].push_back(std::sqrt(sum/240));}
        double best=-1;int lag=0;for(int shift=-20;shift<=20;++shift){double dot=0,a2=0,b2=0;for(int n=20;n<int(envelope[0].size())-20;++n){const double a=envelope[0][n],b=envelope[1][n+shift];dot+=a*b;a2+=a*a;b2+=b*b;}const double correlation=dot/std::sqrt(std::max(1e-20,a2*b2));if(correlation>best){best=correlation;lag=shift;}}
        std::cout<<"SYNC_AUDIO envelope_lag_seconds="<<lag*.005<<" correlation="<<best<<"\n";check(std::abs(lag)*.005<.03 && best>.85,"actual audible pulse envelopes align under neutral sync");return;
    }
    if(mode=="perf_stretch_limits")
    {
        check(f.dj.setSpeed(0,1.6) && !f.dj.setTempoMode(0,DjTempoMode::preservePitch),"neutral tempo limit is explicit");
        check(f.dj.setSpeed(0,1) && f.dj.setTempoMode(0,DjTempoMode::preservePitch),"supported neutral mode");
        check(!f.dj.setSpeed(0,.74) && !f.dj.setSpeed(0,1.51),"neutral bounds enforced");return;
    }
    if(mode=="perf_buffer_starvation")
    {
        check(f.dj.setTempoMode(0,DjTempoMode::preservePitch) && f.dj.setSpeed(0,.75),"deliberately outrun neutral producer");f.block(false);check(f.dj.waitForBuffered(0,4096),"starvation fixture starts fully prepared");check(f.dj.play(0,true),"starvation fixture plays");
        for(unsigned n=0;n<1000 && !f.dj.status().decks[0].underruns;++n)f.block(false);
        const auto s=f.dj.status().decks[0];check(s.phase==DjDeckPhase::ready && !s.preparing && s.underruns>0,"genuine starvation after prepared playback is still reported");return;
    }
    if(mode=="perf_sync_startup")
    {
        const auto b=dir/"startup-slave.wav";tone(b,880,8,AudioExportFormat::wave,44100);f.load(1,b);
        check(f.dj.setBpm(0,120) && f.dj.setBpm(1,128) && f.dj.setFirstBeat(0,0) && f.dj.setFirstBeat(1,0),"startup known grids");
        check(f.dj.setTempoMode(1,DjTempoMode::preservePitch),"paused mode change immediately before Play");
        check(f.dj.play(0,true) && f.dj.play(1,true),"queued playback while new mode prepares");
        auto next=std::chrono::steady_clock::now();
        for(unsigned n=0;n<600;++n){if(n==12 || n==350)check(f.dj.setSync(1,0,true),"sync during actual paced startup");if(n==300){check(f.dj.setSync(1,0,false) && f.dj.seek(1,.25),"live seek before reacquiring");}
            next+=std::chrono::microseconds(2667);f.engine.render(f.l.data(),f.r.data(),128);std::this_thread::sleep_until(next);}
        const auto s=f.dj.status();std::cout<<"PACED_STARTUP underruns_A="<<s.decks[0].underruns<<" underruns_B="<<s.decks[1].underruns<<" position_A="<<s.decks[0].positionSeconds<<" position_B="<<s.decks[1].positionSeconds<<"\n";
        check(s.decks[0].underruns==0 && s.decks[1].underruns==0 && !s.decks[1].syncAcquiring,"startup, seek and sync at 128-frame device pace stay buffered");return;
    }
    if(mode.starts_with("perf_sync") || mode=="perf_realtime_stretch")
    {
        const auto b=dir/"slave.wav";tone(b,880,8);f.load(1,b);check(f.dj.setBpm(0,120) && f.dj.setBpm(1,128),"known independent tempos");
        check(f.dj.setFirstBeat(0,0) && f.dj.setFirstBeat(1,0),"known grid anchors");
        check(f.dj.setTempoMode(1,DjTempoMode::preservePitch),"slave neutral tempo");
        if(mode=="perf_sync_loop")check(f.dj.setLoopBeats(0,.25) && f.dj.setLoopBeats(1,.25),"quantized quarter-beat loops on both sync decks");
        f.block(false);check(f.dj.waitForBuffered(1,1024),"slave neutral prebuffer");check(f.dj.play(0,true) && f.dj.play(1,true),"play both sources");f.blocks(12);
        check(f.dj.setSync(1,0,true),"enable B follows A");f.block(false);
        const bool paced=mode=="perf_realtime_stretch";
        const auto cadence=std::chrono::microseconds(10667);
        auto next=std::chrono::steady_clock::now();
        double maxPhase=0;
        for(unsigned n=0;n<100;++n)
        {
            // The realtime case keeps one device cadence across both loops.
            // A faster-than-realtime phase loop can empty the master ring
            // immediately before the first measured callback.
            f.block(!paced);
            if(n>25){const auto s=f.dj.status();auto error=s.decks[0].positionSeconds*2-s.decks[1].positionSeconds*128/60;const double period=mode=="perf_sync_loop"?.25:1;error-=std::round(error/period)*period;maxPhase=std::max(maxPhase,std::abs(error));}
            if(paced){next+=cadence;std::this_thread::sleep_until(next);}
        }
        std::cout<<"SYNC maximum_phase_beats="<<maxPhase<<"\n";check(maxPhase<.01,"slave stays within documented phase budget");
        auto status=f.dj.status();check(std::abs(status.decks[1].speed-120./128)<1e-10,"slave effective BPM matches master");
        if(mode=="perf_sync_loop"){check(status.decks[0].positionSeconds<.125 && status.decks[1].positionSeconds<60./128*.25 && !status.decks[1].syncAcquiring,"short-loop sync acquires without holding a deck indefinitely");return;}
        if(mode=="perf_sync_change" || mode=="perf_sync_swap")
        {
            unsigned master=0,slave=1;if(mode=="perf_sync_swap"){check(f.dj.setTempoMaster(1),"swap active tempo master");master=1;slave=0;}
            else check(f.dj.setSpeed(0,1.1),"master tempo change while both decks play");
            maxPhase=0;for(unsigned n=0;n<160;++n){f.block();if(n>100){status=f.dj.status();double error=status.decks[0].positionSeconds*2-status.decks[1].positionSeconds*128/60;error-=std::round(error);maxPhase=std::max(maxPhase,std::abs(error));}}
            status=f.dj.status();check(status.decks[slave].syncMaster==int(master) && status.decks[master].syncMaster<0,"one-way sync relationship after master change");
            check(std::abs(status.decks[slave].bpm*status.decks[slave].speed-status.decks[master].bpm*status.decks[master].speed)<1e-8 && maxPhase<.01,"live sync follows changed master rate and phase");return;
        }
        if(mode=="perf_sync_disable")
        {
            const auto before=status.decks[1];check(f.dj.setSync(1,0,false),"disable sync");f.block();const auto after=f.dj.status().decks[1];
            check(after.generation==before.generation && after.positionSeconds>before.positionSeconds && after.positionSeconds-before.positionSeconds<.012,"sync off does not seek or jump");return;
        }
        if(mode=="perf_realtime_stretch")
        {
            const auto allocation=realtimeAllocations.load(),io=samplerIoThreadViolations();std::uint64_t underruns=status.decks[0].underruns+status.decks[1].underruns;
            std::array<std::uint64_t,2> firstBuffer{status.decks[0].bufferedFrames,status.decks[1].bufferedFrames};
            int firstUnderrun=-1;std::array<std::uint64_t,2> previousBuffer=firstBuffer,bufferBeforeUnderrun{};
            double maxMs=0,maxLatenessMs=0;
            for(unsigned n=0;n<100;++n)
            {
                const auto begin=std::chrono::steady_clock::now();
                maxLatenessMs=std::max(maxLatenessMs,std::chrono::duration<double,std::milli>(begin-next).count());
                next+=cadence;
                f.engine.render(f.l.data(),f.r.data(),512);
                maxMs=std::max(maxMs,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
                const auto sample=f.dj.status();
                if(firstUnderrun<0 && sample.decks[0].underruns+sample.decks[1].underruns!=underruns)
                {firstUnderrun=int(n);bufferBeforeUnderrun=previousBuffer;}
                previousBuffer={sample.decks[0].bufferedFrames,sample.decks[1].bufferedFrames};
                std::this_thread::sleep_until(next);
            }
            std::cout<<"NEUTRAL_PACING startup_A="<<firstBuffer[0]<<" startup_B="<<firstBuffer[1]
                     <<" first_underrun_block="<<firstUnderrun<<" preceding_A="<<bufferBeforeUnderrun[0]
                     <<" preceding_B="<<bufferBeforeUnderrun[1]<<" max_lateness_ms="<<maxLatenessMs
                     <<" callback_max_ms="<<maxMs<<'\n';
            status=f.dj.status();check(realtimeAllocations.load()==allocation && samplerIoThreadViolations()==io,"stretch has no callback allocation or decoder I/O");
            check(status.decks[0].underruns+status.decks[1].underruns==underruns,"workers supply neutral audio at actual device pace");check(maxMs<512000./48000,"neutral callback within device budget");std::cout<<"NEUTRAL callback_max_ms="<<maxMs<<"\n";
        }
        return;
    }
    const bool neutral=mode!="perf_varispeed";
    const double speed=mode=="perf_stretch075"?.75:mode=="perf_stretch150"?1.5:mode=="perf_stretch100"?1:1.25;
    if(neutral)check(f.dj.setTempoMode(0,DjTempoMode::preservePitch),"choose genuine pitch-preserving tempo mode");
    check(f.dj.setSpeed(0,speed),"set requested tempo factor");f.block(false);check(f.dj.waitForBuffered(0,1024,10000),"neutral pre-roll completed off callback");
    check(f.dj.play(0,true),"start measured signal");const auto begin=std::chrono::steady_clock::now();const auto rendered=collect(f);
    const auto hz=measuredPitch(rendered[0]);const double expected=neutral?440:440*speed;
    const double duration=double(rendered[0].size())/48000;
    std::cout<<"QUALITY mode="<<mode<<" speed="<<speed<<" frequency_hz="<<hz<<" duration="<<duration<<" wall_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<<"\n";
    check(std::abs(hz-expected)<1,"tempo and pitch are independently verified");check(std::abs(duration-3/speed)<.02,"actual rendered duration follows tempo ratio");
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"DJ test mode and own fixture directory required");const std::string mode=argv[1];const auto dir=std::filesystem::u8path(argv[2]);std::filesystem::create_directories(dir);
        if(mode.starts_with("rt_") || mode=="quality_transitions"){profileTests(mode,dir);return 0;}
        if(mode.starts_with("session_")){sessionTests(mode,dir);return 0;}
        if(mode.starts_with("export_")){exportTests(mode,dir);return 0;}
        if(mode.starts_with("lib_")){libraryTests(mode,dir);return 0;}
        if(mode.starts_with("tags_")){tagTests(mode,dir);return 0;}
        if(mode.starts_with("fx_")){effectPerformance(mode,dir);return 0;}
        if(mode.starts_with("pro_")){professional(mode,dir);return 0;}
        if(mode.starts_with("bpm_") || mode.starts_with("perf_")){performance(mode,dir);return 0;}
        if(mode=="crossfade_linear" || mode=="crossfade_power")
        {
            const auto curve=mode=="crossfade_linear"?DjCurve::linear:DjCurve::equalPower;
            for(int n=0;n<=1000;++n){const auto x=n/1000.;const auto w=DjEngine::crossfaderGains(x,curve);check(w[0]>=0 && w[1]>=0,"nonnegative crossfader weights");check(std::abs((curve==DjCurve::linear?w[0]+w[1]:w[0]*w[0]+w[1]*w[1])-1)<1e-12,"crossfader curve equation");}
            check(DjEngine::crossfaderGains(0,curve)==std::array<double,2>{1,0},"left endpoint A only");check(DjEngine::crossfaderGains(1,curve)==std::array<double,2>{0,1},"right endpoint B only");return 0;
        }
        if(mode=="limits")
        {
            DjEngine dj;check(!dj.setGain(2,1) && !dj.setVolume(2,1) && !dj.seek(2,0),"invalid deck rejected");
            check(!dj.setEq(0,3,1) && !dj.setEq(0,0,-1) && !dj.setGain(0,5),"mixer bounds");
            check(!dj.setCrossfader(-.1) && !dj.setCrossfader(1.1) && !dj.setCrossfader(std::nan("")),"invalid crossfader");
            check(!dj.setSpeed(0,.49) && !dj.setSpeed(0,2.01) && !dj.setMasterVolume(std::nan("")),"rate and master bounds");
            check(!dj.play(0,true) && !dj.load(0,{}),"empty deck does not play");return 0;
        }
        const bool alternateRate=mode=="device_rate";const unsigned outputRate=alternateRate?44100:48000;
        if(mode=="device_race")
        {
            const auto path=dir/"rate.wav";tone(path,440);
            for(unsigned attempt=0;attempt<16;++attempt)
            {
                auto audio=std::make_unique<AudioEngine>();std::atomic<bool> go{};
                std::jthread device([&]{while(!go.load(std::memory_order_acquire))std::this_thread::yield();for(unsigned n=0;n<32;++n)check(audio->prepare(n%2?44100:48000),"device rate prepare");});
                go.store(true,std::memory_order_release);auto& dj=audio->dj();device.join();check(audio->telemetry().sampleRate==44100,"published final device rate");
                dj.setActive(true);check(dj.load(0,path) && dj.waitForBuffered(0,4096),"DJ prepared after concurrent creation");check(dj.play(0,true),"play concurrent-rate fixture");
                std::array<float,4096> l{},r{};audio->render(l.data(),r.data(),4096);
                check(std::abs(dj.status().decks[0].positionSeconds-4095./44100)<2./44100,"lazy publication retains current device sample rate");
            }
            return 0;
        }
        Fixture f(dir,outputRate);
        if(mode=="missing")
        {
            check(f.dj.load(0,dir/"does-not-exist.wav"),"queue missing file");check(!f.dj.waitForBuffered(0,512,2000),"missing file fails preparation");check(f.dj.status().decks[0].phase==DjDeckPhase::failed,"missing file status");f.block(false);check(f.rms()==0,"failed deck silent");return 0;
        }
        AudioExportFormat format=mode=="flac"?AudioExportFormat::flac:mode=="mp3"?AudioExportFormat::mp3:AudioExportFormat::wave;
        const double frequency=mode=="eq_low"?80:mode=="eq_mid"?1000:mode=="eq_high"?10000:440;
        const auto a=dir/(std::string("A")+exportExtension(format));tone(a,frequency,mode=="large_stream"?120:mode=="end"?.15:3,format);
        f.load(0,a);
        if(mode=="waveform")
        {
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(!f.dj.status().decks[0].peaks && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));
            const auto s=f.dj.status().decks[0];check(s.peaks && s.peaks->bins.size()<=65536 && !s.peaks->bins.empty(),"bounded asynchronous waveform cache");
            float peak=0;for(const auto& p:s.peaks->bins)peak=std::max(peak,p.maximum);check(peak>.19f && peak<.21f,"waveform peak envelope");return 0;
        }
        if(mode=="large_stream")
        {
            const auto s=f.dj.status().decks[0];check(s.track && s.track->duration==120,"large duration metadata");check(s.bufferedFrames<=DjEngine::bufferFrames,"fixed PCM buffer independent of file size");check(s.decodedFrames<=DjEngine::bufferFrames,"deck does not decode complete file into RAM");return 0;
        }
        if(mode=="reload")
        {
            f.load(0,a);f.block(false);check(f.dj.waitForBuffered(0,1024),"same file reload produces new generation");check(f.dj.status().decks[0].phase==DjDeckPhase::ready,"reload ready");return 0;
        }
        if(mode=="shutdown")
        {check(f.dj.load(1,a),"load during shutdown");f.engine.shutdown();f.engine.shutdown();return 0;}
        check(f.dj.setCrossfader(0),"select A");check(f.dj.play(0,true),"play A");f.blocks(8);check(f.rms()>.12 && f.rms()<.16,"audible deck A");
        if(mode=="wav" || mode=="flac" || mode=="mp3")
        {const auto s=f.dj.status().decks[0];check(s.positionSeconds>.07 && s.positionSeconds<.1,"stream playback advances");check(s.underruns==0,"no initial streaming underruns");return 0;}
        if(mode=="transport")
        {
            const auto position=f.dj.status().decks[0].positionSeconds;check(f.dj.play(0,false),"pause A");f.blocks(8);check(f.rms()<1e-6,"pause fades to silence");check(f.dj.status().decks[0].positionSeconds==position,"pause preserves position");check(f.dj.play(0,true),"resume A");f.blocks(4);check(f.dj.status().decks[0].positionSeconds>position,"resume continues");return 0;
        }
        if(mode=="end")
        {
            for(unsigned n=0;n<40 && !f.dj.status().decks[0].ended;++n){f.block(false);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            check(f.dj.status().decks[0].ended && !f.dj.status().decks[0].playing,"deck stops at file end");f.blocks(4);check(f.rms()<1e-6,"end of file fades to silence");return 0;
        }
        if(mode=="seek" || mode=="cue")
        {
            if(mode=="cue"){check(f.dj.cue(0),"cue to beginning");f.block(false);check(f.dj.status().decks[0].positionSeconds==0 && !f.dj.status().decks[0].playing,"cue paused at zero");}
            else {f.relocate(0,1.25);check(f.dj.play(0,true),"play seek result");f.block();const auto position=f.dj.status().decks[0].positionSeconds;check(position>=1.25 && position<1.262,"seek accuracy within one output block");}
            return 0;
        }
        if(mode=="device_rate")
        {check(std::abs(f.dj.status().decks[0].positionSeconds-4095./44100)<2./44100,"independent source/output sample rates");return 0;}
        if(mode=="eq")
        {for(unsigned b=0;b<3;++b)check(f.dj.setEq(0,b,0),"kill EQ band");f.blocks(10);check(f.rms()<1e-6,"all EQ bands killed means silence");return 0;}
        if(mode=="eq_low" || mode=="eq_mid" || mode=="eq_high")
        {
            const auto original=f.rms();const unsigned band=mode=="eq_low"?0:mode=="eq_mid"?1:2;
            check(f.dj.setEq(0,band,0),"kill specific band");f.blocks(10);const auto ratio=f.rms()/original;
            std::cout<<"EQ band="<<band<<" frequency="<<frequency<<" ratio="<<ratio<<"\n";check(ratio<.65,"EQ attenuates its actual frequency band");return 0;
        }
        if(mode=="mode_isolation")
        {
            const auto pos=f.dj.status().decks[0].positionSeconds;check(f.engine.seek(9600),"set separate DAW playhead");f.blocks(4);check(f.engine.telemetry().positionTicks==9600,"DJ rendering never advances DAW ticks");
            f.dj.setActive(false);check(!f.dj.status().decks[0].playing,"leaving DJ pauses decks");f.block(false);check(f.rms()==0,"DAW empty graph remains silent");check(f.dj.status().decks[0].positionSeconds>pos,"deck retained last position");return 0;
        }
        if(mode=="realtime")
        {
            const auto b=dir/"B.wav";tone(b,880);f.load(1,b);check(f.dj.play(1,true) && f.dj.setCrossfader(.5),"RT test plays both decks");
            const auto before=realtimeAllocations.load(),io=samplerIoThreadViolations();double total=0,max=0;
            for(unsigned n=0;n<100;++n){check(f.dj.waitForBuffered(0,512) && f.dj.waitForBuffered(1,512),"RT prebuffer for both decks");const auto start=std::chrono::steady_clock::now();f.engine.render(f.l.data(),f.r.data(),512);const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();total+=elapsed;max=std::max(max,elapsed);}
            std::cout<<"DJ callback average_ms="<<total/100<<" max_ms="<<max<<" budget_ms="<<512000./48000<<"\n";
            check(realtimeAllocations.load()==before,"no allocation on audio callback");check(samplerIoThreadViolations()==io,"no decoder I/O on audio callback");check(total/100<512000./48000*.5 && max<512000./48000,"DJ callback meets device block budget");return 0;
        }
        if(mode=="smoothing")
        {
            check(f.dj.setGain(0,0),"gain gesture");float previous=f.l.back(),largest=0;
            f.block();for(float x:f.l){largest=std::max(largest,std::abs(x-previous));previous=x;}
            check(largest<.025f,"gain ramp does not add a discontinuity");f.blocks(8);check(f.rms()<1e-6,"gain reaches silence");return 0;
        }
        const auto b=dir/"B.wav";tone(b,880);f.load(1,b);
        check(f.dj.status().decks[1].positionSeconds==0,"B position independent while A plays");
        check(f.dj.play(1,true),"play B");
        if(mode=="independent")
        {
            check(f.dj.play(0,false),"pause A independently");const auto position=f.dj.status().decks[0].positionSeconds;f.blocks(8);
            check(f.dj.status().decks[0].positionSeconds==position && f.dj.status().decks[1].positionSeconds>.07,"independent deck clocks and transport");return 0;
        }
        if(mode=="simultaneous")
        {check(f.dj.setCrossfader(.5),"center mix");f.blocks(12);const auto s=f.dj.status();check(s.decks[0].playing && s.decks[1].playing && s.decks[0].positionSeconds>s.decks[1].positionSeconds,"simultaneous independent playback");check(f.rms()>.12 && f.rms()<.17,"equal-power mix energy");return 0;}
        if(mode=="crossfade_audio")
        {
            auto projection=[&](double frequency){double a=0,b=0;for(unsigned n=0;n<f.l.size();++n){a+=f.l[n]*std::cos(2*std::numbers::pi*frequency*n/48000);b+=f.l[n]*std::sin(2*std::numbers::pi*frequency*n/48000);}return 2*std::hypot(a,b)/f.l.size();};
            f.blocks(10);check(projection(440)>.18 && projection(880)<.02,"left endpoint contains A and excludes B");
            check(f.dj.setCrossfader(1),"sweep to B");f.blocks(12);check(projection(880)>.18 && projection(440)<.02,"right endpoint contains B and excludes A");
            check(f.dj.setCrossfader(.5),"center crossfader");f.blocks(12);check(projection(440)>.12 && projection(880)>.12,"center includes both decks");return 0;
        }
        throw std::runtime_error("Unknown DJ phase 3A test");
    }
    catch(const std::exception& e){std::cerr<<"DJ TEST FAILED: "<<e.what()<<"\n";return 1;}
}
