#include <opendaw/engine/ClusterStream.h>
#include <opendaw/engine/AudioEngine.h>
#include <fstream>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <vector>
#include <deque>
using namespace opendaw::engine;
struct Simulation {unsigned rate{},callback{},streams{},jitterMs{},delayMs{},dropEvery{},holes{};std::uint64_t underruns{},late{},overflows{};};
Simulation simulate(unsigned rate,unsigned callback,unsigned streams,unsigned jitter,unsigned delay,unsigned drop)
{
    auto graph=std::make_unique<RenderGraph>();for(unsigned i=0;i<streams;++i)graph->clusterLiveTracks.push_back(i+1);
    ClusterStream stream;stream.prepare(rate);stream.begin(*graph,true);
    struct Delivery {std::uint64_t due{};ClusterAudioBlock block;};std::deque<Delivery> network;
    std::array<std::uint64_t,clusterStreamSlots> ordered{};unsigned requests=0,holes=0;std::uint64_t frame=0;const auto total=stream.latencyFrames()+rate;
    while(frame<total)
    {
        // An ordered TLS stream preserves bytes under jitter: later blocks
        // wait behind the same peer's delayed block instead of overtaking it.
        while(!network.empty() && network.front().due<=frame){stream.receive(network.front().block);network.pop_front();}
        for(unsigned n=0;n<callback && frame<total;++n,++frame)
        {
            const auto value=stream.mix(*graph,0,true,{});
            if(frame>stream.latencyFrames()+unsigned(std::ceil(rate*.006)) && value[0]<.249f)++holes;
        }
        ClusterAudioRequest r;
        while(stream.request(r))
        {
            if(drop && ++requests%drop==0)continue;
            const auto random=jitter?((r.frame/clusterBlockFrames*37+13)%101)*jitter/100:0;
            auto due=frame+std::uint64_t(delay+random)*rate/1000;const auto index=unsigned(r.track-1);due=std::max(due,ordered[index]+1);ordered[index]=due;
            ClusterAudioBlock block{r.track,r.epoch,r.frame};block.pcm.fill(.25f/streams);network.push_back({due,std::move(block)});
        }
        // This test uses one multiplexed ordered connection for all sources.
        std::stable_sort(network.begin(),network.end(),[](const auto& a,const auto& b){return a.due<b.due;});
    }
    const auto stats=stream.stats();return {rate,callback,streams,jitter,delay,drop,holes,stats.underruns,stats.late,stats.overflows};
}
void routeRecovery(const std::filesystem::path& evidence)
{
    using State=ClusterAudioState;
    const auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    auto graph=std::make_unique<RenderGraph>();graph->clusterLiveTracks={1,2};
    ClusterStream stream;stream.prepare(48000);
    std::array routes{ClusterAudioRoute{1,11,true},ClusterAudioRoute{2,22,true}};
    stream.publishRoutes(routes);
    stream.begin(*graph,false);
    bool playing=false;
    float last{};
    const auto step=[&](unsigned blocks,bool returnSecond,bool dropFirst=false)
    {
        for(unsigned block=0;block<blocks;++block)
        {
            for(unsigned frame=0;frame<clusterBlockFrames;++frame)last=stream.mix(*graph,0,playing,{})[0];
            ClusterAudioRequest request;
            while(stream.request(request))
            {
                if(request.track==2 && !returnSecond || request.track==1 && dropFirst && block==0)continue;
                ClusterAudioBlock reply{request.track,request.epoch,request.frame};
                reply.connection=request.connection;
                reply.pcm.fill(request.track==1?.125f:.25f);
                require(stream.receive(reply),"Current authenticated PCM was rejected");
            }
        }
    };
    step(30,false);
    require(stream.state(1)==State::ready && stream.state(2)==State::buffering,"Cold worker must remain unavailable while the other worker is ready");
    require(stream.stats().bufferingBlocks && stream.stats().underruns==0,"Cold prefill classified as an underrun");
    step(25,true);
    require(stream.state(2)==State::ready && std::abs(last-.375f)<1e-6f,"Both returns must fill before coordinated playback");

    playing=true;
    stream.begin(*graph,true);
    step(25,true);
    const auto warm=stream.stats();
    require(warm.underruns==0 && std::abs(last-.375f)<1e-6f,"Warm play epoch lost PCM");
    routes[1]={2,0,false};
    stream.publishRoutes(routes);
    stream.begin(*graph,true);
    step(12,false);
    const auto offline=stream.stats();
    require(offline.epoch==warm.epoch && offline.underruns==0 && offline.offlineBlocks-warm.offlineBlocks==12 &&
        std::abs(last-.125f)<1e-6f,"Disconnect changed the healthy timeline or concealed the missing worker PCM");

    routes[1]={2,23,true};
    stream.publishRoutes(routes);
    stream.begin(*graph,true);
    ClusterAudioBlock stale{2,warm.epoch,stream.publishedFrame()};
    stale.connection=22;
    require(!stream.receive(stale),"Previous authenticated connection may not reenter the ring");
    stale.connection=23;
    require(!stream.receive(stale) && stream.routeEpoch(2)!=warm.epoch && stream.routeEpoch(1)==warm.epoch,
        "An old return epoch cannot reenter the ring on the new connection");
    step(25,true);
    const auto recovered=stream.stats();
    require(recovered.epoch==warm.epoch && recovered.disconnects==1 && recovered.reconnects==1 && recovered.recoveries==1 &&
        recovered.bufferingBlocks>offline.bufferingBlocks && recovered.underruns==0 && std::abs(last-.375f)<1e-6f,
        "Recovery must prefill, preserve the other return and restore PCM");
    step(25,true,true);
    const auto loss=stream.stats();
    require(loss.underruns==1 && loss.missing==loss.underruns+loss.offlineBlocks+loss.bufferingBlocks,
        "A dropped block on an active ready stream must remain a real underrun");

    playing=false;
    stream.begin(*graph,false);
    require(stream.state(1)==State::buffering && stream.state(2)==State::buffering,
        "An epoch change must invalidate readiness even when both connections stay open");
    step(30,false);
    const auto priming=stream.stats();
    require(priming.epoch!=loss.epoch && priming.bufferingBlocks>loss.bufferingBlocks &&
        priming.underruns==loss.underruns && priming.offlineBlocks==loss.offlineBlocks &&
        stream.state(1)==State::ready && stream.state(2)==State::buffering && std::abs(last-.125f)<1e-6f,
        "Preparing the new epoch must classify the missing worker while preserving the ready return");
    step(25,true);
    const auto primed=stream.stats();
    require(stream.state(2)==State::ready && std::abs(last-.375f)<1e-6f &&
        primed.disconnects==loss.disconnects && primed.reconnects==loss.reconnects && primed.recoveries==loss.recoveries,
        "Epoch prefill must restore both returns within the same connections");

    // A block that arrives just after its first playout sample must not
    // splice stale PCM into the rest of that same block.
    ClusterStream boundary;
    boundary.prepare(48000);
    auto single=std::make_unique<RenderGraph>();single->clusterLiveTracks={1};
    boundary.begin(*single,true);
    const auto at=boundary.latencyFrames();
    for(unsigned frame=0;frame<=at;++frame)boundary.mix(*single,0,true,{});
    ClusterAudioBlock delayed{1,boundary.stats().epoch,0};
    delayed.pcm.fill(.9f);
    require(!boundary.receive(delayed),"A block past its first playout sample was admitted");
    for(unsigned frame=1;frame<clusterBlockFrames;++frame)
        require(boundary.mix(*single,0,true,{})[0]==0,"Late samples spliced into an already started block");
    require(boundary.stats().late==1 && boundary.stats().underruns==1,"Missed playout is still reported exactly once");
    delayed.frame=clusterBlockFrames;
    require(boundary.receive(delayed) && boundary.mix(*single,0,true,{})[0]>0,
        "An on-time following block must start at its boundary");

    std::ofstream out(evidence);
    out<<"{\"offline_blocks\":"<<loss.offlineBlocks<<",\"buffering_blocks\":"<<loss.bufferingBlocks
       <<",\"underruns\":"<<loss.underruns<<",\"disconnects\":"<<loss.disconnects
       <<",\"reconnects\":"<<loss.reconnects<<",\"recoveries\":"<<loss.recoveries
       <<",\"new_epoch_buffering_blocks\":"<<primed.bufferingBlocks-loss.bufferingBlocks
       <<",\"new_epoch_underruns\":"<<primed.underruns-loss.underruns<<"}\n";
}
int main(int argc,char** argv)
{
    try
    {
        if(argc==3 && std::string(argv[1])=="routes")
        {
            routeRecovery(std::filesystem::u8path(argv[2]));
            std::cout<<"PASS two live return routes preserve PCM and classify startup, reconnect and actual loss\n";return 0;
        }
        if(argc==3 && std::string(argv[1])=="loop")
        {
            auto audio=std::make_unique<AudioEngine>();
            if(!audio->prepare(48000))throw std::runtime_error("Prepare loop continuity engine");
            auto project=std::make_shared<opendaw::model::ProjectState>();project->nextId=2;project->songRegion={0,1920,true};
            opendaw::model::Track track;track.id=1;track.name="Loop return QA";track.kind=opendaw::model::TrackKind::clusterHost;
            track.cluster.mode=opendaw::model::ClusterExecution::worker;track.cluster.nodeId=std::string(32,'a');track.clusterPlayback.mode=opendaw::model::ClusterPlaybackMode::live;project->tracks.push_back(track);
            if(!audio->submitProject(project,1) || !audio->waitForGraph(1))throw std::runtime_error("Prepare loop continuity graph");
            audio->setPlaying(true);std::array<float,256> left{},right{};std::uint64_t epoch{},holes{},requests{};double minimum=1;
            for(unsigned frame=0;frame<48000*4;frame+=left.size())
            {
                audio->render(left.data(),right.data(),int(left.size()));if(!epoch)epoch=audio->clusterStream().stats().epoch;
                ClusterAudioRequest request;
                while(audio->clusterStream().request(request)){ClusterAudioBlock block{request.track,request.epoch,request.frame};block.pcm.fill(.125f);if(!audio->clusterStream().receive(block))throw std::runtime_error("Fresh loop return rejected");++requests;}
                if(frame>16000)for(float sample:left){minimum=std::min(minimum,double(sample));holes+=sample<.01f;}
            }
            const auto after=audio->clusterStream().stats();const auto wraps=audio->transportDiscontinuity();
            ClusterAudioBlock stale{1,after.epoch,0};audio->seek(480);audio->render(left.data(),right.data(),int(left.size()));
            const auto seekEpoch=audio->clusterStream().stats().epoch;const bool oldRejected=!audio->clusterStream().receive(stale);
            std::ofstream out(std::filesystem::u8path(argv[2]));out<<"{\"initial_epoch\":"<<epoch<<",\"loop_epoch\":"<<after.epoch<<",\"wraps\":"<<wraps<<",\"pcm_hole_samples\":"<<holes<<",\"minimum\":"<<minimum<<",\"requests\":"<<requests<<",\"seek_epoch\":"<<seekEpoch<<",\"old_epoch_rejected\":"<<(oldRejected?"true":"false")<<"}\n";out.close();audio->shutdown();
            if(wraps<3 || !requests || after.epoch!=epoch || holes)throw std::runtime_error("Natural loop clears the aligned cluster return and inserts silence");
            if(seekEpoch==after.epoch || !oldRejected)throw std::runtime_error("Explicit seek must still invalidate old PCM");
            std::cout<<"PASS natural loops preserve aligned live PCM; explicit seek rejects old epoch\n";return 0;
        }
        if(argc==3 && std::string(argv[1])=="zero")
        {
            auto audio=std::make_unique<AudioEngine>();
            if(!audio->prepare(48000))throw std::runtime_error("Prepare control-boundary engine");
            auto project=std::make_shared<opendaw::model::ProjectState>();project->nextId=2;
            opendaw::model::Track track;track.id=1;track.name="Zero-control QA";track.kind=opendaw::model::TrackKind::midi;track.instrument.kind=opendaw::model::InstrumentKind::sine;project->tracks.push_back(track);
            if(!audio->submitProject(project,7) || !audio->waitForGraph(7))throw std::runtime_error("Prepare control-boundary graph");
            float left=.25f,right=.5f;audio->setPlaying(true);audio->render(&left,&right,0);
            const auto state=audio->telemetry();const auto callbacks=audio->deviceCallbackStats();
            std::ofstream out(std::filesystem::u8path(argv[2]));
            out<<"{\"requested_revision\":7,\"active_revision\":"<<state.activeRevision<<",\"position_ticks\":"<<state.positionTicks<<",\"device_callbacks\":"<<callbacks.calls<<",\"pcm_untouched\":"<<(left==.25f && right==.5f?"true":"false")<<"}\n";out.close();
            if(state.activeRevision!=7 || state.positionTicks!=0 || callbacks.calls || left!=.25f || right!=.5f)throw std::runtime_error("Zero-frame control boundary must adopt the graph without advancing audio");
            audio->setPlaying(false);audio->render(&left,&right,0);audio->shutdown();
            std::cout<<"PASS zero-frame control boundary adopts graph without PCM, timeline or device-callback changes\n";return 0;
        }
        if(argc==3 && std::string(argv[1])=="matrix")
        {
            std::ofstream out(std::filesystem::u8path(argv[2]));out<<"rate,callback_frames,streams,jitter_ms,delay_ms,drop_every,pcm_holes,underruns,late,overflows\n";unsigned count=0;
            const auto record=[&](Simulation s,bool healthy){out<<s.rate<<','<<s.callback<<','<<s.streams<<','<<s.jitterMs<<','<<s.delayMs<<','<<s.dropEvery<<','<<s.holes<<','<<s.underruns<<','<<s.late<<','<<s.overflows<<'\n';out.flush();if(healthy?(s.holes||s.underruns||s.overflows):(!s.holes||!s.underruns))throw std::runtime_error("PCM continuity or truthful missing-block telemetry failed");++count;};
            for(unsigned rate:{44100u,48000u,96000u})for(unsigned callback:{64u,128u,256u,512u,1024u})for(unsigned jitter:{0u,5u,20u,50u,100u})record(simulate(rate,callback,1,jitter,10,0),true);
            record(simulate(48000,256,4,50,10,0),true);record(simulate(48000,256,1,0,10,47),false);record(simulate(48000,256,1,0,250,0),false);
            std::cout<<"PASS "<<count<<" stream continuity and controlled impairment cases; overload/loss remain visible\n";return 0;
        }
        if(argc!=2)throw std::runtime_error("Isolated output path required");
        auto graph=std::make_unique<RenderGraph>();graph->clusterLiveTracks={1};
        ClusterStream stream;stream.prepare(48000);stream.begin(*graph,false);
        unsigned oldAccepted=0;
        for(unsigned i=0;i<64;++i){ClusterAudioBlock b{1,stream.stats().epoch,std::uint64_t(i)*clusterBlockFrames};b.pcm.fill(.25f);oldAccepted+=stream.receive(b);}
        // Start/stop/seek changes the epoch while a full previous return remains queued.
        stream.begin(*graph,true);unsigned rejected=0,holes=0;double minimum=1;
        const auto latency=stream.latencyFrames();
        for(unsigned i=0;i<latency+4096;++i)
        {
            const auto out=stream.mix(*graph,0,true,{});
            ClusterAudioRequest r;
            while(stream.request(r)){ClusterAudioBlock b{r.track,r.epoch,r.frame};b.pcm.fill(.25f);rejected+=!stream.receive(b);}
            if(i>latency+300){minimum=std::min(minimum,double(out[0]));holes+=out[0]<.249f;}
        }
        const auto s=stream.stats();std::ofstream report(std::filesystem::u8path(argv[1]));
        report<<"{\"old_blocks_accepted\":"<<oldAccepted<<",\"new_blocks_rejected\":"<<rejected<<",\"underruns\":"<<s.underruns<<",\"overflows\":"<<s.overflows<<",\"pcm_hole_samples\":"<<holes<<",\"minimum_after_ramp\":"<<minimum<<"}\n";report.close();
        if(oldAccepted!=64 || rejected || holes || s.underruns)throw std::runtime_error("Epoch reset retains old PCM and blocks the new stream");
        if(s.discardedOnReset!=64 || s.activeStreams!=1 || s.bufferedFrames>s.bufferCapacityFrames || s.sampleRate!=48000 || std::abs(s.inputRms-.25)>1e-6 || std::abs(s.outputRms-.25)>1e-6)throw std::runtime_error("Live PCM buffer/level telemetry is inconsistent");
        std::cout<<"PASS cluster stream epoch reset, no rejected fresh blocks or PCM holes\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
