// Explicit real three-machine LAN QA. Disposable identities only; the production
// physical-interface validation, TLS, roles and MasterSync are exercised intact.
#include <opendaw/bridge/Bridge.h>
#include <opendaw/control/ProjectFile.h>
#include <fstream>
#include <iostream>
#include <thread>
#include <set>
#include <algorithm>
#include <cmath>
using namespace opendaw;using namespace bridge;using namespace bridge::cluster;using namespace control;
namespace
{
void require(bool b,const char* reason){if(!b)throw std::runtime_error(reason);}
Json readPlan(const std::filesystem::path& p){require(std::filesystem::file_size(p)<262144,"Bounded local QA plan");std::ifstream f(p);std::string s((std::istreambuf_iterator<char>(f)),{});Json v;require(juce::JSON::parse(juce::String::fromUTF8(s.c_str()),v).wasOk() && v.isObject(),"Local plan object");return v;}
void write(const std::filesystem::path& p,const Json& v){std::ofstream f(p);f<<juce::JSON::toString(v,true,17);require(bool(f),"Write QA evidence");}
model::ObjectId run(CommandService& c,const Command& command){const auto r=c.execute(command);require(r.ok(),errorMessage(r.error));return r.id;}
Json node(Bridge& b,const juce::String& id){const auto rows=b.clusterStatus()["nodes"];if(rows.isArray())for(const auto& r:*rows.getArray())if(r["nodeId"].toString()==id)return r;return {};}
}
int main(int argc,char** argv)
{
    std::filesystem::path output;
    try
    {
        require(argc==3,"prepare/run plus isolated local plan required");const auto plan=readPlan(std::filesystem::u8path(argv[2]));
        const bool master=plan["role"].toString()=="master";const auto name=plan["name"].toString();
        output=std::filesystem::u8path(plan["output"].toString().toStdString());const auto profile=std::filesystem::u8path(plan["profile"].toString().toStdString());
        require(output.is_absolute() && profile.is_absolute() && output!=profile,"Absolute separate QA profile and evidence");std::filesystem::create_directories(output);std::filesystem::create_directories(profile);
        auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio);commands.setRecordingDirectory(output/"recordings");Bridge bridge(commands,profile/"cluster-node-id");
        auto settings=bridge.clusterHostSettings();settings.role=master?HostRole::master:HostRole::worker;require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Explicit test role");auto& service=bridge.clusterService();
        auto pump=[&]{bridge.pump();commands.pollMidiRecording();commands.pollAudioRecording();commands.pollImports();std::this_thread::sleep_for(std::chrono::milliseconds(3));};
        auto wait=[&](auto done,const char* reason,int seconds=40){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);do{pump();if(done())return;}while(std::chrono::steady_clock::now()<end);write(output/"failure-sync.json",bridge.clusterMasterSyncStatus());write(output/"failure-network.json",bridge.clusterStatus());throw std::runtime_error(reason);};
        wait([&]{return bool(service.status()["initialized"]);},"Disposable local TLS identity");
        if(std::string(argv[1])=="prepare")
        {auto interfaces=array();for(const auto& i:lanInterfaces())interfaces.append(object({{"name",i.name},{"address",i.address},{"prefix",int(i.prefix)}}));write(output/"public.json",object({{"card",service.pairingCard()},{"interfaces",interfaces},{"identity",bridge.localNodeId()}}));bridge.shutdown();return 0;}
        require(std::string(argv[1])=="run" && bool(plan["authorized"]),"Explicit local QA authorization");
        require(service.pairingCard()["sha256"].toString()==plan["expectedFingerprint"].toString(),"Independent public fingerprint from prepare phase");
        Configuration config;require(parseConfiguration(plan["configuration"],config) && config.enabled && config.lanReviewed,"Reviewed LAN configuration");require(service.configure(config),"Queue physical LAN config");
        wait([&]{return !bool(service.status()["configurationPending"]);},"LAN config finishes");require(service.status()["configurationError"].toString().isEmpty(),"Production interface/route/pin checks");
        auto& sync=bridge.clusterMasterSync();const auto localTrack=run(commands,AddTrack{model::TrackKind::midi,"Authorized local QA input"});commands.setMidiInputRoute(localTrack,false);run(commands,SetRecordArm{localTrack,0});
        require(audio->prepare(48000),"Paced software callback at 48 kHz");
        std::atomic<std::uint64_t> callbacks{},deadlineMisses{},firstLivePcmUs{};std::atomic<double> maxCallbackUs{},livePeak{};std::atomic<bool> measureOnset{};
        const auto ppm=double(plan["audioDriftPpm"]);
        std::jthread render([&](std::stop_token stop)
        {
            std::array<float,256> left{},right{};auto next=std::chrono::steady_clock::now();
            while(!stop.stop_requested())
            {
                const auto start=engine::AudioEngine::transportMicroseconds();audio->render(left.data(),right.data(),256);
                for(unsigned n=0;n<left.size();++n)
                {
                    const auto peak=std::max(std::abs(double(left[n])),std::abs(double(right[n])));livePeak.store(std::max(livePeak.load(),peak));
                    if(measureOnset.load() && !firstLivePcmUs.load() && peak>.0001)firstLivePcmUs.store(start+std::uint64_t(n*1000000.0/48000));
                }
                const auto elapsed=double(engine::AudioEngine::transportMicroseconds()-start);maxCallbackUs.store(std::max(maxCallbackUs.load(),elapsed));if(elapsed>256000000.0/48000)++deadlineMisses;++callbacks;
                next+=std::chrono::nanoseconds(std::int64_t(256000000000.0/48000*(1+ppm/1000000.0)));std::this_thread::sleep_until(next);
            }
        });
        auto state=[&]{return sync.status()["transport"];};
        auto report=[&](bool passed){const auto stream=audio->clusterStream().stats();return object({{"passed",passed},{"host",name},{"physicalLan",true},{"audioBackend","paced software callback; no physical audio device"},{"audioDriftInjectedPpm",ppm},{"callbackCount",id(callbacks.load())},{"callbackDeadlineMisses",id(deadlineMisses.load())},{"maxCallbackUs",maxCallbackUs.load()},{"samplerUnderruns",id(audio->samplerStreamingStats().underruns)},{"clusterUnderruns",id(stream.underruns)},{"clusterReceivedBlocks",id(stream.received)},{"clusterLateBlocks",id(stream.late)},{"networkLatencyFrames",int(stream.latencyFrames)},{"livePeak",livePeak.load()},{"sync",sync.status()},{"network",bridge.clusterStatus()},{"localCapture",commands.midiRecordingStatus().recording},{"localTakeNotes",int(commands.midiRecordingStatus().notes)},{"manualAcceptance",false}});};
        if(!master)
        {
            model::ObjectId bus{};std::set<int> handled;bool offlineEdited{},wasOnline{},noteOn{},noteOff{},recorded{};std::uint64_t lastReport{};
            const auto end=std::chrono::steady_clock::now()+std::chrono::minutes(6);
            while(std::chrono::steady_clock::now()<end && !std::filesystem::exists(output/"stop.json"))
            {
                pump();const auto status=sync.status();if(!bus && status["offers"].size())
                {require(sync.accept(status["offers"][0]["id"].toString(),0,status["offers"][0]["generation"].toString()).isEmpty(),"Explicit disposable worker acceptance");const auto rows=sync.status()["channels"];require(rows.size()==1,"Single authoritative master binding");unsignedId(rows[0]["localTrack"],bus);}
                if(!bus)continue;const auto s=state();
                if(name=="linux")for(const auto& marker:commands.markers().items)if(marker.name=="C35:9")handled.insert(9);
                const bool online=bool(node(bridge,config.peers[0].id)["online"]);
                if(name=="linux" && handled.contains(9) && wasOnline && !online && !offlineEdited)
                {require(commands.execute(SetTempo{164}).ok(),"Offline command accepted into bounded queue");offlineEdited=true;}
                wasOnline|=online;
                if(s["state"].toString()=="synchronized")for(const auto& m:commands.markers().items)
                {
                    if(!m.name.starts_with("C35:"))continue;const auto stage=std::stoi(m.name.substr(4));if(handled.contains(stage))continue;
                    if(stage==1 && name=="linux")run(commands,Play{});
                    else if(stage==2 && name=="macos")run(commands,Stop{});
                    else if(stage==3 && name=="linux")run(commands,SetTempo{136.5});
                    else if(stage==4 && name=="macos")run(commands,SetTimeSignature{{7,8}});
                    else if(stage==5 && name=="linux")run(commands,AddMarker{1920,"Worker marker"});
                    else if(stage==11 && name=="macos")
                    {for(auto m:commands.markers().items)if(m.name=="Worker marker"){m.name="LAN moved marker";m.tick=2880;run(commands,UpdateMarker{m});break;}}
                    else if(stage==12 && name=="linux")
                    {for(const auto& m:commands.markers().items)if(m.name=="LAN moved marker"){run(commands,DeleteMarker{m.id});break;}}
                    else if(stage==10 && name=="macos")require(sync.setTimeDisplay(1).ok(),"Versioned macOS time display proposal");
                    else if(stage==6 && name=="macos"){run(commands,SetLoopRegion{960,11520});run(commands,SetLoopEnabled{true});}
                    else if(stage==7 && name=="linux")run(commands,Seek{7680});
                    else if(stage==8 && name=="linux")
                    {if(!commands.midiRecordingStatus().ready)continue;run(commands,Record{});recorded=true;}
                    handled.insert(stage);
                }
                if(recorded && commands.midiRecordingStatus().recording)
                {
                    const auto at=double(engine::AudioEngine::transportMicroseconds())+double(s["clockOffsetUs"]);std::uint64_t start{};unsignedId(s["recordStart"],start);
                    if(!noteOn && at>double(start)+80000){require(audio->sendLiveMidi(localTrack,0x90,60,100,0),"Authorized local MIDI Note-On");noteOn=true;}
                    if(noteOn && !noteOff && at>double(start)+220000){require(audio->sendLiveMidi(localTrack,0x80,60,0,0),"Authorized local MIDI Note-Off");noteOff=true;}
                }
                if(name=="macos")require(!commands.midiRecordingStatus().recording && !commands.audioRecordingStatus().busy,"Armed macOS input never records a Linux request");
                if(engine::AudioEngine::transportMicroseconds()-lastReport>250000){write(output/"progress.json",report(false));lastReport=engine::AudioEngine::transportMicroseconds();}
            }
            require(std::filesystem::exists(output/"stop.json"),"Master completed test before deadline");
            if(name=="linux")require(recorded && noteOn && noteOff && commands.midiRecordingStatus().notes>0 && offlineEdited,"Local authorized take and reconnect edit completed");
            write(output/"result.json",report(true));render.request_stop();render.join();bridge.shutdown();std::cout<<"C3.5 worker PASS "<<name.toStdString()<<'\n';return 0;
        }
        require(config.peers.size()==2,"Exactly two physical workers");wait([&]{for(const auto& peer:config.peers)if(!bool(node(bridge,peer.id)["online"]))return false;return true;},"Both real mutually authenticated TLS workers");
        std::vector<model::ObjectId> hosts;
        for(const auto& peer:config.peers){const auto host=run(commands,AddTrack{model::TrackKind::clusterHost,peer.name.toStdString()});hosts.push_back(host);model::ClusterAssignment a;a.mode=model::ClusterExecution::worker;a.nodeId=peer.id.toStdString();run(commands,ConfigureClusterTrack{host,a,{}});require(sync.offer(host).isEmpty(),"Offer existing MasterSync channel");}
        auto settled=[&]{wait([&]{return state()["state"].toString()=="synchronized";},"All workers confirm current transport sequence");};
        settled();auto stage=[&](int n){run(commands,AddMarker{0,"C35:"+std::to_string(n)});settled();};
        run(commands,Play{});settled();require(!commands.midiRecordingStatus().recording,"Master play does not capture armed input");run(commands,Stop{});settled();
        stage(1);wait([&]{return bool(state()["playing"]);},"Linux Play reaches master");settled();
        stage(2);wait([&]{return !bool(state()["playing"]);},"macOS Stop reaches master");settled();
        stage(3);wait([&]{return commands.sharedTimeline().tempo==136.5;},"Linux tempo returns");settled();
        stage(4);wait([&]{return commands.sharedTimeline().meter==model::TimeSignature{7,8};},"macOS meter returns");settled();
        stage(5);wait([&]{for(const auto& m:commands.markers().items)if(m.name=="Worker marker")return true;return false;},"Linux marker returns");settled();
        stage(11);wait([&]{for(const auto& m:commands.markers().items)if(m.name=="LAN moved marker" && m.tick==2880)return true;return false;},"macOS marker rename and move return");settled();
        stage(12);wait([&]{for(const auto& m:commands.markers().items)if(m.name=="LAN moved marker")return false;return true;},"Linux marker deletion returns");settled();
        stage(6);wait([&]{return commands.loopRegion()==model::SongRegion{960,11520,true};},"macOS IN OUT and loop return");settled();
        run(commands,Play{});settled();run(commands,Seek{0});settled();
        require(double(state()["positionTicks"])>=960 && double(state()["positionTicks"])<2000,"Shared loop entry resolves to the loop boundary");
        wait([&]{return std::abs(audio->telemetry().positionTicks-double(state()["positionTicks"]))<200;},"Shared loop entry agrees with the running master audio engine");
        stage(7);wait([&]{return double(state()["positionTicks"])>=7680;},"Linux seek during playback reaches authoritative timeline");settled();
        run(commands,Stop{});settled();run(commands,SetLoopEnabled{false});settled();run(commands,SetTimecodeRate{25});settled();
        stage(10);wait([&]{return int(state()["display"])==1;},"macOS seconds display reaches master");settled();require(sync.setTimeDisplay(0).ok(),"Restore shared 25 fps NDF display");settled();
        stage(8);wait([&]{return bool(state()["recording"]);},"Authorized Linux record status returns");settled();
        const auto recordingUntil=std::chrono::steady_clock::now()+std::chrono::milliseconds(650);while(std::chrono::steady_clock::now()<recordingUntil){pump();require(!commands.midiRecordingStatus().recording && !commands.audioRecordingStatus().busy,"Armed master never remotely captures");}
        run(commands,Stop{});settled();std::uint64_t completedRecordEnd{},completedRecordStart{};
        require(unsignedId(state()["recordEnd"],completedRecordEnd) && unsignedId(state()["recordStart"],completedRecordStart) && completedRecordEnd>completedRecordStart && completedRecordEnd-completedRecordStart<3000000,"Confirmed take end belongs to the actual short recording");
        stage(9);const auto oldSession=node(bridge,config.peers[0].id)["sessionId"].toString();require(service.reconnect(config.peers[0].id),"Explicit worker reconnect");
        wait([&]{return node(bridge,config.peers[0].id)["sessionId"].toString()!=oldSession && commands.sharedTimeline().tempo==164;},"Offline worker edit converges after real TLS reconnect",60);settled();
        for(unsigned n=0;n<hosts.size();++n)
        {
            const auto track=run(commands,AddTrack{model::TrackKind::midi,"LAN sine "+std::to_string(n),hosts[n]});const auto clip=run(commands,AddMidiClip{track,{},230400,"LAN sustained MIDI"});
            run(commands,CreateNotes{clip,{{int(60+n*7),0,230400,75,1}}});
            wait([&]{return sync.channelState(hosts[n])=="synchronized";},"MIDI source reaches its physical worker");
            require(sync.setPlayback(hosts[n],model::ClusterPlaybackMode::live).isEmpty(),"Enable existing live network audio path");
            wait([&]{return sync.channelState(hosts[n])=="synchronized";},"Live mode confirmed by physical worker");
        }
        wait([&]{return audio->telemetry().activeRevision==commands.snapshot().revision;},"Master live graph and latency publication are ready");
        firstLivePcmUs=0;measureOnset=true;const auto playRequestedUs=engine::AudioEngine::transportMicroseconds();
        run(commands,Play{});settled();const auto warmUntil=std::chrono::steady_clock::now()+std::chrono::seconds(2);while(std::chrono::steady_clock::now()<warmUntil)pump();
        const auto streamBefore=audio->clusterStream().stats();livePeak.store(0);
        const auto measureUntil=std::chrono::steady_clock::now()+std::chrono::seconds(15);while(std::chrono::steady_clock::now()<measureUntil){pump();write(output/"progress.json",report(false));}
        const auto streamAfter=audio->clusterStream().stats();require(streamAfter.received>streamBefore.received+100,"Real remote PCM blocks return over existing TLS");require(livePeak.load()>.001,"Remote sustained MIDI produces nonzero master audio");
        require(streamAfter.underruns==streamBefore.underruns,"Steady measured live interval has no new network-audio underruns");
        require(firstLivePcmUs.load()>=playRequestedUs,"Measured first remote PCM onset follows the shared Play request");
        write(output/"steady-live.json",object({{"seconds",15},{"streams",2},{"receivedBlocks",id(streamAfter.received-streamBefore.received)},{"underruns",id(streamAfter.underruns-streamBefore.underruns)},{"lateBlocks",id(streamAfter.late-streamBefore.late)},{"latencyFrames",int(streamAfter.latencyFrames)},{"sampleRate",48000},{"commandToFirstPcmUs",id(firstLivePcmUs.load()-playRequestedUs)},{"onsetIncludesScheduledLead",true},{"physicalDeviceLatencyMeasured",false},{"peak",livePeak.load()}}));
        run(commands,Stop{});settled();std::uint64_t finalRecordEnd{};require(unsignedId(state()["recordEnd"],finalRecordEnd) && finalRecordEnd==completedRecordEnd,"Later transport actions preserve the completed recording interval");
        run(commands,SaveProject{output/"master.opendaw"});write(output/"result.json",report(true));render.request_stop();render.join();bridge.shutdown();std::cout<<"C3.5 real three-machine LAN PASS\n";return 0;
    }
    catch(const std::exception& e){if(!output.empty() && std::filesystem::exists(output))write(output/"failure.json",object({{"passed",false},{"error",juce::String(e.what())}}));std::cerr<<"C3.5 LAN FAIL "<<e.what()<<'\n';return 1;}
}
