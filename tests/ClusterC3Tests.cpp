#include <opendaw/bridge/Bridge.h>
#include "../src/bridge/ClusterSecurity.h"
#include <opendaw/bridge/ClusterAudio.h>
#include "WaveFixtures.h"
#include <opendaw/model/NumberParsing.h>
#include <iostream>
#include <thread>
using namespace opendaw;using namespace bridge;using namespace bridge::cluster;
namespace
{
void check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
template<class F>void until(F f,const char* why,int ms=5000){for(int i=0;i<ms/10;++i){if(f())return;std::this_thread::sleep_for(std::chrono::milliseconds(10));}throw std::runtime_error(why);}
void ready(Service& service){until([&]{return bool(service.status()["initialized"])||service.status()["lastError"].toString().isNotEmpty();},"Service initialization deadline");check(service.status()["lastError"].toString().isEmpty()&&bool(service.status()["certificateValid"]),"Service initializes with a valid existing certificate");}
Json node(Service& service){return service.status()["nodes"][0];}
Configuration config(Service& peer,const char* own,const char* remote,Role expected,int port)
{
    Configuration c;c.enabled=true;c.lanReviewed=true;c.interfaceName="loopback-fixture";c.bindAddress=own;c.port=port;c.heartbeatMs=100;c.timeoutMs=600;c.handshakeMs=1000;c.allowedSubnets={juce::String(remote)+"/32"};
    Peer p;juce::String error;const auto card=peer.pairingCard();check(confirmPeer(card,expected,card["sha256"].toString(),remote,p,error),"Explicit fixture fingerprint comparison");c.peers={p};return c;
}
}
int main(int argc,char** argv)
{
    try
    {
        if(argc==4&&std::string(argv[1])=="attempt_duplicate")
        {
            Service service(std::filesystem::absolute(std::filesystem::u8path(argv[2])),juce::String::fromUTF8(argv[3]),Role::worker,false);
            until([&]{return service.status()["lastError"].toString().contains("already owned");},"Cross-process identity lease refuses duplicate");return 0;
        }
        check(argc==3,"Case and root required");const std::string mode=argv[1];const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]))/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);
        if(mode.starts_with("authority_"))
        {
            const auto workerId=juce::Uuid().toString(),masterId=juce::Uuid().toString(),otherId=juce::Uuid().toString();
            auto context=[](const juce::String& id,bool master,int generation,const juce::String& epoch){return object({{"version",1},{"nodeId",id},{"master",master},{"generation",bridge::id(std::uint64_t(generation))},{"epoch",epoch}});};
            auto local=context(workerId,false,1,juce::Uuid().toString()),owner=context(masterId,true,2,juce::Uuid().toString());
            auto makeWorker=[&]{return std::make_unique<Jobs>(root/"worker",workerId,true,[](const Json&,const auto&,const auto&,std::stop_token,auto){throw std::runtime_error("No input was transferred in authority policy fixture");},[](const Json&,const auto&){return object({});},JobLimits{},local);};
            auto worker=makeWorker();
            auto connect=[&](const juce::String& peer,const Json& control){worker->connected(peer,object({{"version",jobVersion},{"engineRevision",jobEngineRevision()},{"worker",false},{"c3Control",control}}));};
            auto offer=[&](const juce::String& peer,const Json& control,int revision,bool accepted)
            {
                const auto job=juce::Uuid().toString();auto stamp=control.clone();stamp.getDynamicObject()->setProperty("projectRevision",bridge::id(std::uint64_t(revision)));auto assets=array();assets.append(object({{"bytes","1"},{"sha256",juce::String::repeatedString("a",64)}}));
                const auto spec=object({{"version",jobVersion},{"engineRevision",jobEngineRevision()},{"jobId",job},{"controllerId",peer},{"workerId",workerId},{"jobType","analysis"},{"parameters",object({{"pitch",false}})},{"assets",assets},{"timeoutSeconds",300},{"priority",0},{"ramBytes","67108864"},{"createdUtcMs","1"},{"authority",stamp}});
                check(worker->receive(peer,object({{"type","c2"},{"version",jobVersion},{"op","offer"},{"jobId",job},{"spec",spec}})),"Queue bounded authority offer");
                if(accepted)until([&]{return worker->get(job).isObject();},"Authorized offer admitted");
                else until([&]{const auto message=worker->outgoing(peer);return message&&(*message)["jobId"].toString()==job&&(*message)["op"].toString()=="error";},"Unauthorized offer rejected");
                if(!accepted)check(!worker->get(job).isObject(),"Rejected authority never creates executable job");return job;
            };
            connect(masterId,owner);const auto first=offer(masterId,owner,7,true);
            if(mode=="authority_owner"){const auto other=context(otherId,true,1,juce::Uuid().toString());connect(otherId,other);offer(otherId,other,8,false);}
            else if(mode=="authority_revision")offer(masterId,owner,6,false);
            else if(mode=="authority_generation"){worker->disconnected(masterId);auto stale=owner.clone();stale.getDynamicObject()->setProperty("generation","1");connect(masterId,stale);offer(masterId,stale,8,false);}
            else if(mode=="authority_epoch")
            {
                worker->disconnected(masterId);auto fresh=owner.clone();fresh.getDynamicObject()->setProperty("epoch",juce::Uuid().toString());connect(masterId,fresh);offer(masterId,owner,8,false);offer(masterId,fresh,1,true);worker->disconnected(masterId);connect(masterId,owner);offer(masterId,owner,9,false);
            }
            else if(mode=="authority_capability")
            {
                auto changed=owner.clone();changed.getDynamicObject()->setProperty("epoch",juce::Uuid().toString());worker->receive(masterId,object({{"type","c2"},{"version",jobVersion},{"op","resources"},{"capabilities",object({{"version",jobVersion},{"c3Control",changed}})}}));offer(masterId,changed,8,false);offer(masterId,owner,8,true);
            }
            else if(mode=="authority_corrupt"||mode=="authority_legacy")
            {
                worker.reset();if(mode=="authority_corrupt"){Json record;check(decode(juce::String(detail::readPrivate(root/"worker"/"authority.json")),record),"Read private authority fixture");record.getDynamicObject()->setProperty("localGeneration","0");detail::writePrivate(root/"worker"/"authority.json",encode(record).toStdString());}
                bool refused=false;try{if(mode=="authority_legacy")local=Json{};worker=makeWorker();}catch(const std::exception&){refused=true;}check(refused,"Corrupt authority or legacy downgrade fails closed");
            }
            else if(mode=="authority_restart"||mode=="authority_release")
            {
                worker.reset();if(mode=="authority_release")local.getDynamicObject()->setProperty("generation","2");worker=makeWorker();const auto other=context(otherId,true,1,juce::Uuid().toString());connect(otherId,other);offer(otherId,other,1,mode=="authority_release");
            }
            else throw std::runtime_error("Unknown authority case");
            return 0;
        }
        if(mode=="numbers")
        {
            double value{};check(model::parseNumber("123.75",value)&&value==123.75,"Portable decimal parse");check(model::parseNumber("1.25e2",value)&&value==125,"Portable exponent parse");for(const auto* bad:{"","+120"," 120","120 ","120x","120,5","0x10","0X10","-0x10"})check(!model::parseNumber(bad,value),"Reject partial or locale-dependent number");return 0;
        }
        if(mode=="settings")
        {
            for(auto role:{HostRole::standalone,HostRole::master,HostRole::worker}){HostSettings s;s.role=role;HostSettings out;check(parseHostSettings(hostSettingsJson(s),out)&&out.role==role,"Versioned role settings roundtrip");}
            HostSettings s,out;s.limits.cpuPercent=0;check(!parseHostSettings(hostSettingsJson(s),out),"Reject zero CPU budget");s={};s.limits.slots=5;check(!parseHostSettings(hostSettingsJson(s),out),"Reject excess slots");s={};s.generation=0;check(!parseHostSettings(hostSettingsJson(s),out),"Reject missing generation");return 0;
        }
        if(mode=="duplicate"||mode=="duplicate_process"||mode=="identity"||mode=="transport_roles"||mode=="port_conflict")
        {
            const auto firstId=juce::Uuid().toString(),secondId=juce::Uuid().toString();
            auto first=std::make_unique<Service>(root/"first",firstId,Role::controller,false);ready(*first);const auto card=first->pairingCard();
            if(mode=="duplicate_process")
            {
                juce::ChildProcess child;const auto executable=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getFullPathName();check(child.start(juce::StringArray{executable,"attempt_duplicate",juce::String(fixtures::utf8(root/"child")),firstId}),"Launch separate duplicate-instance probe");check(child.waitForProcessToFinish(10000)&&child.getExitCode()==0,"Separate process cannot reuse active UUID");return 0;
            }
            if(mode=="duplicate")
            {
                Service duplicate(root/"another-path",firstId,Role::worker,false);until([&]{return duplicate.status()["lastError"].toString().contains("already owned");},"Duplicate UUID refused even with different storage");check(!std::filesystem::exists(root/"another-path"/"identity.key"),"Duplicate rejected before generating or reading keys");return 0;
            }
            if(mode=="identity")
            {
                const auto before=contentHash(root/"first"/"identity.key",8192);first.reset();{Service worker(root/"first",firstId,Role::worker,false);ready(worker);check(worker.pairingCard()["sha256"]==card["sha256"],"Role switch preserves certificate pin");check(contentHash(root/"first"/"identity.key",8192)==before,"Role switch preserves protected key bytes");}
                detail::writePrivate(root/"first"/"identity.key","invalid local fixture key",true);const auto damaged=contentHash(root/"first"/"identity.key",8192);Service failed(root/"first",firstId,Role::controller,false);until([&]{return failed.status()["lastError"].toString().isNotEmpty();},"Damaged local key fails initialization");check(!bool(failed.status()["initialized"])&&!bool(failed.status()["certificateValid"])&&!failed.configure(Configuration{}),"Failed identity cannot report ready or queue activation");check(contentHash(root/"first"/"identity.key",8192)==damaged,"Failure never silently regenerates identity material");return 0;
            }
            auto second=std::make_unique<Service>(root/"second",secondId,Role::worker,false);ready(*second);
            juce::StreamingSocket reservation;check(reservation.createListener(0,"127.0.0.1"),"Reserve ephemeral test port");const auto port=reservation.getBoundPort();reservation.close();
           #if JUCE_MAC
            const auto* other="127.0.0.1";
           #else
            const auto* other="127.0.0.2";
           #endif
            auto master=config(*second,"127.0.0.1",other,Role::worker,port),worker=config(*first,other,"127.0.0.1",Role::controller,port);
            first->configure(master);until([&]{return bool(first->status()["listening"]);},"Master owns listener");
            if(mode=="port_conflict")
            {
                Service conflict(root/"conflict",juce::Uuid().toString(),Role::controller,false);ready(conflict);conflict.configure(master);until([&]{return conflict.status()["lastError"].toString().isNotEmpty();},"Port conflict reported");check(!bool(conflict.status()["listening"]),"Port conflict never reports listening");return 0;
            }
            second->configure(worker);until([&]{return bool(node(*first)["online"])&&bool(node(*second)["online"]);},"TLS and nonce registration before online");
            const auto heartbeat=node(*first)["lastHeartbeatUtcMs"].toString();until([&]{return node(*first)["lastHeartbeatUtcMs"].toString()!=heartbeat;},"Heartbeat advances before role switch");
            first.reset();second.reset();
            first=std::make_unique<Service>(root/"first",firstId,Role::worker,false);second=std::make_unique<Service>(root/"second",secondId,Role::controller,false);ready(*first);ready(*second);
            check(first->pairingCard()["sha256"]==card["sha256"],"Reversed role preserves identity");
            master=config(*first,other,"127.0.0.1",Role::worker,port);worker=config(*second,"127.0.0.1",other,Role::controller,port);
            second->configure(master);until([&]{return bool(second->status()["listening"]);},"New master binds after old listener closes");first->configure(worker);
            until([&]{return bool(node(*first)["online"])&&bool(node(*second)["online"]);},"Both reversed roles authenticate");check(node(*first)["authenticatedRole"].toString()=="master"&&node(*second)["authenticatedRole"].toString()=="worker","GUI snapshots expose only the authenticated peer role");const auto reversed=node(*second)["lastHeartbeatUtcMs"].toString();until([&]{return node(*second)["lastHeartbeatUtcMs"].toString()!=reversed;},"Heartbeat after role switch");return 0;
        }
        engine::AudioEngine audio;control::CommandService commands(audio,root/"instruments",root/"samplers");Bridge bridge(commands,root/"cluster-node-id");
        const auto revision=commands.snapshot().revision;const auto nodeId=bridge.localNodeId();
        if(mode=="standalone"){check(bridge.clusterHostSettings().role==HostRole::standalone,"Fresh installation is standalone");check(!bool(bridge.clusterStatus()["listening"]),"Read snapshot never creates listener");return 0;}
        auto next=bridge.clusterHostSettings();next.role=HostRole::worker;
        if(mode=="authorization")
        {
            check(bridge.setClusterHostSettings(next,bridge.epoch(),false).isNotEmpty(),"Role change requires local confirmation");check(bridge.setClusterHostSettings(next,"old-epoch",true).isNotEmpty(),"Stale epoch refused");++next.generation;check(bridge.setClusterHostSettings(next,bridge.epoch(),true).isNotEmpty(),"Stale generation refused");return 0;
        }
        if(mode=="active_jobs")
        {
            const auto wave=root/"signal.wav";fixtures::wave(wave,48000,1,std::vector<float>(48000,.1f));JobRequest request;request.type="analysis";request.worker="local";request.inputs={wave};request.parameters=object({{"pitch",false}});check(bridge.clusterJobs().submit(request).isNotEmpty(),"Queue existing C2 analysis");check(bridge.setClusterHostSettings(next,bridge.epoch(),true).isNotEmpty(),"Pending submission prevents role change before snapshot publication");bridge.shutdown();return 0;
        }
        const auto oldEpoch=bridge.epoch();check(bridge.setClusterHostSettings(next,oldEpoch,true).isEmpty(),"Explicit worker role succeeds");check(bridge.epoch()!=oldEpoch,"Role change revokes old MCP epoch and write lease");ready(bridge.clusterService());
        check(bridge.clusterService().pairingCard()["role"].toString()=="worker","Integrated service advertises worker role");check(!bool(bridge.clusterStatus()["enabled"]),"Worker requires explicit start; never autostarts");check(!bool(bridge.clusterStatus()["listening"]),"Worker is an outbound TLS client");
        if(mode=="worker"){check(bool(bridge.clusterJobs().capabilities()["worker"]),"Integrated worker reuses existing C2 backend");JobRequest request;request.type="analysis";request.worker="local";check(bridge.clusterJobs().submit(request).isEmpty(),"Worker cannot acquire master submission rights");return 0;}
        if(mode=="restart"){const auto fingerprint=bridge.clusterService().pairingCard()["sha256"];check(bridge.stopClusterWorker().isEmpty(),"Controlled worker stop");ready(bridge.clusterService());check(bridge.clusterService().pairingCard()["sha256"]==fingerprint,"Worker restart preserves pin");return 0;}
        for(auto role:{HostRole::standalone,HostRole::master,HostRole::worker,HostRole::standalone})
        {
            next=bridge.clusterHostSettings();next.role=role;until([&]{return !bridge.clusterJobs().hasActiveJobs();},"Idle coordinator");check(bridge.setClusterHostSettings(next,bridge.epoch(),true).isEmpty(),"Controlled role transition");check(commands.snapshot().revision==revision&&bridge.localNodeId()==nodeId,"Project revision and node ID unchanged by role transition");check(!bool(bridge.clusterStatus()["listening"]),"No implicit listener after role change");
        }
        return 0;
    }
    catch(const std::exception& e){std::cerr<<"C3: "<<e.what()<<'\n';return 1;}
}
