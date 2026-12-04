#pragma once
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/engine/WaveFile.h>
#include <opendaw/control/ProjectFile.h>
#include "WaveFixtures.h"
#include <fstream>
#include <thread>
#include <cmath>
namespace opendaw::bcdacceptance
{
using namespace bridge;using namespace bridge::cluster;using namespace control;using namespace model;
inline bool run(const std::filesystem::path& planFile)
{
    std::filesystem::path output;
    const auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
    const auto write=[&](const std::string& name,const Json& value){std::ofstream file(output/name);file<<encode(value);require(bool(file),"Write private BCD LAN evidence");};
    try
    {
        require(std::filesystem::file_size(planFile)<262144,"Bounded explicit LAN plan");std::ifstream input(planFile);const std::string bytes((std::istreambuf_iterator<char>(input)),{});Json plan;require(juce::JSON::parse(juce::String::fromUTF8(bytes.c_str()),plan).wasOk(),"Read LAN plan");
        output=std::filesystem::u8path(plan["output"].toString().toStdString());const auto profile=std::filesystem::u8path(plan["profile"].toString().toStdString());require(output.is_absolute() && profile.is_absolute(),"Absolute disposable LAN directories");std::filesystem::create_directories(output);std::filesystem::create_directories(profile);
        auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio);Bridge bridge(commands,profile/"cluster-node-id");
        struct Shutdown {Bridge& bridge;~Shutdown(){bridge.shutdown();}} shutdown{bridge};
        const bool master=plan["role"].toString()=="master";auto settings=bridge.clusterHostSettings();settings.role=master?HostRole::master:HostRole::worker;require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Disposable explicit host role");auto& service=bridge.clusterService();auto& sync=bridge.clusterMasterSync();
        const auto pump=[&]{juce::MessageManager::getInstance()->runDispatchLoopUntil(2);bridge.pump();std::this_thread::sleep_for(std::chrono::milliseconds(3));};
        const auto wait=[&](auto done,const char* why,int seconds=60){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);do{pump();if(done())return;}while(std::chrono::steady_clock::now()<end);write("failure-network.json",bridge.clusterStatus());write("failure-sync.json",sync.status());throw std::runtime_error(why);};
        wait([&]{return bool(service.status()["initialized"]);},"Initialize independent disposable identity");
        if(plan["command"].toString()=="prepare")
        {auto interfaces=array();for(const auto& i:lanInterfaces())interfaces.append(object({{"name",i.name},{"address",i.address},{"prefix",int(i.prefix)}}));write("public.json",object({{"card",service.pairingCard()},{"interfaces",interfaces}}));return true;}
        require(plan["command"].toString()=="run" && plan["authorized"].isBool() && bool(plan["authorized"]),"Physical test requires an explicitly authorized private plan");require(service.pairingCard()["sha256"].toString()==plan["expectedFingerprint"].toString(),"Independently prepared fingerprint");Configuration config;require(parseConfiguration(plan["configuration"],config),"Parse physical configuration");require(config.enabled && config.lanReviewed,"Reviewed physical LAN only");require(service.configure(config),"Configure private test endpoint");wait([&]{return !bool(service.status()["configurationPending"]);},"Private configuration applied");require(service.status()["configurationError"].toString().isEmpty(),"Physical interface and routes validated");
        const auto execute=[&](const Command& command){const auto result=commands.execute(command);require(result.ok(),errorMessage(result.error));return result.id;};
        const auto track=[&](ObjectId id){const auto p=commands.clusterProject();for(const auto& t:p->tracks)if(t.id==id)return t;throw std::runtime_error("Shared LAN track missing");};
        const auto find=[&](ObjectId host,const std::string& name){for(const auto& t:commands.clusterProject()->tracks)if(t.clusterHostId==host && t.name==name)return t.id;return ObjectId{};};
        const auto online=[&](const juce::String& peer){const auto nodes=bridge.clusterStatus()["nodes"];if(nodes.isArray())for(const auto& n:*nodes.getArray())if(n["nodeId"].toString()==peer)return bool(n["online"]);return false;};
        if(!master)
        {
            const auto instrument=plan["instrument"].toString(),effect=plan["effect"].toString();require(instrument.isNotEmpty() && effect.isNotEmpty(),"Exact native QA fixtures required");
            auto nativeHost=std::make_shared<plugins::Vst3Host>(profile/"native",std::filesystem::u8path(plan["scanner"].toString().toStdString()));nativeHost->connect(&commands);commands.setPluginController(nativeHost.get());audio->setPluginFactory(nativeHost);
            struct Close {CommandService& commands;engine::AudioEngine& audio;MasterSync& sync;std::shared_ptr<plugins::Vst3Host> host;~Close(){const auto p=commands.clusterProject();for(const auto& t:p->tracks)if(t.clusterMaster.worker && !t.clusterMaster.id.empty())sync.detach(t.id);commands.setPluginController(nullptr);host->closeEditors();host->connect(nullptr);audio.shutdown();host->drainDisposals();}} close{commands,*audio,sync,nativeHost};
            const auto generation=nativeHost->generation();execute(PluginAction{PluginActionKind::rescan,0,{instrument.toStdString(),effect.toStdString()}});wait([&]{return nativeHost->generation()!=generation && commands.pluginScanStatus().find("Scan beendet")!=std::string::npos;},"Scan exact native LAN fixtures");
            const auto entry=[&](const juce::String& path){for(const auto& e:nativeHost->catalog()){std::error_code ec;if(e.status=="OK" && std::filesystem::equivalent(std::filesystem::u8path(e.description.path),std::filesystem::u8path(path.toStdString()),ec) && !ec)return e;}throw std::runtime_error("Exact LAN plugin not scanned");};const auto synth=entry(instrument),fx=entry(effect);
            ObjectId bus{},lane{},clip{};int stage{};bool offlineEdit{};const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(240);auto nextEvidence=std::chrono::steady_clock::now();
            while(std::chrono::steady_clock::now()<end && !std::filesystem::exists(output/"stop.json"))
            {
                pump();if(!stage && sync.status()["offers"].size())
                {
                    require(commands.snapshot().trackCount==0,"Offer never writes before local QA acceptance");require(sync.accept(sync.status()["offers"][0]["id"].toString()).isEmpty(),"Explicit private worker acceptance");bus=commands.tracks().items[0].id;
                    wait([&]{return sync.channelState(bus)=="synchronized";},"Initial canonical checkpoint confirms the private worker binding");
                    require(int(sync.status()["conflicts"])==0,"Initial confirmation introduces no fixture conflict");
                    const auto group=execute(AddTrack{TrackKind::submix,"Worker group"});lane=execute(AddTrack{TrackKind::midi,"Worker preparing"});execute(MixerTransaction{{SetSubmixParent{group,bus},SetSubmixParent{lane,group}}});clip=execute(AddMidiClip{lane,{},7680,"Native shared MIDI"});execute(CreateNotes{clip,{{69,0,3840,100,1}}});execute(PluginTransaction{{LoadPlugin{lane,0,true,synth.description,synth.classId},LoadPlugin{lane,0,false,fx.description,fx.classId}}});execute(RenameTrack{lane,"Worker ready"});stage=1;
                }
                if(bus)
                {
                    const auto state=track(bus);
                    if(state.colour==0xff123456)execute(MixerTransaction{{SetChannelColour{bus,0xff456789}}});
                    for(unsigned laneIndex=0;laneIndex<3;++laneIndex)for(const auto& point:state.automation[laneIndex].points)if(point.tick==40000)
                        execute(MixerTransaction{{EditAutomationPoint{bus,AutomationTarget(laneIndex),point.id,40001,laneIndex==0?.7:laneIndex==1?.25:1.}}});
                    const auto project=commands.clusterProject();for(const auto& candidate:project->tracks)if(model::trackDescendsFrom(*project,candidate.id,bus) && candidate.name.starts_with("Master create QA "))execute(RenameTrack{candidate.id,"Worker confirmed "+candidate.name});
                }
                if(stage==1 && track(lane).name=="Master edited" && track(lane).clips[0].notes[0].pitch==72 && track(lane).submixId==bus)
                {auto note=track(lane).clips[0].notes[0];note.pitch=64;note.velocity=60;execute(UpdateNotes{clip,{note}});execute(RenameTrack{lane,"Worker edited"});stage=2;}
                if(stage>=2)
                {
                    const auto p=commands.clusterProject();for(const auto& t:p->tracks)if(t.kind==TrackKind::audio && trackDescendsFrom(*p,t.id,bus) && t.name=="Master audio" && !t.audioClips.empty())
                    {execute(TrimAudioClip{t.audioClips[0].id,{},1200,2400});execute(RenameTrack{t.id,"Audio worker done"});stage=3;}
                    const auto deletionSnapshot=commands.clusterProject();for(const auto& t:deletionSnapshot->tracks)if(t.name=="Worker delete audio")execute(DeleteTrack{t.id});
                    if(!offlineEdit && bool(plan["offlineEditOnReconnect"]) && !online(config.peers[0].id)){auto note=track(lane).clips[0].notes[0];note.velocity=55;execute(UpdateNotes{clip,{note}});offlineEdit=true;}
                }
                if(std::chrono::steady_clock::now()>=nextEvidence){nextEvidence=std::chrono::steady_clock::now()+std::chrono::seconds(1);write("worker-progress.json",object({{"stage",stage},{"offlineEdit",offlineEdit},{"plugins",int(commands.pluginSlots().items.size())},{"sync",sync.status()},{"network",bridge.clusterStatus()}}));}
            }
            execute(SaveProject{output/"worker.opendaw"});write("worker-result.json",object({{"passed",stage==3},{"offlineEdit",offlineEdit},{"plugins",int(commands.pluginSlots().items.size())},{"sync",sync.status()},{"manualUiAcceptance",false},{"humanListening",false}}));require(stage==3,"Worker completed B and C LAN operations");return true;
        }
        require(config.peers.size()==2,"Exactly two independent physical workers");wait([&]{return online(config.peers[0].id) && online(config.peers[1].id);},"Both physical workers authenticated");std::vector<ObjectId> hosts,lanes;
        for(const auto& peer:config.peers){const auto host=execute(AddTrack{TrackKind::clusterHost,"LAN "+peer.name.toStdString()});hosts.push_back(host);ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=peer.id.toStdString();execute(ConfigureClusterTrack{host,assignment,{}});require(sync.offer(host).isEmpty(),"Offer physical BCD channel");}
        for(auto host:hosts)
        {
            wait([&]{return find(host,"Worker ready")!=0;},"Worker creates native MIDI hierarchy bidirectionally");const auto lane=find(host,"Worker ready");lanes.push_back(lane);require(track(lane).submixId!=0,"Nested worker hierarchy retained");execute(MixerTransaction{{SetSubmixParent{lane,0}}});auto note=track(lane).clips[0].notes[0];note.pitch=72;execute(UpdateNotes{track(lane).clips[0].id,{note}});execute(RenameTrack{lane,"Master edited"});wait([&]{return track(lane).name=="Worker edited" && track(lane).clips[0].notes[0].pitch==64 && track(lane).clips[0].notes[0].velocity==60;},"Worker piano-roll edits return after master rename, routing and pitch edits");
            const auto group=find(host,"Worker group");require(group!=0,"Worker submix UUID mapped once");execute(DeleteTrack{group});const auto wave=output/("audio-"+std::to_string(host)+".wav");fixtures::wave(wave,48000,1,std::vector<float>(4800,.125f));const auto source=execute(AddTrack{TrackKind::audio,"Master audio"});execute(ConfigureClusterTrack{source,{},host});AudioClip audioClip;audioClip.name="LAN source";audioClip.sourcePath=fixtures::utf8(wave);audioClip.sourceFrames=4800;audioClip.sourceSampleRate=48000;audioClip.sourceChannels=1;audioClip.lengthTicks=192;execute(AttachAudioClip{source,audioClip});wait([&]{const auto t=track(source);return t.name=="Audio worker done" && t.audioClips[0].sourceOffsetFrames==1200 && t.audioClips[0].sourceLengthFrames==2400;},"Physical audio transfer and worker trim retain exact source frames");execute(RenameTrack{source,"Worker delete audio"});wait([&]{for(const auto& t:commands.clusterProject()->tracks)if(t.id==source)return false;return true;},"Worker deletion reaches master once");
        }
        const auto secondNodes=bridge.clusterStatus()["nodes"];juce::String secondSession;for(const auto& n:*secondNodes.getArray())if(n["nodeId"].toString()==config.peers[1].id)secondSession=n["sessionId"].toString();auto disconnected=service.configuration();disconnected.peers[0].enabled=false;require(service.configure(disconnected),"Suspend first private peer without changing second");wait([&]{return !online(config.peers[0].id);},"First peer disconnected");auto note=track(lanes[0]).clips[0].notes[0];note.pitch=67;execute(UpdateNotes{track(lanes[0]).clips[0].id,{note}});const auto resumeAt=std::chrono::steady_clock::now()+std::chrono::seconds(2);wait([&]{return std::chrono::steady_clock::now()>=resumeAt;},"Allow worker to record offline edit");auto resumed=service.configuration();resumed.peers[0].enabled=true;require(service.configure(resumed),"Reconnect first peer");wait([&]{const auto n=track(lanes[0]).clips[0].notes[0];return online(config.peers[0].id) && n.pitch==67 && n.velocity==55;},"Independent offline note properties converge on reconnect");const auto resumedNodes=bridge.clusterStatus()["nodes"];for(const auto& n:*resumedNodes.getArray())if(n["nodeId"].toString()==config.peers[1].id)require(n["sessionId"].toString()==secondSession,"Unrelated physical worker retains exact TLS session");
        for(auto host:hosts)
        {
            for(auto kind:{TrackKind::audio,TrackKind::midi,TrackKind::submix})
            {
                const auto id=execute(AddTrack{kind,"Master create QA "+std::to_string(int(kind)),host});
                wait([&]{return track(id).name.starts_with("Worker confirmed ");},"Normal master parent creation is acknowledged by physical worker");
                execute(DeleteTrack{id});wait([&]{return sync.channelState(host)=="synchronized";},"Physical worker confirms master deletion");
            }
            execute(MixerTransaction{{SetChannelColour{host,0xff123456}}});
            wait([&]{return track(host).colour==0xff456789;},"Physical worker changes shared group colour back to master");
            for(auto mode:{ClusterPlaybackMode::disabled,ClusterPlaybackMode::live,ClusterPlaybackMode::render})
            {
                require(sync.setPlayback(host,mode).isEmpty(),"Mode preserves confirmed automation binding");
                MixerTransaction points;for(unsigned laneIndex=0;laneIndex<3;++laneIndex)points.edits.push_back(AddAutomationPoint{host,AutomationTarget(laneIndex),40000,laneIndex==1?-.5:laneIndex==2?0:.5});execute(points);
                wait([&]{const auto state=track(host);for(unsigned laneIndex=0;laneIndex<3;++laneIndex)if(state.automation[laneIndex].points.size()!=1 || state.automation[laneIndex].points[0].tick!=40001)return false;return true;},"Physical Volume/Pan/Mute edits converge in Off/Live/Render");
                MixerTransaction remove;const auto state=track(host);for(unsigned laneIndex=0;laneIndex<3;++laneIndex)remove.edits.push_back(DeleteAutomationPoint{host,AutomationTarget(laneIndex),state.automation[laneIndex].points[0].id});execute(remove);
                wait([&]{return sync.channelState(host)=="synchronized";},"Physical automation deletion is confirmed");
            }
            execute(SetTrackMixerParameter{host,MixerParameter::volume,.5});require(sync.setPlayback(host,ClusterPlaybackMode::render).isEmpty(),"Enable shared render mode");require(sync.render(host).isEmpty(),"Render native worker MIDI");wait([&]{return track(host).clusterPlayback.rendered.has_value();},"Native worker audio transfers and validates",90);const auto pcm=engine::readWaveFile(std::filesystem::u8path(track(host).clusterPlayback.rendered->path));require(pcm.audio && pcm.audio->frames>=192000,"Transferred native render geometry");double energy{};for(float value:pcm.audio->samples)energy+=double(value)*value;require(energy>1e-4,"Physical native VSTi/effect render produces audio");
        }
        require(commands.pluginSlots().items.empty(),"No VST instances on master");for(auto lane:lanes){auto n=track(lane).clips[0].notes[0];n.lengthTicks=57600;execute(ResizeMidiClip{track(lane).clips[0].id,61440});execute(UpdateNotes{track(lane).clips[0].id,{n}});}for(auto host:hosts){require(track(host).clusterPlayback.rendered->stale,"MIDI edits retain and mark native cache stale");require(sync.setPlayback(host,ClusterPlaybackMode::live).isEmpty(),"Enable physical live native processing");}
        require(audio->prepare(48000) && audio->waitForGraph(commands.snapshot().revision),"Physical live master graph");execute(Play{});std::atomic<unsigned> audible{};std::atomic<bool> invalid{};std::atomic<double> lastEnergy{};
        std::jthread callback([&](std::stop_token stop){auto deadline=std::chrono::steady_clock::now();std::array<float,512> l{},r{};unsigned blocks{};while(!stop.stop_requested()){audio->render(l.data(),r.data(),512);double energy{};for(auto x:l){if(!std::isfinite(x))invalid=true;energy+=double(x)*x;}lastEnergy=energy;if(energy>1e-8)++audible;++blocks;deadline+=std::chrono::nanoseconds(10666667);std::this_thread::sleep_until(deadline);}});
        wait([&]{return audible>100 && lastEnergy>1e-8;},"Both native worker streams play through physical LAN at actual callback cadence",30);for(unsigned iteration=0;iteration<4;++iteration)for(auto mode:{ClusterPlaybackMode::render,ClusterPlaybackMode::disabled,ClusterPlaybackMode::live})
        {
            for(auto host:hosts)require(sync.setPlayback(host,mode).isEmpty(),"Repeated physical mode switch");
            wait([&]{for(auto host:hosts)if(sync.channelState(host)!="synchronized")return false;return true;},"Both physical workers confirm repeated mode switch");
            if(mode==ClusterPlaybackMode::live){const auto previous=audible.load();wait([&]{return audible>previous+10 && lastEnergy>1e-8;},"Native audio resumes after physical Render/Off/Live cycle");}
        }
        const auto before=audio->clusterStream().stats();require(service.reconnect(config.peers[0].id),"Reconnect during physical live playback");const auto observedAt=std::chrono::steady_clock::now()+std::chrono::seconds(4);wait([&]{return online(config.peers[0].id) && std::chrono::steady_clock::now()>=observedAt && lastEnergy>1e-8;},"Live playback recovers after physical session reconnect",30);callback.request_stop();callback.join();require(!invalid,"Physical live output remains finite");execute(Stop{});execute(SaveProject{output/"master.opendaw"});const auto after=audio->clusterStream().stats();write("result.json",object({{"passed",true},{"physicalHosts",3},{"nativeWorkerVst",true},{"nativeRender",true},{"liveAudio",true},{"actualCallbackCadence",true},{"audioDeviceOpened",false},{"humanListening",false},{"manualUiAcceptance",false},{"trackHierarchyAndRouting",true},{"bidirectionalMidiAndAudio",true},{"offlineIndependentNoteMerge",true},{"unrelatedSessionPreserved",true},{"liveReconnect",true},{"audibleBlocks",int(audible.load())},{"underrunsBeforeReconnect",id(before.underruns)},{"underrunsAfterReconnect",id(after.underruns)},{"sync",sync.status()},{"network",bridge.clusterStatus()}}));audio->shutdown();return true;
    }
    catch(const std::exception& e){if(!output.empty() && std::filesystem::is_directory(output))write("failure.json",object({{"passed",false},{"error",juce::String(e.what())}}));std::cerr<<e.what()<<'\n';return false;}
}
}
