#include "ClusterC32Fixture.h"
using namespace c32test;
namespace {
void run(const std::string& mode,const std::filesystem::path& root)
{
    Fixture f(root);auto next=f.master.configuration();
    if(mode=="add_blocked")
    {
        f.bp.enabled=false;next.peers.push_back(f.bp);require(f.master.configure(next),"Queue second registered worker");
        wait([&]{return f.master.configuration().peers.size()==2;},"Second worker is registered");f.preserved();return;
    }
    if(mode=="invalid_allowlist"||mode=="invalid_certificate"||mode=="node_id"||mode=="duplicate_id"||mode=="duplicate_ip"||mode=="listener_failure"||mode=="persist_failure")
    {
        const auto before=configurationJson(next);const auto revision=next.revision;juce::StreamingSocket occupied;
        if(mode=="invalid_allowlist")next.allowedSubnets.push_back("0.0.0.0/0");
        else if(mode=="listener_failure"){require(occupied.createListener(0,"127.0.0.1"),"Reserve conflicting endpoint");next.port=occupied.getBoundPort();}
        else if(mode=="persist_failure"){std::filesystem::rename(root/"master/configuration.json",root/"master/saved.json");std::filesystem::create_directory(root/"master/configuration.json");next.peers[0].name="Cannot persist";}
        else
        {
            auto p=f.bp;
            if(mode=="invalid_certificate")p.certificate="invalid";
            if(mode=="node_id")p.id=juce::Uuid().toString();
            if(mode=="duplicate_id")p.id=f.ap.id;
            if(mode=="duplicate_ip")p.address=f.ap.address;
            next.peers.push_back(p);
        }
        f.apply(next);require(f.master.status()["configurationError"].toString().isNotEmpty(),"Rejected update has explicit diagnostic");require(f.master.configuration().revision==revision&&encode(configurationJson(f.master.configuration()))==encode(before),"Rejected update keeps entire committed configuration");f.preserved();
        if(mode=="persist_failure"){std::filesystem::remove(root/"master/configuration.json");std::filesystem::rename(root/"master/saved.json",root/"master/configuration.json");}
        return;
    }
    if(mode=="stale"||mode=="concurrent")
    {
        const auto revision=next.revision;auto changed=next;changed.peers[0].name="New name";
        if(mode=="stale"){f.apply(changed);require(!f.master.configure(next,revision),"Stale GUI revision rejected synchronously");require(f.master.configuration().peers[0].name=="New name","Stale update cannot overwrite committed peer edits");}
        else
        {
            std::atomic<int> accepted{};std::vector<std::jthread> writers;
            for(int n=0;n<8;++n)writers.emplace_back([&]{if(f.master.configure(changed,revision))++accepted;});writers.clear();
            wait([&]{return !bool(f.master.status()["configurationPending"]);},"Concurrent update finishes");require(accepted==1,"Exactly one compare-and-swap writer succeeds");
        }
        f.preserved();return;
    }
    if(mode=="limits")
    {next.peers.resize(maxNodes+1);require(!f.master.configure(next,next.revision),"Existing 16-node bound retained");f.preserved();return;}
    f.both();next=f.master.configuration();const auto secondSession=node(f.master,f.bId)["sessionId"].toString();
    if(mode=="add_worker"||mode=="parallel_heartbeat")
    {const auto before=node(f.master,f.bId)["lastHeartbeatMonotonicMs"].toString();wait([&]{return node(f.master,f.bId)["lastHeartbeatMonotonicMs"].toString()!=before;},"Independent second heartbeat advances");}
    else if(mode=="rename"){next.peers[1].name="Renamed worker";f.apply(next);require(node(f.master,f.bId)["sessionId"].toString()==secondSession,"Display-name update preserves that peer TLS session too");}
    else if(mode=="reorder"){std::reverse(next.peers.begin(),next.peers.end());f.apply(next);require(node(f.master,f.bId)["sessionId"].toString()==secondSession,"Stable identity remaps sessions after vector reorder");}
    else if(mode=="remove"){next.peers.erase(next.peers.begin()+1);f.apply(next);require(f.master.configuration().peers.size()==1,"Only selected peer removed");}
    else if(mode=="disable"||mode=="allowlist_remove"||mode=="address"||mode=="certificate")
    {
        if(mode=="disable")next.peers[1].enabled=false;
        if(mode=="allowlist_remove")next.allowedSubnets.erase(next.allowedSubnets.begin()+1);
        if(mode=="address")next.peers[1].address="10.32.1.45";
        if(mode=="certificate"){detail::Identity replacement;replacement.load(root/"replacement",f.bId);next.peers[1].certificate=replacement.pem;next.peers[1].fingerprint=replacement.fingerprint;}
        f.apply(next);require(!bool(node(f.master,f.bId)["online"]),"Only changed peer is disconnected");
        if(mode=="allowlist_remove")require(node(f.master,f.bId)["state"].toString()=="Blocked","Allowlist revocation is visible and enforced before TLS");
        if(mode=="disable"){next=f.master.configuration();next.peers[1].enabled=true;f.apply(next);wait([&]{return bool(node(f.master,f.bId)["online"]);},"Re-enabled worker reconnects with fresh mutual TLS");}
    }
    else if(mode=="reconnect")
    {require(f.master.reconnect(f.bId),"Reconnect selected peer");wait([&]{return bool(node(f.master,f.bId)["online"])&&node(f.master,f.bId)["sessionId"].toString()!=secondSession;},"Only selected peer gets a fresh TLS registration");}
    else if(mode=="worker_loss")
    {auto off=f.b.configuration();off.enabled=false;require(f.b.configure(off),"Controlled second worker outage");wait([&]{return !bool(node(f.master,f.bId)["online"]);},"Second worker outage visible");f.preserved();require(f.b.configure(f.bc),"Restart second worker network");wait([&]{return bool(node(f.master,f.bId)["online"]);},"Second worker recovers");}
    else throw std::runtime_error("Unknown C3.2 case");
    f.preserved();
}
}
int main(int argc,char** argv)
{try{require(argc==3,"mode and isolated QA directory required");const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]))/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);run(argv[1],root);std::cout<<"PASS "<<argv[1]<<'\n';return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
