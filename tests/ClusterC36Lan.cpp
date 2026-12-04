// Disposable physical-host acceptance endpoint. No GUI/user-profile automation.
#include <opendaw/bridge/Bridge.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/model/Diagnostics.h>
#include "../src/bridge/ClusterProjectStore.h"
#include "SoundFontFixtures.h"
#include "WaveFixtures.h"
#include "ClusterCheckpointPlugin.h"
#include <fstream>
#include <iostream>
#include <thread>
#include <atomic>
#include <cstdlib>
#include <algorithm>

using namespace opendaw;using namespace bridge;using namespace bridge::cluster;using namespace control;
namespace
{
void require(bool b,const char* error){if(!b)throw std::runtime_error(error);}
Json readQa(const std::filesystem::path& path)
{
    require(std::filesystem::file_size(path)<262144,"Bounded QA plan/control required");
    std::ifstream file(path);std::string text((std::istreambuf_iterator<char>(file)),{});Json result;
    require(juce::JSON::parse(juce::String::fromUTF8(text.c_str()),result).wasOk(),"QA JSON invalid");return result;
}
void writeQa(const std::filesystem::path& path,const Json& value)
{
    const auto temp=path.parent_path()/(path.filename().string()+".tmp");
    {std::ofstream file(temp,std::ios::binary);file<<juce::JSON::toString(value,true,17);require(bool(file),"QA report write failed");}
    std::error_code ec;
    for(unsigned attempt=0;attempt<100;++attempt)
    {
        ec.clear();std::filesystem::rename(temp,path,ec);if(!ec)return;
        std::filesystem::remove(path,ec);ec.clear();std::filesystem::rename(temp,path,ec);if(!ec)return;
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    require(!ec,"QA report publication failed");
}
model::ObjectId run(CommandService& commands,const Command& command)
{const auto result=commands.execute(command);if(!result.ok())throw std::runtime_error(errorMessage(result.error));return result.id;}
Json summary(CommandService& commands)
{
    const auto project=commands.clusterProject();auto tracks=array();std::size_t notes{},clips{},audioClips{};
    for(const auto& track:project->tracks)
    {
        auto midi=array(),audio=array(),curves=array();
        for(const auto& clip:track.clips)
        {
            auto rows=array();for(const auto& note:clip.notes){auto row=array();for(const auto n:{std::int64_t(note.id),std::int64_t(note.pitch),note.startTick,note.lengthTicks,std::int64_t(note.velocity),std::int64_t(note.channel)})row.append(id(std::uint64_t(n)));rows.append(row);++notes;}
            auto events=array();for(const auto& event:clip.events){const std::string payload(event.payload.begin(),event.payload.end());events.append(object({{"id",id(event.id)},{"kind",int(event.kind)},{"tick",id(std::uint64_t(event.tick))},{"channel",event.channel},{"number",event.number},{"value",event.value},{"payloadHash",checkpointHash(payload,{})}}));}
            midi.append(object({{"id",id(clip.id)},{"name",juce::String(clip.name)},{"length",id(std::uint64_t(clip.lengthTicks))},{"notes",rows},{"events",events}}));++clips;
        }
        for(const auto& clip:track.audioClips){audio.append(object({{"id",id(clip.id)},{"frames",id(clip.sourceFrames)},{"rate",int(clip.sourceSampleRate)},{"gain",clip.gain},{"hash",juce::String(clip.mediaHash)},{"path",juce::String(clip.sourcePath)}}));++audioClips;}
        for(const auto& curve:track.automation){auto points=array();for(const auto& p:curve.points)points.append(object({{"id",id(p.id)},{"tick",id(std::uint64_t(p.tick))},{"value",p.value}}));curves.append(object({{"enabled",curve.enabled},{"points",points}}));}
        tracks.append(object({{"id",id(track.id)},{"name",juce::String(track.name)},{"kind",int(track.kind)},{"parent",id(track.submixId)},{"host",id(track.clusterHostId)},{"instrument",int(track.instrument.kind)},{"soundFontId",id(track.instrument.soundFontId)},{"bank",track.instrument.bank},{"program",track.instrument.program},{"automationMode",int(track.automationMode)},{"link",juce::String(track.clusterMaster.id)},{"workerNode",juce::String(track.clusterMaster.workerNode)},{"mode",int(track.clusterPlayback.mode)},{"volume",track.mixer.volume},{"pan",track.mixer.pan},{"mute",track.mixer.mute},{"clips",midi},{"audio",audio},{"automation",curves}}));
    }
    auto plugins=array();for(const auto& plugin:project->plugins){const std::string bytes(plugin.state.begin(),plugin.state.end());plugins.append(object({{"id",id(plugin.id)},{"classId",juce::String(plugin.classId)},{"stateHash",checkpointHash(bytes,{})}}));}
    auto fonts=array();for(const auto& font:project->soundFonts)fonts.append(object({{"id",id(font.id)},{"name",juce::String(font.name)},{"path",juce::String(font.path)}}));
    auto data=object({{"tracks",tracks},{"soundFonts",fonts},{"plugins",plugins},{"tempo",project->tempoBpm},{"meterN",project->timeSignature.numerator},{"meterD",project->timeSignature.denominator},{"markers",int(project->markers.size())},{"loopIn",id(std::uint64_t(project->songRegion.in))},{"loopOut",id(std::uint64_t(project->songRegion.out))},{"loop",project->songRegion.loop}});
    const auto digest=checkpointHash(juce::JSON::toString(data,true,17).toStdString(),{});
    return object({{"digest",digest},{"content",data},{"tracks",int(project->tracks.size())},{"clips",int(clips)},{"audioClips",int(audioClips)},{"notes",int(notes)},{"dirty",commands.snapshot().dirty},{"revision",id(commands.snapshot().revision)},{"playing",commands.snapshot().playing},{"blocker",juce::String(commands.projectSwitchBlocker())}});
}
}
int main(int argc,char** argv)
{
    std::filesystem::path output;
    try
    {
        require(argc==3,"prepare/run and explicit isolated plan required");const auto plan=readQa(std::filesystem::u8path(argv[2]));
        output=std::filesystem::u8path(plan["output"].toString().toStdString());const auto profile=std::filesystem::u8path(plan["profile"].toString().toStdString());
        require(output.is_absolute() && profile.is_absolute() && output!=profile && juce::String(output.string()).toLowerCase().contains("c3-6"),"Explicit C3.6 QA directories required");
        std::filesystem::create_directories(output);std::filesystem::create_directories(profile);diagnostics::configure(output/"diagnostics");
        auto audio=std::make_unique<engine::AudioEngine>();audio->setPluginFactory(std::make_shared<opendaw::tests::CheckpointFactory>());CommandService commands(*audio);Bridge bridge(commands,profile/"cluster-node-id");
        const bool master=plan["role"].toString()=="master";const auto name=plan["name"].toString();auto settings=bridge.clusterHostSettings();settings.role=master?HostRole::master:HostRole::worker;
        require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Disposable QA role configuration");auto& service=bridge.clusterService();auto& sync=bridge.clusterMasterSync();
        const auto initialized=std::chrono::steady_clock::now()+std::chrono::seconds(30);while(!bool(service.status()["initialized"]) && std::chrono::steady_clock::now()<initialized){bridge.pump();std::this_thread::sleep_for(std::chrono::milliseconds(3));}
        require(bool(service.status()["initialized"]),"Private QA TLS identity initialization");
        if(std::string(argv[1])=="prepare")
        {auto interfaces=array();for(const auto& i:lanInterfaces())interfaces.append(object({{"name",i.name},{"address",i.address},{"prefix",int(i.prefix)}}));writeQa(output/"public.json",object({{"card",service.pairingCard()},{"interfaces",interfaces},{"identity",bridge.localNodeId()}}));bridge.shutdown();return 0;}
        require(std::string(argv[1])=="run" && bool(plan["authorized"]),"Explicitly authorized QA run required");
        require(service.pairingCard()["sha256"].toString()==plan["expectedFingerprint"].toString(),"Independently checked QA certificate pin");
        Configuration config;require(parseConfiguration(plan["configuration"],config) && config.enabled && config.lanReviewed,"Reviewed private-LAN QA configuration");require(service.configure(config),"QA network configuration accepted");
        require(audio->prepare(48000),"Software audio engine at 48 kHz");
        std::atomic<std::uint64_t> callbacks{},misses{};std::atomic<double> peak{},maxUs{};
        std::jthread callback([&](std::stop_token stop)
        {
            std::array<float,256> l{},r{};auto next=std::chrono::steady_clock::now();
            while(!stop.stop_requested())
            {
                const auto start=engine::AudioEngine::transportMicroseconds();audio->render(l.data(),r.data(),256);double value{};
                for(unsigned n=0;n<256;++n)value=std::max({value,std::abs(double(l[n])),std::abs(double(r[n]))});peak.store(value);
                const auto elapsed=double(engine::AudioEngine::transportMicroseconds()-start);maxUs.store(std::max(maxUs.load(),elapsed));if(elapsed>256000000./48000)++misses;++callbacks;
                next+=std::chrono::nanoseconds(std::int64_t(256000000000./48000));std::this_thread::sleep_until(next);
            }
        });
        bool stop{},crashOnCommit{},disconnectOnPrepare{},networkEnabled=true;std::uint64_t sequence{};Json response=object({});double lastReport{};
        if(std::filesystem::exists(output/"handled-sequence.json")){const auto saved=readQa(output/"handled-sequence.json");require(unsignedId(saved["sequence"],sequence),"Saved QA command sequence");}
        const auto state=[&]
        {
            auto meters=array();const auto page=commands.mixerChannels();if(page.result.ok())for(const auto& m:page.items)meters.append(object({{"track",id(m.id)},{"peakL",m.meter.peak[0]},{"peakR",m.meter.peak[1]},{"rmsL",m.meter.rms[0]},{"rmsR",m.meter.rms[1]}}));
            const auto stream=audio->clusterStream().stats();return object({{"host",name},{"node",bridge.localNodeId()},{"sequence",id(sequence)},{"response",response},{"model",summary(commands)},{"sync",sync.status()},{"network",bridge.clusterStatus()},{"meters",meters},{"peak",peak.load()},{"callbacks",id(callbacks.load())},{"callbackDeadlineMisses",id(misses.load())},{"maxCallbackUs",maxUs.load()},{"pcmReceived",id(stream.received)},{"pcmLate",id(stream.late)},{"underruns",id(stream.underruns)},{"epoch",id(stream.epoch)},{"physicalAudioDevice",false},{"softwareSampleRate",48000}});
        };
        const auto filename=[&](const Json& request)
        {const auto text=request["filename"].toString().toStdString();const auto leaf=std::filesystem::u8path(text);require(!text.empty() && !leaf.is_absolute() && leaf==leaf.filename() && text!="." && text!="..","QA filename must stay under output");return output/leaf;};
        const auto end=std::chrono::steady_clock::now()+std::chrono::minutes(40);
        while(!stop && std::chrono::steady_clock::now()<end)
        {
            bridge.pump();commands.pollImports();commands.pollAutomationWrites();
            auto status=sync.status();const auto life=status["projectLifecycle"];
            if(!commands.projectLifecycleLocked() && bool(plan["acceptQaBindings"]) && status["offers"].size())
            {const auto offer=status["offers"][0];require(offer["peer"].toString()==config.peers[0].id,"Only planned master may offer binding");const auto error=sync.accept(offer["id"].toString(),0,offer["generation"].toString());if(error.isNotEmpty() && error!="unavailable")throw std::runtime_error(error.toStdString());}
            if(crashOnCommit && life["state"].toString()=="Committing")
            {writeQa(output/"commit-crash.json",state());std::cout<<"C36_QA_CRASH_ON_COMMIT\n"<<std::flush;std::_Exit(75);}
            if(disconnectOnPrepare && life["state"].toString()=="Prepared")
            {auto disabled=config;disabled.enabled=false;require(service.configure(disabled),"Inject owned QA connection loss");networkEnabled=false;disconnectOnPrepare=false;writeQa(output/"prepare-disconnect.json",state());}
            const auto control=output/"control.json";
            if(std::filesystem::exists(control))
            {
                Json request;try{request=readQa(control);}catch(...){request=Json{};}
                std::uint64_t next{};if(unsignedId(request["sequence"],next) && next>sequence)
                {
                    sequence=next;writeQa(output/"handled-sequence.json",object({{"sequence",id(sequence)}}));juce::String error;auto data=object({});const auto action=request["action"].toString();
                    try
                    {
                        if(action=="hosts")
                        {
                            require(master,"Only QA master creates host lanes");auto rows=array();for(const auto& peer:config.peers)
                            {
                                model::ObjectId host{};for(const auto& t:commands.clusterProject()->tracks)if(t.kind==model::TrackKind::clusterHost && t.cluster.nodeId==peer.id.toStdString())host=t.id;
                                if(!host){host=run(commands,AddTrack{model::TrackKind::clusterHost,"C36 host "+peer.name.toStdString()});model::ClusterAssignment assignment;assignment.mode=model::ClusterExecution::worker;assignment.nodeId=peer.id.toStdString();run(commands,ConfigureClusterTrack{host,assignment,{}});}
                                if(sync.channelState(host)=="inactive")error=sync.offer(host);rows.append(id(host));
                            }data=object({{"hosts",rows}});
                        }
                        else if(action=="seed")
                        {
                            require(!master && status["channels"].size()==1 && !commands.projectLifecycleLocked(),"One confirmed worker bus required");std::uint64_t bus{};require(unsignedId(status["channels"][0]["localTrack"],bus),"Worker bus identity");
                            const auto midi=run(commands,AddTrack{model::TrackKind::midi,"C36 MIDI "+name.toStdString(),bus});const auto clip=run(commands,AddMidiClip{midi,{},768000,"C36 sustained instrument"});run(commands,CreateNotes{clip,{{24,0,120,50,1},{name=="linux"?60:67,0,768000,85,1}}});
                            run(commands,CreateMidiEvents{clip,{{model::MidiEventKind::cc,0,1,11,100,0,{}}}});
                            run(commands,MixerTransaction{{AddAutomationPoint{midi,model::AutomationTarget::volume,0,.75},AddAutomationPoint{midi,model::AutomationTarget::volume,1920,.75}}});
                            run(commands,MixerTransaction{{SetAutomationMode{midi,model::AutomationMode::read},SetAutomationMode{bus,model::AutomationMode::off}}});
                            auto font=std::filesystem::u8path(plan["soundFont"].toString().toStdString());if(bool(plan["generateFont"])){font=output/"qa-soundfont.sf2";if(!std::filesystem::exists(font))sfFixtures::write(font,sfFixtures::font(false,{}));}
                            if(!font.empty()){const auto fontId=run(commands,SessionTransaction{{LoadSoundFont{font,"C36 QA instrument"}}});run(commands,SessionTransaction{{AssignInstrument{midi,{model::InstrumentKind::soundFont,fontId,int(plan["bank"]),int(plan["program"])}}}});}
                            const auto wave=output/("qa-audio-"+juce::Uuid().toString().substring(0,8).toStdString()+".wav");fixtures::wave(wave,48000,1,std::vector<float>(4800,.015f));const auto audioTrack=run(commands,AddTrack{model::TrackKind::audio,"C36 audio "+name.toStdString(),bus});model::AudioClip c;c.name="C36 audio fixture";c.position={};c.lengthTicks=192;c.sourceSampleRate=48000;c.sourceChannels=1;c.sourceFrames=4800;c.sourcePath=fixtures::utf8(wave);run(commands,AttachAudioClip{audioTrack,c});
                            data=object({{"midi",id(midi)},{"audio",id(audioTrack)},{"clip",id(clip)}});
                        }
                        else if(action=="checkpointPlugin")
                        {
                            require(!master && !commands.projectLifecycleLocked(),"Owned worker checkpoint fixture only");model::ObjectId audioTrack{};for(const auto& track:commands.clusterProject()->tracks)if(track.kind==model::TrackKind::audio){audioTrack=track.id;break;}require(audioTrack!=0,"Seeded audio track required");
                            model::PluginDescription effect{"c36-checkpoint-effect","C36 checkpoint effect","OpenDAW QA",fixtures::utf8(output/"owned-disabled-metadata.vst3"),"Fx",1,false,2,2};
                            const auto slot=run(commands,PluginTransaction{{LoadPlugin{audioTrack,0,false,effect,"0123456789ABCDEF0123456789ABCDEF"}}});
                            run(commands,PluginTransaction{{EnablePlugin{slot,false},SetPluginState{slot,{0,1,127,128,255,0,42}},SetPluginParameter{slot,"gain","Gain",.375},SetPluginCurve{slot,"gain",true,true,{{0,0,.25},{0,960,.75}}}}});data=object({{"checkpointPlugin",id(slot)}});
                        }
                        else if(action=="mode")
                        {for(const auto& row:*status["channels"].getArray()){std::uint64_t track{};require(unsignedId(row["localTrack"],track),"Mode track");const auto result=sync.setPlayback(track,static_cast<model::ClusterPlaybackMode>(int(request["mode"])));if(result.isNotEmpty())error=result;}}
                        else if(action=="play")run(commands,Play{});
                        else if(action=="stop")run(commands,Stop{});
                        else if(action=="seek")run(commands,Seek{model::Tick(int(request["tick"]))});
                        else if(action=="new")error=sync.newSong();
                        else if(action=="decide")error=sync.decideNewSong(life["operation"].toString(),int(request["choice"]));
                        else if(action=="save")error=sync.saveClusterProject(master?filename(request):std::filesystem::path{},bool(request["saveAs"]));
                        else if(action=="savePath")error=sync.setClusterSavePath(life["operation"].toString(),filename(request));
                        else if(action=="open")error=sync.openClusterProject(master?filename(request):std::filesystem::path{});
                        else if(action=="openPath")error=sync.setClusterOpenPath(life["openOperation"].toString(),filename(request));
                        else if(action=="close")error=sync.closeClusterProject();
                        else if(action=="reconnect")require(service.reconnect(config.peers[0].id),"Owned QA reconnect requested");
                        else if(action=="networkOn"){require(service.configure(config),"Restore owned QA configuration");networkEnabled=true;}
                        else if(action=="armPrepareDisconnect")disconnectOnPrepare=true;
                        else if(action=="armCommitCrash")crashOnCommit=true;
                        else if(action=="snapshot")writeQa(output/("checkpoint-"+std::to_string(sequence)+".json"),state());
                        else if(action=="finish")stop=true;
                        else throw std::runtime_error("Unknown QA action");
                    }
                    catch(const std::exception& e){error=juce::String::fromUTF8(e.what());}
                    response=object({{"action",action},{"ok",error.isEmpty()},{"error",error},{"data",data},{"networkEnabled",networkEnabled}});writeQa(output/"response.json",object({{"sequence",id(sequence)},{"response",response}}));
                }
            }
            const auto now=juce::Time::getMillisecondCounterHiRes();if(now-lastReport>100){writeQa(output/"status.json",state());lastReport=now;}
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        writeQa(output/"final.json",state());callback.request_stop();callback.join();bridge.shutdown();diagnostics::shutdown();require(stop,"QA controller deadline exceeded");std::cout<<"C36_QA_ENDPOINT_PASS\n";return 0;
    }
    catch(const std::exception& e){if(!output.empty())writeQa(output/"failure.json",object({{"error",juce::String::fromUTF8(e.what())}}));std::cerr<<e.what()<<'\n';return 1;}
}
