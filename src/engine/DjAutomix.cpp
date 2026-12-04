#include <opendaw/engine/DjAutomix.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/analyzer/Analyzer.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <numeric>
#include <thread>
namespace opendaw::engine
{
namespace
{
double reliability(const DjDeckStatus& d)
{return d.bpm<=0?0:d.manualBpm && d.manualGrid?.98:d.analysis && !d.analysis->uncertain?d.analysis->confidence:0;}
const analyzer::Window* window(const analyzer::AudioMetrics* m,double time)
{if(!m || m->windows.empty())return nullptr;const auto i=std::lower_bound(m->windows.begin(),m->windows.end(),time,[](const auto& w,double t){return w.seconds+w.duration<t;});return i==m->windows.end()?&m->windows.back():&*i;}
double density(const analyzer::Window* w)
{if(!w)return .5;const double total=std::accumulate(w->bands.begin(),w->bands.end(),0.);unsigned bands=0;for(const auto e:w->bands)if(e>total*.08)++bands;return double(bands)/8;}
}
std::vector<DjMixCandidate> planDjTransitions(const DjDeckStatus& a,const DjDeckStatus& b,const analyzer::AudioMetrics* am,const analyzer::AudioMetrics* bm,const DjAutomixSettings& settings,const DjListEntry& ae,const DjListEntry& be)
{
    if(!a.track || !b.track)return {};
    const double speed=std::max(.01,a.speed),bpm=a.bpm*speed;
    const bool grid=reliability(a)>=.45 && reliability(b)>=.45;
    const double ratio=b.bpm>0?bpm/b.bpm:1;
    const bool tempo=std::isfinite(ratio) && std::abs(ratio-1)<=settings.tempoLimit && ratio>=.75 && ratio<=1.5;
    DjMixCandidate base;base.requested=base.effective=settings.profile;base.bpmDifference=b.bpm-a.bpm;
    base.synchronized=settings.profile!=DjTransitionProfile::simpleFade && settings.beatSync && settings.matchTempo && grid && tempo;
    base.tempoRatio=base.synchronized?ratio:1;
    base.durationSeconds=settings.secondsMode?settings.seconds:bpm>0?settings.beats*60/bpm:settings.seconds;
    base.durationSeconds=std::clamp(base.durationSeconds,.05,std::max(.05,std::min((a.track->duration-a.positionSeconds)/speed-.01,(b.track->duration-.01)/base.tempoRatio)));
    if(settings.profile!=DjTransitionProfile::simpleFade && (!am || !bm || am->nonFiniteSamples || bm->nonFiniteSamples))base.reason="analysis_unavailable";
    else if((settings.profile==DjTransitionProfile::beatmatch || settings.profile==DjTransitionProfile::loop) && (!grid || !tempo || !base.synchronized))base.reason=!grid?"unreliable_grid":!tempo?"tempo_difference":"sync_disabled";
    if(!base.reason.empty()){base.effective=DjTransitionProfile::simpleFade;base.synchronized=false;base.tempoRatio=1;}
    const double outgoingSpan=base.durationSeconds*speed,incomingSpan=base.durationSeconds*base.tempoRatio;
    std::vector<double> outs{a.track->duration-outgoingSpan-.015},ins{0};
    if(base.effective!=DjTransitionProfile::simpleFade)
    {
        for(double part:{.72,.82,.90})outs.push_back(a.track->duration*part);
        ins.push_back(std::max(0.,b.firstBeatSeconds));ins.push_back(std::min(b.track->duration*.10,8.));
        for(const auto& cue:a.hotCues)if(cue.set && cue.seconds>=a.track->duration*.55)outs.push_back(cue.seconds);
        for(const auto& cue:b.hotCues)if(cue.set && cue.seconds<=b.track->duration*.25)ins.push_back(cue.seconds);
        if(am){double energy=1e30,point=-1;for(const auto& w:am->windows)if(w.seconds>=a.track->duration*.65 && w.seconds+outgoingSpan<a.track->duration && w.rms>1e-6 && w.rms<energy){energy=w.rms;point=w.seconds;}if(point>=0)outs.push_back(point);}
    }
    if(ae.mixOut>=0)outs={ae.mixOut};if(be.mixIn>=0)ins={be.mixIn};
    std::vector<DjMixCandidate> candidates;
    for(auto out:outs)for(auto in:ins)
    {
        auto c=base;
        if(c.synchronized){const double bar=240/a.bpm;out=a.firstBeatSeconds+std::floor((out-a.firstBeatSeconds)/bar)*bar;const double nextBar=240/b.bpm;in=b.firstBeatSeconds+std::ceil((in-b.firstBeatSeconds)/nextBar)*nextBar;}
        if(out<a.positionSeconds+.04 || out+outgoingSpan>a.track->duration+.001 || in<0 || in+incomingSpan>b.track->duration+.001)continue;
        c.outgoingSeconds=out;c.incomingSeconds=in;const auto* aw=window(am,out);const auto* bw=window(bm,in);
        const double energy=aw && bw?1-std::min(1.,std::abs(20*std::log10(std::max(1e-8,aw->rms)/std::max(1e-8,bw->rms)))/24):.3;
        const double loudness=aw && bw && aw->momentary> -100 && bw->momentary> -100?1-std::min(1.,std::abs(aw->momentary-bw->momentary)/18):.3;
        const double intro=1-in/std::max(.01,b.track->duration),outro=out/a.track->duration;
        const double sparse=1-(density(aw)+density(bw))*.5;
        c.score=std::clamp(.20*(tempo?1.:.2)+.15*std::min(reliability(a),reliability(b))+.20*(outro+intro)*.5+.15*loudness+.15*energy+.15*sparse,0.,1.);
        if(settings.profile==DjTransitionProfile::energy)c.score=std::clamp(c.score*.6+energy*.4,0.,1.);
        c.confidence=c.effective==DjTransitionProfile::simpleFade?.25:std::min(c.score,std::max(.35,std::min(reliability(a),reliability(b))));
        if(settings.matchEnergy && aw && bw && aw->rms>1e-6 && bw->rms>1e-6)c.gainFactor=std::clamp(aw->rms/bw->rms,.25,1.);
        candidates.push_back(c);
    }
    std::stable_sort(candidates.begin(),candidates.end(),[](const auto& x,const auto& y){return x.score>y.score;});if(candidates.size()>8)candidates.resize(8);
    if(candidates.empty())
    {base.effective=DjTransitionProfile::simpleFade;base.synchronized=false;base.tempoRatio=1;base.reason="late_or_short_track";base.durationSeconds=std::max(.001,std::min({settings.seconds,(a.track->duration-a.positionSeconds)/speed*.5,b.track->duration*.5}));base.outgoingSeconds=std::max(a.positionSeconds,a.track->duration-base.durationSeconds*speed-.01);base.confidence=.1;candidates.push_back(base);}
    return candidates;
}
struct DjAutomixController::Impl
{
    DjEngine& engine;DjWorkspace& workspace;DjAutomixStatus state;DjAutomixPhase pausedFrom{};
    std::function<bool(const std::filesystem::path&)> allowed;
    std::uint64_t runSerial{};std::uint64_t expectedManual{},analysisSerial{},acceptedSerial{};std::array<std::uint64_t,2> ownedGeneration{};std::array<std::filesystem::path,2> ownedPath;
    std::array<double,2> baseGain{1,1};std::uint64_t incomingUnderruns{},currentUnderruns{};bool prepared{},scheduled{},pausedPlayback{},closing{};
    std::chrono::steady_clock::time_point phaseSince{};
    struct Analysis{std::uint64_t serial{};std::array<std::filesystem::path,2> paths;std::array<std::shared_ptr<const analyzer::AudioMetrics>,2> metrics;bool done{};};
    std::mutex mutex;std::shared_ptr<Analysis> request,result;std::jthread worker;std::stop_source cancel;
    explicit Impl(DjEngine& e,DjWorkspace& w):engine(e),workspace(w){}
    void phase(DjAutomixPhase p){state.phase=p;phaseSince=std::chrono::steady_clock::now();}
    void acknowledge(){expectedManual=engine.manualControlSerial();const auto s=engine.status();currentUnderruns=s.decks[state.currentDeck].underruns;for(unsigned n=0;n<2;++n){ownedGeneration[n]=s.decks[n].generation;ownedPath[n]=s.decks[n].sourcePath;}}
    bool permit(const std::filesystem::path& p)const{return !allowed || allowed(p);}
    bool running() const{return state.phase!=DjAutomixPhase::stopped && state.phase!=DjAutomixPhase::paused && state.phase!=DjAutomixPhase::complete && state.phase!=DjAutomixPhase::failed;}
    void run(std::stop_token stop)
    {
        while(!stop.stop_requested())
        {
            std::shared_ptr<Analysis> job;std::stop_token token;{std::lock_guard lock(mutex);job=std::move(request);token=cancel.get_token();}
            if(!job){std::this_thread::sleep_for(std::chrono::milliseconds(5));continue;}
            std::stop_callback shutdown(stop,[this]{std::lock_guard lock(mutex);cancel.request_stop();});
            for(unsigned n=0;n<2 && !token.stop_requested();++n)try{job->metrics[n]=std::make_shared<analyzer::AudioMetrics>(analyzer::analyzeAudioFile(job->paths[n],false,token));}catch(...){}
            if(!token.stop_requested()){job->done=true;std::lock_guard lock(mutex);result=std::move(job);}
        }
    }
    void analyze()
    {
        auto job=std::make_shared<Analysis>();job->serial=++analysisSerial;const auto s=engine.status();job->paths={s.decks[state.currentDeck].sourcePath,s.decks[1-state.currentDeck].sourcePath};
        {std::lock_guard lock(mutex);cancel.request_stop();cancel=std::stop_source{};request=job;result.reset();}phase(DjAutomixPhase::analyzing);
    }
    void preload()
    {
        state.candidates.clear();state.progress=0;
        const auto& c=workspace.collections();state.cursor=c.queueCursor;
        if(c.queueCursor+1>=c.queue.size()){state.nextPath.clear();acknowledge();phase(DjAutomixPhase::running);return;}
        state.nextPath=c.queue[c.queueCursor+1].path;const unsigned next=1-state.currentDeck;
        if(!permit(state.nextPath)){state.reason="path_denied";phase(DjAutomixPhase::paused);return;}
        if(!engine.load(next,state.nextPath,true)){state.reason="load_failed";phase(DjAutomixPhase::paused);return;}prepared=false;acknowledge();phase(DjAutomixPhase::preloading);
    }
    void completeTransition()
    {
        const unsigned current=state.currentDeck,next=1-current;
        engine.play(current,false);engine.setSync(next,current,false);engine.setLoopEnabled(next,false);++state.completedTransitions;
        workspace.editCollections([&](auto& d){if(d.queueCursor>=d.queue.size())return false;if(d.history.size()>=DjCollections::maxEntries)d.history.erase(d.history.begin());auto entry=d.queue[d.queueCursor];entry.id=nextDjCollectionId(d);d.history.push_back(entry);++d.queueCursor;return true;});
        state.currentDeck=next;state.currentPath=state.nextPath;state.nextPath.clear();acknowledge();preload();
    }
    void skipFailed(const char* cause="load_or_prepare")
    {
        const auto snapshot=engine.status();const auto& incoming=snapshot.decks[1-state.currentDeck];
        diagnostics::record("dj","AUTOMIX_SKIP",cause,"phase="+std::to_string(int(state.phase))+" incoming_phase="+std::to_string(int(incoming.phase))+" underruns="+std::to_string(incoming.underruns)+" baseline="+std::to_string(incomingUnderruns)+" ended="+std::to_string(incoming.ended)+" fade_complete="+std::to_string(snapshot.fade.complete)+" error="+incoming.error);
        ++state.skippedFiles;state.reason="load_failed";
        workspace.editCollections([&](auto& c){if(c.queueCursor+1>=c.queue.size())return false;c.queue.erase(c.queue.begin()+c.queueCursor+1);return true;});preload();
    }
};
DjAutomixController::DjAutomixController(DjEngine& e,DjWorkspace& w):impl_(std::make_unique<Impl>(e,w)){impl_->worker=std::jthread([this](std::stop_token stop){impl_->run(stop);});}
DjAutomixController::~DjAutomixController(){shutdown();}
void DjAutomixController::shutdown(){auto& p=*impl_;if(p.closing)return;p.closing=true;stop();{std::lock_guard lock(p.mutex);p.cancel.request_stop();}p.worker.request_stop();if(p.worker.joinable())p.worker.join();}
DjAutomixStatus DjAutomixController::status() const{auto state=impl_->state;const bool showingFade=!state.candidates.empty() && (state.phase==DjAutomixPhase::armed || state.phase==DjAutomixPhase::transitioning || state.phase==DjAutomixPhase::paused);state.progress=showingFade?impl_->engine.status().fade.progress:state.phase==DjAutomixPhase::complete?1.:0.;return state;}
void DjAutomixController::sessionRestored()
{
    auto& p=*impl_;stop();p.state={};const auto state=p.engine.status();const auto& queue=p.workspace.collections().queue;
    for(unsigned n=0;n<2;++n){const auto& d=state.decks[n];const bool associated=d.sourcePath.empty() || std::any_of(queue.begin(),queue.end(),[&](const auto& e){return e.path==d.sourcePath;});p.ownedPath[n]=associated?d.sourcePath:std::filesystem::path{};p.ownedGeneration[n]=associated?d.generation:0;}
}
bool DjAutomixController::start(std::function<bool(const std::filesystem::path&)> allowed)
{
    auto& p=*impl_;if(p.closing){p.state.reason="closing";return false;}if(p.running()){p.state.reason="already_running";return false;}const auto& c=p.workspace.collections();if(c.queue.empty()){p.state.reason="empty_queue";return false;}
    const auto s=p.engine.status();if(!s.active){p.state.reason="dj_mode_required";return false;}if(!s.routing.deviceReady){p.state.reason="audio_not_ready";return false;}if(!p.engine.effects().ready()){p.state.reason="effects_not_ready";return false;}
    for(unsigned n=0;n<2;++n)if(s.decks[n].playing || (!s.decks[n].sourcePath.empty() && s.decks[n].sourcePath!=p.ownedPath[n])){p.state.reason="deck_occupied";return false;}
    for(const auto& d:s.decks)if(!d.sourcePath.empty() && d.phase==DjDeckPhase::loading){p.state.reason="loading";return false;}
    p.allowed=std::move(allowed);for(const auto& e:c.queue)if(!p.permit(e.path)){p.state.reason="path_denied";return false;}
    if(c.queueCursor>=c.queue.size())p.workspace.editCollections([](auto& data){data.queueCursor=0;return true;});
    p.state={};p.state.runToken=++p.runSerial;p.state.cursor=p.workspace.collections().queueCursor;p.state.currentPath=p.workspace.collections().queue[p.state.cursor].path;
    p.baseGain={s.decks[0].gain,s.decks[1].gain};p.engine.cancelCrossfade();p.engine.setCrossfader(0);
    if(!p.engine.load(0,p.state.currentPath,true)){p.state.reason="load_failed";p.phase(DjAutomixPhase::failed);return false;}p.acknowledge();p.phase(DjAutomixPhase::loading);return true;
}
void DjAutomixController::stop(){auto& p=*impl_;p.engine.cancelCrossfade();{std::lock_guard lock(p.mutex);p.cancel.request_stop();p.request.reset();p.result.reset();}p.phase(DjAutomixPhase::stopped);p.allowed={};}
void DjAutomixController::takeOver(){auto& p=*impl_;p.engine.cancelCrossfade();p.pausedPlayback=false;p.pausedFrom=p.state.phase;p.phase(DjAutomixPhase::paused);p.state.reason="manual_takeover";}
bool DjAutomixController::pause()
{
    auto& p=*impl_;if(!p.running())return false;
    // Audio may finish the handover before the next GUI/MCP controller tick.
    // Acknowledge it before cancelCrossfade clears the completion flag; otherwise
    // resume would restart an ended outgoing deck and lose the incoming song.
    if(p.state.phase==DjAutomixPhase::transitioning && p.engine.status().fade.progress>=1)p.completeTransition();
    p.pausedFrom=p.state.phase;p.pausedPlayback=true;p.engine.cancelCrossfade();for(unsigned n=0;n<2;++n)p.engine.play(n,false);p.acknowledge();p.phase(DjAutomixPhase::paused);return true;
}
bool DjAutomixController::resume(std::function<bool(const std::filesystem::path&)> allowed)
{
    auto& p=*impl_;if(p.state.phase!=DjAutomixPhase::paused)return false;auto s=p.engine.status();if(!s.active || !s.routing.deviceReady)return false;if(allowed)p.allowed=std::move(allowed);
    for(unsigned n=0;n<2;++n)if(s.decks[n].sourcePath!=p.ownedPath[n] || s.decks[n].generation!=p.ownedGeneration[n] || (!s.decks[n].sourcePath.empty() && !p.permit(s.decks[n].sourcePath)))return false;
    const auto& queue=p.workspace.collections();if(queue.queueCursor>=queue.queue.size() || queue.queue[queue.queueCursor].path!=p.state.currentPath){p.state.reason="queue_changed";return false;}
    if(!p.pausedPlayback)return false;
    if(p.pausedFrom==DjAutomixPhase::loading){p.phase(p.pausedFrom);p.acknowledge();return true;}
    // Cover completion racing with pause's snapshot/cancellation as well.
    if(p.pausedFrom==DjAutomixPhase::transitioning && !p.state.candidates.empty() && s.fade.progress>=1)
    {if(!p.engine.play(1-p.state.currentDeck,true))return false;p.completeTransition();return p.running();}
    if(!p.engine.play(p.state.currentDeck,true))return false;
    if(p.pausedFrom!=DjAutomixPhase::transitioning && !p.state.nextPath.empty() && (queue.queueCursor+1>=queue.queue.size() || queue.queue[queue.queueCursor+1].path!=p.state.nextPath)){p.preload();return p.state.phase!=DjAutomixPhase::paused;}
    if(p.pausedFrom==DjAutomixPhase::transitioning && !p.state.candidates.empty())
    {p.engine.play(1-p.state.currentDeck,true);const auto& plan=p.state.candidates.front();const double remaining=std::max(.05,plan.durationSeconds*(1-s.fade.progress));p.engine.scheduleCrossfade(p.state.currentDeck,s.decks[p.state.currentDeck].positionSeconds,remaining,s.crossfader,p.state.currentDeck?0:1);p.phase(DjAutomixPhase::transitioning);}
    else if(p.pausedFrom==DjAutomixPhase::armed && !p.state.candidates.empty()){const auto& plan=p.state.candidates.front();p.engine.scheduleCrossfade(p.state.currentDeck,plan.outgoingSeconds,plan.durationSeconds,s.crossfader,p.state.currentDeck?0:1);p.phase(DjAutomixPhase::armed);}
    else p.phase(p.pausedFrom);
    p.acknowledge();return true;
}
bool DjAutomixController::skipNext()
{
    auto& p=*impl_;if(p.state.phase==DjAutomixPhase::transitioning)return false;
    const bool ok=p.workspace.editCollections([](auto& c){if(c.queueCursor+1>=c.queue.size())return false;c.queue.erase(c.queue.begin()+c.queueCursor+1);return true;});if(ok && p.running()){p.engine.cancelCrossfade();p.preload();}return ok;
}
void DjAutomixController::tick()
{
    auto& p=*impl_;if(!p.running())return;auto s=p.engine.status();
    if(!s.active || !s.routing.deviceReady){takeOver();p.state.reason="device_unavailable";return;}
    if(p.engine.manualControlSerial()!=p.expectedManual){takeOver();return;}
    const auto& c=p.workspace.collections();if(c.queueCursor>=c.queue.size() || c.queue[c.queueCursor].path!=p.state.currentPath){takeOver();p.state.reason="queue_changed";return;}
    const unsigned current=p.state.currentDeck,next=1-current;
    if(!p.permit(p.state.currentPath) || (!p.state.nextPath.empty() && !p.permit(p.state.nextPath))){takeOver();p.state.reason="path_denied";return;}
    if(!p.state.nextPath.empty() && (c.queueCursor+1>=c.queue.size() || c.queue[c.queueCursor+1].path!=p.state.nextPath)){p.engine.cancelCrossfade();p.preload();return;}
    const bool timeout=std::chrono::steady_clock::now()-p.phaseSince>std::chrono::seconds(15);
    if(p.state.phase==DjAutomixPhase::loading)
    {
        if(s.decks[0].phase==DjDeckPhase::failed || timeout){++p.state.skippedFiles;p.state.reason="load_failed";p.workspace.editCollections([](auto& data){if(data.queueCursor>=data.queue.size())return false;data.queue.erase(data.queue.begin()+data.queueCursor);return true;});const auto& data=p.workspace.collections();if(data.queueCursor>=data.queue.size()){p.phase(DjAutomixPhase::failed);return;}p.state.currentPath=data.queue[data.queueCursor].path;p.engine.load(0,p.state.currentPath,true);p.acknowledge();p.phase(DjAutomixPhase::loading);return;}
        if(s.decks[0].phase==DjDeckPhase::ready && s.decks[0].bufferedFrames>=std::min<std::uint64_t>(1024,s.decks[0].track->frames))
        {if(!p.engine.play(0,true)){p.phase(DjAutomixPhase::failed);return;}p.acknowledge();p.preload();}return;
    }
    if((s.decks[current].phase==DjDeckPhase::failed && p.state.phase!=DjAutomixPhase::transitioning) || s.decks[current].underruns>p.currentUnderruns)
    {
        if(!p.state.nextPath.empty() && s.decks[next].phase==DjDeckPhase::ready && s.decks[next].bufferedFrames>=1024)
        {
            p.engine.cancelCrossfade();p.engine.setSync(next,current,false);p.engine.setLoopEnabled(next,false);
            DjMixCandidate fallback;fallback.requested=c.automix.profile;fallback.effective=DjTransitionProfile::simpleFade;fallback.reason="streaming_recovery";fallback.outgoingSeconds=s.decks[current].positionSeconds;fallback.incomingSeconds=s.decks[next].positionSeconds;fallback.durationSeconds=.1;fallback.tempoRatio=s.decks[next].speed;fallback.confidence=.1;
            if(p.engine.scheduleCrossfade(current,fallback.outgoingSeconds,fallback.durationSeconds,s.crossfader,current?0:1)){p.state.candidates={fallback};p.state.reason="streaming_recovery";p.scheduled=true;p.incomingUnderruns=s.decks[next].underruns;++p.state.skippedFiles;p.acknowledge();p.phase(DjAutomixPhase::transitioning);return;}
        }
        // A seek may still be filling the incoming generation. The callback
        // already gates its start on priming; give that worker the bounded
        // preparation window instead of abandoning a recoverable transition.
        if(!p.state.nextPath.empty() && (s.decks[next].phase==DjDeckPhase::ready || s.decks[next].phase==DjDeckPhase::loading) && !timeout)return;
        takeOver();p.state.reason="streaming_stall";return;
    }
    if(p.state.phase==DjAutomixPhase::running)
    {if(c.queueCursor+1<c.queue.size()){p.preload();return;}if(s.decks[current].ended){p.phase(DjAutomixPhase::complete);p.workspace.editCollections([](auto& d){if(d.queueCursor<d.queue.size()){if(d.history.size()>=DjCollections::maxEntries)d.history.erase(d.history.begin());auto entry=d.queue[d.queueCursor];entry.id=nextDjCollectionId(d);d.history.push_back(entry);}d.queueCursor=unsigned(d.queue.size());return true;});p.state.cursor=p.workspace.collections().queueCursor;}return;}
    if(p.state.phase==DjAutomixPhase::preloading)
    {if(s.decks[next].phase==DjDeckPhase::failed || timeout){p.skipFailed();return;}if(s.decks[next].phase==DjDeckPhase::ready && s.decks[next].bufferedFrames>=1024)p.analyze();return;}
    if(p.state.phase==DjAutomixPhase::analyzing)
    {
        std::shared_ptr<Impl::Analysis> analysis;{std::lock_guard lock(p.mutex);if(p.result && p.result->serial==p.analysisSerial)analysis=p.result;}
        const double remaining=s.decks[current].track?(s.decks[current].track->duration-s.decks[current].positionSeconds)/std::max(.01,s.decks[current].speed):0;
        if(!analysis && remaining>std::max(2.,c.automix.seconds+1) && !timeout)return;
        p.state.candidates=planDjTransitions(s.decks[current],s.decks[next],analysis?analysis->metrics[0].get():nullptr,analysis?analysis->metrics[1].get():nullptr,c.automix,c.queue[c.queueCursor],c.queue[c.queueCursor+1]);
        if(p.state.candidates.empty()){takeOver();p.state.reason="plan_failed";return;}auto& plan=p.state.candidates.front();
        p.engine.setLoopEnabled(next,false);p.engine.setSync(next,current,false);
        if(plan.synchronized)
        {if(!p.engine.setTempoMode(next,DjTempoMode::preservePitch) || !p.engine.setSpeed(next,plan.tempoRatio)){plan.synchronized=false;plan.effective=DjTransitionProfile::simpleFade;plan.reason="stretch_failed";p.engine.setTempoMode(next,DjTempoMode::varispeed);p.engine.setSpeed(next,1);}}
        else {p.engine.setTempoMode(next,DjTempoMode::varispeed);p.engine.setSpeed(next,1);}
        p.engine.seek(next,plan.incomingSeconds);
        if(plan.synchronized && !p.engine.setSync(next,current,true)){plan.synchronized=false;plan.reason="sync_failed";plan.effective=DjTransitionProfile::simpleFade;}
        if(plan.effective==DjTransitionProfile::loop){const double loopEnd=plan.incomingSeconds+240/std::max(20.,s.decks[next].bpm);if(!p.engine.setLoop(next,plan.incomingSeconds,loopEnd,true)){plan.effective=DjTransitionProfile::simpleFade;plan.reason="loop_failed";}}
        if(c.automix.matchEnergy)p.engine.setGain(next,p.baseGain[next]*plan.gainFactor);
        p.workspace.editCollections([&](auto& data){if(data.queueCursor+1>=data.queue.size())return false;data.queue[data.queueCursor].mixOut=plan.outgoingSeconds;data.queue[data.queueCursor+1].mixIn=plan.incomingSeconds;return true;});
        p.incomingUnderruns=s.decks[next].underruns;p.prepared=true;p.scheduled=false;p.acknowledge();p.phase(DjAutomixPhase::armed);return;
    }
    if(p.state.phase==DjAutomixPhase::armed)
    {
        if(s.decks[next].phase==DjDeckPhase::failed || timeout && s.decks[next].bufferedFrames<1024){p.skipFailed();return;}
        const auto& plan=p.state.candidates.front();if(!p.scheduled && s.decks[next].bufferedFrames>=1024)
        {if(!p.engine.scheduleCrossfade(current,std::max(plan.outgoingSeconds,s.decks[current].positionSeconds),plan.durationSeconds,s.crossfader,current?0:1)){takeOver();p.state.reason="schedule_failed";return;}p.scheduled=true;}
        if(s.fade.running || p.scheduled && s.fade.complete)p.phase(DjAutomixPhase::transitioning);return;
    }
    if(p.state.phase==DjAutomixPhase::transitioning)
    {
        if(s.decks[next].phase==DjDeckPhase::failed || s.decks[next].underruns>p.incomingUnderruns || s.decks[next].ended && !s.fade.complete){const auto cause=s.decks[next].phase==DjDeckPhase::failed?"decoder_failed":s.decks[next].underruns>p.incomingUnderruns?"incoming_underrun":"incoming_ended_before_fade";p.engine.cancelCrossfade();p.engine.setCrossfader(current?1:0);p.engine.play(next,false);p.acknowledge();p.skipFailed(cause);return;}
        if(!s.fade.complete)return;
        p.completeTransition();
    }
}
}
