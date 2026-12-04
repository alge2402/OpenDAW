#pragma once
#include <opendaw/bridge/ClusterNetwork.h>
#include "../src/bridge/ClusterSecurity.h"
#include <thread>
#include <iostream>
#include <fstream>
#include <array>
#if JUCE_MAC
#include <ifaddrs.h>
#include <arpa/inet.h>
#endif
using namespace opendaw::bridge;
using namespace opendaw::bridge::cluster;
namespace c32test {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> void wait(F done,const char* why,int ms=5000)
{const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);do{if(done())return;std::this_thread::sleep_for(std::chrono::milliseconds(10));}while(std::chrono::steady_clock::now()<end);throw std::runtime_error(why);}
Json node(Service& service,const juce::String& id)
{const auto rows=service.status()["nodes"];if(rows.isArray())for(const auto& row:*rows.getArray())if(row["nodeId"].toString()==id)return row;return {};}
juce::String secondAddress()
{
#if JUCE_MAC
    ifaddrs* list{};require(getifaddrs(&list)==0,"Read existing native address");juce::String result;
    for(auto* p=list;p;p=p->ifa_next)if(p->ifa_addr&&p->ifa_addr->sa_family==AF_INET&&juce::String(p->ifa_name).startsWith("en"))
    {char ip[INET_ADDRSTRLEN]{};inet_ntop(AF_INET,&reinterpret_cast<sockaddr_in*>(p->ifa_addr)->sin_addr,ip,sizeof(ip));if(privateIPv4(ip)){result=ip;break;}}
    freeifaddrs(list);require(result.isNotEmpty(),"Existing physical address for second native fixture");return result;
#else
    return "127.0.0.3";
#endif
}
struct Fixture {
    std::filesystem::path root;juce::String masterId,aId,bId;
    Service master,a,b;Configuration mc,ac,bc;Peer ap,bp;std::uint64_t firstHeartbeat{};juce::String firstSession,firstAuthentications,listenerGeneration;
    explicit Fixture(std::filesystem::path dir,std::array<juce::String,3> ids={juce::Uuid().toString(),juce::Uuid().toString(),juce::Uuid().toString()},std::array<std::shared_ptr<Extension>,3> extensions={}):root(std::move(dir)),masterId(ids[0]),aId(ids[1]),bId(ids[2]),master(root/"master",masterId,Role::controller,false,extensions[0]),a(root/"a",aId,Role::worker,false,extensions[1]),b(root/"b",bId,Role::worker,false,extensions[2])
    {
        // Three fresh RSA/TLS identities can exceed five seconds on the older
        // physical macOS QA host under load. This changes only test bootstrap;
        // production handshake/heartbeat/pin-validation timeouts are unchanged.
        wait([&]{return bool(master.status()["initialized"])&&bool(a.status()["initialized"])&&bool(b.status()["initialized"]);},"Initialize disposable TLS identities",20000);
        auto peer=[](Service& other,Role role,const juce::String& address){Peer p;juce::String error;auto card=other.pairingCard();require(confirmPeer(card,role,card["sha256"].toString(),address,p,error),"Explicit fixture certificate pin");return p;};
        juce::StreamingSocket port;require(port.createListener(0,"127.0.0.1"),"Reserve loopback port");const auto number=port.getBoundPort();port.close();
#if JUCE_MAC
        const juce::String first="127.0.0.1";
#else
        const juce::String first="127.0.0.2";
#endif
        ap=peer(a,Role::worker,first);bp=peer(b,Role::worker,secondAddress());
        auto config=[&](const juce::String& local,const Peer& remote){Configuration c;c.enabled=true;c.lanReviewed=true;c.interfaceName="loopback-fixture";c.bindAddress=local;c.port=number;c.heartbeatMs=100;c.timeoutMs=2000;c.allowedSubnets={remote.address+"/32"};c.peers={remote};return c;};
        mc=config("127.0.0.1",ap);ac=config(first,peer(master,Role::controller,"127.0.0.1"));bc=config(bp.address,peer(master,Role::controller,"127.0.0.1"));
        require(master.configure(mc),"Start fixture master");wait([&]{return bool(master.status()["listening"]);},"Master listener");require(a.configure(ac),"Start first worker");
        wait([&]{return bool(node(master,aId)["online"]);},"First real mutual TLS connection");unsignedId(node(master,aId)["lastHeartbeatMonotonicMs"],firstHeartbeat);
        firstSession=node(master,aId)["sessionId"].toString();firstAuthentications=node(master,aId)["authentications"].toString();listenerGeneration=master.status()["listenerGeneration"].toString();
    }
    ~Fixture(){b.stop();a.stop();master.stop();}
    void preserved()
    {
        require(bool(master.status()["enabled"])&&bool(master.status()["listening"])&&bool(node(master,aId)["online"]),"Adding/changing another worker must preserve the first TLS connection and master listener");
        require(firstSession.isNotEmpty()&&node(master,aId)["sessionId"].toString()==firstSession&&node(master,aId)["authentications"].toString()==firstAuthentications,"Unrelated peer keeps exact TLS session and authentication generation");
        require(master.status()["listenerGeneration"].toString()==listenerGeneration,"Listener socket is preserved");
        wait([&]{std::uint64_t beat{};unsignedId(node(master,aId)["lastHeartbeatMonotonicMs"],beat);return beat>firstHeartbeat;},"First heartbeat advances without reauthentication");
    }
    void apply(Configuration c){const auto rev=master.configuration().revision;require(master.configure(std::move(c),rev),"Queue current configuration revision");wait([&]{return !bool(master.status()["configurationPending"]);},"Atomic update finishes");}
    void both()
    {
        auto c=master.configuration();c.peers.push_back(bp);c.allowedSubnets.push_back(bp.address+"/32");apply(c);require(master.status()["configurationError"].toString().isEmpty(),"Second peer configuration accepted");
        require(b.configure(bc),"Start second real worker");wait([&]{return bool(node(master,bId)["online"]);},"Second mutual TLS connection");preserved();
    }
};
}
