#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/engine/DjAutomix.h>
#include <opendaw/engine/SampleStreaming.h>
#include <opendaw/model/Diagnostics.h>
#include "../src/engine/AudioTags.h"
#include "../src/engine/AudioFileDecoder.h"
#include <cstdlib>
#include <new>
#include <opendaw/analyzer/Analyzer.h>
#include <numbers>
#include <numeric>
#include <opendaw/engine/AudioEngine.h>
#include <fstream>
#include <iostream>
#include <thread>
#include <cmath>
#include <limits>
namespace {std::atomic<std::uint64_t> rtAllocations{};}
void* operator new(std::size_t count){if(opendaw::diagnostics::isRealtimeThread())++rtAllocations;if(auto* p=std::malloc(std::max(count,std::size_t{1})))return p;throw std::bad_alloc();}
void* operator new[](std::size_t count){return ::operator new(count);}
void operator delete(void* p) noexcept{std::free(p);}void operator delete[](void* p) noexcept{std::free(p);}void operator delete(void* p,std::size_t) noexcept{std::free(p);}void operator delete[](void* p,std::size_t) noexcept{std::free(p);}
using namespace opendaw::engine;
namespace
{
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void collections(const std::string& mode,const std::filesystem::path& dir)
{
    AudioEngine audio;check(audio.prepare(48000),"prepare shared engine");DjWorkspace workspace(audio.dj());std::string error;
    auto create=[&](DjCollections& c){c.playlists.push_back({nextDjCollectionId(c),"Test playlist",{}});return addDjTracks(c,c.playlists.back().tracks,{dir/"a.wav",dir/"b.wav",dir/"c.wav",dir/"d.wav"});};
    check(workspace.editCollections(create),"atomic create with four ordered entries");const auto original=workspace.collections();
    if(mode=="collections_bounds")
    {
        for(const auto bad:{-1.,0.,121.,std::numeric_limits<double>::quiet_NaN()})check(!workspace.editCollections([&](auto& c){c.automix.seconds=bad;return true;}),"invalid duration rejected atomically");
        check(!workspace.editCollections([&](auto& c){c.playlists[0].tracks[0].path="relative.wav";return true;}),"relative references rejected");
        check(!workspace.editCollections([&](auto& c){c.playlists[0].tracks[0].id=c.playlists[0].id;return true;}),"duplicate stable IDs rejected");
        check(!workspace.editCollections([&](auto& c){c.queueCursor=1;return true;}),"cursor cannot exceed queue");
        check(workspace.collections()==original,"failed transactions preserve exact collections");return;
    }
    if(mode=="collections_undo")
    {check(workspace.undoCollections() && workspace.collections()==DjCollections{},"undo restores empty model");check(workspace.redoCollections() && workspace.collections()==original,"redo restores stable IDs and exact order");return;}
    if(mode=="collections_order")
    {
        check(workspace.editCollections([&](auto& c){return moveDjTrack(c.playlists[0].tracks,0,3);}),"reorder preserves list membership");const auto tracks=workspace.collections().playlists[0].tracks;check(tracks[0].path==dir/"b.wav" && tracks[3].path==dir/"a.wav","explicit playlist order");
        check(workspace.editCollections([&](auto& c){return addDjTracks(c,c.queue,{tracks[0].path,tracks[3].path});}),"independent queue append");check(workspace.collections().playlists[0].tracks==tracks && workspace.collections().queue[0].path==dir/"b.wav","queue edits preserve playlist");return;
    }
    if(mode=="collections_limits")
    {check(workspace.editCollections([&](auto& c){std::vector<std::filesystem::path> paths(64,dir/"a.wav");return addDjTracks(c,c.queue,paths);}),"bounded full queue accepted");const auto full=workspace.collections();check(!workspace.editCollections([&](auto& c){return addDjTracks(c,c.queue,{dir/"b.wav"});}) && workspace.collections()==full,"over-limit batch cannot partially append");return;}
    if(mode=="collections_session")
    {
        check(workspace.editCollections([&](auto& c){c.automix.secondsMode=true;c.automix.seconds=3.25;c.automix.profile=DjTransitionProfile::energy;c.activePlaylist=c.playlists[0].id;c.playlists[0].tracks[0].mixIn=1;c.playlists[0].tracks[0].mixOut=8;return addDjTracks(c,c.queue,{dir/"d.wav",dir/"a.wav"});}),"configure version 2 payload");
        DjSessionData session;check(audio.dj().captureSession(session,error),"capture native deck/mixer state");session.collections=workspace.collections();session.automixHeadroom=true;const auto path=dir/"phase4.odj";check(writeDjSession(path,session,true,error),"write extended session");auto loaded=readDjSession(path,error);check(loaded && loaded->collections==session.collections && loaded->automixHeadroom,"exact collections/settings/cues session roundtrip");
        check(writeDjSession(dir/"legacy.odj",DjSessionData{},true,error),"write legacy-compatible empty session");auto legacy=readDjSession(dir/"legacy.odj",error);check(legacy && legacy->collections==DjCollections{},"version 1 remains readable");return;
    }
    if(mode=="collections_async")
    {
        const auto path=dir/"async.odj";check(workspace.save(path,true),"asynchronous collections save");for(int n=0;n<5000 && workspace.status().phase==DjJobPhase::running;++n){workspace.tick();std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(workspace.status().phase==DjJobPhase::complete,"save completes");check(workspace.undoCollections(),"modify before reopen");check(workspace.open(path),"queue async restore");for(int n=0;n<5000 && workspace.status().phase==DjJobPhase::running;++n){workspace.tick();std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(workspace.status().phase==DjJobPhase::complete && workspace.collections()==original,"asynchronous restore commits exact collections");check(!audio.dj().status().decks[0].playing && !audio.dj().status().decks[1].playing,"session load never autoplays");return;
    }
    throw std::runtime_error("unknown collections test");
}
void music(const std::filesystem::path& path,double bpm,double frequency,double duration=8,bool quietOutro=false)
{
    std::ofstream out(path,std::ios::binary);const auto word=[&](std::uint32_t v,unsigned bytes){for(unsigned n=0;n<bytes;++n)out.put(char(v>>(8*n)));};const auto frames=unsigned(duration*48000);
    out.write("RIFF",4);word(36+frames*4,4);out.write("WAVEfmt ",8);word(16,4);word(1,2);word(2,2);word(48000,4);word(192000,4);word(4,2);word(16,2);out.write("data",4);word(frames*4,4);
    for(unsigned n=0;n<frames;++n){const double t=double(n)/48000,beat=t*bpm/60,phase=beat-std::floor(beat);const double envelope=(quietOutro && t>duration*.7)?.12:1.;const double fade=std::min(1.,t/.02)*std::min(1.,(duration-t)/.02);const auto x=std::int16_t(32767*.16*fade*envelope*(.35*std::sin(2*std::numbers::pi*frequency*t)+.65*std::exp(-phase*32)*std::sin(2*std::numbers::pi*61*t)));word(std::uint16_t(x),2);word(std::uint16_t(x),2);}check(bool(out),"write synthetic music");
}
void verifyFrozenHeadroom(DjEngine& engine,const std::array<float,512>& actual)
{
    const auto state=engine.status();check(state.fade.headroom,"manual takeover/stop keeps the automatic level reserve");
    auto weights=DjEngine::crossfaderGains(state.crossfader,state.curve);const auto sum=std::max(1.,weights[0]+weights[1]);
    std::array<double,512> expected{};
    for(unsigned d=0;d<2;++d)
    {
        auto source=openAudioFile(state.decks[d].sourcePath,{});check(bool(source.decoder),"independent source decoder for gain oracle");
        const auto last=std::llround(state.decks[d].positionSeconds*48000);check(last>=511,"steady output has a full source block");
        std::array<float,1024> pcm{};check(source.decoder->read(last-511,512,pcm.data(),{}),"read the actual consumed source samples");
        for(unsigned n=0;n<512;++n)expected[n]+=pcm[n*2]*weights[d]/sum*state.masterVolume;
    }
    double error=0;for(unsigned n=0;n<512;++n)error=std::max(error,std::abs(actual[n]-expected[n]));
    std::cout<<"frozen_gain_max_error="<<error<<" underruns_a="<<state.decks[0].underruns<<" underruns_b="<<state.decks[1].underruns<<" buffered_a="<<state.decks[0].bufferedFrames<<" buffered_b="<<state.decks[1].bufferedFrames<<'\n';
    check(error<.0005,"actual master retains normalized gains after manual takeover/stop");
}
void renderManualSteady(AudioEngine& audio,DjWorkspace& workspace,std::array<float,512>& l,std::array<float,512>& r)
{
    auto& engine=audio.dj();const auto before=engine.status();
    for(unsigned n=0;n<12;++n)
    {
        for(unsigned d=0;d<2;++d)check(engine.waitForBuffered(d,1024,1000),"decoder supplies complete steady-state blocks after manual intervention");
        audio.render(l.data(),r.data(),512);workspace.tick();
    }
    const auto after=engine.status();
    check(before.decks[0].underruns==after.decks[0].underruns && before.decks[1].underruns==after.decks[1].underruns,"steady gain comparison cannot consume decoder-starved blocks");
}
void verifyConcurrentManualPriority(AudioEngine& audio)
{
    auto& engine=audio.dj();
    for(unsigned d=0;d<2;++d)check(engine.setQuantize(d,false) && engine.setLoop(d,.25,2.25,true) && engine.seek(d,.25),"own looping sources for concurrent manual-control stress");
    check(engine.setMidiCrossfader(1,11,false),"known MIDI crossfader mapping");
    std::atomic<unsigned> blocks{};std::atomic<bool> failed{};
    const auto allocationBaseline=rtAllocations.load();
    std::jthread consumer([&](std::stop_token stop)
    {
        std::array<float,512> l{},r{};
        while(!stop.stop_requested())
        {
            if(!engine.waitForBuffered(0,1024,1000) || !engine.waitForBuffered(1,1024,1000)){failed=true;return;}
            audio.render(l.data(),r.data(),512);for(auto x:l)if(!std::isfinite(x))failed=true;
            ++blocks;std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
    });
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
    const auto wait=[&](const auto& ready)
    {while(!ready()){check(!failed && std::chrono::steady_clock::now()<deadline,"concurrent audio consumer stays supplied and responsive");std::this_thread::yield();}};
    for(unsigned n=0;n<256;++n)
    {
        check(engine.setCrossfader(0),"reset next automatic fade endpoint");
        wait([&]{return engine.scheduleCrossfade(0,0,120,0,1);});
        wait([&]{return engine.status().fade.running;});
        const double target=n%2?.37:93./127.;
        if(n%2)check(engine.setCrossfader(target),"concurrent GUI takeover");else check(engine.handleMidiCc(1,11,93),"concurrent MIDI takeover");
        check(engine.status().crossfader==target,"manual target is authoritative immediately");
        const auto consumed=blocks.load();wait([&]{return blocks.load()>=consumed+2;});
        check(engine.status().crossfader==target,"in-flight audio fade cannot overwrite a GUI/MIDI gesture");
    }
    consumer.request_stop();consumer.join();
    check(!failed && rtAllocations.load()==allocationBaseline,"concurrent manual-control audio stays finite and allocation-free");
    std::cout<<"concurrent_manual_takeovers=256 rendered_blocks="<<blocks.load()<<'\n';
}
void automixTests(const std::string& mode,const std::filesystem::path& dir)
{
    if(mode=="cache_background" || mode=="cache_shared_background")
    {
        const auto cache=dir/"isolated-cache",a=dir/"a.wav",b=dir/"b.wav";music(a,120,440);music(b,124,660);const auto stamp=std::filesystem::last_write_time(a);
        {
            DjEngine dj;check(dj.setStorageDirectory(cache),"isolated existing track cache");check(dj.load(0,a) && dj.waitForBuffered(0,1024),"initial cache source");check(dj.setBpm(0,123) && dj.setFirstBeat(0,.5) && dj.setQuantize(0,false) && dj.setHotCue(0,2,.75,"Retained cue"),"manual source settings before asynchronous replacement");
            if(mode=="cache_shared_background"){check(dj.flushTrackSettings() && dj.load(1,a) && dj.waitForBuffered(1,1024),"second live instance shares source");check(dj.setQuantize(1,false) && dj.setHotCue(1,2,1.25,"Newer cue"),"newer per-field edit on shared source");}
            check(dj.waitForBuffered(0,DjEngine::bufferFrames,15000),"fill the paused old-generation ring before replacement");
            auto begin=std::chrono::steady_clock::now();check(dj.load(0,b,true),"stage source snapshot without synchronous disk work");const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();check(elapsed<100,"GUI preload stages only bounded immutable data");
            check(dj.waitForBuffered(0,1024,15000),"replacement prebuffer waits for current-generation PCM without a device callback");
            const auto graphDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!dj.effects().ready() && std::chrono::steady_clock::now()<graphDeadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(dj.effects().ready(),"shared identity FX graph is prepared before source comparison");
            dj.setActive(true);check(dj.setCrossfader(0) && dj.setMasterVolume(1) && dj.play(0,true),"play the prepared replacement source");
            std::array<float,512> switchedL{},switchedR{};
            for(unsigned n=0;n<12;++n){check(dj.waitForBuffered(0,1024,1000),"complete replacement blocks");dj.render(switchedL.data(),switchedR.data(),512,48000);}
            const auto last=std::llround(dj.status().decks[0].positionSeconds*48000);check(last>=511,"replacement source advanced a full block");
            auto decoded=openAudioFile(b,{});std::array<float,1024> expected{};check(decoded.decoder && decoded.decoder->read(last-511,512,expected.data(),{}),"independent replacement-source PCM");
            double switchError=0;for(unsigned n=0;n<512;++n)switchError=std::max(switchError,std::abs(double(switchedL[n])-expected[n*2]));
            std::cout<<"source_switch_pcm_error="<<switchError<<'\n';check(switchError<.0005,"actual output after a full-ring replacement is the new source, not obsolete buffered audio");check(dj.play(0,false),"pause replacement before restoring cached source");
            if(mode=="cache_shared_background")check(dj.load(1,b,true),"retire both shared instances");
            check(dj.load(0,a,true) && dj.waitForBuffered(0,1024,15000),"decoder drains retired snapshots before reading replacement cache");const auto state=dj.status().decks[0];check(state.manualBpm && state.manualGrid && state.bpm==123 && state.firstBeatSeconds==.5 && state.hotCues[2].name==(mode=="cache_shared_background"?"Newer cue":"Retained cue"),"background replacement preserves newest manual cue/grid/BPM");check(dj.flushTrackSettings(),"explicit save barrier drains pending cache writes");std::cout<<"stage_ms="<<elapsed<<'\n';
        }
        DjEngine restarted;check(restarted.setStorageDirectory(cache) && restarted.load(0,a) && restarted.waitForBuffered(0,1024,15000),"fresh process-equivalent engine reads persisted source settings");check(restarted.status().decks[0].hotCues[2].name==(mode=="cache_shared_background"?"Newer cue":"Retained cue"),"shutdown flush retains latest merged source cue");check(std::filesystem::last_write_time(a)==stamp,"original synthetic audio remains unchanged");return;
    }
    if(mode.starts_with("plan_") || mode=="analysis_structure")
    {
        const auto media=dir/"own-synthetic-120.wav";music(media,120,440,12,true);auto metrics=opendaw::analyzer::analyzeAudioFile(media,false);
        if(mode=="analysis_structure"){check(metrics.windows.size()>=100 && metrics.loudnessReliable,"existing FFT/RMS/loudness produces bounded measured time series");double early=0,late=0;for(const auto& w:metrics.windows){if(w.seconds>2 && w.seconds<5)early+=w.rms;if(w.seconds>9 && w.seconds<12)late+=w.rms;}check(late<early*.3,"synthetic quiet outro is measured in actual audio");check(std::accumulate(metrics.bandEnergy.begin(),metrics.bandEnergy.end(),0.)>0,"actual spectral energy exists");return;}
        DjDeckStatus a,b;a.track=b.track=std::make_shared<DjTrack>();const_cast<DjTrack&>(*a.track).duration=12;a.phase=b.phase=DjDeckPhase::ready;a.bpm=b.bpm=120;a.manualBpm=a.manualGrid=b.manualBpm=b.manualGrid=true;a.speed=b.speed=1;
        DjAutomixSettings settings;settings.secondsMode=true;settings.seconds=.5;settings.profile=DjTransitionProfile::outroIntro;DjListEntry ae{1,media},be{2,media};
        if(mode=="plan_duration"){settings.secondsMode=false;settings.beats=8;a.speed=1.25;const_cast<DjTrack&>(*a.track).duration=120;auto plans=planDjTransitions(a,b,&metrics,&metrics,settings,ae,be);check(!plans.empty() && std::abs(plans.front().durationSeconds-3.2)<1e-9,"beat duration uses effective outgoing deck BPM");return;}
        if(mode=="plan_large_bpm"){settings.profile=DjTransitionProfile::beatmatch;b.bpm=170;auto plans=planDjTransitions(a,b,&metrics,&metrics,settings,ae,be);check(!plans.empty() && plans.front().effective==DjTransitionProfile::simpleFade && !plans.front().synchronized && plans.front().reason=="tempo_difference","large BPM differences use explained fade without extreme stretch");return;}
        if(mode=="plan_unreliable"){settings.profile=DjTransitionProfile::loop;b.manualGrid=false;b.manualBpm=false;auto plans=planDjTransitions(a,b,&metrics,&metrics,settings,ae,be);check(!plans.empty() && plans.front().effective==DjTransitionProfile::simpleFade && plans.front().reason=="unreliable_grid","uncertain grid cannot force loop/beatmatch");return;}
        if(mode=="plan_beatmatch"){settings.profile=DjTransitionProfile::beatmatch;b.bpm=124;auto plans=planDjTransitions(a,b,&metrics,&metrics,settings,ae,be);check(!plans.empty() && plans.front().synchronized && std::abs(plans.front().tempoRatio-120./124)<1e-9,"small BPM difference uses bounded pitch preserving ratio");check(std::abs(std::remainder(plans.front().outgoingSeconds,2))<1e-8,"outgoing aligned to bar");return;}
        if(mode=="plan_cues"){ae.mixOut=10;be.mixIn=2;auto plans=planDjTransitions(a,b,&metrics,&metrics,settings,ae,be);check(!plans.empty() && plans.front().outgoingSeconds==10 && plans.front().incomingSeconds==2,"prepared mix points respected without altering original audio");return;}
        throw std::runtime_error("unknown planner test");
    }
    AudioEngine audio;check(audio.prepare(48000),"prepare same engine");audio.setAudioOutputCount(2,true);auto& engine=audio.dj();engine.setActive(true);DjWorkspace workspace(engine);auto& controller=workspace.automix();std::vector<std::filesystem::path> paths;
    for(int n=0;n<4;++n){auto file=dir/("own-"+std::to_string(n)+".wav");music(file,n==1?124:n==2?165:120,220+n*110,8,n==0);paths.push_back(file);}
    if(mode=="automix_missing")paths.insert(paths.begin()+1,dir/"missing.wav");if(mode=="automix_corrupt"){auto bad=dir/"broken.wav";std::ofstream(bad)<<"broken synthetic file";paths.insert(paths.begin()+1,bad);}
    const bool beatProfile=mode=="automix_beatmatch" || mode=="automix_loop";
    if(beatProfile){const auto cache=dir/"track-cache";check(engine.setStorageDirectory(cache),"isolated persistent analysis cache");{DjEngine prepared;check(prepared.setStorageDirectory(cache),"prepare manual synthetic grids on existing cache path");for(unsigned n=0;n<paths.size();++n){check(prepared.load(0,paths[n]) && prepared.waitForBuffered(0,1024),"prepare cached test track");check(prepared.setBpm(0,n==1?124:n==2?165:120) && prepared.setFirstBeat(0,0),"known synthetic beatgrid");check(prepared.flushTrackSettings(),"persist known manual grid without changing audio");}}}
    const auto allocationBaseline=rtAllocations.load(),ioBaseline=samplerIoThreadViolations(),tagBaseline=audioTagIoThreadViolations(),recordBaseline=audioRecordingIoThreadViolations();
    check(workspace.editCollections([&](auto& c){c.automix.profile=mode=="automix_loop"?DjTransitionProfile::loop:mode=="automix_beatmatch"?DjTransitionProfile::beatmatch:mode=="automix_energy"?DjTransitionProfile::energy:DjTransitionProfile::simpleFade;c.automix.secondsMode=true;c.automix.seconds=.5;return addDjTracks(c,c.queue,paths);}),"four synthetic tracks in independent queue");
    if(mode=="automix_occupied"){check(engine.load(1,paths[1]),"manual deck ownership");check(!controller.start() && controller.status().reason=="deck_occupied","manual deck cannot be overwritten");return;}
    const auto recording=dir/("mix-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".wav");if(mode=="automix_record")check(engine.startRecording(recording),"record actual master path");
    check(controller.start(),"explicit automix start on simulated stereo hardware");std::array<float,512> l{},r{};double peak=0,diff=0;float previous=0;unsigned transitions=0;bool intervention=false,observedSync=false,observedLoop=false;double budgetMax=0;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(40);
    while(std::chrono::steady_clock::now()<deadline)
    {
        workspace.tick();auto status=controller.status();auto state=engine.status();if(!status.candidates.empty()){observedSync |= status.candidates.front().synchronized;observedLoop |= status.candidates.front().effective==DjTransitionProfile::loop;}
        if(mode=="automix_stream_error" && status.phase==DjAutomixPhase::armed && !intervention)
        {std::filesystem::resize_file(paths[0],44+4096);intervention=true;}
        if(mode=="automix_pause_completed" && status.phase==DjAutomixPhase::transitioning && !intervention)
        {
            // Reproduce a delayed GUI/MCP tick: the audio callback completes
            // the handover and the outgoing deck ends before pause is handled.
            const auto outgoing=status.currentDeck;
            while(!engine.status().fade.complete || !engine.status().decks[outgoing].ended)
            {
                check(std::chrono::steady_clock::now()<deadline,"Audio handover completes without a controller tick");
                for(unsigned n=0;n<2;++n)if(engine.status().decks[n].playing && !engine.status().decks[n].ended)engine.waitForBuffered(n,512,1000);
                audio.render(l.data(),r.data(),512);
            }
            check(controller.pause(),"Pause after callback completion before controller acknowledgement");
            check(controller.status().completedTransitions==1 && controller.status().currentDeck==1,"Completed audio handover is committed before freezing playback");
            const auto paused=engine.status();for(unsigned n=0;n<10;++n)audio.render(l.data(),r.data(),512);
            check(engine.status().decks[1].positionSeconds==paused.decks[1].positionSeconds,"Completed-transition pause freezes incoming deck");
            check(controller.resume(),"Resume the acknowledged incoming deck");intervention=true;
        }
        if(status.phase==DjAutomixPhase::transitioning && state.fade.progress>.15 && !intervention)
        {
            if(mode=="automix_takeover"){const auto positions=state;check(engine.setCrossfader(.37),"manual crossfader gesture");workspace.tick();check(controller.status().phase==DjAutomixPhase::paused,"manual gesture immediately suspends coordinator");renderManualSteady(audio,workspace,l,r);check(std::abs(engine.status().crossfader-.37)<1e-9,"automation cannot fight manual crossfader");check(engine.status().decks[0].playing && engine.status().decks[1].playing,"takeover leaves both audible transports untouched");verifyFrozenHeadroom(engine,l);verifyConcurrentManualPriority(audio);return;}
            if(mode=="automix_pause"){check(controller.pause(),"pause during transition");const auto paused=engine.status();for(int n=0;n<10;++n){audio.render(l.data(),r.data(),512);workspace.tick();}check(engine.status().crossfader==paused.crossfader && engine.status().decks[0].positionSeconds==paused.decks[0].positionSeconds && engine.status().decks[1].positionSeconds==paused.decks[1].positionSeconds,"pause freezes both positions and fader");check(controller.resume(),"explicit resume continues remaining fade");intervention=true;}
            if(mode=="automix_stop"){const auto fader=state.crossfader;controller.stop();renderManualSteady(audio,workspace,l,r);check(controller.status().phase==DjAutomixPhase::stopped && engine.status().crossfader==fader,"controller stop freezes fader without stopping current mix");verifyFrozenHeadroom(engine,l);return;}
        }
        if(status.phase==DjAutomixPhase::complete){transitions=status.completedTransitions;break;}
        if(status.phase==DjAutomixPhase::failed || status.phase==DjAutomixPhase::paused)std::cerr<<"phase="<<int(status.phase)<<" reason="<<status.reason<<" current_phase="<<int(state.decks[status.currentDeck].phase)<<" next_phase="<<int(state.decks[1-status.currentDeck].phase)<<" next_preparing="<<state.decks[1-status.currentDeck].preparing<<" next_buffered="<<state.decks[1-status.currentDeck].bufferedFrames<<'\n';
        check(status.phase!=DjAutomixPhase::failed && status.phase!=DjAutomixPhase::paused,"automix remains live until playlist ends");
        for(unsigned n=0;n<2;++n)if(state.decks[n].playing && !state.decks[n].ended && state.decks[n].track && state.decks[n].positionSeconds<state.decks[n].track->duration-.03)engine.waitForBuffered(n,512,1000);
        const auto begin=std::chrono::steady_clock::now();audio.render(l.data(),r.data(),512);budgetMax=std::max(budgetMax,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
        for(auto sample:l){check(std::isfinite(sample),"finite automix master samples");peak=std::max(peak,double(std::abs(sample)));diff=std::max(diff,double(std::abs(sample-previous)));previous=sample;}
        std::this_thread::sleep_for(std::chrono::milliseconds(beatProfile?10:1));
    }
    check(transitions==3 && controller.status().phase==DjAutomixPhase::complete,"four tracks complete exactly three real transitions");check(peak>.01 && peak<.5 && diff<.1,"measured non-silent, bounded, smoothed master output");if(mode=="automix_stream_error")check(intervention && controller.status().skippedFiles==1,"actual current-stream failure recovers exactly once through the buffered next deck");if(mode=="automix_missing" || mode=="automix_corrupt")check(controller.status().skippedFiles==1,"unreadable pending track skipped without silencing current deck");
    check(rtAllocations.load()==allocationBaseline && samplerIoThreadViolations()==ioBaseline && audioTagIoThreadViolations()==tagBaseline && audioRecordingIoThreadViolations()==recordBaseline,"active automix performs zero callback allocations, decoder/tag/recorder file I/O");
    std::cout<<"measured_callback_max_ms="<<budgetMax<<" budget_ms="<<512000./48000<<'\n';check(budgetMax<512000./48000,"active automix callback remains inside the unchanged actual block budget");
    if(mode=="automix_pause_completed")check(intervention,"Completed-fade pause boundary was actually exercised");
    if(mode=="automix_beatmatch")check(observedSync,"controller actually executes at least one bounded synchronized transition");
    if(mode=="automix_loop")check(observedLoop,"controller actually executes reliable loop transitions and leaves them after handover");
    if(mode=="automix_record"){engine.stopRecording();engine.waitForRecording();const auto measured=opendaw::analyzer::analyzeAudioFile(recording,false);check(measured.duration>20 && measured.samplePeakDb> -40 && measured.samplePeakDb< -6,"actual master recording contains full four-track automix at measured level");std::cout<<"record_seconds="<<measured.duration<<" peak_dbfs="<<measured.samplePeakDb<<' ';}
    std::cout<<"transitions="<<transitions<<" peak="<<peak<<" max_adjacent_delta="<<diff<<" callback_max_ms="<<budgetMax<<'\n';
}

}
int main(int argc,char** argv)
{
    try{check(argc==3,"test name and directory required");const auto dir=std::filesystem::absolute(std::filesystem::u8path(argv[2]));std::filesystem::create_directories(dir);if(std::string(argv[1]).starts_with("collections_"))collections(argv[1],dir);else automixTests(argv[1],dir);std::cout<<"PASS "<<argv[1]<<'\n';return 0;}
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
