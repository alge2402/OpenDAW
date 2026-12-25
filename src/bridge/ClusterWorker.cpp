#include <opendaw/BuildInfo.h>
#include <opendaw/UpdateGate.h>
#include "ClusterSecurity.h"
#include <iostream>
#include <csignal>
#include <thread>
#include <map>
#if defined(OPENDAW_CLUSTER_C2_AUDIO)
#include <opendaw/bridge/ClusterAudio.h>
#endif
using namespace opendaw::bridge;
using namespace opendaw::bridge::cluster;
namespace
{
volatile std::sig_atomic_t interrupted{};
void signalHandler(int){interrupted=1;}
void waitReady(Service& service)
{
    for(int n=0;n<1000;++n){const auto status=service.status();if(bool(status["initialized"]))return;const auto error=status["lastError"].toString();if(error.isNotEmpty())throw std::runtime_error(error.toStdString());std::this_thread::sleep_for(std::chrono::milliseconds(10));}throw std::runtime_error("Identity initialization timeout");
}
}
int main(int argc,char** argv)
{
    if(opendaw::update::pending())return 75;
    try
    {
        std::map<std::string,std::string> args;
        for(int i=1;i<argc;++i)
        {
            const std::string key=argv[i];if(!key.starts_with("--")||args.contains(key))throw std::runtime_error("Invalid or duplicate command line option");
            const bool flag=key=="--init"||key=="--interfaces"||key=="--show-card"||key=="--status"||key=="--run"||key=="--enable"||key=="--lan-reviewed"||key=="--help"||key=="--jobs";
            if(flag)args[key]="true";else{if(i+1>=argc)throw std::runtime_error("Missing option value");args[key]=argv[++i];}
        }
        if(args.empty()||args.contains("--help"))
        {
            std::cout<<"OpenDAW-Cluster-Worker "<<opendaw::build::productVersion<<" / C1 LAN + optional C2 offline compute\n"
                "  --interfaces\n  --storage ABSOLUTE_DIRECTORY --init\n  --storage DIR --show-card\n"
                "  --storage DIR --trust-controller PUBLIC_CARD --fingerprint COMPARED_SHA256\n"
                "    --address CONTROLLER_LAN_IP --interface NAME --bind WORKER_LAN_IP\n"
                "    --allow CIDR [--port 47500] --lan-reviewed\n"
                "  --storage DIR --run --enable [--duration SECONDS]\n"
                "  --storage DIR --status\n"
                "  --storage DIR --run --enable --jobs --jobs-storage ABSOLUTE_PRIVATE_DIR\n"
                "    [--slots 2 --ram-mib 512 --total-ram-mib 1024 --cpu-percent 25]\n"
                "    [--temp-mib 2048 --cache-mib 1024 --transfer-mib 512 --job-seconds 300]\n"
                "  --storage DIR --jobs --jobs-storage DIR --clear-cache SHA256\n"
                "  --storage DIR --jobs --jobs-storage DIR --clear-job CONSUMED_JOB_ID\n"
                "Compare fingerprints on both machines locally before trusting. No automatic service.\n";return 0;
        }
        const std::vector<std::string> known={"--init","--interfaces","--show-card","--status","--run","--enable","--lan-reviewed","--help","--storage","--trust-controller","--fingerprint","--address","--interface","--bind","--allow","--port","--heartbeat","--timeout","--duration","--jobs","--jobs-storage","--slots","--ram-mib","--total-ram-mib","--cpu-percent","--temp-mib","--cache-mib","--transfer-mib","--job-seconds","--clear-cache","--clear-job"};
        for(const auto& [key,value]:args)if(std::find(known.begin(),known.end(),key)==known.end())throw std::runtime_error("Unknown worker option");
        if(args.contains("--interfaces")){auto list=array();for(const auto& i:lanInterfaces())list.append(object({{"interface",i.name},{"address",i.address},{"prefix",int(i.prefix)}}));std::cout<<encode(list)<<'\n';return 0;}
        if(!args.contains("--storage"))throw std::runtime_error("--storage is required");const auto storage=std::filesystem::u8path(args.at("--storage"));detail::secureDirectory(storage);
        juce::String nodeId;const auto idFile=storage/"node-id";
        if(std::filesystem::exists(idFile))nodeId=juce::String(detail::readPrivate(idFile,false,128)).trim();
        else{if(!args.contains("--init"))throw std::runtime_error("Initialize locally with --init first");nodeId=juce::Uuid().toString();detail::writePrivate(idFile,nodeId.toStdString()+"\n");}
        std::shared_ptr<Extension> extension;
       #if defined(OPENDAW_CLUSTER_C2_AUDIO)
        std::shared_ptr<Jobs> jobs;
        if(args.contains("--jobs"))
        {
            if(!args.contains("--jobs-storage"))throw std::runtime_error("--jobs requires explicit private --jobs-storage");JobLimits limits;
            auto setting=[&](const char* key,std::uint64_t fallback){return args.contains(key)?std::stoull(args.at(key)):fallback;};
            limits.slots=unsigned(setting("--slots",limits.slots));limits.cpuPercent=unsigned(setting("--cpu-percent",limits.cpuPercent));limits.maxSeconds=unsigned(setting("--job-seconds",limits.maxSeconds));
            limits.ramPerJob=setting("--ram-mib",limits.ramPerJob>>20)<<20;limits.totalRam=setting("--total-ram-mib",limits.totalRam>>20)<<20;limits.tempBytes=setting("--temp-mib",limits.tempBytes>>20)<<20;limits.cacheBytes=setting("--cache-mib",limits.cacheBytes>>20)<<20;limits.transferBytes=setting("--transfer-mib",limits.transferBytes>>20)<<20;
            const auto executable=std::filesystem::absolute(std::filesystem::u8path(argv[0])).parent_path()/
               #if JUCE_WINDOWS
                "OpenDAW-Cluster-Compute.exe";
               #else
                "OpenDAW-Cluster-Compute";
               #endif
            jobs=std::make_shared<Jobs>(std::filesystem::u8path(args.at("--jobs-storage")),nodeId,true,audioJobExecutor(executable,limits),validateAudioJobResult,limits);extension=jobs;
        }
       #else
        if(args.contains("--jobs"))throw std::runtime_error("This status-only C1 worker has no audio computation backend");
       #endif
        Service service(storage,nodeId,Role::worker,false,extension);waitReady(service);
       #if defined(OPENDAW_CLUSTER_C2_AUDIO)
        if(args.contains("--clear-cache")||args.contains("--clear-job"))
        {
            if(!jobs)throw std::runtime_error("Explicit --jobs and --jobs-storage required for cleanup");const bool accepted=args.contains("--clear-cache")?jobs->eraseCache(juce::String(args.at("--clear-cache"))):jobs->cleanup(juce::String(args.at("--clear-job")));if(!accepted)throw std::runtime_error("Invalid cache digest/job ID or cleanup queue full");std::this_thread::sleep_for(std::chrono::milliseconds(100));jobs->shutdown();std::cout<<"Targeted offline artifact cleanup processed; consumed job IDs remain protected.\n";return 0;
        }
       #endif
        if(args.contains("--init")||args.contains("--show-card")){std::cout<<encode(service.pairingCard())<<'\n';return 0;}
        if(args.contains("--trust-controller"))
        {
            for(const auto* key:{"--fingerprint","--address","--interface","--bind","--allow","--lan-reviewed"})if(!args.contains(key))throw std::runtime_error("Trust requires fingerprint, address, interface, bind, allow and --lan-reviewed");
            juce::File cardFile(juce::String::fromUTF8(args.at("--trust-controller").c_str()));if(!cardFile.existsAsFile()||cardFile.getSize()>12288)throw std::runtime_error("Invalid public pairing file");Json card;Peer peer;juce::String error;
            if(!decode(cardFile.loadFileAsString(),card)||!confirmPeer(card,Role::controller,juce::String(args.at("--fingerprint")),juce::String(args.at("--address")),peer,error))throw std::runtime_error(error.isEmpty()?"Invalid pairing card":error.toStdString());
            Configuration config;config.bindAddress=args.at("--bind");config.interfaceName=args.at("--interface");config.allowedSubnets={juce::String(args.at("--allow"))};config.peers={peer};config.lanReviewed=true;
            if(args.contains("--port"))config.port=std::stoi(args.at("--port"));if(args.contains("--heartbeat"))config.heartbeatMs=std::stoi(args.at("--heartbeat"));if(args.contains("--timeout"))config.timeoutMs=std::stoi(args.at("--timeout"));
            config.enabled=true;const auto invalid=validateConfiguration(config,Role::worker,lanInterfaces());if(invalid.isNotEmpty())throw std::runtime_error(invalid.toStdString());config.enabled=false;service.configure(config);
            const auto expected=encode(configurationJson(config));
            for(int n=0;n<500&&encode(configurationJson(service.configuration()))!=expected;++n)std::this_thread::sleep_for(std::chrono::milliseconds(10));
            if(encode(configurationJson(service.configuration()))!=expected||service.status()["lastError"].toString().isNotEmpty())throw std::runtime_error("Trust configuration could not be saved");
            std::cout<<"Controller trust saved locally; worker remains disabled.\n";return 0;
        }
        if(args.contains("--status")){std::cout<<encode(service.status())<<'\n';return 0;}
        if(!args.contains("--run")||!args.contains("--enable"))throw std::runtime_error("Networking requires explicit --run --enable");
        auto config=service.configuration();config.enabled=true;const auto invalid=validateConfiguration(config,Role::worker,lanInterfaces());if(invalid.isNotEmpty())throw std::runtime_error(invalid.toStdString());service.configure(config);
        std::signal(SIGINT,signalHandler);std::signal(SIGTERM,signalHandler);const auto start=std::chrono::steady_clock::now();const auto seconds=args.contains("--duration")?std::stoi(args.at("--duration")):0;
        while(!interrupted)
        {
            if(opendaw::update::pending()
            #if defined(OPENDAW_CLUSTER_C2_AUDIO)
                && (!jobs || !jobs->hasActiveJobs())
            #endif
            )break;
            auto status=service.status();
           #if defined(OPENDAW_CLUSTER_C2_AUDIO)
            if(jobs){auto offline=jobs->status();const auto rows=offline["jobs"];if(rows.isArray())for(auto& row:*rows.getArray()){row.getDynamicObject()->removeProperty("result");row.getDynamicObject()->removeProperty("history");}status.getDynamicObject()->setProperty("offline",offline);status.getDynamicObject()->setProperty("jobsEnabled",true);}
           #endif
            std::cout<<encode(status).toStdString()<<'\n'<<std::flush;
            if(seconds>0&&std::chrono::steady_clock::now()-start>=std::chrono::seconds(seconds))break;
            for(int n=0;n<100&&!interrupted;++n)std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        service.stop();return 0;
    }
    catch(const std::exception& e){std::cerr<<"OpenDAW C1: "<<e.what()<<'\n';return 1;}
}
