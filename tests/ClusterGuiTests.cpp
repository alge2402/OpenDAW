#include <opendaw/ui/MainComponent.h>
#include "ClusterGuiTests.h"
#include <opendaw/ui/ClusterSettings.h>
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/devices/JuceAudioService.h>
#include "WaveFixtures.h"
#include <cmath>
#include <thread>
#include <iostream>
#include "ClusterLanAcceptance.h"
#include "ClusterArrangerCases.h"
#include "ClusterMasterGuiCases.h"
#include "ClusterPerformanceNative.h"
#include "ClusterC38Native.h"
#include "ClusterC38EditorReentrant.h"
#include "ClusterC39GuiTests.h"
#include "ClusterC2LanAcceptance.h"
#include "ClusterC3LanAcceptance.h"
namespace opendaw::ui
{
struct ClusterSettingsTestAccess
{
    static bool initialized(ClusterSettings& p){return p.initialized_;}
    static bool c3Controls(ClusterSettings& p){return p.role_.getNumItems()==3&&p.roleApply_.isVisible()&&p.workerStart_.isVisible()&&p.workerStop_.isVisible()&&p.workerRestart_.isVisible()&&p.slots_.isVisible()&&p.cpu_.isVisible()&&p.ram_.isVisible()&&p.totalRam_.isVisible();}
    static void selectRole(ClusterSettings& p,int role){p.role_.setSelectedId(role,juce::dontSendNotification);p.roleApply_.onClick();}
    static bool c2Controls(ClusterSettings& p){p.tabs_.setCurrentTabIndex(1);return p.execution_.getNumItems()==3&&p.execution_.getSelectedId()==1&&p.analysis_.isVisible()&&p.render_.isVisible()&&p.cancel_.isVisible()&&p.retry_.isVisible()&&p.save_.isVisible();}
    static void c2CancelFirst(ClusterSettings& p){p.timerCallback();p.jobs_.setSelectedId(1,juce::dontSendNotification);p.cancel_.onClick();}
    static void c2RetryFirst(ClusterSettings& p){p.timerCallback();p.jobs_.setSelectedId(1,juce::dontSendNotification);p.retry_.onClick();}
    static juce::String text(ClusterSettings& p){p.timerCallback();return p.status_.getText();}
    static void invalidPair(ClusterSettings& p){p.card_.setText("{}");p.add_.onClick();}
    static void pair(ClusterSettings& p,const bridge::Json& card,const juce::String& ip)
    {p.card_.setText(bridge::encode(card),false);p.address_.setText(ip,false);p.fingerprint_.setText(card["sha256"].toString(),false);p.invalidatePairing();p.independent_.setToggleState(true,juce::dontSendNotification);p.add_.onClick();}
    static void pairingCase(ClusterSettings&,bridge::Bridge&,const juce::String&,const std::filesystem::path&);
    static void multiCase(ClusterSettings&,bridge::Bridge&,const juce::String&,const std::filesystem::path&);
    static void savePairingCase(ClusterSettings&,bridge::Bridge&,const juce::String&,const std::filesystem::path&);
    static bool p4Lan(const std::filesystem::path&);
    static void nativeSave(ClusterSettings& p){p.savePairing_.onClick();}
    static bool nativeSavePending(ClusterSettings& p){return p.pairingSavePending_;}
    static juce::String nativeSaveName(ClusterSettings& p){return p.pairingFileName(juce::SystemStats::getComputerName(),p.bridge_.clusterHostSettings().role);}
    static juce::String nativeSaveError(ClusterSettings& p){return p.localError_;}
    static void activate(ClusterSettings& p,const bridge::cluster::LanInterface& selected)
    {
        for(std::size_t i=0;i<p.interfaces_.size();++i)if(p.interfaces_[i].name==selected.name&&p.interfaces_[i].address==selected.address)p.interface_.setSelectedId(int(i+1),juce::dontSendNotification);
        p.enabled_.setToggleState(true,juce::dontSendNotification);p.reviewed_.setToggleState(true,juce::dontSendNotification);p.port_.setText("47500");p.subnets_.setText("192.168.50.21/32, 192.168.50.27/32");p.apply_.onClick();
    }
    static void action(ClusterSettings& p,int peer,int action){p.timerCallback();p.nodes_.setSelectedId(peer+1,juce::dontSendNotification);p.peerAction(action);}
    static void selectId(ClusterSettings& p,const juce::String& id){p.timerCallback();const auto i=std::find(p.nodeIds_.begin(),p.nodeIds_.end(),id);if(i==p.nodeIds_.end())throw std::runtime_error("Expected GUI node identity");p.nodes_.setSelectedId(int(i-p.nodeIds_.begin())+1,juce::dontSendNotification);}
    static void allow(ClusterSettings& p){p.allowPeer_.onClick();}
    static void selectedAction(ClusterSettings& p,int action){p.peerAction(action);}
};
}
#include "ClusterPairingGuiCases.h"
#include "ClusterMultiGuiCases.h"
#include "ClusterPairingSaveCases.h"
#include "ClusterPairingP4Lan.h"
#include "ClusterC32LanAcceptance.h"
#include "ClusterBcdLanAcceptance.h"
namespace
{
class PairingSaveNativeSmoke;
std::shared_ptr<PairingSaveNativeSmoke> pairingSaveNativeSmoke;
// Native OS dialogs need the normal application event loop. A nested test
// loop can delay Win32 COM completion and does not represent ordinary use.
class PairingSaveNativeSmoke final:private juce::Timer
{
    std::filesystem::path root_;
    opendaw::engine::AudioEngine audio_;
    opendaw::control::CommandService commands_;
    opendaw::bridge::Bridge bridge_;
    opendaw::ui::ClusterSettings panel_;
    std::function<void(bool)> done_;
    opendaw::bridge::Json card_;
    juce::int64 deadline_=juce::Time::currentTimeMillis()+60000;
    bool launched_{};
    bool nativeCancel_{};
#if JUCE_MAC
    bool nativeCancelDone_{};

#endif
    void write(const char* name,const opendaw::bridge::Json& value)
    {const auto native=(root_/name).u8string();juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(native.c_str()))).replaceWithText(opendaw::bridge::encode(value));}
    void finish(bool ok)
    {
        stopTimer();write("native-smoke-complete.json",opendaw::bridge::object({{"passed",ok},{"error",opendaw::ui::ClusterSettingsTestAccess::nativeSaveError(panel_)}}));
        juce::MessageManager::callAsync([done=std::move(done_),ok]{pairingSaveNativeSmoke.reset();done(ok);});
    }
    void timerCallback()override
    {
        if(juce::Time::currentTimeMillis()>deadline_){finish(false);return;}
        if(!launched_)
        {
            if(!opendaw::ui::ClusterSettingsTestAccess::initialized(panel_))return;
            card_=bridge_.clusterService().pairingCard();panel_.addToDesktop(juce::ComponentPeer::windowHasTitleBar);panel_.setVisible(true);panel_.toFront(true);
            opendaw::ui::ClusterSettingsTestAccess::nativeSave(panel_);launched_=true;
            const auto path=root_.u8string();write("native-dialog-ready.json",opendaw::bridge::object({{"root",juce::String::fromUTF8(reinterpret_cast<const char*>(path.c_str()))},{"filename",opendaw::ui::ClusterSettingsTestAccess::nativeSaveName(panel_)},{"nativeAvailable",juce::FileChooser::isPlatformDialogAvailable()},{"card",card_}}));return;
        }
#if JUCE_MAC
        if(nativeCancel_&&!nativeCancelDone_)nativeCancelDone_=cancelPairingSaveNativePanel();
#endif
        if(!opendaw::ui::ClusterSettingsTestAccess::nativeSavePending(panel_))
            finish(opendaw::ui::ClusterSettingsTestAccess::nativeSaveError(panel_).isEmpty()&&opendaw::bridge::encode(card_)==opendaw::bridge::encode(bridge_.clusterService().pairingCard()));
    }
public:
    PairingSaveNativeSmoke(std::filesystem::path root,std::function<void(bool)> done,bool cancel):root_(std::move(root)),commands_(audio_,root_/"instruments",root_/"samplers"),bridge_(commands_,root_/"cluster-node-id"),panel_(bridge_),done_(std::move(done)),nativeCancel_(cancel){startTimer(20);}
};
}
void startPairingSaveNativeTest(const juce::StringArray& args,std::function<void(bool)> done)
{
    const auto i=args.indexOf("--pairing-save-native-test");if(i<0||i+1>=args.size()){done(false);return;}
    const auto root=std::filesystem::absolute(std::filesystem::u8path(args[i+1].unquoted().toStdString()));std::filesystem::create_directories(root);
    pairingSaveNativeSmoke=std::make_shared<PairingSaveNativeSmoke>(root,std::move(done),args.contains("--native-save-cancel"));
}
bool runClusterGuiTests(const juce::StringArray& args)
{
    using namespace opendaw;using namespace bridge;
    try
    {
        const auto index=args.indexOf("--cluster-test");if(index<0||args.size()<index+3)throw std::runtime_error("cluster case and root required");
        if(args[index+1].unquoted()=="lan_c38" || args[index+1].unquoted()=="lan_c38_prepare")return runClusterC38Lan(args);
        const auto mode=args[index+1].unquoted();if(mode=="lan_p4")return ui::ClusterSettingsTestAccess::p4Lan(std::filesystem::absolute(std::filesystem::u8path(args[index+2].unquoted().toStdString())));if(mode=="lan_c34_bcd")return opendaw::bcdacceptance::run(std::filesystem::absolute(std::filesystem::u8path(args[index+2].unquoted().toStdString())));if(mode=="lan_c33")return ui::ArrangerClusterTestAccess::runLan(std::filesystem::absolute(std::filesystem::u8path(args[index+2].unquoted().toStdString())));if(mode=="lan_c32")return opendaw::c32acceptance::run(std::filesystem::absolute(std::filesystem::u8path(args[index+2].unquoted().toStdString())));if(mode=="lan_c3")return opendaw::c3acceptance::run(std::filesystem::absolute(std::filesystem::u8path(args[index+2].unquoted().toStdString())),[]{juce::MessageManager::getInstance()->runDispatchLoopUntil(10);})==0;if(mode=="lan_c2")return runClusterC2LanAcceptance(args);if(mode=="lan_existing")return runClusterExistingAcceptance(args);const auto requestedRoot=std::filesystem::absolute(std::filesystem::u8path(args[index+2].unquoted().toStdString()));const auto root=mode=="lan"?requestedRoot:requestedRoot/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);
        if(mode.startsWith("c39_"))return runC39Tests(mode,root);
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio,root/"instruments",root/"samplers");Bridge bridge(commands,root/"cluster-node-id");
        const auto revision=commands.snapshot().revision;bridge.setPolicy({true,false,false,false,{}});
        Request request;request.clientId="cluster-reader";request.requestId="cluster-read-1";request.name="get_application_info";request.arguments=object({});auto pending=bridge.post(requestJson(request));bridge.pump();const auto info=pending->wait();
        if(!bool(info["ok"])||info["data"]["cluster_status"]["state"].toString()!="Disabled"||int(info["data"]["tool_count"])!=int(tools().size()) || !tool("cluster_list_hosts"))
        {std::cerr<<"Cluster fixture initial MCP response: "<<encode(info)<<'\n';throw std::runtime_error("Read-only MCP returns disabled status and the complete compatible C3.9 catalog");}
        if(mode!="lan"&&std::filesystem::exists(root/"cluster-c1"))throw std::runtime_error("MCP read must not initialize keys, trust or networking");
        if(mode=="c3_7_navigation"){ui::MainComponent main(commands,root/"workspace.json");return main.runClusterRemoteNavigationTest();}
        if(mode=="c3_8_e_reentrant")return runC38EditorReentrancyTest();
        if(mode=="mcp_read")return true;
        if(mode=="c3_8_d_native"){if(args.size()<index+5)throw std::runtime_error("Exact native instrument/effect paths required");return tests::c34::nativeHostControl(root,args[index+3].unquoted(),args[index+4].unquoted());}
        if(mode=="c3_8_e_native"){if(args.size()<index+5)throw std::runtime_error("Exact native instrument/effect paths required");return tests::c34::nativeHostControl(root,args[index+3].unquoted(),args[index+4].unquoted(),true);}
        if(mode=="c3_4_d_native"){if(args.size()<index+5)throw std::runtime_error("Exact native instrument/effect paths required");return tests::c34::nativePerformance(root,args[index+3].unquoted(),args[index+4].unquoted());}
        if(mode=="c3_5_hotfix_mute"){ui::MixerView view(commands);view.setSize(1000,550);return view.runMuteHotfixSmokeTest();}
        if(mode=="c3_4_d_gui"){ui::ArrangerView view(commands);ui::ArrangerClusterTestAccess::run34(view,bridge,"performance",root);return true;}
        if(mode.startsWith("c3_4_a_")){ui::ArrangerView view(commands);ui::ArrangerClusterTestAccess::run34(view,bridge,mode.substring(7),root);return true;}
        if(mode.startsWith("c3_3_")){ui::ArrangerView view(commands);ui::ArrangerClusterTestAccess::run(view,bridge,mode.substring(5),root);return true;}
        ui::ClusterSettings panel(bridge);panel.setVisible(true);
        for(int n=0;n<1000&&!ui::ClusterSettingsTestAccess::initialized(panel);++n)juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
        if(!ui::ClusterSettingsTestAccess::initialized(panel))throw std::runtime_error("GUI observes background identity initialization");
        if(mode.startsWith("pairing_save_")){ui::ClusterSettingsTestAccess::savePairingCase(panel,bridge,mode.substring(13),root);return true;}
        if(mode.startsWith("c3_1_")){ui::ClusterSettingsTestAccess::pairingCase(panel,bridge,mode.substring(5),root);return true;}
        if(mode.startsWith("c3_2_")){ui::ClusterSettingsTestAccess::multiCase(panel,bridge,mode.substring(5),root);return true;}
        if(mode=="c3_gui")
        {
            if(!ui::ClusterSettingsTestAccess::c3Controls(panel))throw std::runtime_error("Integrated role and worker controls visible");
            const auto fingerprint=bridge.clusterService().pairingCard()["sha256"];const auto nodeId=bridge.localNodeId();
            juce::LookAndFeel::getDefaultLookAndFeel().setUsingNativeAlertWindows(false);
            for(const auto role:{3,1,2,1})
            {
                ui::ClusterSettingsTestAccess::selectRole(panel,role);
                auto wait=[&](auto predicate){for(int n=0;n<1000;++n){juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(predicate())return;}throw std::runtime_error("C3 GUI role confirmation deadline");};
                wait([&]{return juce::Component::getCurrentlyModalComponent()!=nullptr;});
                auto* confirmation=dynamic_cast<juce::AlertWindow*>(juce::Component::getCurrentlyModalComponent());if(!confirmation||!confirmation->getButton(juce::String::fromUTF8("Bestätigen")))throw std::runtime_error("Explicit local role confirmation required");
                confirmation->getButton(juce::String::fromUTF8("Bestätigen"))->triggerClick();wait([&]{return int(bridge.clusterHostSettings().role)==role-1&&ui::ClusterSettingsTestAccess::initialized(panel);});
                if(bridge.localNodeId()!=nodeId||bridge.clusterService().pairingCard()["sha256"]!=fingerprint||commands.snapshot().revision!=revision||bool(bridge.clusterStatus()["listening"]))throw std::runtime_error("GUI role switch preserves project, node and pin and requires explicit network start");
            }
            return true;
        }
        if(mode=="c2_gui")
        {
            if(!ui::ClusterSettingsTestAccess::c2Controls(panel)||!ui::ClusterSettingsTestAccess::text(panel).contains("C2-Jobs"))throw std::runtime_error("C2 execution, job and result controls visible");
            const auto source=root/"gui-c2.wav";fixtures::wave(source,48000,1,std::vector<float>(48000*20,.1f));cluster::JobRequest request;request.type="analysis";request.worker="local";request.inputs={source};request.parameters=object({{"pitch",false}});auto& jobs=bridge.clusterJobs();const auto id=jobs.submit(request);if(id.isEmpty())throw std::runtime_error("GUI local job accepted");
            auto wait=[&](auto condition,const char* why){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(60);while(std::chrono::steady_clock::now()<end){juce::MessageManager::getInstance()->runDispatchLoopUntil(10);if(condition())return;}throw std::runtime_error(why);};
            wait([&]{return jobs.get(id).isObject();},"C2 job reaches GUI snapshot");ui::ClusterSettingsTestAccess::c2CancelFirst(panel);wait([&]{return jobs.get(id)["state"].toString()=="Cancelled";},"GUI cancellation takes effect");ui::ClusterSettingsTestAccess::c2RetryFirst(panel);wait([&]{const auto rows=jobs.status()["jobs"];if(rows.size()!=2)return false;for(const auto& row:*rows.getArray())if(row["jobId"].toString()!=id)return row["state"].toString()=="Completed";return false;},"GUI local retry completes real analyzer child");
            const auto bad=root/"private-sensitive-audio";std::ofstream(bad)<<"unknown audio content";request.inputs={bad};const auto failed=jobs.submit(request);
            wait([&]{return jobs.get(failed)["state"].toString()=="Failed";},"GUI input failure becomes terminal");const auto text=ui::ClusterSettingsTestAccess::text(panel);
            if(!text.contains(juce::String::fromUTF8("Audioformat nicht unterstützt"))||!text.contains("decoding")||!text.contains(failed)||text.contains("private-sensitive-audio"))throw std::runtime_error("GUI shows safe specific error, phase and job ID");
            if(commands.snapshot().revision!=revision)throw std::runtime_error("C2 GUI preserves project revision");return true;
        }
        if(mode=="lan")
        {
            // Explicitly invoked live acceptance harness, never a default CTest.
            // Uses real local GUI controls and the actual trust confirmation,
            // with public fixture cards read over the authenticated admin channel.
            auto& service=bridge.clusterService();
            auto write=[&](const char* name,const Json& json){juce::File file(juce::String::fromUTF8((root/name).string().c_str()));if(!file.replaceWithText(encode(json)))throw std::runtime_error("write LAN evidence");};
            auto pumpUntil=[&](auto done,const char* reason,int seconds=30){const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);while(std::chrono::steady_clock::now()<deadline){juce::MessageManager::getInstance()->runDispatchLoopUntil(10);if(done())return;}write("failed-status.json",service.status());throw std::runtime_error(reason);};
            write("controller-card.json",service.pairingCard());
            juce::LookAndFeel::getDefaultLookAndFeel().setUsingNativeAlertWindows(false);
            for(const auto& entry:{std::pair{"linux-card.json","192.168.50.21"},std::pair{"mac-card.json","192.168.50.27"}})
            {
                juce::File file(juce::String::fromUTF8((root/entry.first).string().c_str()));Json card;if(!decode(file.loadFileAsString(),card))throw std::runtime_error("Missing public worker acceptance card");
                const auto previous=service.configuration().peers.size();ui::ClusterSettingsTestAccess::pair(panel,card,entry.second);
                pumpUntil([&]{return juce::Component::getCurrentlyModalComponent()!=nullptr;},"GUI trust confirmation must open");
                auto* confirmation=dynamic_cast<juce::AlertWindow*>(juce::Component::getCurrentlyModalComponent());if(!confirmation||!confirmation->getButton("Vertrauen"))throw std::runtime_error("Local GUI trust button required");
                confirmation->getButton("Vertrauen")->triggerClick();pumpUntil([&]{return service.configuration().peers.size()==previous+1;},"Local GUI confirmation saves explicit peer trust");
            }
            const auto interfaces=bridge::cluster::lanInterfaces();const auto selected=std::find_if(interfaces.begin(),interfaces.end(),[](const auto& i){return i.address=="192.0.2.20";});if(selected==interfaces.end())throw std::runtime_error("Actual WindowsMaster LAN address must still match acceptance setup");
            ui::ClusterSettingsTestAccess::activate(panel,*selected);pumpUntil([&]{return bool(service.status()["listening"]);},"Selected LAN controller listener");
            for(int peer=0;peer<2;++peer){ui::ClusterSettingsTestAccess::action(panel,peer,1);pumpUntil([&]{return service.configuration().peers[std::size_t(peer)].enabled;},"GUI node connection enabled");}
            write("listening.json",service.status());
            auto countOnline=[&]{const auto rows=service.status()["nodes"];int count=0;if(rows.isArray())for(const auto& row:*rows.getArray())if(bool(row["online"]))++count;return count;};
            pumpUntil([&]{return countOnline()==2;},"Both real LAN workers must authenticate",180);write("connected.json",service.status());
            devices::JuceAudioService device(*audio);commands.setDeviceController(&device);
            if(!device.request(engine::DeviceAction::start))throw std::runtime_error("Request actual audio device");
            pumpUntil([&]{const auto state=device.state();return state&&(state->phase==engine::DevicePhase::running||state->phase==engine::DevicePhase::failed);},"Audio device settles");
            const auto deviceState=device.state();Json audioEvidence=object({{"deviceRunning",deviceState&&deviceState->phase==engine::DevicePhase::running},{"humanListening",false}});
            if(deviceState&&deviceState->phase==engine::DevicePhase::running)
            {
                std::vector<float> pcm(48000);for(std::size_t n=0;n<pcm.size();++n)pcm[n]=.003f*float(std::sin(double(n)*6.283185307179586*220/48000));fixtures::wave(root/"lan-audio-qa.wav",48000,1,pcm);
                const auto track=commands.execute(control::AddTrack{model::TrackKind::audio,"LAN acceptance fixture"});if(!track.ok()||!commands.execute(control::ImportWav{track.id,root/"lan-audio-qa.wav",{1,1,0}}).ok())throw std::runtime_error("Isolated audio fixture");
                commands.execute(control::SetLoopRegion{0,1920});commands.execute(control::SetLoopEnabled{true});commands.execute(control::Play{});
                pumpUntil([&]{const auto t=audio->telemetry();return t.playing&&(t.peakLeft>0||t.peakRight>0);},"Real device playback produces PCM while LAN connected");
                audioEvidence.getDynamicObject()->setProperty("backend",juce::String(deviceState->config.backend));audioEvidence.getDynamicObject()->setProperty("device",juce::String(deviceState->config.outputDevice));audioEvidence.getDynamicObject()->setProperty("pcmObserved",true);
            }
            const auto clusterRevision=commands.snapshot().revision;
            const auto observeEnd=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(std::chrono::steady_clock::now()<observeEnd)juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
            write("heartbeat.json",service.status());write("audio.json",audioEvidence);
            for(int peer=0;peer<2;++peer)
            {
                ui::ClusterSettingsTestAccess::action(panel,peer,2);pumpUntil([&]{return !bool(service.status()["nodes"][peer]["online"]);},"GUI disconnect is really offline");write(peer==0?"linux-disconnected.json":"mac-disconnected.json",service.status());
                ui::ClusterSettingsTestAccess::action(panel,peer,1);pumpUntil([&]{return bool(service.status()["nodes"][peer]["online"]);},"Real worker reconnect after GUI connect",90);
            }
            write("reconnected.json",service.status());write("ready-worker-stop.json",object({{"ready",true}}));
            pumpUntil([&]{return countOnline()==0;},"Both worker exits must become offline",120);write("workers-offline.json",service.status());
            if(commands.snapshot().revision!=clusterRevision)throw std::runtime_error("Heartbeats, GUI connection and worker exits do not edit the project");
            commands.execute(control::Stop{});device.request(engine::DeviceAction::stop);pumpUntil([&]{return device.state()->phase==engine::DevicePhase::closed;},"Stop acceptance audio device");commands.setDeviceController(nullptr);
            auto disabled=service.configuration();disabled.enabled=false;service.configure(disabled);pumpUntil([&]{return !bool(service.status()["listening"]);},"Controller stops LAN listener");write("complete.json",object({{"passed",true},{"actualTcpTls",true},{"localGuiTrust",true},{"audio",audioEvidence},{"projectRevisionUnchanged",true}}));return true;
        }
        if(!ui::ClusterSettingsTestAccess::text(panel).contains("Disabled"))throw std::runtime_error("GUI shows actual disabled snapshot");
        ui::ClusterSettingsTestAccess::invalidPair(panel);if(!bridge.clusterService().configuration().peers.empty())throw std::runtime_error("Invalid local pairing must not grant trust");
        if(mode=="realtime")
        {
            if(!audio->prepare(48000))throw std::runtime_error("existing audio engine prepare");float left[256]{},right[256]{};
            std::thread worker([&]{for(int n=0;n<1000;++n)bridge.clusterService().configure({});});
            for(int n=0;n<2000;++n)audio->render(left,right,256);worker.join();
            for(float x:left)if(x!=0)throw std::runtime_error("Status service must not inject PCM");
        }
        if(commands.snapshot().revision!=revision||commands.snapshot().dirty)throw std::runtime_error("Cluster GUI/status never modifies project state");
        const auto image=panel.createComponentSnapshot(panel.getLocalBounds());juce::File file(juce::String::fromUTF8((root/"cluster-panel.png").string().c_str()));auto stream=file.createOutputStream();if(stream)juce::PNGImageFormat().writeImageToStream(image,*stream);
        return true;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return false;}
}

