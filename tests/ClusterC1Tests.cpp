#include <opendaw/bridge/ClusterNetwork.h>
#include "../src/bridge/ClusterSecurity.h"
#include <mbedtls/net_sockets.h>
#include <iostream>
#include <thread>
#include <fstream>
#if JUCE_WINDOWS
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <arpa/inet.h>
#if JUCE_MAC
#include <ifaddrs.h>
#include <net/if.h>
#endif
#endif
using namespace opendaw::bridge;using namespace opendaw::bridge::cluster;
namespace
{
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
const char* fixtureWorkerAddress()
{
   #if JUCE_MAC
    return "127.0.0.1";
   #else
    return "127.0.0.2";
   #endif
}
juce::String deniedSource()
{
   #if JUCE_MAC
    ifaddrs* list{};check(getifaddrs(&list)==0,"Read native addresses for local denied-source fixture");juce::String result;
    for(auto* i=list;i;i=i->ifa_next)if(i->ifa_addr&&i->ifa_addr->sa_family==AF_INET&&(i->ifa_flags&IFF_UP)&&!(i->ifa_flags&IFF_LOOPBACK)&&juce::String(i->ifa_name).startsWith("en"))
    {char address[INET_ADDRSTRLEN]{};inet_ntop(AF_INET,&reinterpret_cast<sockaddr_in*>(i->ifa_addr)->sin_addr,address,sizeof(address));if(privateIPv4(address)){result=address;break;}}
    freeifaddrs(list);check(result.isNotEmpty(),"Physical native address for local denied-source fixture");return result;
   #else
    return "127.0.0.3";
   #endif
}
template<class F>void until(F predicate,const char* message,int ms=5000)
{for(int n=0;n<ms/10;++n){if(predicate())return;std::this_thread::sleep_for(std::chrono::milliseconds(10));}throw std::runtime_error(message);}
Json nodeStatus(Service& s){const auto rows=s.status()["nodes"];return rows.isArray()&&rows.size()?rows[0]:Json();}
void ready(Service& s){until([&]{return bool(s.status()["initialized"])||s.status()["lastError"].toString().isNotEmpty();},"identity initialization");check(s.status()["lastError"].toString().isEmpty(),"identity must initialize without error");}
Peer paired(Service& service,const juce::String& ip,Role role)
{const auto card=service.pairingCard();Peer peer;juce::String error;check(confirmPeer(card,role,card["sha256"].toString(),ip,peer,error),"Explicit fixture pairing");return peer;}
Configuration config(const Peer& peer,const char* local,int port)
{Configuration c;c.enabled=true;c.lanReviewed=true;c.interfaceName="loopback-fixture";c.bindAddress=local;c.port=port;c.allowedSubnets={peer.address+"/32"};c.peers={peer};c.heartbeatMs=100;c.timeoutMs=600;c.handshakeMs=1000;return c;}
struct Pair
{
    std::filesystem::path root;juce::String controllerId{juce::Uuid().toString()},workerId{juce::Uuid().toString()};
    std::unique_ptr<Service> controller,worker;Configuration cc,wc;int port{};
    Pair(const std::filesystem::path& dir):root(dir)
    {
        controller=std::make_unique<Service>(root/"controller",controllerId,Role::controller);worker=std::make_unique<Service>(root/"worker",workerId,Role::worker);ready(*controller);ready(*worker);
        // Ask the OS for an available loopback port instead of guessing a
        // random port that can already be bound or excluded by Windows.
        juce::StreamingSocket reservation;check(reservation.createListener(0,"127.0.0.1"),"Reserve an available loopback fixture port");port=reservation.getBoundPort();check(port>1023,"Assigned fixture port is unprivileged");
        cc=config(paired(*worker,fixtureWorkerAddress(),Role::worker),"127.0.0.1",port);wc=config(paired(*controller,"127.0.0.1",Role::controller),fixtureWorkerAddress(),port);
    }
    void start(){controller->configure(cc);until([&]{return bool(controller->status()["listening"]);},"real controller listener");worker->configure(wc);connected();}
    void connected(){until([&]{return nodeStatus(*controller)["online"]==Json(true)&&nodeStatus(*worker)["online"]==Json(true);},"mutual TLS and nonce registration must really connect");}
};
struct Raw
{
    detail::Identity identity;mbedtls_net_context net;mbedtls_ssl_context ssl;mbedtls_ssl_config tls;mbedtls_x509_crt ca;juce::String nonce;std::uint64_t sequence{};
    Raw(Pair& pair,const std::filesystem::path& identityDir,juce::String id,const char* source=nullptr):nonce("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef")
    {
        mbedtls_net_init(&net);mbedtls_ssl_init(&ssl);mbedtls_ssl_config_init(&tls);mbedtls_x509_crt_init(&ca);identity.load(identityDir,id);
        detail::requireTls(mbedtls_x509_crt_parse(&ca,reinterpret_cast<const unsigned char*>(pair.controller->pairingCard()["certificate"].toString().toRawUTF8()),pair.controller->pairingCard()["certificate"].toString().getNumBytesAsUTF8()+1),"test CA");
        detail::requireTls(mbedtls_ssl_config_defaults(&tls,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT),"test config");
        mbedtls_ssl_conf_authmode(&tls,MBEDTLS_SSL_VERIFY_REQUIRED);mbedtls_ssl_conf_ca_chain(&tls,&ca,nullptr);mbedtls_ssl_conf_rng(&tls,mbedtls_ctr_drbg_random,&identity.random);
        mbedtls_ssl_conf_min_tls_version(&tls,MBEDTLS_SSL_VERSION_TLS1_2);mbedtls_ssl_conf_max_tls_version(&tls,MBEDTLS_SSL_VERSION_TLS1_2);mbedtls_ssl_conf_read_timeout(&tls,2000);
        detail::requireTls(mbedtls_ssl_conf_own_cert(&tls,&identity.certificate,&identity.key),"test cert");detail::requireTls(mbedtls_ssl_setup(&ssl,&tls),"test SSL");detail::requireTls(mbedtls_ssl_set_hostname(&ssl,pair.controllerId.toRawUTF8()),"test host");
        // mbedtls_net_connect initializes Winsock, then bind the actual fixture
        // source identity before connecting to the controller's real socket.
        mbedtls_net_context startup;mbedtls_net_init(&startup);mbedtls_net_connect(&startup,"127.0.0.1","1",MBEDTLS_NET_PROTO_TCP);mbedtls_net_free(&startup);
        net.fd=int(::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP));sockaddr_in local{};local.sin_family=AF_INET;inet_pton(AF_INET,source?source:fixtureWorkerAddress(),&local.sin_addr);check(::bind(net.fd,reinterpret_cast<sockaddr*>(&local),sizeof(local))==0,"raw fixture source bind");
        sockaddr_in remote{};remote.sin_family=AF_INET;remote.sin_port=htons(static_cast<unsigned short>(pair.port));inet_pton(AF_INET,"127.0.0.1",&remote.sin_addr);check(::connect(net.fd,reinterpret_cast<sockaddr*>(&remote),sizeof(remote))==0,"raw fixture connect");
        mbedtls_ssl_set_bio(&ssl,&net,mbedtls_net_send,mbedtls_net_recv,mbedtls_net_recv_timeout);
    }
    ~Raw(){mbedtls_ssl_free(&ssl);mbedtls_ssl_config_free(&tls);mbedtls_x509_crt_free(&ca);mbedtls_net_free(&net);}
    int handshake(){return mbedtls_ssl_handshake(&ssl);}
    void bytes(const unsigned char* data,std::size_t size){while(size){auto n=mbedtls_ssl_write(&ssl,data,size);check(n>0,"raw TLS write");data+=n;size-=std::size_t(n);}}
    void send(Json json){json.getDynamicObject()->setProperty("sequence",opendaw::bridge::id(++sequence));const auto text=encode(json).toStdString();unsigned char header[]={static_cast<unsigned char>(text.size()>>24),static_cast<unsigned char>(text.size()>>16),static_cast<unsigned char>(text.size()>>8),static_cast<unsigned char>(text.size())};bytes(header,4);bytes(reinterpret_cast<const unsigned char*>(text.data()),text.size());}
    Json read(){unsigned char header[4]{};readBytes(header,4);const std::size_t count=(std::size_t(header[0])<<24)|(std::size_t(header[1])<<16)|(std::size_t(header[2])<<8)|header[3];check(count>0&&count<=frameLimit,"raw frame limit");std::string data(count,'\0');readBytes(reinterpret_cast<unsigned char*>(data.data()),count);Json j;check(decode(juce::String::fromUTF8(data.data(),int(data.size())),j),"raw JSON decode");return j;}
    void readBytes(unsigned char* data,std::size_t size){while(size){const auto n=mbedtls_ssl_read(&ssl,data,size);check(n>0,"raw TLS read");data+=n;size-=std::size_t(n);}}
    void hello(Pair& pair,int version=wireMajor,juce::String nodeId={}){auto node=localNode(nodeId.isEmpty()?pair.workerId:nodeId);node.audioFormats.clear();node.pluginFormats.clear();node.services={"cluster.status","cluster.heartbeat"};send(object({{"type","hello"},{"wireMajor",version},{"wireMinor",wireMinor},{"role","worker"},{"nonce",nonce},{"node",serialize(node)}}));}
    void registerNode(Pair& pair){check(handshake()==0,"raw mutual TLS");const auto helloMessage=read();hello(pair);const auto ack=read();check(ack["echo"].toString()==nonce,"server nonce confirmation");send(object({{"type","registered"},{"echo",helloMessage["nonce"]},{"nonce",nonce}}));until([&]{return bool(nodeStatus(*pair.controller)["online"]);},"raw fixture registered");}
};
void run(const std::string& mode,const std::filesystem::path& root)
{
    if(mode=="addresses")
    {
        for(const auto* ip:{"10.1.2.3","172.16.1.2","172.31.2.3","192.168.50.20"})check(privateIPv4(ip),"private canonical LAN IPv4 accepted");
        for(const auto* ip:{"0.0.0.0","8.8.8.8","100.64.0.1","172.32.0.1","169.254.1.2","192.168.1.255","192.168.01.2","example.com","::1"})check(!privateIPv4(ip),"public, wildcard, VPN CGNAT, link-local and nonliteral addresses rejected");
       #if !defined(OPENDAW_CLUSTER_LOOPBACK_TEST)
        check(!privateIPv4("127.0.0.1"),"Production never permits the loopback fixture");
       #endif
        check(inSubnet("192.168.50.20","192.168.50.0/24")&&!inSubnet("192.168.51.20","192.168.50.0/24")&&!inSubnet("192.168.50.20","0.0.0.0/0"),"bounded CIDR checks");return;
    }
    if(mode=="configuration"||mode=="interface_binding")
    {
        check(!Configuration{}.enabled,"default disabled");Configuration c;c.port=48080;Json j=configurationJson(c);Configuration copy;check(parseConfiguration(j,copy)&&copy.port==48080&&!copy.enabled,"port persistence");
        for(int port:{0,80,47501,47502,47503,65536}){c.port=port;check(validateConfiguration(c,Role::controller,{}).isNotEmpty(),"invalid/reserved ports rejected");}c.port=47500;c.enabled=true;c.lanReviewed=true;c.bindAddress="0.0.0.0";check(validateConfiguration(c,Role::controller,lanInterfaces()).isNotEmpty(),"no implicit all-interface listener");
        c.enabled=false;c.peers.resize(maxNodes+1);check(validateConfiguration(c,Role::controller,{}).isNotEmpty(),"bounded peer storage");return;
    }
    if(mode=="identity"||mode=="pairing"||mode=="invalid_certificate")
    {
        const auto id=juce::Uuid().toString();detail::Identity identity;identity.load(root/"identity",id);const auto hash=identity.fingerprint;detail::Identity again;again.load(root/"identity",id);check(hash==again.fingerprint,"stable persisted identity and certificate/key binding");
        auto card=publicCard(id,"QA Worker",Role::worker,identity.pem);Peer peer;juce::String error;check(!confirmPeer(card,Role::worker,"not-compared","192.168.50.21",peer,error),"no TOFU or unknown-device trust");
        check(confirmPeer(card,Role::worker,hash,"192.168.50.21",peer,error),"explicit out-of-band fingerprint confirmation");check(!parseCard(card,Role::controller,peer,error),"pairing role is explicit");
        card.getDynamicObject()->setProperty("nodeId",juce::Uuid().toString());check(!parseCard(card,Role::worker,peer,error),"certificate UUID mismatch rejected");card.getDynamicObject()->setProperty("certificate","garbage");check(!parseCard(card,Role::worker,peer,error),"invalid certificate rejected");
       #if JUCE_WINDOWS
        std::ifstream file(root/"identity"/"identity.key",std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(file)),{});check(bytes.find("PRIVATE KEY")==std::string::npos,"Windows key is DPAPI encrypted at rest");
       #endif
        if(mode=="identity")
        {
            std::filesystem::create_directory(root/"identity"/"configuration.json");Service failed(root/"identity",id,Role::controller);
            until([&]{return failed.status()["lastError"].toString().isNotEmpty();},"invalid storage fails closed");
            const auto state=failed.status();check(!bool(state["listening"])&&!bool(state["enabled"])&&!state["lastError"].toString().contains(root.filename().string()),"read diagnostics never disclose private storage paths");
        }
        return;
    }
    if(mode=="disabled"||mode=="shutdown"||mode=="queue")
    {
        Service service(root/"service",juce::Uuid().toString(),Role::controller);ready(service);check(!bool(service.status()["enabled"])&&!bool(service.status()["listening"]),"no default listener");
        Configuration c;c.port=49001;for(int i=0;i<1000;++i)check(service.configure(c),"latest-only bounded GUI command slot");until([&]{return int(service.status()["port"])==49001;},"asynchronous config applied");
        const auto start=std::chrono::steady_clock::now();service.stop();check(std::chrono::steady_clock::now()-start<std::chrono::milliseconds(500),"bounded worker shutdown");return;
    }
   #if defined(OPENDAW_CLUSTER_LOOPBACK_TEST)
    Pair pair(root);
    if(mode=="reconnect_budget")
    {
        pair.wc.maxReconnects=1;pair.worker->configure(pair.wc);
        until([&]{return int(nodeStatus(*pair.worker)["reconnectAttempts"])==2;},"bounded retry budget",5000);
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));check(int(nodeStatus(*pair.worker)["reconnectAttempts"])==2&&!bool(nodeStatus(*pair.worker)["online"]),"no endless aggressive retry");return;
    }
    if(mode=="wrong_server_certificate")
    {
        Service stranger(root/"stranger",juce::Uuid().toString(),Role::controller);ready(stranger);pair.wc.peers={paired(stranger,"127.0.0.1",Role::controller)};
        pair.controller->configure(pair.cc);until([&]{return bool(pair.controller->status()["listening"]);},"listener");pair.worker->configure(pair.wc);
        until([&]{return nodeStatus(*pair.worker)["state"].toString()=="Error";},"client rejects unexpected server certificate");check(!bool(nodeStatus(*pair.worker)["online"]),"no authentication via a different controller");return;
    }
    if(mode=="mutual_auth"||mode=="heartbeat"||mode=="disconnect"||mode=="reconnect"||mode=="worker_abort"||mode=="status")
    {
        pair.start();check(nodeStatus(*pair.controller)["authenticatedNodeId"].toString()==pair.workerId,"actual authenticated UUID, not a simulated Online flag");
        until([&]{std::uint64_t n{};return unsignedId(nodeStatus(*pair.controller)["lastHeartbeatMonotonicMs"],n)&&n>0;},"heartbeat received");
        std::this_thread::sleep_for(std::chrono::milliseconds(300));check(bool(nodeStatus(*pair.controller)["online"]),"heartbeats maintain live connection");
        if(mode=="disconnect"||mode=="reconnect"||mode=="worker_abort")
        {
            pair.worker->stop();until([&]{return !bool(nodeStatus(*pair.controller)["online"]);},"worker process shutdown becomes offline");
            if(mode=="reconnect"){pair.worker=std::make_unique<Service>(root/"worker",pair.workerId,Role::worker,false);ready(*pair.worker);pair.worker->configure(pair.wc);pair.connected();}
        }
        if(mode=="status"){auto json=pair.controller->status();json.getDynamicObject()->setProperty("enabled",false);check(bool(pair.controller->status()["enabled"]),"read snapshots detached from mutable runtime");check(!bool(json["remoteAudio"])&&!bool(json["jobsEnabled"]),"status cannot authorize audio or jobs");}
        return;
    }
    pair.controller->configure(pair.cc);until([&]{return bool(pair.controller->status()["listening"]);},"raw fixture listener");
    if(mode=="denied_peer")
    {const auto source=deniedSource();Raw raw(pair,root/"worker",pair.workerId,source.toRawUTF8());check(raw.handshake()!=0,"disallowed source IP rejected before TLS even with a paired certificate");check(!bool(nodeStatus(*pair.controller)["online"]),"IP and certificate policy both required");return;}
    if(mode=="untrusted")
    {Raw raw(pair,root/"untrusted",juce::Uuid().toString());check(raw.handshake()!=0,"untrusted client certificate fails mutual TLS");until([&]{return nodeStatus(*pair.controller)["state"].toString()=="Error";},"TLS rejection is visible");check(!bool(nodeStatus(*pair.controller)["online"]),"untrusted never online");return;}
    Raw raw(pair,root/"worker",pair.workerId);
    if(mode=="protocol"||mode=="identity_mismatch"||mode=="handshake_timeout")
    {
        check(raw.handshake()==0,"TLS before registration");if(mode=="protocol")raw.hello(pair,99);if(mode=="identity_mismatch")raw.hello(pair,wireMajor,juce::Uuid().toString());
        until([&]{const auto state=nodeStatus(*pair.controller)["state"].toString();return state=="Error"||state=="Incompatible";},"invalid or missing registration rejected");check(!bool(nodeStatus(*pair.controller)["online"]),"invalid registration never online");return;
    }
    raw.registerNode(pair);
    if(mode=="heartbeat_timeout")until([&]{return !bool(nodeStatus(*pair.controller)["online"]);},"nonresponsive TLS peer heartbeat times out");
    else if(mode=="oversize"||mode=="memory_limit"){const unsigned char header[]={0,1,0,0};raw.bytes(header,4);until([&]{return !bool(nodeStatus(*pair.controller)["online"]);},"length rejected before any payload allocation");}
    else if(mode=="invalid_message"){raw.send(object({{"type","run_shell"},{"command","must never execute"}}));until([&]{return !bool(nodeStatus(*pair.controller)["online"]);},"arbitrary commands are not protocol messages");}
    else if(mode=="invalid_json"||mode=="embedded_nul")
    {const unsigned char invalid[]={0,0,0,5,'{','}',0,'{','}'};const unsigned char json[]={0,0,0,1,'{'};if(mode=="invalid_json")raw.bytes(json,sizeof(json));else raw.bytes(invalid,sizeof(invalid));until([&]{return !bool(nodeStatus(*pair.controller)["online"]);},"malformed or NUL-truncated payload rejected");}
    else if(mode=="replay"){raw.sequence=1;raw.send(object({{"type","ping"}}));until([&]{return !bool(nodeStatus(*pair.controller)["online"]);},"replayed sequence rejected");}
    else if(mode=="stale_nonce"){raw.send(object({{"type","registered"},{"nonce",raw.nonce},{"echo",raw.nonce}}));until([&]{return !bool(nodeStatus(*pair.controller)["online"]);},"old registration cannot refresh a live session");}
    else if(mode=="slow_frame"){const unsigned char header[]={0,0,1,0};raw.bytes(header,4);until([&]{return !bool(nodeStatus(*pair.controller)["online"]);},"partial-frame or heartbeat timeout closes slow sender");}
    else throw std::runtime_error("Unknown loopback case");
   #else
    throw std::runtime_error("Unknown policy case");
   #endif
}
}
int main(int argc,char** argv)
{
    try{check(argc==3,"mode and QA directory required");const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]))/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);run(argv[1],root);std::cout<<"PASS "<<argv[1]<<'\n';return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
