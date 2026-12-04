// Physical three-host hotfix acceptance. Only explicit disposable QA plans,
// profiles, TLS pins and the production C3.4/C3.5 path are used.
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
Json readQa(const std::filesystem::path& p){require(std::filesystem::file_size(p)<262144,"Bounded QA JSON");std::ifstream f(p);std::string s((std::istreambuf_iterator<char>(f)),{});Json v;require(juce::JSON::parse(juce::String::fromUTF8(s.c_str()),v).wasOk(),"QA JSON parse");return v;}
void write(const std::filesystem::path& p,const Json& v){std::ofstream f(p);f<<juce::JSON::toString(v,true,17);require(bool(f),"Write QA evidence");}
model::ObjectId run(CommandService& c,const Command& command){const auto r=c.execute(command);require(r.ok(),errorMessage(r.error));return r.id;}
model::Track track(CommandService& c,model::ObjectId id){for(const auto& t:c.clusterProject()->tracks)if(t.id==id)return t;throw std::runtime_error("QA track missing");}
Json node(Bridge& b,const juce::String& id){const auto rows=b.clusterStatus()["nodes"];if(rows.isArray())for(const auto& r:*rows.getArray())if(r["nodeId"].toString()==id)return r;return {};}
}
int main(int argc,char** argv)
{
    std::filesystem::path output;
    try
    {
        require(argc==3,"prepare/run and explicit local plan");const auto plan=readQa(std::filesystem::u8path(argv[2]));
        const bool master=plan["role"].toString()=="master";const auto name=plan["name"].toString();
        output=std::filesystem::u8path(plan["output"].toString().toStdString());const auto profile=std::filesystem::u8path(plan["profile"].toString().toStdString());
        require(output.is_absolute() && profile.is_absolute() && output!=profile,"Separate absolute QA directories");std::filesystem::create_directories(output);std::filesystem::create_directories(profile);
        auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio);Bridge bridge(commands,profile/"cluster-node-id");
        auto settings=bridge.clusterHostSettings();settings.role=master?HostRole::master:HostRole::worker;require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Explicit disposable role");auto& service=bridge.clusterService();
        auto pump=[&]{bridge.pump();commands.pollAutomationWrites();std::this_thread::sleep_for(std::chrono::milliseconds(3));};
        auto wait=[&](auto done,const char* reason,int seconds=45){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);do{pump();if(done())return;}while(std::chrono::steady_clock::now()<end);write(output/"failure-sync.json",bridge.clusterMasterSyncStatus());write(output/"failure-network.json",bridge.clusterStatus());throw std::runtime_error(reason);};
        wait([&]{return bool(service.status()["initialized"]);},"QA TLS identity initialized");
        if(std::string(argv[1])=="prepare")
        {auto interfaces=array();for(const auto& i:lanInterfaces())interfaces.append(object({{"name",i.name},{"address",i.address},{"prefix",int(i.prefix)}}));write(output/"public.json",object({{"card",service.pairingCard()},{"interfaces",interfaces},{"identity",bridge.localNodeId()}}));bridge.shutdown();return 0;}
        require(std::string(argv[1])=="run" && bool(plan["authorized"]),"Explicit reviewed QA execution");
        require(service.pairingCard()["sha256"].toString()==plan["expectedFingerprint"].toString(),"Independent public fingerprint");
        const auto resumed=output/"resume.opendaw";if(!master && std::filesystem::exists(resumed))run(commands,LoadProject{resumed});
        Configuration config;require(parseConfiguration(plan["configuration"],config) && config.enabled && config.lanReviewed,"Reviewed private LAN configuration");require(service.configure(config),"Configure physical LAN");
        wait([&]{return !bool(service.status()["configurationPending"]);},"Physical LAN config finishes");require(service.status()["configurationError"].toString().isEmpty(),"Production route/interface/pin checks");
        auto& sync=bridge.clusterMasterSync();require(audio->prepare(48000),"48 kHz software callback");
        std::atomic<std::uint64_t> callbacks{},deadlineMisses{},firstPcm{};std::atomic<double> maxCallbackUs{},peak{};std::atomic<bool> onset{};
        bool measurePhase{};std::uint64_t phaseSamples{};double stableMaxDeviation{},stableLastDeviation{};
        std::jthread callback([&](std::stop_token stop){std::array<float,256> l{},r{};auto next=std::chrono::steady_clock::now();while(!stop.stop_requested()){
            const auto start=engine::AudioEngine::transportMicroseconds();audio->render(l.data(),r.data(),256);
            for(unsigned i=0;i<256;++i){const auto v=std::max(std::abs(double(l[i])),std::abs(double(r[i])));auto seen=peak.load();while(v>seen && !peak.compare_exchange_weak(seen,v)){}if(onset.load() && !firstPcm.load() && v>.0001)firstPcm.store(start+std::uint64_t(i*1000000./48000));}
            const auto us=double(engine::AudioEngine::transportMicroseconds()-start);maxCallbackUs.store(std::max(maxCallbackUs.load(),us));if(us>256000000./48000)++deadlineMisses;++callbacks;
            next+=std::chrono::nanoseconds(std::int64_t(256000000000./48000));std::this_thread::sleep_until(next);
        }});
        auto pause=[&](int ms){const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);while(std::chrono::steady_clock::now()<end)pump();};
        auto report=[&](bool passed){const auto s=audio->clusterStream().stats();return object({{"passed",passed},{"host",name},{"physicalLan",true},{"physicalAudioDeviceTest",false},{"callbacks",id(callbacks.load())},{"callbackDeadlineMisses",id(deadlineMisses.load())},{"maxCallbackUs",maxCallbackUs.load()},{"received",id(s.received)},{"underruns",id(s.underruns)},{"lateOrDiscarded",id(s.late)},{"latencyFrames",int(s.latencyFrames)},{"peak",peak.load()},{"stablePhaseSamples",id(phaseSamples)},{"stableMaxDeviationUs",stableMaxDeviation},{"stableLastDeviationUs",stableLastDeviation},{"sync",sync.status()},{"network",bridge.clusterStatus()},{"manualAcceptance",false}});};
        if(!master)
        {
            model::ObjectId bus{};std::set<std::string> handled;unsigned restartCount{};bool reconnectRenderArmed{},renderReconnected{},liveReconnected{};
            const auto handledFile=output/"handled.json";if(std::filesystem::exists(handledFile)){const auto list=readQa(handledFile);for(const auto& value:*list.getArray())handled.insert(value.toString().toStdString());}
            if(std::filesystem::exists(output/"restart-count.json"))restartCount=unsigned(int(readQa(output/"restart-count.json")["count"]));
            const auto end=std::chrono::steady_clock::now()+std::chrono::minutes(12);
            while(std::chrono::steady_clock::now()<end && !std::filesystem::exists(output/"stop.json"))
            {
                pump();auto status=sync.status();
                if(status["offers"].size())require(sync.accept(status["offers"][0]["id"].toString(),0,status["offers"][0]["generation"].toString()).isEmpty(),"Explicit initial QA binding acceptance");
                status=sync.status();if(status["channels"].size()){require(status["channels"].size()==1,"No duplicate worker binding");require(unsignedId(status["channels"][0]["localTrack"],bus),"Worker bus identity");}
                if(!bus)continue;
                const auto timing=status["transport"];if(measurePhase && bool(timing["playing"]) && timing["state"].toString()=="synchronized"){stableLastDeviation=double(timing["deviationUs"]);stableMaxDeviation=std::max(stableMaxDeviation,std::abs(stableLastDeviation));++phaseSamples;}
                if(reconnectRenderArmed && !renderReconnected && bool(status["channels"][0]["rendering"]))
                {require(service.reconnect(config.peers[0].id),"Reconnect while worker render is active");renderReconnected=true;write(output/"render-reconnect.json",object({{"duringRender",true}}));}
                const auto project=commands.clusterProject();model::ObjectId child{};for(const auto& t:project->tracks)if(t.name=="HF source "+name.toStdString())child=t.id;
                if(sync.channelState(bus)!="synchronized" || !child)continue;
                for(const auto& marker:commands.markers().items)
                {
                    if(handled.contains(marker.name))continue;const auto fields=juce::StringArray::fromTokens(juce::String(marker.name),":","");
                    if(fields.size()!=5 || fields[0]!="HF" || fields[1]!=name)continue;
                    const auto action=fields[2];const int value=fields[3].getIntValue();
                    if(action=="rootMute" || action=="childMute")run(commands,SetTrackMixerParameter{action=="rootMute"?bus:child,model::MixerParameter::mute,double(value)});
                    else if(action=="writeMute"){if(audio->telemetry().activeRevision!=commands.snapshot().revision || !audio->telemetry().playing)continue;const auto token=run(commands,BeginAutomationWrite{child,model::AutomationTarget::mute,double(value)});run(commands,EndAutomationWrite{token,true});}
                    else if(action=="mode"){const auto error=sync.setPlayback(bus,static_cast<model::ClusterPlaybackMode>(value));require(error.isEmpty(),"Worker mode action uses existing binding");}
                    else if(action=="armRenderReconnect")reconnectRenderArmed=true;
                    else if(action=="measureSteady"){measurePhase=value!=0;if(measurePhase){phaseSamples=0;stableMaxDeviation=stableLastDeviation=0;}}
                    else if(action=="reconnectLive"){require(service.reconnect(config.peers[0].id),"Reconnect during Live");liveReconnected=true;write(output/"live-reconnect.json",object({{"duringLive",true}}));}
                    else if(action=="restart")
                    {
                        handled.insert(marker.name);auto list=array();for(const auto& item:handled)list.append(juce::String(item));write(handledFile,list);
                        run(commands,SaveProject{resumed});write(output/"restart-count.json",object({{"count",int(++restartCount)}}));
                        write(output/("before-restart-"+std::to_string(restartCount)+".json"),report(true));
                        callback.request_stop();callback.join();bridge.shutdown();std::cout<<"HF_RESTART "<<restartCount<<'\n';return 75;
                    }
                    else continue;
                    handled.insert(marker.name);auto list=array();for(const auto& item:handled)list.append(juce::String(item));write(handledFile,list);
                    write(output/"last-action.json",object({{"name",juce::String(marker.name)},{"handled",int(handled.size())}}));
                }
                const auto telemetry=commands.mixerChannels();for(const auto& ch:telemetry.items)if(ch.id==bus || ch.id==child)
                {const auto current=track(commands,ch.id);if(current.automationMode==model::AutomationMode::off)require(ch.mute==current.mixer.mute,"Worker GUI publication follows confirmed manual mute");}
                require(sync.status()["processing"].size()<=1,"One worker DSP session maximum");
            }
            require(std::filesystem::exists(output/"stop.json") && restartCount==2,"Both controlled worker restarts completed");
            require(std::filesystem::exists(output/"render-reconnect.json") && std::filesystem::exists(output/"live-reconnect.json"),"Render and Live reconnects completed");
            write(output/"result.json",report(true));callback.request_stop();callback.join();bridge.shutdown();std::cout<<"HF_WORKER_PASS\n";return 0;
        }
        std::vector<model::ObjectId> hosts,children;unsigned nonce{};auto measurements=array();
        for(const auto& peer:config.peers){wait([&]{return bool(node(bridge,peer.id)["authenticated"]);},"Authenticated physical worker");const auto host=run(commands,AddTrack{model::TrackKind::clusterHost,"HF "+peer.name.toStdString()});model::ClusterAssignment a;a.mode=model::ClusterExecution::worker;a.nodeId=peer.id.toStdString();run(commands,ConfigureClusterTrack{host,a,{}});require(sync.offer(host).isEmpty(),"Offer explicit QA channel");hosts.push_back(host);wait([&]{return sync.channelState(host)=="synchronized";},"Worker explicitly accepts initial channel");}
        auto acknowledged=[&]{for(auto host:hosts)if(sync.channelState(host)!="synchronized")return false;return sync.status()["channels"].size()==2;};
        auto settle=[&]{wait(acknowledged,"Both channel states are acknowledged");wait([&]{return audio->telemetry().activeRevision==commands.snapshot().revision;},"Current master audio graph");};
        auto marker=[&](unsigned index,const char* action,int value){run(commands,AddMarker{0,"HF:"+std::string(index?"macos":"linux")+":"+action+":"+std::to_string(value)+":"+std::to_string(++nonce)});};
        for(unsigned i=0;i<2;++i){const auto child=run(commands,AddTrack{model::TrackKind::midi,"HF source "+std::string(i?"macos":"linux"),hosts[i]});children.push_back(child);const auto clip=run(commands,AddMidiClip{child,{},7680,"HF sustained sine"});run(commands,CreateNotes{clip,{{int(60+i*7),0,7680,75,1}}});run(commands,MixerTransaction{{SetAutomationMode{hosts[i],model::AutomationMode::off},SetAutomationMode{child,model::AutomationMode::off}}});}
        run(commands,SetLoopRegion{0,7680});run(commands,SetLoopEnabled{true});settle();
        const auto selected=[&](unsigned i,model::ClusterPlaybackMode mode){require(sync.setPlayback(hosts[i],mode).isEmpty(),"Mode switch on existing authenticated binding");wait([&]{const auto t=commands.clusterMasterTrack(hosts[i]);return t && t->clusterPlayback.mode==mode && sync.channelState(hosts[i])=="synchronized";},"Mode change confirmed");};
        const auto live=[&](unsigned i){selected(i,model::ClusterPlaybackMode::live);const auto before=audio->clusterStream().stats().received;wait([&]{return audio->clusterStream().stats().received>before+8;},"Fresh Live PCM after transition");};
        const auto renderTrack=[&](unsigned i){selected(i,model::ClusterPlaybackMode::render);require(sync.render(hosts[i]).isEmpty(),"Render request through existing channel");wait([&]{const auto t=commands.clusterMasterTrack(hosts[i]);const auto rows=sync.status()["channels"];for(const auto& row:*rows.getArray())if(row["localTrack"].toString()==id(hosts[i]).toString())return t && t->clusterPlayback.rendered && !bool(row["rendering"]) && row["renderError"].toString().isEmpty();return false;},"Validated worker render result",90);settle();};
        for(unsigned i=0;i<2;++i)live(i);run(commands,Play{});pause(900);
        const auto sample=[&](const char* label,bool silent){pause(650);peak=0;pause(200);const auto value=peak.load();require(silent?value<.00001:value>.0001,"Expected audible/silent actual master PCM");measurements.append(object({{"stage",label},{"silent",silent},{"peak",value}}));};
        const auto setMute=[&](model::ObjectId track,bool muted){run(commands,SetTrackMixerParameter{track,model::MixerParameter::mute,double(muted)});settle();};
        for(int repeat=0;repeat<3;++repeat)for(const bool mute:{true,false,true,false}){for(const auto host:hosts)setMute(host,mute);sample("master-root-mute",mute);}
        for(unsigned i=0;i<2;++i)
        {
            setMute(hosts[1-i],true);setMute(hosts[i],false);
            for(const bool mute:{true,false,true,false}){marker(i,"childMute",int(mute));wait([&]{return track(commands,children[i]).mixer.mute==mute;},"Worker child mute reaches master");settle();sample("worker-child-mute",mute);}
            marker(i,"rootMute",1);wait([&]{return commands.clusterMasterTrack(hosts[i])->mixer.mute;},"Worker bus mute reaches master");sample("worker-root-muted",true);marker(i,"rootMute",0);wait([&]{return !commands.clusterMasterTrack(hosts[i])->mixer.mute;},"Worker bus unmute reaches master");
            run(commands,MixerTransaction{{SetAutomationMode{children[i],model::AutomationMode::read},AddAutomationPoint{children[i],model::AutomationTarget::mute,0,1}}});settle();sample("read-mute",true);
            run(commands,MixerTransaction{{SetAutomationLane{children[i],model::AutomationTarget::mute,false,true}}});settle();sample("disabled-read-mute",false);
            run(commands,SetLoopEnabled{false});run(commands,Seek{0});pause(500);
            run(commands,MixerTransaction{{SetAutomationLane{children[i],model::AutomationTarget::mute,true,true},SetAutomationMode{children[i],model::AutomationMode::write}}});settle();
            const auto token=run(commands,BeginAutomationWrite{children[i],model::AutomationTarget::mute,1});run(commands,EndAutomationWrite{token,true});
            wait([&]{return commands.automationWriteStatus().phase==AutomationWritePhase::committed;},"Master mute Write gesture commits");settle();sample("master-write-mute",true);
            const auto points=track(commands,children[i]).automation[2].points.size();marker(i,"writeMute",0);
            wait([&]{const auto curve=track(commands,children[i]).automation[2].points;return curve.size()>points && curve.back().value==0;},"Worker Write gesture reaches master");settle();sample("worker-write-unmute",false);
            run(commands,MixerTransaction{{SetAutomationMode{children[i],model::AutomationMode::off}}});settle();
            run(commands,SetLoopEnabled{true});run(commands,Seek{0});pause(500);
            for(int repeat=0;repeat<2;++repeat){selected(i,model::ClusterPlaybackMode::disabled);live(i);renderTrack(i);const auto artifact=*commands.clusterMasterTrack(hosts[i])->clusterPlayback.rendered;live(i);selected(i,model::ClusterPlaybackMode::disabled);live(i);selected(i,model::ClusterPlaybackMode::render);selected(i,model::ClusterPlaybackMode::disabled);renderTrack(i);live(i);require(std::filesystem::is_regular_file(std::filesystem::u8path(artifact.path)),"Earlier validated render remains available");}
            marker(i,"mode",2);wait([&]{return commands.clusterMasterTrack(hosts[i])->clusterPlayback.mode==model::ClusterPlaybackMode::render;},"Worker chooses Render");marker(i,"mode",1);wait([&]{return commands.clusterMasterTrack(hosts[i])->clusterPlayback.mode==model::ClusterPlaybackMode::live;},"Worker chooses Live");
            auto session=node(bridge,config.peers[i].id)["sessionId"].toString();marker(i,"reconnectLive",0);wait([&]{return node(bridge,config.peers[i].id)["sessionId"].toString()!=session && acknowledged();},"Physical Live reconnect confirmed",90);live(i);
            marker(i,"armRenderReconnect",0);pause(250);session=node(bridge,config.peers[i].id)["sessionId"].toString();renderTrack(i);wait([&]{return node(bridge,config.peers[i].id)["sessionId"].toString()!=session && acknowledged();},"Physical reconnect while Render is active",90);live(i);
            for(int restart=0;restart<2;++restart){selected(i,restart?model::ClusterPlaybackMode::render:model::ClusterPlaybackMode::live);session=node(bridge,config.peers[i].id)["sessionId"].toString();const auto link=commands.clusterMasterTrack(hosts[i])->clusterMaster.id;marker(i,"restart",restart);wait([&]{return node(bridge,config.peers[i].id)["sessionId"].toString()!=session && bool(node(bridge,config.peers[i].id)["authenticated"]) && acknowledged();},"Actual worker process restart resumes saved binding",120);require(commands.clusterMasterTrack(hosts[i])->clusterMaster.id==link,"Restart retains exact accepted link");live(i);}
            setMute(hosts[1-i],false);
        }
        // Measure uninterrupted streaming separately from the deliberate short
        // loop/seek transitions above. Existing loop boundaries reset stream
        // epochs and are retained as a separate transition diagnostic.
        run(commands,Stop{});pause(500);run(commands,SetLoopEnabled{false});
        for(const auto child:children){const auto clip=track(commands,child).clips.at(0);run(commands,ResizeMidiClip{clip.id,76800});auto note=clip.notes.at(0);note.lengthTicks=76800;run(commands,UpdateNotes{clip.id,{note}});}
        settle();for(unsigned i=0;i<2;++i)live(i);run(commands,Seek{0});pause(100);firstPcm=0;onset=true;const auto requested=engine::AudioEngine::transportMicroseconds();run(commands,Play{});pause(2000);
        for(unsigned i=0;i<2;++i)marker(i,"measureSteady",1);pause(200);
        const auto before=audio->clusterStream().stats();peak=0;pause(15000);const auto after=audio->clusterStream().stats();
        require(after.received>before.received+100 && peak.load()>.0001,"Two actual live PCM streams after repeated transitions and restarts");
        write(output/"steady-live.json",object({{"seconds",15},{"streams",2},{"receivedBlocks",id(after.received-before.received)},{"underruns",id(after.underruns-before.underruns)},{"lateBlocks",id(after.late-before.late)},{"latencyFrames",int(after.latencyFrames)},{"sampleRate",48000},{"commandToFirstPcmUs",id(firstPcm.load()>requested?firstPcm.load()-requested:0)},{"onsetIncludesScheduledLead",true},{"physicalDeviceLatencyMeasured",false},{"peak",peak.load()}}));
        for(unsigned i=0;i<2;++i)marker(i,"measureSteady",0);pause(200);
        write(output/"mute-measurements.json",measurements);write(output/"result.json",report(false));
        require(after.underruns==before.underruns && after.late==before.late,"Stable live window has no new underruns or late blocks");
        run(commands,Stop{});pause(700);settle();run(commands,SaveProject{output/"master.opendaw"});write(output/"mute-measurements.json",measurements);write(output/"result.json",report(true));
        callback.request_stop();callback.join();bridge.shutdown();std::cout<<"HF_MASTER_PASS\n";return 0;
    }
    catch(const std::exception& e){if(!output.empty())write(output/"failure.json",object({{"passed",false},{"error",juce::String(e.what())}}));std::cerr<<"HF_FAIL "<<e.what()<<'\n';return 1;}
}
