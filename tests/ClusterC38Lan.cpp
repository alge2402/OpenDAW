// Disposable physical-host acceptance endpoint, using real native plugins.
#include <opendaw/bridge/Bridge.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/model/Diagnostics.h>
#include "../src/bridge/ClusterProjectStore.h"
#include "SoundFontFixtures.h"
#include "Hotfix1UITests.h"
#include "AutomationLayoutTests.h"
#include "WaveFixtures.h"
#include "ClusterPhaseK.h"
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/devices/JuceAudioService.h>
#include "../src/ui/RemoteEditorView.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/SignalDiagnosisPanel.h>
#include <fstream>
#include <iostream>
#include <thread>
#include <atomic>
#include <cstdlib>
#include <algorithm>
#include <ctime>
#include <map>
#if JUCE_WINDOWS
#include <windows.h>
#else
#include <sys/resource.h>
#endif

using namespace opendaw;using namespace bridge;using namespace bridge::cluster;using namespace control;
namespace opendaw::ui
{
struct ClusterC38LanAccess
{
    static bridge::Bridge& bridge(MainComponent& c){return c.aiBridge_;}
    static void externalDecisions(MainComponent& c){c.externalLifecycleDecisionsForTest_=true;}
    static juce::String select(MainComponent& c,const juce::String& peer,const juce::String& label){return c.activateClusterHostContext(peer,label);}
    static void home(MainComponent& c){c.homeNavigate_.onClick();}
    static void automation(MainComponent& c,model::ObjectId id){c.showArranger();c.showChannelAutomation(id);}
    static juce::Component* signal(MainComponent& c,bool start)
    {c.menuItemSelected(MainComponent::signalDiagnosisAction,11);if(auto* window=c.signalWindow_.getComponent())if(auto* panel=dynamic_cast<SignalDiagnosisPanel*>(window->getContentComponent())){if(start)panel->start_.onClick();panel->timerCallback();return panel;}return nullptr;}
    static juce::String context(MainComponent& c){return c.hostContext_.getText();}
    static bool managedHttp(MainComponent& c, int port, bool rotate)
    {
        if (!c.managedMcp_) return false;
        const auto token = juce::SystemStats::getEnvironmentVariable(
            rotate ? "OPENDAW_QA_HTTP_TOKEN_NEXT" : "OPENDAW_QA_HTTP_TOKEN",{});
        if (!bridge::managedMcp::validToken(token)) return false;
        auto settings = ManagedMcp::Settings{};
        settings.port = port;
        settings.writable = true;
        settings.autoStart = true;
        const auto initial = c.managedMcp_->status();
        c.applyManagedMcp(rotate ? ManagedMcp::Action::apply : ManagedMcp::Action::start,settings,token);
        const auto until = std::chrono::steady_clock::now()+std::chrono::seconds(12);
        while (std::chrono::steady_clock::now()<until)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
            c.aiBridge_.pump();
            const auto state = c.managedMcp_->status();
            if (state.phase == ManagedMcp::Phase::active && state.tokenReference != initial.tokenReference)
                return true;
            if (state.phase == ManagedMcp::Phase::error) break;
        }
        return false;
    }
    static bool mcpMidiView(MainComponent& c, model::ObjectId clip, const juce::File& dir)
    {
        const auto notes = c.commands_.notes(clip);
        if (!notes.result.ok() || notes.items.empty()) return false;
        const auto capture = [&](const juce::String& name)
        {
            juce::FileOutputStream stream(dir.getChildFile(name));
            return stream.openedOk() && stream.setPosition(0) && stream.truncate().wasOk()
                && juce::PNGImageFormat{}.writeImageToStream(c.createComponentSnapshot(c.getLocalBounds()), stream);
        };
        c.showArranger();
        c.refresh();
        c.arranger_.selectClip(clip);
        if (!c.arranger_.isShowing() || !c.arranger_.hasSelectedClip() || !capture("loopback-arranger.png"))
            return false;
        c.openPiano(clip);
        c.pianoRoll_.selectAll();
        return c.pianoRoll_.isShowing() && c.pianoRoll_.clipId() == clip && c.pianoRoll_.hasSelection()
            && capture("loopback-piano-roll.png");
    }
};
}
namespace
{
void require(bool b,const char* error){if(!b)throw std::runtime_error(error);}
double cpuSeconds()
{
#if JUCE_WINDOWS
    FILETIME created{},ended{},kernel{},user{};require(GetProcessTimes(GetCurrentProcess(),&created,&ended,&kernel,&user)!=0,"QA process CPU measurement");
    const auto ticks=[](FILETIME t){return (std::uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};return double(ticks(kernel)+ticks(user))/10000000.0;
#else
    rusage usage{};require(getrusage(RUSAGE_SELF,&usage)==0,"QA process CPU measurement");return usage.ru_utime.tv_sec+usage.ru_utime.tv_usec/1e6+usage.ru_stime.tv_sec+usage.ru_stime.tv_usec/1e6;
#endif
}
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
Json summary(CommandService& commands,bool detail=true)
{
    if(!detail)
    {
        const auto snapshot=commands.snapshot();
        return object({{"tracks",int(snapshot.trackCount)},{"clips",int(snapshot.clipCount)},
            {"notes",int(snapshot.noteCount)},{"revision",id(snapshot.revision)},
            {"playing",snapshot.playing},{"dirty",snapshot.dirty}});
    }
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
        tracks.append(object({{"id",id(track.id)},{"name",juce::String(track.name)},{"kind",int(track.kind)},{"parent",id(track.submixId)},{"host",id(track.clusterHostId)},{"instrument",int(track.instrument.kind)},{"soundFontId",id(track.instrument.soundFontId)},{"bank",track.instrument.bank},{"program",track.instrument.program},{"automationMode",int(track.automationMode)},{"link",juce::String(track.clusterMaster.id)},{"workerNode",juce::String(track.clusterMaster.workerNode)},{"hasRender",bool(track.clusterPlayback.rendered)},{"renderStale",track.clusterPlayback.rendered?track.clusterPlayback.rendered->stale:false},{"mode",int(track.clusterPlayback.mode)},{"volume",track.mixer.volume},{"pan",track.mixer.pan},{"mute",track.mixer.mute},{"clips",midi},{"audio",audio},{"automation",curves}}));
    }
    auto plugins=array();for(const auto& plugin:project->plugins)
    {
        const std::string bytes(plugin.state.begin(),plugin.state.end());auto parameters=array();
        for(const auto& p:plugin.parameters){auto points=array();for(const auto& point:p.automation.points)points.append(object({{"id",id(point.id)},{"tick",id(std::uint64_t(point.tick))},{"value",point.value}}));parameters.append(object({{"id",juce::String(p.id)},{"value",p.value},{"enabled",p.automation.enabled},{"points",points}}));}
        plugins.append(object({{"id",id(plugin.id)},{"channel",id(plugin.channel)},{"instrument",plugin.instrument},{"enabled",plugin.enabled},{"key",juce::String(plugin.description.key)},{"classId",juce::String(plugin.classId)},{"stateHash",checkpointHash(bytes,{})},{"parameters",parameters}}));
    }
    auto fonts=array();for(const auto& font:project->soundFonts)fonts.append(object({{"id",id(font.id)},{"name",juce::String(font.name)},{"path",juce::String(font.path)},{"host",juce::String(font.hostId)},{"sha256",juce::String(font.contentHash)}}));
    auto data=object({{"masterVolume",project->master.volume},{"masterPan",project->master.pan},{"masterVolumePoints",int(project->master.automation[0].points.size())},{"masterPanPoints",int(project->master.automation[1].points.size())},{"tracks",tracks},{"soundFonts",fonts},{"plugins",plugins},{"tempo",project->tempoBpm},{"meterN",project->timeSignature.numerator},{"meterD",project->timeSignature.denominator},{"markers",int(project->markers.size())},{"loopIn",id(std::uint64_t(project->songRegion.in))},{"loopOut",id(std::uint64_t(project->songRegion.out))},{"loop",project->songRegion.loop}});
    const auto digest=checkpointHash(juce::JSON::toString(data,true,17).toStdString(),{});
    auto waveforms=array();for(const auto& clip:commands.audioBuildStatus()->audioClips){double peak{};for(const auto& range:clip.peaks)for(auto value:range)peak=std::max(peak,std::abs(double(value)));waveforms.append(object({{"clip",id(clip.clipId)},{"bins",int(clip.peaks.size())},{"peak",peak},{"error",juce::String(clip.error)}}));}
    return object({{"metronome",commands.metronomeEnabled()},{"metronomeLocalOutput",commands.metronomeLocalOutput()},{"positionTicks",commands.engineTelemetry().positionTicks},{"transportDiscontinuity",id(commands.transportDiscontinuity())},{"digest",digest},{"content",data},{"tracks",int(project->tracks.size())},{"clips",int(clips)},{"audioClips",int(audioClips)},{"notes",int(notes)},{"dirty",commands.snapshot().dirty},{"revision",id(commands.snapshot().revision)},{"playing",commands.snapshot().playing},{"blocker",juce::String(commands.projectSwitchBlocker())},{"waveforms",waveforms},{"mixerDspChannels",int(commands.clusterAudioEngine().mixerChannelCount())}});
}
}
bool runClusterC38Lan(const juce::StringArray& args)
{
    std::filesystem::path output;
    try
    {
        const auto index=args.indexOf("--cluster-test");require(index>=0 && args.size()>index+2,"Explicit isolated C3.8 LAN plan required");
        const auto operation=args[index+1].unquoted().endsWith("_prepare")?std::string("prepare"):std::string("run");
        const auto plan=readQa(std::filesystem::u8path(args[index+2].unquoted().toStdString()));
        output=std::filesystem::u8path(plan["output"].toString().toStdString());const auto profile=std::filesystem::u8path(plan["profile"].toString().toStdString());
        require(output.is_absolute() && profile.is_absolute() && output!=profile && (juce::String(output.string()).toLowerCase().contains("c3-8") || juce::String(output.string()).toLowerCase().contains("c3-9") || juce::String(output.string()).toLowerCase().contains("c3-10")),"Explicit C3.8 QA directories required");
        const bool phaseKEnabled=bool(plan["phaseK"]) && juce::String(output.string()).toLowerCase().contains("c3-10-k-");
        const bool compact=phaseKEnabled && bool(plan["compactStatus"]);
        require(profile.parent_path()==output.parent_path() && profile.filename().string().ends_with("-profile"),"QA profile must be adjacent to this isolated endpoint");
        std::filesystem::create_directories(output);std::filesystem::create_directories(profile);diagnostics::configure(output/"diagnostics");
        auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio,profile/"instruments",profile/"samplers");
        std::ofstream audioTrace;
        if(operation=="run" && bool(plan["traceAudio"]))
        {
            audioTrace.open(output/("audio-trace-"+std::to_string(engine::AudioEngine::transportMicroseconds())+".csv"));
            require(audioTrace.good(),"Open isolated audio trace");
            audioTrace<<"stage,monotonic_us,epoch,frame,channel,frames,elapsed_us,budget_us,peak,flags,connection,change,graph_revision,underruns,tick,gain_before,gain_after,buffered_frames\n";
            audio->clusterStream().enableQaTrace();
        }
        auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory().getChildFile(
#if JUCE_WINDOWS
            "OpenDAWPluginScanner.exe"
#else
            "OpenDAWPluginScanner"
#endif
        );
        if(plan["scannerPath"].isString()){const auto path=plan["scannerPath"].toString();require(juce::File::isAbsolutePath(path) && (path.toLowerCase().contains("c3-8") || path.toLowerCase().contains("c3-9")),"Explicit current C3.8 QA scanner only");scanner=juce::File(path);}
        auto native=std::make_shared<plugins::Vst3Host>(profile/"native-plugins",std::filesystem::u8path(scanner.getFullPathName().toStdString()));
        native->connect(&commands);commands.setPluginController(native.get());audio->setPluginFactory(native);
        struct Dispose
        {
            CommandService& commands;engine::AudioEngine& audio;std::shared_ptr<plugins::Vst3Host> native;
            ~Dispose(){commands.setPluginController(nullptr);native->closeEditors();native->connect(nullptr);audio.setPlaying(false);audio.shutdown();audio.setPluginFactory({});native->drainDisposals();}
        } dispose{commands,*audio,native};
        ui::MainComponent main(commands,profile/"workspace.json");
        ui::ClusterC38LanAccess::externalDecisions(main);
        auto& bridge=ui::ClusterC38LanAccess::bridge(main);
        struct QaWindow final:juce::DocumentWindow
        {
            QaWindow(juce::Component& content,const juce::String& name):DocumentWindow("OpenDAW C3.8 QA - "+name,juce::Colour(0xff20242c),closeButton)
            {setUsingNativeTitleBar(true);setContentNonOwned(&content,false);setResizable(true,false);centreWithSize(1280,900);}
            void closeButtonPressed() override{setVisible(false);}
        } window(main,plan["name"].toString());
        const bool master=plan["role"].toString()=="master";const auto name=plan["name"].toString();auto settings=bridge.clusterHostSettings();settings.role=master?HostRole::master:HostRole::worker;
        const bool preserveStartup=bool(plan["preserveStartup"]);
        if(preserveStartup)require(bridge.clusterHostSettings().role==settings.role,"Regular restart must load the saved role without QA reconfiguration");
        else require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Disposable QA role configuration");auto& service=bridge.clusterService();auto& sync=bridge.clusterMasterSync();
        const auto initialized=std::chrono::steady_clock::now()+std::chrono::seconds(30);while(!bool(service.status()["initialized"]) && std::chrono::steady_clock::now()<initialized){bridge.pump();std::this_thread::sleep_for(std::chrono::milliseconds(3));}
        require(bool(service.status()["initialized"]),"Private QA TLS identity initialization");
        if(operation=="prepare")
        {auto interfaces=array();for(const auto& i:lanInterfaces())interfaces.append(object({{"name",i.name},{"address",i.address},{"prefix",int(i.prefix)}}));writeQa(output/"public.json",object({{"card",service.pairingCard()},{"interfaces",interfaces},{"identity",bridge.localNodeId()}}));bridge.shutdown();return true;}
        require(operation=="run" && bool(plan["authorized"]),"Explicitly authorized QA run required");
        if(bool(plan["enableQaMcp"]) && !preserveStartup)
        {
            require(juce::String(output.string()).toLowerCase().contains("c3-9") || juce::String(output.string()).toLowerCase().contains("c3-10"),"MCP writes confined to explicit C39 QA plans");
            Policy policy;policy.sessionGate=bool(plan["sessionMcp"]);policy.writeMode=0;policy.enabled=true;policy.allowEdit=true;policy.allowDestructive=true;policy.allowExternal=master;if(master)policy.directories={output};bridge.setPolicy(policy);
        }
        window.setVisible(true);
        require(service.pairingCard()["sha256"].toString()==plan["expectedFingerprint"].toString(),"Independently checked QA certificate pin");
        Configuration config;require(parseConfiguration(plan["configuration"],config) && config.enabled && config.lanReviewed,"Reviewed private-LAN QA configuration");if(!preserveStartup)require(service.configure(config),"QA network configuration accepted");
        require(audio->prepare(48000),"Software audio engine at 48 kHz");
        std::unique_ptr<devices::JuceAudioService> hardware;
        struct DeviceDetach{CommandService& commands;~DeviceDetach(){commands.setDeviceController(nullptr);}} deviceDetach{commands};
        if(bool(plan["hardwareOutput"]))
        {
            require(master && bool(plan["allowGuiPermissionDriver"]),"Physical output requires an explicit isolated master plan");
            hardware=std::make_unique<devices::JuceAudioService>(*audio);commands.setDeviceController(hardware.get());
            engine::DeviceConfig config;config.sampleRate=48000;config.bufferSize=256;config.inputChannels=0;config.outputChannels=2;
            if(plan["outputBackend"].isString())config.backend=plan["outputBackend"].toString().toStdString();
            if(plan["outputDevice"].isString())config.outputDevice=plan["outputDevice"].toString().toStdString();
            if(plan["outputBuffer"].isInt())config.bufferSize=int(plan["outputBuffer"]);
            require(hardware->request(engine::DeviceAction::start,config),"Queue isolated physical output");
            const auto deadline=juce::Time::getMillisecondCounterHiRes()+15000;
            while(hardware->state()->phase!=engine::DevicePhase::running && hardware->state()->phase!=engine::DevicePhase::failed && juce::Time::getMillisecondCounterHiRes()<deadline)juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
            require(hardware->state()->phase==engine::DevicePhase::running,("Physical output: "+hardware->state()->error).c_str());
            if(phaseKEnabled)
            {
                auto selected=hardware->state()->config;
                if(!config.backend.empty())selected.backend=config.backend;
                if(!config.outputDevice.empty())selected.outputDevice=config.outputDevice;
                selected.sampleRate=config.sampleRate;
                selected.bufferSize=config.bufferSize;
                const auto request=hardware->state()->requestId;
                run(commands,ConfigureAudioDevice{selected});
                const auto deadline=juce::Time::getMillisecondCounterHiRes()+15000;
                while((hardware->state()->requestId<=request || hardware->state()->phase==engine::DevicePhase::starting)
                    && juce::Time::getMillisecondCounterHiRes()<deadline)juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
                require(hardware->state()->requestId>request && hardware->state()->phase==engine::DevicePhase::running,
                    ("Phase K configured output: "+hardware->state()->error).c_str());
            }
        }
        auto remoteAudio=std::make_unique<engine::AudioEngine>();CommandService remoteCommands(*remoteAudio);remoteCommands.enableRemoteView();std::uint64_t remoteSerial=UINT64_MAX,remoteOwn{},remoteRevision{};
        std::atomic<std::uint64_t> callbacks{},misses{},nonFinite{},clipped{};std::atomic<double> peak{},maxUs{};
        std::jthread callback([&](std::stop_token stop)
        {
            if(hardware)return; // Exactly one render consumer: the real device owns it.
            std::array<float,256> l{},r{};auto next=std::chrono::steady_clock::now();
            while(!stop.stop_requested())
            {
                const auto start=engine::AudioEngine::transportMicroseconds();audio->render(l.data(),r.data(),256);double value{};
                for(unsigned n=0;n<256;++n){if(!std::isfinite(l[n]) || !std::isfinite(r[n]))++nonFinite;if(std::abs(l[n])>1 || std::abs(r[n])>1)++clipped;value=std::max({value,std::abs(double(l[n])),std::abs(double(r[n]))});}peak.store(value);
                const auto elapsed=double(engine::AudioEngine::transportMicroseconds()-start);maxUs.store(std::max(maxUs.load(),elapsed));if(elapsed>256000000./48000)++misses;++callbacks;
                if(audio->clusterStream().qaTraceEnabled())
                    audio->clusterStream().traceCallback(engine::QaAudioTraceEntry::Stage::workerCallback,start,256,
                        unsigned(elapsed),unsigned(256000000./48000),float(value),0);
                next+=std::chrono::nanoseconds(std::int64_t(256000000000./48000));std::this_thread::sleep_until(next);
            }
        });
        std::map<juce::String,std::uint64_t> viewedFrames,viewedBytes,viewedCount,expectedInput;std::map<juce::String,double> viewedInputSent,viewedInputLatency;
        bool acceptBindings=bool(plan["acceptQaBindings"]);bool stop{},crashOnCommit{},disconnectOnPrepare{},networkEnabled=true;std::uint64_t sequence{};Json response=object({});double lastReport{};
        if(std::filesystem::exists(output/"handled-sequence.json")){const auto saved=readQa(output/"handled-sequence.json");require(unsignedId(saved["sequence"],sequence),"Saved QA command sequence");}
        const auto started=juce::Time::getMillisecondCounterHiRes();
        if(phaseKEnabled && hardware)commands.monitorDeviceCallbacks(true);
        std::ofstream phaseKSamples;
        if(phaseKEnabled)
            phaseKSamples.open(output/"phase-k-samples.jsonl",std::ios::out|std::ios::app);
        double nextSample{},previousPump=started,maxPumpGap{};
        const auto state=[&]
        {
            auto meters=array();const auto page=commands.mixerChannels();if(page.result.ok())for(const auto& m:page.items)meters.append(object({{"track",id(m.id)},{"peakL",m.meter.peak[0]},{"peakR",m.meter.peak[1]},{"rmsL",m.meter.rms[0]},{"rmsR",m.meter.rms[1]}}));
            Json actualDevice;
            if(hardware){const auto d=hardware->state();actualDevice=object({{"backend",juce::String::fromUTF8(d->config.backend.c_str())},{"output",juce::String::fromUTF8(d->config.outputDevice.c_str())},{"sampleRate",d->config.sampleRate},{"bufferFrames",d->config.bufferSize},{"inputLatencyFrames",d->inputLatencySamples},{"outputLatencyFrames",d->outputLatencySamples}});}
            const auto stream=audio->clusterStream().stats();const auto device=audio->deviceCallbackStats();const auto actual=audio->telemetry();return object({{"cpuSeconds",cpuSeconds()},{"elapsedMs",juce::Time::getMillisecondCounterHiRes()-started},{"pluginScan",juce::String(commands.pluginScanStatus())},{"remoteModel",summary(remoteCommands,!compact)},{"nonFinite",id(nonFinite.load())},{"clipped",id(clipped.load())},{"latencyFrames",id(stream.latencyFrames)},{"host",name},{"node",bridge.localNodeId()},{"sequence",id(sequence)},{"response",response},{"model",summary(commands,!compact)},{"sync",sync.status()},{"network",bridge.clusterStatus()},{"meters",meters},{"peak",hardware?double(std::max(actual.peakLeft,actual.peakRight)):peak.load()},{"callbacks",id(hardware?device.calls:callbacks.load())},{"callbackDeadlineMisses",id(hardware?device.deadlineMisses:misses.load())},{"maxCallbackUs",hardware?double(device.maxUs):maxUs.load()},{"pcmReceived",id(stream.received)},{"pcmLate",id(stream.late)},{"underruns",id(stream.underruns)},{"epoch",id(stream.epoch)},{"physicalAudioDevice",bool(hardware)},{"actualDevice",actualDevice},{"softwareCallbackFrames",hardware?0:256},{"softwareSampleRate",actual.sampleRate}});
        };
        const auto filename=[&](const Json& request)
        {const auto text=request["filename"].toString().toStdString();const auto leaf=std::filesystem::u8path(text);require(!text.empty() && !leaf.is_absolute() && leaf==leaf.filename() && text!="." && text!="..","QA filename must stay under output");return output/leaf;};
        const auto end=std::chrono::steady_clock::now()+std::chrono::minutes(std::clamp(plan.hasProperty("qaMinutes")?int(plan["qaMinutes"]):40,1,phaseKEnabled?300:180));
        std::map<juce::String,std::unique_ptr<juce::DocumentWindow>> viewers;
        while(!stop && std::chrono::steady_clock::now()<end)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil(1);
            bridge.pump();commands.pollImports();commands.pollAutomationWrites();commands.pollPluginWrites();
            const auto remote=sync.remoteStatus();std::uint64_t currentRemote{},ownRemote{};
            if(bool(remote["ready"]) && unsignedId(remote["serial"],currentRemote) && unsignedId(remote["ownSerial"],ownRemote) && currentRemote!=remoteSerial)
            {require(remoteCommands.installRemoteView(sync.remoteProject(),ownRemote!=remoteOwn).ok(),"Install QA remote replica");remoteSerial=currentRemote;remoteOwn=ownRemote;require(unsignedId(remote["revision"],remoteRevision),"Remote revision");}
            for(auto& [request,last]:viewedFrames)if(const auto frame=sync.hostResources().editorFrame(request);frame && frame->sequence!=last)
            {last=frame->sequence;++viewedCount[request];viewedBytes[request]+=frame->jpeg.size();if(viewedInputSent.contains(request) && frame->inputSequence>=expectedInput[request]){viewedInputLatency[request]=juce::Time::getMillisecondCounterHiRes()-viewedInputSent[request];viewedInputSent.erase(request);}}
            auto status=sync.status();const auto life=status["projectLifecycle"];
            if(!commands.projectLifecycleLocked() && acceptBindings && status["offers"].size())
            {const auto offer=status["offers"][0];require(offer["peer"].toString()==config.peers[0].id,"Only planned master may offer binding");const auto error=sync.accept(offer["id"].toString(),0,offer["generation"].toString());if(error.isNotEmpty() && error!="unavailable")throw std::runtime_error(error.toStdString());}
            if(crashOnCommit && life["state"].toString()=="Committing")
            {writeQa(output/"commit-crash.json",state());std::cout<<"C38_QA_CRASH_ON_COMMIT\n"<<std::flush;std::_Exit(75);}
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
                        if(phaseKEnabled && action=="phaseKDsp")
                        {
                            const auto mode=int(request["mode"]),workers=int(request["workers"]);
                            require(mode>=0 && mode<=2 && workers>=0 && workers<=31,"Explicit local DSP selection");
                            const engine::DspConfiguration next{{static_cast<engine::DspMode>(mode),unsigned(workers)},
                                {static_cast<engine::DspMode>(mode),unsigned(workers)},{}};
                            audio->configureDsp(next);
                            data=phaseK::controls(commands);
                        }
                        else if(phaseKEnabled && action=="phaseKSeed")
                            data=phaseK::seed(commands,output,request,master);
                        else if(phaseKEnabled && action=="phaseKMixer")
                        {
                            std::uint64_t track{};
                            require(unsignedId(request["track"],track),"Explicit local mixer channel");
                            const auto key=request["parameter"].toString();
                            require(key=="volume" || key=="pan" || key=="mute" || key=="solo","Known mixer parameter");
                            const auto parameter=key=="volume"?model::MixerParameter::volume:key=="pan"?model::MixerParameter::pan:
                                key=="mute"?model::MixerParameter::mute:model::MixerParameter::solo;
                            run(commands,SetTrackMixerParameter{track,parameter,double(request["value"])});
                        }
                        else if(phaseKEnabled && action=="phaseKNative")
                        {
                            std::uint64_t track{};
                            require(unsignedId(request["track"],track),"Explicit QA plugin destination");
                            const auto key=request["plugin"].toString();
                            const auto entries=native->catalog();
                            const auto plugin=std::find_if(entries.begin(),entries.end(),[&](const auto& entry){
                                return entry.status=="OK" && entry.description.name==key.toStdString();
                            });
                            require(plugin!=entries.end(),"Requested scanned native class exists on this host");
                            const bool isInstrument=plugin->description.instrument;
                            const auto channel=isInstrument?model::ObjectId{}:run(commands,MixerTransaction{{AddChannelEffect{
                                track,plugin->description.name,plugin->description.key}}});
                            const auto slot=run(commands,PluginTransaction{{LoadPlugin{track,channel,isInstrument,
                                plugin->description,plugin->classId}}});
                            data=object({{"class_id",juce::String(plugin->classId)},{"slot",id(slot)}});
                        }
                        else if(phaseKEnabled && action=="phaseKNativeCatalog")
                        {
                            auto rows=array();
                            for(const auto& item:native->catalog())
                                rows.append(object({{"name",juce::String(item.description.name)},
                                    {"class_id",juce::String(item.classId)},{"status",juce::String(item.status)},
                                    {"instrument",item.description.instrument}}));
                            data=object({{"classes",rows}});
                        }
                        else if(phaseKEnabled && action=="phaseKExport")
                        {
                            engine::AudioExportOptions options;
                            options.path=filename(request);options.allowedDirectory=output;options.format=engine::AudioExportFormat::wave;
                            options.encoding=engine::WaveEncoding::float32;options.sampleRate=48000;options.stems=bool(request["stems"]);
                            run(commands,ExportAudio{options});
                        }
                        else if(phaseKEnabled && action=="phaseKExportStatus")
                        {
                            const auto e=commands.audioExportStatus();
                            data=object({{"running",e.running},{"ok",e.result.ok},{"cancelled",e.result.cancelled},
                                {"frames",id(e.result.frames)},{"peak",e.result.peak},{"workers",e.effectiveDspWorkers},
                                {"message",juce::String(e.result.message)}});
                        }
                        else if(phaseKEnabled && action=="phaseKCancelExport")run(commands,CancelAudioExport{});
                        else if(phaseKEnabled && action=="phaseKLoop")
                        {
                            require(master && int(request["out"])>int(request["in"]),"Master owns the musical loop");
                            run(commands,SetLoopRegion{int(request["in"]),int(request["out"])});
                            run(commands,SetLoopEnabled{bool(request["enabled"])});
                        }
                        else if(action=="hotfixGui")
                        {
                            require(bool(plan["allowGuiPermissionDriver"]),"Explicit isolated QA GUI permission driver required");
                            data=performHotfix1GuiAction(bridge,request,juce::File(juce::String::fromUTF8(fixtures::utf8(output).c_str())));
                        }
                        else if(action=="mcpStartHttp" || action=="mcpRotateHttp")
                        {
                            require(bool(plan["allowGuiPermissionDriver"]),"Explicit isolated QA GUI permission driver required");
                            require(ui::ClusterC38LanAccess::managedHttp(main,int(request["port"]),action=="mcpRotateHttp"),
                                "Native managed Loopback HTTP listener starts with securely stored token");
                        }
                        else if(action=="mcpIssueHttp" || action=="mcpIssueStdio")
                        {
                            require(bool(plan["allowGuiPermissionDriver"]),"Explicit isolated QA GUI permission driver required");
                            const auto key = action=="mcpIssueStdio" ? bridge.issueStdioMcpKey() : bridge.issueHttpMcpKey();
                            require(key.isNotEmpty(),"Issue a key for the isolated real client");
                            // Send only to the private subprocess pipe used by the QA launcher.
                            std::cout << "HTTP_QA_KEY " << key << std::endl;
                        }
                        else if(action=="mcpMidiView")
                        {
                            require(bool(plan["allowGuiPermissionDriver"]),"Explicit isolated QA GUI permission driver required");
                            std::uint64_t clip{};
                            require(unsignedId(request["clip"], clip) && ui::ClusterC38LanAccess::mcpMidiView(
                                main, clip, juce::File(juce::String::fromUTF8(fixtures::utf8(output).c_str()))),
                                "MCP clip is visible in the Arranger and Piano Roll");
                        }
                        else if(action=="signalGui")
                        {
                            require(bool(plan["allowGuiPermissionDriver"]),"Explicit isolated QA signal GUI driver required");auto* panel=ui::ClusterC38LanAccess::signal(main,bool(request["start"]));require(panel!=nullptr,"Native menu opens signal diagnosis");auto stream=juce::File(juce::String::fromUTF8(fixtures::utf8(output/"signal-diagnosis.png").c_str())).createOutputStream();require(stream && juce::PNGImageFormat().writeImageToStream(panel->createComponentSnapshot(panel->getLocalBounds()),*stream),"Actual signal GUI snapshot");
                        }
                        else if(action=="automationLayout")
                        {
                            require(bool(plan["allowGuiPermissionDriver"]),"Explicit isolated QA layout driver required");
                            data=performAutomationLayoutGuiAction(main,request,juce::File(juce::String::fromUTF8(fixtures::utf8(output).c_str())));
                        }
                        else if(action=="inlineAutomation")
                        {
                            require(bool(plan["allowGuiPermissionDriver"]),"Explicit isolated QA GUI automation driver required");
                            std::uint64_t track{};require(unsignedId(request["track"],track),"Inline GUI track ID");ui::ClusterC38LanAccess::automation(main,track);
                            auto stream=juce::File(juce::String::fromUTF8(fixtures::utf8(output/"inline-automation.png").c_str())).createOutputStream();require(bool(stream) && juce::PNGImageFormat().writeImageToStream(main.createComponentSnapshot(main.getLocalBounds()),*stream),"Actual inline GUI screenshot");
                        }
                        else if(action=="resourceRefresh"){error=sync.hostResources().refresh(request["host"].toString(),request["type"].toString());}
                        else if(action=="scanSoundFonts"){error=sync.hostResources().scanSoundFonts();}
                        else if(action=="resourceCatalog"){data=sync.hostResources().catalog(request["host"].toString(),request["type"].toString());}
                        else if(action=="resourceCommand"){data=object({{"request",sync.hostResources().command(request["host"].toString(),request["command"])}});}
                        else if(action=="resourceOperation"){data=sync.hostResources().operation(request["request"].toString());}
                        else if(action=="nativeScan")
                        {
                            std::vector<std::string> paths;
                            for(const auto* key:{"instrumentPath","effectPath"})if(plan[key].isString())paths.push_back(plan[key].toString().toStdString());
                            require(paths.size()==2,"Explicit native QA instrument/effect on this physical host required");
                            const auto result=commands.execute(PluginAction{PluginActionKind::rescan,0,paths});if(!result.ok())error=errorMessage(result.error);
                        }
                        else if(action=="registerRolandReadOnly")
                        {require(master && name=="windows" && plan["rolandSource"].isString(),"Only explicitly planned original Windows library");error=sync.hostResources().addSoundFontDirectory(std::filesystem::u8path(plan["rolandSource"].toString().toStdString()));}
                        else if(action=="editorWatch")
                        {
                            const auto key=request["editor"].toString();
                            if(bool(request["viewer"])){auto viewer=ui::createRemoteEditorViewer(sync.hostResources(),request["host"].toString(),key,request["session"].toString());require(bool(viewer),"Actual native viewer window");viewers[key]=std::move(viewer);}
                            else require(sync.hostResources().watchEditor(request["host"].toString(),key,request["session"].toString()),"Watch exact granted viewer");
                            viewedFrames[key]=0;
                        }
                        else if(action=="editorStatus")
                        {
                            const auto key=request["editor"].toString();data=sync.hostResources().editorStatus(key).clone();if(auto* o=data.getDynamicObject())o->removeProperty("token");
                            data.getDynamicObject()->setProperty("receivedFrame",id(viewedFrames[key]));data.getDynamicObject()->setProperty("jpegBytes",id(viewedBytes[key]));data.getDynamicObject()->setProperty("inputToImageMs",viewedInputLatency[key]);
                            data.getDynamicObject()->setProperty("uniqueReceivedFrames",id(viewedCount[key]));
                        }
                        else if(action=="editorInput")
                        {
                            const auto key=request["editor"].toString();const auto frame=sync.hostResources().editorFrame(key);require(bool(frame),"Current native frame before scoped input");
                            control::EditorInput input;input.kind=control::EditorInputKind(int(request["kind"]));require(int(input.kind)>=0 && int(input.kind)<=int(control::EditorInputKind::release),"QA input kind");
                            require(unsignedId(request["inputSequence"],input.sequence),"QA input sequence");input.frame=frame->sequence;input.width=frame->logicalWidth;input.height=frame->logicalHeight;
                            input.x=double(request["x"]);input.y=double(request["y"]);input.button=int(request["button"]);input.key=int(request["key"]);input.text=request["text"].toString().toStdString();input.wheelX=double(request["wheelX"]);input.wheelY=double(request["wheelY"]);
                            viewedInputSent[key]=juce::Time::getMillisecondCounterHiRes();expectedInput[key]=input.sequence;require(sync.hostResources().editorInput(key,input),"Scoped viewer input queued");
                        }
                        else if(action=="editorCapture")
                        {const auto frame=sync.hostResources().editorFrame(request["editor"].toString());require(frame && frame->jpeg.size()<=65536,"Current bounded JPEG");std::ofstream image(output/"native-frame.jpg",std::ios::binary);image.write(reinterpret_cast<const char*>(frame->jpeg.data()),std::streamsize(frame->jpeg.size()));require(bool(image),"QA native image evidence");data=object({{"bytes",int(frame->jpeg.size())},{"width",frame->width},{"height",frame->height},{"frame",id(frame->sequence)}});}
                        else if(action=="editorClose"){const auto key=request["editor"].toString();viewers.erase(key);sync.hostResources().closeEditor(key);}
                        else if(action=="editorScaledGesture")
                        {
                            require(juce::String(output.string()).toLowerCase().contains("c3-9") || juce::String(output.string()).toLowerCase().contains("c3-10"),"Owned C39 QA viewer only");const auto at=viewers.find(request["editor"].toString());require(at!=viewers.end(),"Actual owned viewer required");
                            require(ui::exerciseRemoteEditorViewerForTest(*at->second,int(request["zoom"]),double(request["x"]),double(request["y"]),int(request["kind"]),double(request["wheel"])),"Production viewer input mapping");
                            const auto image=at->second->getContentComponent()->createComponentSnapshot(at->second->getContentComponent()->getLocalBounds());auto stream=juce::File(juce::String((output/"scaled-viewer.png").string())).createOutputStream();if(stream)juce::PNGImageFormat().writeImageToStream(image,*stream);
                            data=object({{"zoom",request["zoom"]},{"width",at->second->getWidth()},{"height",at->second->getHeight()},{"productionViewer",true}});
                        }
                        else if(action=="approveOriginalQaEditor")
                        {
                            require(bool(plan["allowQaNativeWindowApproval"]),"Local QA approval must be explicitly enabled in this isolated plan");
                            const auto key=request["editor"].toString();const auto window=native->remoteEditorStatus(key.toStdString());bool original{};
                            for(const auto& slot:commands.clusterProject()->plugins)if(slot.id==window.slot)original=slot.description.name=="OpenDAW QA Sine" && slot.description.vendor=="OpenDAW QA";
                            require(original && native->approveRemoteEditorForTest(key.toStdString()),"Only original owner-local QA Sine window may receive simulated local consent");
                        }
                        else if(action=="couplingStrategy"){error=bridge.setClusterCouplingStrategy(int(request["strategy"]));}
                        else if(action=="autoBindings"){require(!master,"QA worker binding simulation only");acceptBindings=bool(request["enabled"]);}
                        else if(action=="acceptOffer"){error=sync.accept(request["offer"].toString(),std::uint64_t(request["track"].toString().getLargeIntValue()),request["generation"].toString());}
                        else if(action=="offerHost"){std::uint64_t track{};require(master && unsignedId(request["track"],track),"Explicit QA master track");error=sync.offer(track);}
                        else if(action=="replaceOfflineOfferId")
                        {
                            std::uint64_t track{};require(master && unsignedId(request["track"],track) && sync.channelState(track)=="inactive" && model::projectUuid(request["link"].toString().toStdString()),"Only explicit offline QA master link ID");
                            const auto previous=commands.clusterMasterTrack(track);require(previous && previous->kind==model::TrackKind::clusterHost && !previous->clusterMaster.id.empty(),"Saved QA host mapping");
                            auto link=previous->clusterMaster;link.id=request["link"].toString().toStdString();run(commands,MixerTransaction{{SetClusterMasterLink{track,link}}});
                        }
                        else if(action=="relocateOriginalQaFont")
                        {
                            require(!master && bool(plan["generateFont"]),"Only generated original worker QA font may move");
                            const auto source=output/"qa-soundfont.sf2",folder=output/"relocated-fonts",target=folder/"qa-soundfont.sf2";
                            require(std::filesystem::is_regular_file(source) && !std::filesystem::is_symlink(source) && !std::filesystem::exists(target) && !std::filesystem::is_symlink(folder),"Fresh owned QA relocation");
                            std::filesystem::create_directories(folder);std::filesystem::rename(source,target);error=sync.hostResources().scanSoundFonts();
                        }
                        else if(action=="hosts")
                        {
                            require(master,"Only QA master creates host lanes");auto rows=array();for(const auto& peer:config.peers)
                            {
                                model::ObjectId host{};for(const auto& t:commands.clusterProject()->tracks)if(t.kind==model::TrackKind::clusterHost && t.cluster.nodeId==peer.id.toStdString())host=t.id;
                                if(!host){host=run(commands,AddTrack{model::TrackKind::clusterHost,"C38 host "+peer.name.toStdString()});model::ClusterAssignment assignment;assignment.mode=model::ClusterExecution::worker;assignment.nodeId=peer.id.toStdString();run(commands,ConfigureClusterTrack{host,assignment,{}});}
                                if(sync.channelState(host)=="inactive")error=sync.offer(host);rows.append(id(host));
                            }data=object({{"hosts",rows}});
                        }
                        else if(action=="seed")
                        {
                            require(!master && status["channels"].size()==1 && !commands.projectLifecycleLocked(),"One confirmed worker bus required");std::uint64_t bus{};require(unsignedId(status["channels"][0]["localTrack"],bus),"Worker bus identity");
                            const auto duration=request.hasProperty("ticks")?int(request["ticks"]):768000;require(duration>=1920 && duration<=768000,"QA song duration");const auto midi=run(commands,AddTrack{model::TrackKind::midi,"C38 MIDI "+name.toStdString(),bus});const auto clip=run(commands,AddMidiClip{midi,{},duration,"C38 sustained instrument"});run(commands,CreateNotes{clip,{{24,0,120,50,1},{name=="linux"?60:67,0,duration,85,1}}});
                            run(commands,CreateMidiEvents{clip,{{model::MidiEventKind::cc,0,1,11,100,0,{}}}});
                            run(commands,MixerTransaction{{AddAutomationPoint{midi,model::AutomationTarget::volume,0,.75},AddAutomationPoint{midi,model::AutomationTarget::volume,1920,.75}}});
                            run(commands,MixerTransaction{{SetAutomationMode{midi,model::AutomationMode::read},SetAutomationMode{bus,model::AutomationMode::off}}});
                            auto font=std::filesystem::u8path(plan["soundFont"].toString().toStdString());if(bool(plan["generateFont"])){font=output/"qa-soundfont.sf2";if(!std::filesystem::exists(font))sfFixtures::write(font,sfFixtures::font(false,{}));}
                            // Explicit QA seed selection, kept stopped until
                            // the controller verifies its real SF/plugin assignment.
                            run(commands,SessionTransaction{{AssignInstrument{midi,{model::InstrumentKind::sine}}}});
                            if(!font.empty()){const auto error=sync.hostResources().addSoundFontDirectory(font.parent_path());require(error.isEmpty(),"Register original local QA font source");}
                            const auto wave=output/("qa-audio-"+juce::Uuid().toString().substring(0,8).toStdString()+".wav");fixtures::wave(wave,48000,1,std::vector<float>(4800,.015f));const auto audioTrack=run(commands,AddTrack{model::TrackKind::audio,"C38 audio "+name.toStdString(),bus});model::AudioClip c;c.name="C38 audio fixture";c.position={};c.lengthTicks=192;c.sourceSampleRate=48000;c.sourceChannels=1;c.sourceFrames=4800;c.sourcePath=fixtures::utf8(wave);run(commands,AttachAudioClip{audioTrack,c});
                            data=object({{"midi",id(midi)},{"audio",id(audioTrack)},{"clip",id(clip)}});
                        }
                        else if(action=="midiInputRoute")
                        {require(bool(plan["allowGuiPermissionDriver"]),"Isolated virtual MIDI input setup only");std::uint64_t track{};require(unsignedId(request["track"],track),"Explicit QA MIDI route");commands.setMidiInputRoute(track,false);}
                        else if(action=="unboundFixtures")
                        {
                            require(bool(plan["generateFont"]) && bool(plan["allowGuiPermissionDriver"]),"Original fixtures only in explicit isolated QA plan");
                            const auto font=output/"qa-soundfont.sf2";if(!std::filesystem::exists(font))sfFixtures::write(font,sfFixtures::font(false,{}));
                            const auto wave=output/"qa-unbound.wav";fixtures::wave(wave,48000,1,std::vector<float>(4800,.015f));
                            error=sync.hostResources().addSoundFontDirectory(font.parent_path());data=object({{"wave",juce::String(fixtures::utf8(wave))},{"font",juce::String(fixtures::utf8(font))}});
                        }
                        else if(action=="importAudio" || action=="remoteAudio")
                        {
                            const bool remote=action=="remoteAudio";auto& edit=remote?remoteCommands:commands;
                            if(remote)require(bool(sync.remoteStatus()["ready"]),"Remote context must be ready");
                            std::uint64_t frames{};require(unsignedId(request["frames"],frames) && frames>=4800 && frames<=8388608,"Bounded QA WAV frame count");
                            const auto sample=double(request["sample"]);require(std::isfinite(sample) && sample>-.5 && sample<.5,"QA sample range");
                            const auto path=filename(request);fixtures::wave(path,48000,1,std::vector<float>(std::size_t(frames),float(sample)));
                            model::ObjectId parent{};for(const auto& t:edit.clusterProject()->tracks)
                            {if(t.clusterMaster.worker && !t.clusterMaster.id.empty())parent=t.id;if(!remote && master && t.kind==model::TrackKind::clusterHost && t.cluster.nodeId==request["peer"].toString().toStdString())parent=t.id;}
                            const auto track=run(edit,AddTrack{model::TrackKind::audio,request["name"].toString().toStdString(),parent});model::AudioClip clip;clip.name=request["filename"].toString().toStdString();clip.sourcePath=fixtures::utf8(path);clip.sourceFrames=frames;clip.sourceSampleRate=48000;clip.sourceChannels=1;const auto length=model::audioDurationTicks(*edit.clusterProject(),{},frames,48000);require(bool(length),"QA audio duration");clip.lengthTicks=*length;
                            const auto id=run(edit,AttachAudioClip{track,clip});if(remote)require(sync.submitRemoteProject(edit.clusterProject(),remoteRevision),"Remote audio submit");data=object({{"track",bridge::id(track)},{"clip",bridge::id(id)},{"source",juce::String(fixtures::utf8(path))}});
                        }
                        else if(action=="remoteSelect"){error=ui::ClusterC38LanAccess::select(main,request["peer"].toString(),request["label"].toString());data=object({{"context",ui::ClusterC38LanAccess::context(main)}});}
                        else if(action=="home"){ui::ClusterC38LanAccess::home(main);data=object({{"context",ui::ClusterC38LanAccess::context(main)}});}
                        else if(action=="uiContext")data=object({{"context",ui::ClusterC38LanAccess::context(main)}});
                        else if(action=="guiScreenshot")
                        {
                            main.setSize(1680,1000);main.resized();juce::PNGImageFormat png;
                            auto stream=juce::File(juce::String(fixtures::utf8(output/("gui-"+std::to_string(sequence)+".png")))).createOutputStream();
                            require(stream && png.writeImageToStream(main.createComponentSnapshot(main.getLocalBounds()),*stream),"Actual GUI screenshot");
                            data=object({{"context",ui::ClusterC38LanAccess::context(main)},{"file","gui-"+juce::String(sequence)+".png"}});
                        }
                        else if(action=="remoteMaster")
                        {
                            require(bool(sync.remoteStatus()["ready"]),"Remote master requires ready view");const auto parameter=request["parameter"].toString()=="pan"?model::MasterParameter::pan:model::MasterParameter::volume;
                            if(bool(request["automation"]))run(remoteCommands,AddMasterAutomationPoint{parameter,model::Tick(int(request["tick"])),double(request["value"])});else run(remoteCommands,SetMasterParameter{parameter,double(request["value"])});
                            require(sync.submitRemoteProject(remoteCommands.clusterProject(),remoteRevision),"Remote master submit");
                        }
                        else if(action=="remoteMidi")
                        {
                            require(bool(sync.remoteStatus()["ready"]),"Remote notes require ready view");model::ObjectId parent{};for(const auto& t:remoteCommands.clusterProject()->tracks)if(t.clusterMaster.worker && !t.clusterMaster.id.empty())parent=t.id;
                            const auto track=run(remoteCommands,AddTrack{model::TrackKind::midi,request["name"].toString().toStdString(),parent});const auto clip=run(remoteCommands,AddMidiClip{track,{},1920,"C38 remote Piano Roll"});const auto note=run(remoteCommands,CreateNotes{clip,{{int(request["pitch"]),120,480,91,1}}});require(sync.submitRemoteProject(remoteCommands.clusterProject(),remoteRevision),"Remote MIDI submit");data=object({{"track",id(track)},{"clip",id(clip)},{"note",id(note)}});
                        }
                        else if(action=="remoteQaNotes")
                        {
                            require(master && bool(plan["allowGuiPermissionDriver"]),"Isolated master MIDI fixture required");
                            const auto remote=sync.remoteStatus();
                            std::uint64_t clip{},revision{};
                            require(bool(remote["ready"]) && unsignedId(remote["revision"],revision) &&
                                    unsignedId(request["clip"],clip) && clip,"Ready owner view and exact MIDI clip required");
                            const auto pending=sync.submitRemoteUiCommand(CreateNotes{clip,{{60,240,240,90,1},{64,720,240,90,1},{72,1200,480,95,1}}},revision);
                            require(pending.isNotEmpty(),"Production owner command queued from master");
                            data=object({{"request",pending},{"clip",id(clip)}});
                        }
                        else if(action=="master")run(commands,SetMasterParameter{request["parameter"].toString()=="pan"?model::MasterParameter::pan:model::MasterParameter::volume,double(request["value"])});
                        else if(action=="workerOutput")error=bridge.setWorkerAudioOutput(int(request["value"]));
                        else if(action=="deleteTrack")
                        {std::uint64_t track{};require(unsignedId(request["track"],track),"Delete track ID");run(commands,DeleteTrack{track});}
                        else if(action=="fileExists")data=object({{"exists",std::filesystem::is_regular_file(filename(request))}});
                        else if(action=="pauseAssets")sync.pauseAssetTransfers(bool(request["pause"]));
                        else if(action=="networkOff"){auto disabled=config;disabled.enabled=false;require(service.configure(disabled),"Disconnect only owned QA endpoint");networkEnabled=false;}
                        else if(action=="dropAudioCache")
                        {
                            require(commands.clusterProject()->tracks.empty(),"Cache failure injection requires empty QA song");const auto cache=profile/("cluster-master-conflicts-assets");
                            // The exact cache folder is discovered only inside this QA profile.
                            auto removed=array();for(const auto& entry:std::filesystem::recursive_directory_iterator(profile))if(entry.is_regular_file() && validContentHash(juce::String(entry.path().filename().string())) && entry.path().parent_path().filename().string().ends_with("-assets"))
                            {removed.append(juce::String(fixtures::utf8(entry.path())));std::filesystem::remove(entry.path());}
                            data=object({{"removed",removed}});
                        }
                        else if(action=="mode")
                        {for(const auto& row:*status["channels"].getArray()){std::uint64_t track{};require(unsignedId(row["localTrack"],track),"Mode track");const auto result=sync.setPlayback(track,static_cast<model::ClusterPlaybackMode>(int(request["mode"])));if(result.isNotEmpty())error=result;}}
                        else if(action=="render"){for(const auto& row:*status["channels"].getArray()){std::uint64_t track{};require(unsignedId(row["localTrack"],track),"Render track");const auto result=sync.render(track);if(result.isNotEmpty())error=result;}}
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
            const auto now=juce::Time::getMillisecondCounterHiRes();
            maxPumpGap=std::max(maxPumpGap,now-previousPump);previousPump=now;
            if(phaseKEnabled && phaseKSamples && now>=nextSample)
            {
                const auto tracked=sync.status();
                const auto device=hardware?hardware->state():std::shared_ptr<const engine::DeviceState>{};
                auto connections=array();
                const auto current=bridge.clusterStatus();
                if(const auto* nodes=current["nodes"].getArray())
                    for(const auto& node:*nodes)connections.append(object({
                        {"connected",bool(node["online"])},{"rtt_ms",node["rttMs"]},{"wire",node["wireMajor"]}}));
                phaseKSamples<<juce::JSON::toString(object({{"time_ms",now-started},{"gui_pump_max_gap_ms",maxPumpGap},{"cpu_seconds",cpuSeconds()},
                    {"device_rate",device?device->config.sampleRate:0.0},{"device_frames",device?device->config.bufferSize:0},
                    {"local_dsp",phaseK::controls(commands)},{"processing",tracked["processing"]},{"live",tracked["liveAudio"]},
                    {"transport",tracked["transport"]},{"network",connections}}),true,17)<<'\n'<<std::flush;
                nextSample=now+1000;
            }
            if(now-lastReport>(compact?2000:phaseKEnabled?500:100))
            {
                if(audioTrace.is_open())sync.drainQaAudioTrace(audioTrace);
                writeQa(output/"status.json",state());lastReport=now;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        writeQa(output/"final.json",state());callback.request_stop();callback.join();
        if(audioTrace.is_open()){sync.drainQaAudioTrace(audioTrace);audioTrace.flush();require(audioTrace.good(),"Write isolated audio trace");}
        bridge.shutdown();diagnostics::shutdown();require(stop,"QA controller deadline exceeded");std::cout<<"C38_QA_ENDPOINT_PASS\n";return true;
    }
    catch(const std::exception& e){if(!output.empty())writeQa(output/"failure.json",object({{"error",juce::String::fromUTF8(e.what())}}));std::cerr<<e.what()<<'\n';return false;}
}
