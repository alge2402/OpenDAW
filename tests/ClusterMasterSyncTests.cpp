#include <opendaw/bridge/ClusterMasterSync.h>
#include <opendaw/bridge/ClusterJobs.h>
#include <opendaw/bridge/ClusterHost.h>
#include "../src/bridge/ClusterSharedAssets.h"
#include "../src/bridge/ClusterTransport.h"
#include <opendaw/control/ProjectFile.h>
#include <opendaw/engine/RenderGraph.h>
#include "ClusterC32Fixture.h"
#include "WaveFixtures.h"
#include <iostream>
#include <fstream>

using namespace opendaw;
using namespace opendaw::control;
using namespace opendaw::model;
using namespace opendaw::bridge;
using namespace opendaw::bridge::cluster;
#include "ClusterMasterFixture.h"
using namespace opendaw::tests::c34;

#include "ClusterPerformanceCases.h"
#include "ClusterHotfixCases.h"
#include "ClusterMeterCases.h"
#include "ClusterC37AudioCases.h"
#include "ClusterC37RemoteCases.h"
#include "ClusterC38Cases.h"
#include "ClusterC38SoundFonts.h"
#include "ClusterC38Plugins.h"
#include "ClusterC38Editors.h"
#include "ClusterC38Coupling.h"
#include "Hotfix1BindingCases.h"
#include "C310OwnerCases.h"
#include "C310RecoveryCases.h"
#include "C310Hotfix2RestartCases.h"
#include "C310Hotfix3WorkerCases.h"
#include "C310Hotfix5Cases.h"
#include "C310Hotfix6Cases.h"
#include "C310Hotfix7Cases.h"
static void c312AudioStart(const std::filesystem::path& root)
{
    auto audio=std::make_unique<engine::AudioEngine>();
    CommandService commands(*audio);
    const auto host=run(commands,AddTrack{TrackKind::clusterHost,"QA live worker"});
    const auto peer=juce::Uuid().toString();
    ClusterAssignment assignment;
    assignment.mode=ClusterExecution::worker;
    assignment.nodeId=peer.toStdString();
    run(commands,ConfigureClusterTrack{host,assignment,{}});
    run(commands,MixerTransaction{{SetClusterPlayback{host,{ClusterPlaybackMode::live,{}}}}});
    check(audio->prepare(48000),"Master audio prepared");
    auto graph=std::make_unique<engine::RenderGraph>();
    graph->clusterLiveTracks={host};
    auto& stream=audio->clusterStream();
    std::uint64_t clock=1'000'000;
    std::uint64_t connection=11;
    juce::String phase="pcmPrefill",problem;
    const auto setRoute=[&](bool online)
    {
        const std::array routes{engine::ClusterAudioRoute{host,online?connection:0,online}};
        stream.publishRoutes(routes);
        stream.begin(*graph,false);
    };
    setRoute(true);
    TransportSync transport(commands,juce::Uuid().toString(),false,root/"transport",
        [](const auto&,const auto&){return true;},[&](ObjectId)
        {return TransportSync::AudioRoute{phase,problem,connection,stream.routeEpoch(host)};},[&]{return clock;});
    transport.peers({{peer,"initial",true}});
    const auto tick=[&](std::uint64_t elapsed){clock+=elapsed;transport.pump();};
    const auto status=[&]{return transport.status();};
    const auto begin=[&]
    {
        run(commands,Play{});
        check(bool(status()["waitingForWorkerAudio"]),"Play is pending until current PCM prefill");
        return status()["audioStart"]["operation"].toString();
    };
    const auto pcm=[&]
    {
        for(int block=0;block<40;++block)
        {
            for(unsigned frame=0;frame<engine::clusterBlockFrames;++frame)stream.mix(*graph,0,false,{});
            engine::ClusterAudioRequest request;
            while(stream.request(request))
            {
                engine::ClusterAudioBlock reply{request.track,request.epoch,request.frame};
                reply.connection=request.connection;
                check(stream.receive(reply),"Current PCM route accepts reply");
            }
        }
        check(stream.state(host)==engine::ClusterAudioState::ready,"Three current blocks warm the stream");
    };

    const auto deadlineOperation=begin();
    const auto priorEpoch=stream.routeEpoch(host);
    stream.reset();
    check(stream.routeEpoch(host)!=priorEpoch,"Live prefill can publish a new epoch on the same connection");
    pcm();
    tick(8'000'000);
    check(bool(status()["playing"]) && status()["error"].toString().isEmpty(),"Ready wins at the original deadline");
    check(status()["audioStart"]["operation"].toString()==deadlineOperation,"Ready uses the waiting request");
    run(commands,Stop{});

    phase="workerGraphFailed";problem="pluginUnavailable";
    begin();
    tick(8'000'000);
    check(status()["error"].toString()=="clusterAudioStartFailed","Known current worker failure cannot be hidden behind old buffered PCM");
    phase="pcmPrefill";problem.clear();tick(1);

    ++connection;setRoute(true);
    auto operation=begin();
    phase="workerGraphBuilding";
    tick(8'000'000);
    check(bool(status()["audioStart"]["extended"]) && bool(status()["waitingForWorkerAudio"]),"Confirmed graph build gets one extension");
    pcm();
    tick(2'000'000);
    check(bool(status()["playing"]) && status()["audioStart"]["operation"].toString()==operation,"Delayed PCM starts only the same command");
    run(commands,Stop{});

    ++connection;setRoute(true);
    operation=begin();
    tick(8'000'000);
    tick(8'000'000);
    check(status()["error"].toString()=="clusterAudioStartTimeout" && !bool(status()["waitingForWorkerAudio"]),"Start with no PCM stops at the hard limit");
    pcm();tick(1);
    check(!bool(status()["playing"]) && status()["error"].toString().isEmpty(),"Late PCM clears the active warning without replaying Play");
    check(status()["audioStart"]["operation"].toString()==operation,"Expired request retained for diagnosis");

    ++connection;setRoute(true);
    phase="workerGraphFailed";problem="pluginUnavailable";begin();
    tick(8'000'000);
    check(status()["error"].toString()=="clusterAudioStartFailed" && !bool(status()["audioStart"]["extended"]),"Worker graph failure reports its cause without extension");
    phase="workerGraphReady";problem.clear();begin();
    run(commands,Stop{});
    pcm();tick(1);
    check(!bool(status()["playing"]) && status()["audioStart"]["outcome"].toString()=="clusterAudioStartCancelled","Stop cancels a waiting Play");

    ++connection;setRoute(true);
    begin();
    phase="workerOffline";setRoute(false);tick(1);
    check(status()["error"].toString()=="clusterAudioWorkerDisconnected" && !bool(status()["waitingForWorkerAudio"]),"Offline route cancels immediately");
    phase="pcmPrefill";++connection;setRoute(true);
    operation=begin();
    ++connection;setRoute(true);pcm();tick(1);
    check(!bool(status()["playing"]) && status()["audioStart"]["outcome"].toString()=="clusterAudioStartCancelled","New authenticated connection cannot complete the old Play");
    check(status()["audioStart"]["operation"].toString()==operation,"New connection leaves the old operation cancelled");
    run(commands,Play{});
    check(bool(status()["playing"]),"Explicit Play works after reconnect");
}

int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"Case and isolated QA path required");
        const std::string mode=argv[1];
        const auto root=std::filesystem::absolute(argv[2])/juce::Uuid().toString().toStdString();
        if(mode=="c312_audio_start"){c312AudioStart(root);return 0;}
        Pair p(root);
        std::unique_ptr<c32test::Fixture> tls;
        std::unique_ptr<engine::AudioEngine> extraAudio;std::unique_ptr<CommandService> extraCommands;std::unique_ptr<MasterSync> extraSync;std::shared_ptr<MasterSyncWire> other;const auto extraNode=juce::Uuid().toString();
        if(mode=="h7_tls" || mode=="h6_tls" || mode=="c38_remote_tls" || mode=="c38_catalog_tls" || mode=="c37_audio_worker_tls" || mode=="c37_audio_master_tls" || mode=="tls" || mode=="tracks_tls" || mode=="tracks_unicode" || mode=="tracks_multi" || mode=="content_tls" || mode=="content_large_tls" || mode=="content_multi" || mode=="performance_live_tls" || mode=="performance_live_multi")
        {
            std::filesystem::create_directory(p.root/"tls");
            p.direct=false;other=std::make_shared<MasterSyncWire>(true);
            tls=std::make_unique<c32test::Fixture>(p.root/"tls",std::array<juce::String,3>{p.masterId,p.workerId,extraNode},std::array<std::shared_ptr<Extension>,3>{p.mw,p.ww,other});
            p.networkDiagnostics=[&]{return object({{"master",tls->master.status()},{"worker",tls->a.status()}});};
            if(mode=="tracks_multi" || mode=="content_multi" || mode=="performance_live_multi")
            {
                extraAudio=std::make_unique<engine::AudioEngine>();extraCommands=std::make_unique<CommandService>(*extraAudio);extraSync=std::make_unique<MasterSync>(*extraCommands,extraNode,true,p.root/"third-conflicts",other);p.secondary=[&]{extraSync->pump();};
            }
        }
        if(mode=="initial_values")
        {
            p.host=run(p.master,AddTrack{TrackKind::clusterHost,"Already adjusted master"});ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=p.workerId.toStdString();run(p.master,ConfigureClusterTrack{p.host,assignment,{}});
            run(p.master,SetTrackMixerParameter{p.host,MixerParameter::volume,.5});run(p.master,SetTrackMixerParameter{p.host,MixerParameter::pan,-.625});run(p.master,SetTrackMixerParameter{p.host,MixerParameter::mute,1});run(p.master,MixerTransaction{{AddAutomationPoint{p.host,AutomationTarget::volume,1920,.75}}});
            run(p.worker,AddTrack{TrackKind::audio,"Unrelated"});p.bus=run(p.worker,AddTrack{TrackKind::submix,"Explicit target"});
            check(p.ms.offer(p.host).isEmpty(),"Offer preadjusted master");p.wait([&]{return p.ws.status()["offers"].size()==1;},"Preadjusted offer arrives");
            check(p.ws.accept(p.ws.status()["offers"][0]["id"].toString(),p.bus).isEmpty(),"Accept exact existing submix");
            p.wait([&]{return p.ws.channelState(p.bus)=="synchronized";},"First checkpoint is not a concurrent edit");
        }
        else if(!mode.starts_with("h7_") && !mode.starts_with("h5_") && !mode.starts_with("h6_") && mode!="c38_catalog_unbound" && mode!="c38_resource_replay" && !mode.starts_with("c38_coupling_") && !mode.starts_with("hotfix1_binding_"))p.link();
        if(tls)tls->both();
        if(mode.starts_with("h7_"))c310Hotfix7Case(p,mode);
        else if(mode.starts_with("h6_"))c310Hotfix6Case(p,mode);
        else if(mode.starts_with("h5_"))c310Hotfix5Case(p,mode);
        else if(mode.starts_with("h2_restart_"))c310Hotfix2RestartCase(p,mode);
        else if(mode.starts_with("c310_restart"))c310RecoveryCase(p,mode);
        else if(mode.starts_with("c310_owner_"))c310OwnerCase(p,mode);
        else if(mode=="c38_plugins")c38PluginModelCase(p);
        else if(mode=="c38_editors")c38EditorProtocolCase(p);
        else if(mode=="c38_remote_tls")
        {
            const auto session=c32test::node(tls->master,p.workerId)["sessionId"].toString();
            check(p.ms.selectRemoteHost(p.workerId).isEmpty(),"Select actual TLS remote host");
            p.wait([&]{return bool(p.ms.remoteStatus()["ready"]);},"Remote snapshot and display channel cross actual C1 dispatch",15000);
            const auto close=object({{"kind","editor-close"},{"request",juce::Uuid().toString()}});
            check(p.mw->send(p.workerId,close) && p.ww->send(p.masterId,close),"Queue negotiated editor control in both directions");
            p.wait([&]{return value(p.mw->meterDiagnostics()["editorJsonReceivedBytes"])>0 && value(p.ww->meterDiagnostics()["editorJsonReceivedBytes"])>0;},"Editor control crosses actual authenticated TLS dispatch");
            p.cycle(24);
            check(c32test::node(tls->master,p.workerId)["sessionId"].toString()==session && bool(p.ms.remoteStatus()["ready"]),"Lossy display/editor messages preserve the authenticated session");
        }
        else if(mode.starts_with("hotfix1_binding_"))hotfix1BindingCase(p,mode);
        else if(mode.starts_with("c38_coupling_"))c38CouplingCase(p,mode);
        else if(mode=="c38_resource_replay")c38ResourceReplayCase(p);
        else if(mode=="c38_catalog" || mode=="c38_catalog_unbound" || mode=="c38_catalog_tls")c38CatalogCase(p);
        else if(mode=="c310_h3_instruments")c310Hotfix3InstrumentCase(p);
        else if(mode=="c38_font_assign")c38FontAssignCase(p,false);
        else if(mode=="c38_font_restore")c38FontAssignCase(p,true);
        else if(mode=="c38_no_fallback")c38NoFallbackCase(p);
        else if(mode=="c38_missing")c38MissingMediaCase(p);
        else if(mode=="c38_waveform")c38WaveformCase(p);
        else if(mode=="c38_meters")c38MetersCase(p);
        else if(mode=="c37_duplicate_staging")c37DuplicateStagingCase(p);
        else if(mode=="c37_worker_master_audio")c37WorkerMasterAudioCase(p);
        else if(mode=="c37_remote_master" || mode=="c37_remote_worker")c37RemoteCase(p,mode=="c37_remote_worker");
        else if(mode=="c37_external_output")c37ExternalOutputCase(p);
        else if(mode=="c37_asset_progress")c37AssetProgressCase(p);
        else if(mode=="c37_asset_recovery")c37AssetRecoveryCase(p);
        else if(mode.starts_with("c37_audio_"))c37AudioCase(p,mode.starts_with("c37_audio_worker"));
        else if(mode=="hotfix_meter_wire")hotfixMeterWireCase(p);
        else if(mode=="hotfix_meters")hotfixMetersCase(p);
        else if(mode=="hotfix_mute")hotfixMuteCase(p);
        else if(mode=="hotfix_modes")hotfixModesCase(p);
        else if(mode=="hotfix_resume")hotfixModesCase(p,true);
        else if(mode=="hotfix_diagnostics")hotfixDiagnosticsCase(p);
        else if(mode=="hotfix_live_failure")hotfixModesCase(p,false,true);
        else if(mode=="tracks_parent")
        {
            for(auto kind:{TrackKind::audio,TrackKind::midi,TrackKind::submix})
            {
                const auto name="Master parent "+std::to_string(int(kind));
                const auto id=run(p.master,AddTrack{kind,name,p.host});
                check(p.track(p.master,id).clusterHostId==p.host && !p.track(p.master,id).submixId,"Master creation and cluster membership are atomic");
                run(p.master,Undo{});check(!p.named(p.master,name),"One undo removes grouped creation");run(p.master,Redo{});
                p.wait([&]{return p.named(p.worker,name)!=0;},"Master UI parent reaches worker without a separate assignment event");
                const auto other=p.named(p.worker,name);check(p.track(p.worker,other).submixId==p.bus,"Worker resolves its local parent identity");
                run(p.worker,RenameTrack{other,name+" edited"});p.wait([&]{return p.named(p.master,name+" edited")==id;},"Rename returns with stable local ID");
                run(p.master,DeleteTrack{id});p.wait([&]{return !p.named(p.worker,name+" edited");},"Grouped master deletion reaches worker");
                const auto workerName="Worker parent "+std::to_string(int(kind));
                const auto workerId=run(p.worker,AddTrack{kind,workerName,p.bus});
                p.wait([&]{return p.named(p.master,workerName)!=0;},"Worker creation uses the same parent command");
                run(p.worker,DeleteTrack{workerId});p.wait([&]{return !p.named(p.master,workerName);},"Worker deletion reaches master");
            }
            const auto nested=run(p.master,AddTrack{TrackKind::submix,"Nested parent",p.host});
            const auto child=run(p.master,AddTrack{TrackKind::midi,"Nested child",nested});
            p.wait([&]{return p.named(p.worker,"Nested child")!=0;},"Nested atomic parent creation synchronizes");
            check(p.track(p.worker,p.named(p.worker,"Nested child")).submixId==p.named(p.worker,"Nested parent"),"Nested routing maps differing local IDs");
            run(p.master,MixerTransaction{{SetSubmixParent{child,p.host}}});
            p.wait([&]{return p.track(p.worker,p.named(p.worker,"Nested child")).submixId==p.bus;},"Drag out of nested bus onto cluster root preserves shared membership");
        }
        else if(mode=="presentation")
        {
            run(p.master,MixerTransaction{{SetChannelColour{p.host,0xff123456}}});
            run(p.master,RenameTrack{p.host,"Shared group"});
            p.wait([&]{return p.wt().colour==0xff123456 && p.wt().name=="Shared group";},"Root group colour and name reach worker");
            run(p.worker,MixerTransaction{{SetChannelColour{p.bus,0xffabcdef}}});
            p.wait([&]{return p.mt().colour==0xffabcdef;},"Worker group colour reaches master");
            p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);
            run(p.worker,MixerTransaction{{SetChannelColour{p.bus,0xff456789}}});p.cycle();
            p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
            p.wait([&]{return p.mt().colour==0xff456789 && p.ms.channelState(p.host)=="synchronized";},"Offline group colour converges after reconnect");
            auto legacy=p.ww->capabilities();legacy["c34MasterSync"].getDynamicObject()->removeProperty("presentation");
            p.mw->disconnected(p.workerId);p.mw->connected(p.workerId,legacy);
            check(!p.mw->presentationSupported(p.workerId),"Legacy peers do not negotiate group presentation");
        }
        else if(mode=="automation_modes")
        {
            const auto child=run(p.master,AddTrack{TrackKind::midi,"Automation child",p.host});
            p.wait([&]{return p.named(p.worker,"Automation child")!=0;},"Automation child created");
            const auto other=p.named(p.worker,"Automation child");
            for(auto playback:{ClusterPlaybackMode::disabled,ClusterPlaybackMode::live,ClusterPlaybackMode::render})
            {
                check(p.ms.setPlayback(p.host,playback).isEmpty(),"Switch mode without detaching parameter binding");
                p.wait([&]{return p.wt().clusterPlayback.mode==playback;},"Playback mode converges");
                for(unsigned lane=0;lane<3;++lane)
                {
                    const auto target=AutomationTarget(lane);const double first=lane==1?-.5:lane==2?1:.5,changed=lane==1?.5:lane==2?0:1.;
                    for(bool root:{true,false})
                    {
                        const auto master=root?p.host:child,worker=root?p.bus:other;
                        const auto point=run(p.master,MixerTransaction{{AddAutomationPoint{master,target,960,first}}});
                        p.wait([&]{return p.track(p.worker,worker).automation[lane].points.size()==1;},"Volume/Pan/Mute point reaches worker in every mode");
                        check(p.track(p.worker,worker).automation[lane].visible,"First remote point reveals the ordinary editor lane");
                        const auto remote=p.track(p.worker,worker).automation[lane].points[0].id;
                        run(p.worker,MixerTransaction{{EditAutomationPoint{worker,target,remote,1920,changed}}});
                        p.wait([&]{const auto c=p.track(p.master,master).automation[lane].points;return c.size()==1 && c[0].id==point && c[0].tick==1920 && c[0].value==changed;},"Point edit returns with stable identity");
                        run(p.master,MixerTransaction{{DeleteAutomationPoint{master,target,point}}});
                        p.wait([&]{return p.track(p.worker,worker).automation[lane].points.empty();},"Point deletion converges in every mode");
                    }
                }
                p.wait([&]{return p.ms.channelState(child)=="synchronized" && p.ws.channelState(other)=="synchronized";},"Child status resolves confirmed binding independently of playback mode");
            }
        }
        else if(mode=="initial_values")
        {
            check(p.wt().mixer.volume==.5 && p.wt().mixer.pan==-.625 && p.wt().mixer.mute && p.wt().automation[0].points.size()==1,"Initial mixer and automation reach exact existing target");
            check(int(p.ws.status()["conflicts"])==0,"Negotiated optional fields create no false conflict");
            p.volume(p.worker,p.bus,.25);p.equal(.25);
        }
        else if(mode=="readiness")
        {
            auto node=object({{"online",true},{"registered",true},{"trusted",true},{"pairingState","Trusted"},{"nodeId",p.workerId},{"authenticatedNodeId",p.workerId},{"authorizedRole","worker"},{"authenticatedRole","worker"}});
            auto caps=object({{"version",jobVersion},{"worker",true},{"engineRevision",jobEngineRevision()}});
            check(computeReadiness(node,{})["computeState"].toString()=="Pending","Missing hello never implies version incompatibility");
            auto incomplete=caps.clone();incomplete.getDynamicObject()->removeProperty("engineRevision");check(computeReadiness(node,incomplete)["computeState"].toString()=="Pending","Delayed revision remains pending");
            check(bool(computeReadiness(node,caps)["computeCompatible"]),"Exact authenticated worker accepted");
            auto wrong=caps.clone();wrong.getDynamicObject()->setProperty("engineRevision","old-engine");check(computeReadiness(node,wrong)["computeReason"].toString()=="engineRevision","Real engine mismatch diagnosed");
            wrong=caps.clone();wrong.getDynamicObject()->setProperty("version",jobVersion+1);check(computeReadiness(node,wrong)["computeReason"].toString()=="jobVersion","Job version remains mandatory");
            node.getDynamicObject()->setProperty("authenticatedNodeId",p.masterId);check(!bool(computeReadiness(node,caps)["computeCompatible"]),"Compute never grants identity");
            node.getDynamicObject()->setProperty("online",false);check(computeReadiness(node,caps)["computeState"].toString()=="Offline","Disconnected capabilities never enable worker");
            caps.getDynamicObject()->setProperty("c34MasterSync",p.ww->capabilities()["c34MasterSync"]);
            Jobs jobs(p.root/"resource-readiness",p.masterId,false,{},{});jobs.connected(p.workerId,caps);
            const auto advertised=[&]{const auto rows=jobs.status()["workers"];return rows.isArray() && rows.size()==1?rows[0]["capabilities"]:Json();};
            auto update=[&](const Json& next){check(jobs.receive(p.workerId,object({{"type","c2"},{"version",jobVersion},{"op","resources"},{"capabilities",next}})),"Queue authenticated resource update");};
            auto resources=caps.clone();resources.getDynamicObject()->removeProperty("c34MasterSync");resources.getDynamicObject()->setProperty("freeSlots",1);update(resources);
            c32test::wait([&]{return advertised()["freeSlots"].isInt();},"Delayed resource announcement publishes");
            check(advertised()["c34MasterSync"].isObject(),"Resources retain negotiated MasterSync capabilities");
            auto foreign=resources.clone();foreign.getDynamicObject()->setProperty("engineRevision","changed-during-session");update(foreign);
            resources.getDynamicObject()->setProperty("freeSlots",0);update(resources);
            c32test::wait([&]{const auto actual=advertised();return actual["freeSlots"].isInt() && int(actual["freeSlots"])==0;},"Original compute identity remains usable after rejected mutation");
            check(advertised()["engineRevision"].toString()==jobEngineRevision(),"Resource updates cannot change compute identity");
        }
        else if(mode=="confirmed")
        {
            p.wait([&]{return p.ms.channelState(p.host)=="synchronized";},"Initial worker confirmation arrives");
            p.volume(p.master,p.host,.2);p.ms.pump();check(p.ms.channelState(p.host)=="syncing","Queued master state is not confirmed");
            p.transfer(p.mw,p.ww,p.workerId,p.masterId);p.ws.pump();check(p.wt().mixer.volume==.2 && p.ms.channelState(p.host)=="syncing","Worker applies before confirmation returns");
            p.transfer(p.ww,p.mw,p.masterId,p.workerId);p.ms.pump();check(p.ms.channelState(p.host)=="synchronized","Exact applied sequence confirms synchronization");
            p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
            check(p.ms.channelState(p.host)=="syncing","Previous session confirmation does not survive reconnect");
            p.wait([&]{return p.ms.channelState(p.host)=="synchronized";},"Existing reconnect reconfirms without duplicate channel");
        }
        else if(mode=="reassignment")
        {
            const auto stranger=juce::Uuid().toString();ClusterAssignment next;next.mode=ClusterExecution::worker;next.nodeId=stranger.toStdString();
            run(p.master,ConfigureClusterTrack{p.host,next,{}});p.ms.pump();check(p.ms.channelState(p.host)=="inactive","Changed assignment retires old channel");
            check(p.mt().clusterMaster.id.empty(),"Assignment atomically retires the saved binding");
            auto other=std::make_shared<MasterSyncWire>(true);p.mw->connected(stranger,other->capabilities());check(p.ms.offer(p.host).isEmpty(),"New authenticated worker gets its own offer");
            check(p.mt().clusterMaster.workerNode==stranger.toStdString(),"New offer retains exact assigned worker identity");
            p.volume(p.master,p.host,.2);p.cycle();check(p.wt().mixer.volume==1,"Retired worker receives no subsequent host edits");
        }
        else if(mode=="master" || mode=="tls") {p.volume(p.master,p.host,.5011872336272722);p.equal(.5011872336272722);p.volume(p.worker,p.bus,.25);p.equal(.25);}
        else if(mode=="worker") {p.volume(p.worker,p.bus,.4);p.equal(.4);}
        else if(mode=="pan_mute")
        {
            run(p.master,SetTrackMixerParameter{p.host,MixerParameter::pan,-.75});p.wait([&]{return p.wt().mixer.pan==-.75;},"Pan reaches actual worker submix");
            run(p.worker,SetTrackMixerParameter{p.bus,MixerParameter::mute,1});p.wait([&]{return p.mt().mixer.mute;},"Mute returns to proxy");
            run(p.master,SetTrackMixerParameter{p.host,MixerParameter::solo,1});
            p.cycle();
            check(p.mt().mixer.solo && p.mt().mixer.mute && p.wt().mixer.mute && !p.wt().mixer.solo,"Master return Solo is independent of coupled Mute");
            run(p.worker,SetTrackMixerParameter{p.bus,MixerParameter::solo,1});
            run(p.master,SetTrackMixerParameter{p.host,MixerParameter::solo,0});
            p.cycle();
            check(p.wt().mixer.solo && !p.mt().mixer.solo,"Worker bus Solo stays in its owner mix");
            p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);
            p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
            p.wait([&]{return p.ms.channelState(p.host)=="synchronized";},"Mixer reconnect reconfirms the channel");
            check(p.wt().mixer.solo && !p.mt().mixer.solo,"Reconnect preserves both independent Solo choices");
        }
        else if(mode=="automation" || mode=="identities" || mode=="range")
        {
            const auto local=run(p.master,MixerTransaction{{AddAutomationPoint{p.host,AutomationTarget::volume,12*3840,.5},AddAutomationPoint{p.host,AutomationTarget::volume,18*3840,.75}}});
            p.wait([&]{return p.wt().automation[0].points.size()==2;},"Master points arrive");
            const auto first=p.wt().automation[0].points[0].id;
            run(p.worker,MixerTransaction{{EditAutomationPoint{p.bus,AutomationTarget::volume,first,13*3840,.3}}});
            p.wait([&]{return p.mt().automation[0].points[0].tick==13*3840;},"Worker moves point with unchanged absolute ticks");
            check(p.mt().automation[0].points[1].id==local,"Master ordinary point ID retained");
            if(mode=="range")
            {
                run(p.worker,MixerTransaction{{ReplaceAutomationRange{p.bus,AutomationTarget::volume,13*3840,14*3840,{{13*3840,.2},{14*3840,.8}}}}});
                p.wait([&]{return p.mt().automation[0].points.size()==p.wt().automation[0].points.size();},"Normal range transaction synchronizes");
            }
            else
            {
                run(p.worker,MixerTransaction{{DeleteAutomationPoint{p.bus,AutomationTarget::volume,first}}});
                p.wait([&]{return p.mt().automation[0].points.size()==1;},"Worker deletes same logical point");
            }
        }
        else if(mode=="undo")
        {
            p.volume(p.worker,p.bus,.3);p.equal(.3);run(p.worker,Undo{});p.equal(1);run(p.worker,Redo{});p.equal(.3);
            p.volume(p.master,p.host,.6);p.equal(.6);check(!p.worker.snapshot().canUndo,"Foreign accepted commit creates safe Undo barrier");
            check(!p.worker.execute(Undo{}).ok() && p.wt().mixer.volume==.6,"Undo cannot destroy newer foreign state");
        }
        else if(mode=="conflict")
        {
            p.volume(p.master,p.host,.2);p.volume(p.worker,p.bus,.8);p.cycle();
            p.equal(.2);check(p.ws.channelState(p.bus)=="conflict","Concurrent stale edit visibly conflicts");
            check(std::filesystem::directory_iterator(p.root/"worker-conflicts")!=std::filesystem::directory_iterator{},"Rejected payload durably preserved");
        }
        else if(mode=="reconnect")
        {
            p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.volume(p.worker,p.bus,.35);p.cycle();
            check(p.ws.channelState(p.bus)=="offline" && p.worker.snapshot().trackCount==1,"Offline structure and local edit retained");
            p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());p.equal(.35);
            check(p.worker.snapshot().trackCount==1,"Reconnect never duplicates submix");
        }
        else if(mode=="duplicate" || mode=="stale")
        {
            p.volume(p.master,p.host,.3);p.ms.pump();std::vector<Json> frames;
            c32test::wait([&]{p.ms.pump();while(auto message=p.mw->outgoing(p.workerId))frames.push_back(*message);return !frames.empty();},"Canonical message ready");
            for(const auto& frame:frames)check(p.ww->receive(p.masterId,frame),"Original admitted");p.ws.pump();
            check(p.wt().mixer.volume==.3,"Original applied");
            if(mode=="stale"){p.volume(p.master,p.host,.7);p.equal(.7);}
            const auto revision=p.worker.snapshot().revision;
            for(const auto& frame:frames)check(p.ww->receive(p.masterId,frame),"Duplicate/stale admitted");p.ws.pump();
            check(p.worker.snapshot().revision==revision && p.wt().mixer.volume==(mode=="stale"?.7:.3),"Duplicate/stale message cannot alter current state");
        }
        else if(mode=="detach")
        {
            p.ms.detach(p.host);p.cycle();check(p.ws.channelState(p.bus)=="inactive" && p.worker.snapshot().trackCount==1,"Unlink preserves worker data and stops coupling");
            p.volume(p.master,p.host,.2);p.cycle();check(p.wt().mixer.volume==1,"Closed generation does not receive new edits");
        }
        else if(mode=="echo")
        {
            p.volume(p.worker,p.bus,.25);p.equal(.25);const auto mr=p.master.snapshot().revision,wr=p.worker.snapshot().revision;
            p.cycle(40);check(p.master.snapshot().revision==mr && p.worker.snapshot().revision==wr,"Echo produces no additional commands or knob movement");
        }
        else if(mode=="persist")
        {
            p.volume(p.worker,p.bus,.5);p.equal(.5);run(p.worker,MixerTransaction{{AddAutomationPoint{p.bus,AutomationTarget::volume,1920,.2}}});p.wait([&]{return p.mt().automation[0].points.size()==1;},"Persisted point synchronized");
            for(auto* c:{&p.master,&p.worker})
            {
                ProjectSaveSnapshot save;check(c->prepareProjectSave(save).ok(),"Save immutable project");const auto file=p.root/(c==&p.master?"master.opendaw":"worker.opendaw");
                check(writeProjectFile(file,*save.project,save.nextId).ok(),"Save format 27");ProjectState restored;check(readProjectFile(file,restored).ok() && restored==*save.project,"Format 27 exact roundtrip including point identities");
                std::ifstream input(file);std::string header;std::getline(input,header);check(header=="OPENDAW_PROJECT 27","Conditional new format");
            }
        }
        else if(mode=="generation")
        {
            run(p.worker,NewProject{});p.cycle(20);check(p.worker.snapshot().trackCount==0,"Old session cannot recreate objects in new project");
        }
        else if(mode=="bounds")
        {
            auto bad=object({{"type","c34"},{"transfer",juce::Uuid().toString()},{"index",0},{"count",65},{"data","{}"}});
            check(!p.ww->receive(p.masterId,bad),"Oversized fragmented state rejected");
            check(!p.ww->receive(juce::Uuid().toString(),bad),"Unregistered origin rejected");
            auto caps=object({{"c34MasterSync",object({{"version",1},{"worker",true}})}});auto wrong=std::make_shared<MasterSyncWire>(true);wrong->connected(p.masterId,caps);check(!wrong->online(p.masterId),"Same-role sync capability rejected");
        }
        else if(mode=="large")
        {
            for(int start=0;start<1024;start+=64)
            {
                MixerTransaction tx;for(int i=start;i<std::min(start+64,1024);++i)tx.edits.push_back(AddAutomationPoint{p.host,AutomationTarget::volume,i*960,double(i%20)/10});run(p.master,tx);
            }
            p.wait([&]{return p.wt().automation[0].points.size()==1024;},"Full-size curve crosses bounded frames atomically");
        }
        else if(mode=="gain")
        {
            p.volume(p.master,p.host,.5);p.equal(.5);
            const auto file=p.root/"constant.wav";fixtures::wave(file,48000,1,std::vector<float>(48000,.2f));
            const auto track=run(p.worker,AddTrack{TrackKind::audio,"Source"});AudioClip clip;clip.name="Constant";clip.lengthTicks=1920;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.sourceFrames=48000;clip.sourcePath=fixtures::utf8(file);
            run(p.worker,AttachAudioClip{track,clip});run(p.worker,MixerTransaction{{SetSubmixParent{track,p.bus}}});
            check(p.wa->prepare(48000),"Prepare audio engine");std::array<float,256> left{},right{};
            p.wait([&]{p.wa->render(nullptr,nullptr,0);return p.wa->telemetry().activeRevision==p.worker.snapshot().revision;},"Actual worker rendergraph ready before starting playback");
            check(p.wa->warmOfflineBlock(256,{}),"Constant source pages ready before measuring bus gain");
            run(p.worker,Play{});
            p.wa->render(left.data(),right.data(),256);check(std::abs(left.back()-.1f)<1e-5,"One .5 bus gain, no duplicated synchronized gain");
            p.volume(p.master,p.host,0);p.equal(0);
            float firstChanged=.1f;
            p.wait([&]{p.wa->render(left.data(),right.data(),1);if(firstChanged==.1f && left[0]<.1f-1e-6f)firstChanged=left[0];return p.wa->telemetry().activeRevision==p.worker.snapshot().revision && firstChanged<.1f;},"Remote gain graph switches and its first changed sample is observed");
            if(!(firstChanged>.09f && firstChanged<.1f))std::cerr<<"First changed gain sample="<<firstChanged<<" after graph revision "<<p.wa->telemetry().activeRevision<<'\n';
            check(firstChanged>.09f && firstChanged<.1f,"First changed sample is smoothed rather than jumping to zero");
            for(int i=0;i<16;++i)p.wa->render(left.data(),right.data(),256);
            check(std::abs(left.back())<1e-6,"Smoothed gain reaches silence after defined settling interval");
            run(p.master,MixerTransaction{{AddAutomationPoint{p.host,AutomationTarget::volume,0,.25}}});
            p.wait([&]{return p.wt().automation[0].points.size()==1;},"Normal automation reaches real worker bus");
            p.wait([&]{p.wa->render(left.data(),right.data(),1);return p.wa->telemetry().activeRevision==p.worker.snapshot().revision;},"Imported automation graph ready");
            for(int i=0;i<16;++i)p.wa->render(left.data(),right.data(),256);
            check(std::abs(left.back()-.05f)<1e-5,"Synchronized Read automation drives the worker audio exactly once");
        }
        else if(mode.starts_with("performance_"))performanceCase(p,mode,extraCommands.get(),extraSync.get(),extraNode);
        else if(mode.starts_with("content_"))
        {
            const auto track=p.shared(p.master,TrackKind::midi,"Piano");p.wait([&]{return p.named(p.worker,"Piano")!=0;},"Shared piano track arrives");const auto workerTrack=p.named(p.worker,"Piano");
            const auto clip=run(p.master,AddMidiClip{track,{},15360,"Shared notes"});run(p.master,CreateNotes{clip,{{0,0,240,77,2},{60,480,960,100,1},{127,1920,480,127,16}}});
            p.wait([&]{const auto t=p.track(p.worker,workerTrack);return t.clips.size()==1 && t.clips[0].notes.size()==3;},"Clip and notes arrive atomically");
            const auto original=p.track(p.master,track).clips[0].notes[0].id;const auto workerClip=p.track(p.worker,workerTrack).clips[0].id;
            if(mode=="content_notes" || mode=="content_tls")
            {
                auto note=p.track(p.worker,workerTrack).clips[0].notes[0];note.pitch=12;note.startTick=960;note.lengthTicks=120;note.velocity=64;note.channel=4;note.onOrder=12;note.offOrder=34;note.releaseVelocity=53;run(p.worker,UpdateNotes{workerClip,{note}});
                p.wait([&]{const auto n=p.note(p.master,track,original);return n.pitch==12 && n.startTick==960 && n.lengthTicks==120 && n.velocity==64 && n.channel==4 && n.onOrder==12 && n.offOrder==34 && n.releaseVelocity==53;},"Every supported note property returns from worker");check(p.note(p.master,track,original).id==original,"Piano-roll edit preserves original note ID");
                run(p.worker,DeleteNotes{workerClip,{note.id}});p.wait([&]{return p.track(p.master,track).clips[0].notes.size()==2;},"Worker note deletion arrives");run(p.worker,CreateNotes{workerClip,{{69,3840,960,88,3}}});p.wait([&]{return p.track(p.master,track).clips[0].notes.size()==3;},"Worker inserts a new distinct note");
            }
            else if(mode=="content_clips")
            {
                run(p.worker,MoveMidiClip{workerClip,workerTrack,fromTicks(7680,{})});p.wait([&]{return p.track(p.master,track).clips[0].position==fromTicks(7680,{});},"Worker moves clip without moving source notes");
                run(p.master,ResizeMidiClip{clip,30720});p.wait([&]{return p.track(p.worker,workerTrack).clips[0].lengthTicks==30720;},"Master extends clip");
                const auto copy=run(p.worker,CopyMidiClip{workerClip,workerTrack,fromTicks(46080,{})});p.wait([&]{return p.track(p.master,track).clips.size()==2;},"Clip copy gets a distinct identity");
                const auto mc=p.track(p.master,track);check(mc.clips[0].id!=mc.clips[1].id && mc.clips[0].notes[0].id!=mc.clips[1].notes[0].id,"Copy never duplicates logical object IDs");run(p.worker,DeleteMidiClip{copy});p.wait([&]{return p.track(p.master,track).clips.size()==1;},"Copied clip deletes consistently");
            }
            else if(mode=="content_automation")
            {
                run(p.worker,MixerTransaction{{AddAutomationPoint{workerTrack,AutomationTarget::volume,960,.25},AddAutomationPoint{workerTrack,AutomationTarget::volume,1920,.75}}});p.wait([&]{return p.track(p.master,track).automation[0].points.size()==2;},"Member automation arrives");const auto point=p.track(p.master,track).automation[0].points[0].id;
                run(p.master,MixerTransaction{{EditAutomationPoint{track,AutomationTarget::volume,point,192,.5}}});p.wait([&]{return p.track(p.worker,workerTrack).automation[0].points[0].tick==192;},"Automation point moves bidirectionally");run(p.master,MixerTransaction{{DeleteAutomationPoint{track,AutomationTarget::volume,point}}});p.wait([&]{return p.track(p.worker,workerTrack).automation[0].points.size()==1;},"Point deletion remains stable");
            }
            else if(mode=="content_events")
            {
                MidiEventData cc;cc.tick=480;cc.number=74;cc.value=91;cc.channel=3;MidiEventData bend;bend.kind=MidiEventKind::pitchBend;bend.tick=960;bend.value=12345;bend.channel=3;MidiEventData sys;sys.kind=MidiEventKind::sysEx;sys.channel=0;sys.tick=1440;sys.number=0xf0;sys.payload={0x7e,0x7f,0x09,0x01,0xf7};
                run(p.worker,CreateMidiEvents{workerClip,{cc,bend,sys}});p.wait([&]{return p.track(p.master,track).clips[0].events.size()==3;},"CC, pitch bend and SysEx preserve bytes");const auto events=p.track(p.master,track).clips[0].events;check(events[0].value==91 && events[1].value==12345 && events[2].payload==sys.payload,"MIDI event properties are exact");run(p.master,DeleteMidiEvents{clip,{events[0].id}});p.wait([&]{return p.track(p.worker,workerTrack).clips[0].events.size()==2;},"Controller deletion synchronizes");
            }
            else if(mode=="content_reconnect" || mode=="content_conflict" || mode=="content_undo" || mode=="content_parallel" || mode=="content_note_merge")
            {
                if(mode=="content_reconnect"){p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);}
                auto n=p.track(p.worker,workerTrack).clips[0].notes[0];n.velocity=31;run(p.worker,UpdateNotes{workerClip,{n}});
                if(mode=="content_conflict" || mode=="content_note_merge"){auto masterNote=p.track(p.master,track).clips[0].notes[0];masterNote.pitch=33;if(mode=="content_conflict")masterNote.velocity=99;run(p.master,UpdateNotes{clip,{masterNote}});}
                if(mode=="content_parallel")p.volume(p.master,p.host,.4);
                if(mode=="content_reconnect"){p.cycle();p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());}
                p.wait([&]{return p.track(p.master,track).clips[0].notes[0].velocity==(mode=="content_conflict"?99:31);},"Note edits converge under reconnect/conflict");
                if(mode=="content_conflict")p.wait([&]{return p.track(p.worker,workerTrack).clips[0].notes[0].pitch==33 && p.ws.channelState(p.bus)=="conflict";},"Losing note draft is preserved and accepted state wins");
                if(mode=="content_parallel"){p.equal(.4);check(p.track(p.master,track).clips[0].notes[0].velocity==31 && p.ws.channelState(p.bus)!="conflict","Independent root fader/note changes merge without discarding either edit");}
                if(mode=="content_note_merge")p.wait([&]{return p.note(p.worker,workerTrack,n.id).pitch==33 && p.note(p.worker,workerTrack,n.id).velocity==31 && p.ws.channelState(p.bus)=="synchronized";},"Independent properties of the same note merge without loss or conflict");
                if(mode=="content_undo"){run(p.worker,Undo{});p.wait([&]{return p.track(p.master,track).clips[0].notes[0].velocity==77;},"Local piano-roll Undo becomes a new proposal");run(p.worker,Redo{});p.wait([&]{return p.track(p.master,track).clips[0].notes[0].velocity==31;},"Piano-roll Redo preserves foreign edits");}
            }
            else if(mode=="content_large" || mode=="content_large_tls")
            {
                const int count=mode=="content_large_tls"?6:2;std::vector<NoteData> notes;for(int n=0;n<4096;++n)notes.push_back({n%128,Tick(n*3),2,1+n%127,1+n%16});
                for(int n=0;n<count;++n){const auto big=run(p.worker,AddMidiClip{workerTrack,fromTicks(30720+30720*n,{}),15360,"4096 notes"});run(p.worker,CreateNotes{big,notes});}
                juce::String session;if(tls){session=c32test::node(tls->master,p.workerId)["sessionId"].toString();p.ws.pump();std::this_thread::sleep_for(std::chrono::milliseconds(250));}
                p.wait([&]{const auto t=p.track(p.master,track);return t.clips.size()==std::size_t(count+1) && std::all_of(t.clips.begin()+1,t.clips.end(),[](const auto& c){return c.notes.size()==4096;});},"Full-size MIDI clips cross negotiated content frames");
                if(tls)
                {
                    const auto t=p.track(p.master,track);std::set<ObjectId> identities;std::size_t total{};for(const auto& c:t.clips)for(const auto& note:c.notes){++total;check(identities.insert(note.id).second,"No duplicate note identities after a saturated-owner transfer");}
                    std::ofstream(p.root/"large-tls-flow.json")<<encode(object({{"notes",int(total)},{"sessionPreserved",c32test::node(tls->master,p.workerId)["sessionId"].toString()==session},{"ownerPauseMs",250},{"allClipsComplete",true}}));
                }
            }
            else if(mode=="content_split")
            {
                run(p.worker,CreateNotes{workerClip,{{69,12000,240,99,1}}});auto right=p.track(p.worker,workerTrack).clips[0];right.sourceOffsetTicks=7680;right.contentLengthTicks=15360;right.lengthTicks=7680;
                ClipChange left;left.kind=ClipChangeKind::resize;left.id=workerClip;left.track=workerTrack;left.tick=0;left.length=7680;left.sourceOffset=0;
                run(p.worker,ClipTransaction{{left},{{ClipCopy{workerTrack,0,right,0},workerTrack,7680}}});p.wait([&]{return p.track(p.master,track).clips.size()==2;},"MIDI split publishes both windows atomically");
                const auto split=p.track(p.master,track).clips;check(split[0].lengthTicks==7680 && split[1].sourceOffsetTicks==7680 && split[1].contentLengthTicks==15360,"Non-destructive MIDI source windows retained");check(visibleMidiClip(split[0]).notes.size()+visibleMidiClip(split[1]).notes.size()==4,"Splitting produces neither lost nor duplicated audible notes");
                run(p.worker,Undo{});p.wait([&]{const auto t=p.track(p.master,track);return t.clips.size()==1 && t.clips[0].lengthTicks==15360;},"Split Undo restores the original clip identity/window");
            }
            else if(mode=="content_media_scope")
            {
                const auto file=p.root/"private-scope.wav";fixtures::wave(file,48000,1,std::vector<float>(4800,.2f));SharedAssets store(p.root/"scope-assets");Json descriptor;
                c32test::wait([&]{descriptor=store.prepare(fixtures::utf8(file),"authorized");return descriptor.isObject();},"Prepare authorized source");check(!store.resolve(descriptor,"authorized").empty(),"Authorized scope can resolve its media");check(store.resolve(descriptor,"another-cluster").empty(),"Knowing another cluster's digest grants no cache access");
                auto ask=descriptor.clone();ask.getDynamicObject()->setProperty("op","ask");ask.getDynamicObject()->setProperty("offset",id(0));store.receive("another-cluster",ask);
                c32test::wait([&]{return store.error("another-cluster").isNotEmpty();},"Unauthorized media request is rejected");for(const auto& packet:store.drain())check(packet.body["op"].toString()!="part","No private bytes disclosed to another scope");
            }
            else if(mode=="content_legacy")
            {
                p.ms.detach(p.host);p.ws.detach(p.bus);p.cycle();p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);
                p.mw->connected(p.workerId,object({{"c34MasterSync",object({{"version",1},{"worker",true}})}}));p.ww->connected(p.masterId,object({{"c34MasterSync",object({{"version",1},{"worker",false}})}}));
                check(p.ms.offer(p.host).isEmpty(),"A-only channel remains offerable");p.wait([&]{return p.ws.status()["offers"].size()==1;},"Legacy offer arrives");check(p.ws.accept(p.ws.status()["offers"][0]["id"].toString(),p.bus).isEmpty(),"Legacy peer can accept an existing populated bus");p.wait([&]{return p.ws.channelState(p.bus)=="synchronized";},"No structural overwrite/conflict for A-only coupling");
                run(p.master,CreateNotes{clip,{{69,3840,960,100,1}}});p.volume(p.master,p.host,.4);p.equal(.4);check(p.track(p.worker,workerTrack).clips[0].notes.size()==3,"A-only peer receives controls without unsupported content frames");
            }
            else if(mode=="content_replay")
            {
                auto note=p.track(p.worker,workerTrack).clips[0].notes[0];note.velocity=31;run(p.worker,UpdateNotes{workerClip,{note}});p.ws.pump();std::vector<Json> request;
                while(auto frame=p.ww->outgoing(p.masterId))request.push_back(*frame);check(!request.empty(),"Capture an actual worker content proposal");for(const auto& frame:request)check(p.mw->receive(p.workerId,frame),"Deliver proposal");p.ms.pump();p.wait([&]{return p.note(p.master,track,original).velocity==31;},"Original proposal commits");
                p.volume(p.master,p.host,.4);p.equal(.4);const auto revision=p.master.snapshot().revision;check(p.master.snapshot().canUndo,"New local edit after foreign barrier is undoable");
                for(int n=0;n<3;++n){for(const auto& frame:request)check(p.mw->receive(p.workerId,frame),"Replay accepted old proposal");p.ms.pump();}
                check(p.master.snapshot().revision==revision && p.master.snapshot().canUndo && p.note(p.master,track,original).velocity==31 && p.mt().mixer.volume==.4,"Accepted proposal replay creates no commit, duplicate note or Undo barrier");
            }
            else if(mode=="content_multi")
            {
                const auto host=run(p.master,AddTrack{TrackKind::clusterHost,"Second content cluster"});ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=extraNode.toStdString();run(p.master,ConfigureClusterTrack{host,assignment,{}});check(p.ms.offer(host).isEmpty(),"Offer second content channel");p.wait([&]{return extraSync->status()["offers"].size()==1;},"Second content offer arrives");check(extraSync->accept(extraSync->status()["offers"][0]["id"].toString()).isEmpty(),"Second content worker accepts");const auto bus=extraCommands->tracks().items[0].id;p.wait([&]{return extraSync->channelState(bus)=="synchronized";},"Second content channel canonical");
                const auto otherTrack=run(*extraCommands,AddTrack{TrackKind::midi,"Second piano"});run(*extraCommands,MixerTransaction{{SetSubmixParent{otherTrack,bus}}});const auto otherClip=run(*extraCommands,AddMidiClip{otherTrack,{},3840,"Other notes"});run(*extraCommands,CreateNotes{otherClip,{{42,0,960,99,1}}});
                p.wait([&]{const auto id=p.named(p.master,"Second piano");return id && p.track(p.master,id).clips.size()==1 && p.track(p.master,id).clips[0].notes.size()==1;},"Second worker MIDI arrives over independent TLS");check(!p.named(p.worker,"Second piano"),"Second worker content stays outside first worker scope");
                auto n=p.track(p.worker,workerTrack).clips[0].notes[0];n.velocity=31;run(p.worker,UpdateNotes{workerClip,{n}});p.wait([&]{return p.note(p.master,track,original).velocity==31;},"First worker remains editable alongside second worker MIDI");check(validProject(*p.master.clusterProject()) && p.track(*extraCommands,otherTrack).clips[0].notes[0].velocity==99,"Colliding numeric source IDs never alias independent workers");
            }
            else if(mode=="content_audio" || mode=="content_audio_reconnect" || mode=="content_audio_persist" || mode=="content_audio_split" || mode=="content_audio_relink")
            {
                const auto audio=p.shared(p.master,TrackKind::audio,"Shared PCM");p.wait([&]{return p.named(p.worker,"Shared PCM")!=0;},"Audio track arrives before source attachment");const auto remote=p.named(p.worker,"Shared PCM");
                const auto frames=mode=="content_audio_reconnect"?48000u:4800u;const auto source=p.root/"source.wav";fixtures::wave(source,48000,1,std::vector<float>(frames,.2f));AudioClip data;data.name="PCM";data.sourcePath=fixtures::utf8(source);data.sourceFrames=frames;data.sourceSampleRate=48000;data.sourceChannels=1;data.lengthTicks=frames/25;const auto id=run(p.master,AttachAudioClip{audio,data});
                if(mode=="content_audio_reconnect")
                {
                    p.wait([&]{std::error_code ec;const auto folder=p.root/"worker-conflicts-assets";for(const auto& file:std::filesystem::directory_iterator(folder,ec))if(file.path().extension()==".part"){const auto size=std::filesystem::file_size(file.path(),ec);if(!ec && size>0 && size<192000)return true;}return false;},"Observe a real partial media transfer");
                    p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();check(p.track(p.worker,remote).audioClips.empty(),"Unfinished source never becomes a playable clip");p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
                }
                p.wait([&]{return p.track(p.worker,remote).audioClips.size()==1;},"Audio source transfers before atomic clip publication");auto received=p.track(p.worker,remote).audioClips[0];check(received.sourcePath!=data.sourcePath && contentHash(std::filesystem::u8path(received.sourcePath),512ull<<20)==contentHash(source,512ull<<20),"Receiver owns a separately validated immutable audio file");
                if(mode=="content_audio_relink")
                {
                    const auto before=received.mediaHash;fixtures::wave(source,48000,1,std::vector<float>(frames,.6f));run(p.master,RelinkAudioClip{id,fixtures::utf8(source),frames,48000,1});
                    p.wait([&]{return p.track(p.worker,remote).audioClips[0].mediaHash!=before;},"Explicit relink of a changed file at the same path creates a new immutable source");
                    const auto changed=p.track(p.worker,remote).audioClips[0];const auto pcm=engine::readWaveFile(std::filesystem::u8path(changed.sourcePath));check(pcm.audio && std::abs(pcm.audio->samples[0]-.6f)<1e-6,"Relink never silently reuses the old cached bytes");
                    run(p.master,Undo{});p.wait([&]{return p.track(p.worker,remote).audioClips[0].mediaHash==before;},"Relink Undo restores the previous immutable source");
                }
                if(mode=="content_audio_split")
                {
                    auto right=received;right.sourceOffsetFrames=frames/2;right.sourceLengthFrames=frames/2;right.lengthTicks=data.lengthTicks/2;
                    ClipChange left;left.kind=ClipChangeKind::resize;left.id=received.id;left.track=remote;left.tick=0;left.frames=frames/2;left.offsetFrames=0;
                    run(p.worker,ClipTransaction{{left},{{ClipCopy{remote,0,right,0},remote,data.lengthTicks/2}}});p.wait([&]{return p.track(p.master,audio).audioClips.size()==2;},"Audio split publishes both source windows");const auto clips=p.track(p.master,audio).audioClips;check(clips[0].sourceOffsetFrames==0 && clips[1].sourceOffsetFrames==frames/2 && audioClipFrames(clips[0])+audioClipFrames(clips[1])==frames,"Audio split preserves every source frame exactly once");
                    run(p.worker,TrimAudioClip{received.id,{},0,frames});p.wait([&]{return p.track(p.master,audio).audioClips[0].lengthTicks==data.lengthTicks;},"Audio window can extend back into its retained source");
                }
                else
                {
                run(p.worker,MoveAudioClip{received.id,remote,fromTicks(3840,{})});run(p.worker,SetAudioClip{received.id,.75,true});p.wait([&]{const auto c=p.track(p.master,audio).audioClips[0];return c.position==fromTicks(3840,{}) && c.gain==.75;},"Worker audio movement/gain returns to master");
                run(p.master,CopyAudioClip{id,audio,fromTicks(7680,{})});p.wait([&]{return p.track(p.worker,remote).audioClips.size()==2;},"Audio copy references the same validated resource with a new clip ID");run(p.worker,DeleteAudioClip{received.id});p.wait([&]{return p.track(p.master,audio).audioClips.size()==1;},"Worker audio deletion returns without deleting cached media");
                }
                if(mode=="content_audio_persist")for(auto* c:{&p.master,&p.worker})
                {
                    ProjectSaveSnapshot save;check(c->prepareProjectSave(save).ok(),"Prepare media persistence");const auto path=p.root/(c==&p.master?"media-master.opendaw":"media-worker.opendaw");check(writeProjectFile(path,*save.project,save.nextId).ok(),"Write shared media format 29");ProjectState restored;check(readProjectFile(path,restored).ok() && restored==*save.project,"Media hash, geometry, paths, IDs and sequence survive exact roundtrip");
                }
            }
            else throw std::runtime_error("Unknown C case");
        }
        else if(mode.starts_with("tracks_"))
        {
            const auto a=p.shared(p.master,TrackKind::midi,"Shared MIDI");
            p.wait([&]{return p.named(p.worker,"Shared MIDI")!=0;},"Master creates worker MIDI track");
            const auto wa=p.named(p.worker,"Shared MIDI");
            const auto b=p.shared(p.worker,TrackKind::audio,"Shared Audio");
            p.wait([&]{return p.named(p.master,"Shared Audio")!=0;},"Worker creates master audio track");
            const auto mb=p.named(p.master,"Shared Audio");
            if(mode=="tracks_create" || mode=="tracks_tls")
            {
                run(p.worker,RenameTrack{wa,"Renamed MIDI"});p.wait([&]{return p.named(p.master,"Renamed MIDI")==a;},"Stable identity survives worker rename");
                check(p.master.clusterProject()->tracks.size()==3 && p.worker.clusterProject()->tracks.size()==3,"Exactly one copy per track");
                const auto revision=p.master.snapshot().revision;p.cycle(20);check(p.master.snapshot().revision==revision,"No echo commits");
            }
            else if(mode=="tracks_delete")
            {
                run(p.worker,DeleteTrack{wa});p.wait([&]{return !p.named(p.master,"Shared MIDI");},"Worker delete reaches master");
                run(p.master,DeleteTrack{mb});p.wait([&]{return !p.named(p.worker,"Shared Audio");},"Master delete reaches worker");
                check(p.mt().clusterMaster.objects.size()==2 && p.wt().clusterMaster.objects.size()==2,"Deleted object identities retained");
            }
            else if(mode=="tracks_move")
            {
                run(p.worker,MixerTransaction{{MoveTrack{b,0}}});p.wait([&]{return p.master.clusterProject()->tracks[1].id==mb;},"Worker sibling order reaches master");
                run(p.master,MixerTransaction{{MoveTrack{a,1}}});p.wait([&]{return p.worker.clusterProject()->tracks[1].id==wa;},"Master sibling order reaches worker");
            }
            else if(mode=="tracks_conflict")
            {
                run(p.master,RenameTrack{a,"Master wins"});run(p.worker,DeleteTrack{wa});p.cycle();
                p.wait([&]{return p.named(p.worker,"Master wins")==wa;},"Concurrent stale deletion preserves accepted rename");
                check(p.ws.channelState(p.bus)=="conflict","Losing structural edit preserved visibly");
            }
            else if(mode=="tracks_reconnect")
            {
                p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);run(p.worker,DeleteTrack{wa});run(p.worker,RenameTrack{b,"Offline audio"});p.cycle();
                p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
                p.wait([&]{return !p.named(p.master,"Shared MIDI") && p.named(p.master,"Offline audio")==mb;},"Offline deletion/rename replay once");
                p.cycle(20);check(p.master.clusterProject()->tracks.size()==2,"Reconnect creates no duplicates");
            }
            else if(mode=="tracks_persist")
            {
                run(p.worker,DeleteTrack{wa});p.wait([&]{return !p.named(p.master,"Shared MIDI");},"Deletion committed before save");
                for(auto* c:{&p.master,&p.worker})
                {
                    ProjectSaveSnapshot save;check(c->prepareProjectSave(save).ok(),"Prepare saved ledger");
                    const auto path=p.root/(c==&p.master?"master28.opendaw":"worker28.opendaw");check(writeProjectFile(path,*save.project,save.nextId).ok(),"Write shared format");
                    ProjectState restored;check(readProjectFile(path,restored).ok() && restored==*save.project,"Format 28 exact IDs/tombstones/revision roundtrip");
                }
            }
            else if(mode=="tracks_undo")
            {
                run(p.worker,DeleteTrack{wa});p.wait([&]{return !p.named(p.master,"Shared MIDI");},"Local deletion commits");
                run(p.worker,Undo{});p.wait([&]{return p.named(p.master,"Shared MIDI")==a;},"Undo recreates same logical identity");
                run(p.master,RenameTrack{a,"Foreign"});p.wait([&]{return p.named(p.worker,"Foreign")==wa;},"Foreign edit received");check(!p.worker.snapshot().canUndo,"Foreign track commit establishes Undo barrier");
            }
            else if(mode=="tracks_nested")
            {
                const auto group=p.shared(p.master,TrackKind::submix,"Inner bus");run(p.master,MixerTransaction{{SetSubmixParent{a,group}}});
                p.wait([&]{return p.named(p.worker,"Inner bus")!=0 && p.worker.clusterProject()->tracks.size()==4;},"Shared submix hierarchy arrives");
                const auto wg=p.named(p.worker,"Inner bus");check(model::trackDescendsFrom(*p.worker.clusterProject(),wa,wg) && model::trackDescendsFrom(*p.worker.clusterProject(),wg,p.bus),"Actual nested worker routing retained");
                check(!p.worker.execute(MixerTransaction{{SetSubmixParent{wg,wa}}}).ok(),"Invalid destination rejected");
                check(!p.worker.execute(MixerTransaction{{SetSubmixParent{p.bus,wg}}}).ok(),"Cycle/root reassignment rejected");
                const auto local=run(p.master,AddTrack{TrackKind::submix,"Populated local bus"});const auto inner=run(p.master,AddTrack{TrackKind::submix,"Populated nested bus"});const auto leaf=run(p.master,AddTrack{TrackKind::midi,"Adopted nested MIDI"});
                run(p.master,MixerTransaction{{SetSubmixParent{inner,local},SetSubmixParent{leaf,inner},SetSubmixParent{local,group}}});
                check(p.track(p.master,inner).clusterHostId==p.host && p.track(p.master,leaf).clusterHostId==p.host,"Populated subtree adopts one owner atomically");
                p.wait([&]{return p.named(p.worker,"Adopted nested MIDI")!=0;},"Populated subtree synchronizes with all descendants");
                check(model::trackDescendsFrom(*p.worker.clusterProject(),p.named(p.worker,"Adopted nested MIDI"),wg),"Adopted hierarchy retains nested routing on worker");
            }
            else if(mode=="tracks_legacy")
            {
                auto wire=std::make_shared<MasterSyncWire>(false);wire->connected(p.workerId,object({{"c34MasterSync",object({{"version",1},{"worker",true}})}}));
                check(wire->online(p.workerId) && !wire->tracksSupported(p.workerId),"A-only peer remains supported without structural writes");
            }
            else if(mode=="tracks_multi")
            {
                const auto host=run(p.master,AddTrack{TrackKind::clusterHost,"Second cluster"});ClusterAssignment a2;a2.mode=ClusterExecution::worker;a2.nodeId=extraNode.toStdString();run(p.master,ConfigureClusterTrack{host,a2,{}});check(p.ms.offer(host).isEmpty(),"Second paired worker offered independently");
                p.wait([&]{return extraSync->status()["offers"].size()==1;},"Second worker receives its own offer");check(extraSync->accept(extraSync->status()["offers"][0]["id"].toString()).isEmpty(),"Second worker accepts");const auto bus=extraCommands->tracks().items[0].id;
                p.wait([&]{return extraSync->channelState(bus)=="synchronized";},"Second group canonical");
                const auto id=run(*extraCommands,AddTrack{TrackKind::midi,"Only second worker"});run(*extraCommands,MixerTransaction{{SetSubmixParent{id,bus}}});
                p.wait([&]{return p.named(p.master,"Only second worker")!=0;},"Second worker changes reach master");check(!p.named(p.worker,"Only second worker"),"No cross-cluster object leakage");
                run(p.worker,DeleteTrack{wa});p.wait([&]{return !p.named(p.master,"Shared MIDI");},"First worker remains writable");check(p.named(*extraCommands,"Only second worker")==id && extraCommands->snapshot().trackCount==2,"Second worker independent after first delete");
            }
            else if(mode=="tracks_existing")
            {
                Pair q(p.root/"existing");const auto root=run(q.worker,AddTrack{TrackKind::submix,"Existing bus"});const auto local=run(q.worker,AddTrack{TrackKind::midi,"Private original"});run(q.worker,MixerTransaction{{SetSubmixParent{local,root}}});const auto clip=run(q.worker,AddMidiClip{local,{},3840,"Keep notes"});run(q.worker,CreateNotes{clip,{{60,0,960,100,1}}});
                q.host=run(q.master,AddTrack{TrackKind::clusterHost,"Existing QA"});ClusterAssignment assign;assign.mode=ClusterExecution::worker;assign.nodeId=q.workerId.toStdString();run(q.master,ConfigureClusterTrack{q.host,assign,{}});check(q.ms.offer(q.host).isEmpty(),"Offer existing group");q.wait([&]{return q.ws.status()["offers"].size()==1;},"Existing group offered");const auto accepted=q.ws.accept(q.ws.status()["offers"][0]["id"].toString(),root);if(accepted.isNotEmpty())throw std::runtime_error("Explicitly adopt canonical structure: "+accepted.toStdString());q.wait([&]{return q.worker.snapshot().trackCount==1;},"Canonical empty group installed");
                bool saved{};for(const auto& file:std::filesystem::directory_iterator(q.root/"worker-conflicts"))if(file.path().extension()==".opendaw"){ProjectState original;check(readProjectFile(file.path(),original).ok(),"Conflict project can be reopened");saved=original.tracks.size()==2 && original.tracks[1].clips[0].notes.size()==1;}
                check(saved && q.ws.channelState(root)=="conflict","Existing clips and notes durably preserved before first overwrite");
            }
            else if(mode=="tracks_unicode")
            {
                for(int n=0;n<48;++n)p.shared(p.master,TrackKind::midi,juce::String::fromUTF8(u8"共有-").toStdString()+std::to_string(n)+"-"+juce::String::repeatedString(juce::String::fromUTF8(u8"ä"),40).toStdString());
                p.wait([&]{return p.worker.snapshot().trackCount==51;},"UTF-8 names cross byte-bounded frames intact");
                for(const auto& t:p.master.clusterProject()->tracks)if(t.id!=p.host)check(p.named(p.worker,t.name)!=0,"Every Unicode name retained exactly");
                const auto settled=[&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";};
                p.wait(settled,"acknowledge the initial Unicode batch before editing on the worker");
                const auto flute=p.shared(p.worker,TrackKind::midi,juce::String(u8"Flöte").toStdString());
                p.wait([&]{return p.named(p.master,juce::String(u8"Flöte").toStdString()) && settled();},"acknowledge worker-created German name before the next structural edit");
                p.shared(p.master,TrackKind::midi,juce::String(u8"Hörner").toStdString());
                p.wait([&]{return p.named(p.worker,juce::String(u8"Hörner").toStdString()) && settled();},"acknowledge German master name");
                p.shared(p.master,TrackKind::midi,juce::String(u8"Klaviergröße").toStdString());
                p.wait([&]{return p.named(p.master,juce::String(u8"Flöte").toStdString()) && p.named(p.worker,juce::String(u8"Hörner").toStdString()) && p.named(p.worker,juce::String(u8"Klaviergröße").toStdString()) && settled();},"German names transfer bidirectionally between master and worker");
                const auto renamed=juce::String(u8"Flöte äöü ÄÖÜ ß").toStdString();
                run(p.worker,RenameTrack{flute,renamed});
                p.wait([&]{return p.named(p.master,renamed)!=0 && settled();},"all German characters survive worker rename and master acknowledgement");
                for(auto* owner:{&p.master,&p.worker})
                {
                    ProjectSaveSnapshot save;check(owner->prepareProjectSave(save).ok(),"capture German shared names");
                    const auto file=p.root/(owner==&p.master?std::filesystem::path(u8"Frühling-Master.opendaw"):std::filesystem::path(u8"Frühling-Worker.opendaw"));
                    check(writeProjectFile(file,*save.project,save.nextId).ok(),"save German shared project filename");
                    ProjectState restored;check(readProjectFile(file,restored).ok() && restored==*save.project,"German cluster names persist byte-exactly with existing project format");
                }
            }
            else if(mode=="tracks_replay")
            {
                std::vector<Json> frames;c32test::wait([&]{p.ms.pump();while(auto f=p.mw->outgoing(p.workerId))frames.push_back(*f);return !frames.empty();},"Capture old authoritative structure");
                for(const auto& f:frames)check(p.ww->receive(p.masterId,f),"Deliver original structure");p.ws.pump();run(p.master,DeleteTrack{a});p.wait([&]{return !p.named(p.worker,"Shared MIDI");},"Deletion reaches worker");
                const auto revision=p.worker.snapshot().revision;for(int n=0;n<3;++n){for(const auto& f:frames)check(p.ww->receive(p.masterId,f),"Replay old structure");p.ws.pump();}
                check(!p.named(p.worker,"Shared MIDI") && p.worker.snapshot().revision==revision,"Old and duplicate states never resurrect deleted tracks");
            }
            else throw std::runtime_error("Unknown B case");
        }
        else throw std::runtime_error("Unknown C3.4 case");
        std::cout<<"C3.4-A "<<mode<<" PASS\n";return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}




