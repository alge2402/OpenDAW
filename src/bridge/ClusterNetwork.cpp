#include "ClusterAudioFields.h"
#include "ClusterSecurity.h"
#include "ClusterAudioJson.h"
#include <mbedtls/net_sockets.h>
#include <array>
#include <deque>
#include <mutex>
#include <thread>
#include <set>
#if JUCE_MAC
#include <juce_events/juce_events.h>
#endif
#if JUCE_WINDOWS
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#endif

namespace opendaw::bridge::cluster
{
namespace
{
// Same UUID means the same host, even when a second process uses another path.
// The process-local set also covers POSIX locks which can be process-reentrant.
std::mutex leaseMutex;
std::set<juce::String> leasedNodes;
struct NodeLease
{
    juce::String node;juce::InterProcessLock lock;bool owned{};
    explicit NodeLease(const juce::String& id):node(id),lock("OpenDAW-cluster-node-"+id)
    {
        std::lock_guard guard(leaseMutex);
        if(leasedNodes.contains(id)||!lock.enter(0))throw std::runtime_error("Node identity already owned by another cluster instance");
        try{leasedNodes.insert(id);owned=true;}catch(...){lock.exit();throw;}
    }
    ~NodeLease(){if(owned){std::lock_guard guard(leaseMutex);leasedNodes.erase(node);lock.exit();}}
};
using Clock=std::chrono::steady_clock;
std::uint64_t nowMs(){return std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());}
bool wantsIo(int rc){return rc==MBEDTLS_ERR_SSL_WANT_READ||rc==MBEDTLS_ERR_SSL_WANT_WRITE;}
int tlsSend(void* context,const unsigned char* bytes,std::size_t count)
{
   #if JUCE_LINUX
    // Our explicit-address sockets intentionally bypass mbedtls_net_connect /
    // net_bind. Do not depend on their process-wide SIGPIPE handler: a closed
    // peer must become an ordinary disconnect, never terminate the DAW/worker.
    const int fd=static_cast<mbedtls_net_context*>(context)->fd;
    const auto result=::send(fd,bytes,count,MSG_NOSIGNAL);if(result>=0)return int(result);
    if(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR)return MBEDTLS_ERR_SSL_WANT_WRITE;
    return errno==EPIPE||errno==ECONNRESET?MBEDTLS_ERR_NET_CONN_RESET:MBEDTLS_ERR_NET_SEND_FAILED;
   #else
    return mbedtls_net_send(context,bytes,count);
   #endif
}
juce::String diagnosticError(const std::exception& error)
{
    // The read-only MCP snapshot must not disclose private storage paths from
    // std::filesystem's exception text, even when initialization fails.
    if(const auto* file=dynamic_cast<const std::filesystem::filesystem_error*>(&error))return "Local cluster storage operation failed ("+juce::String(file->code().value())+")";
    return juce::String::fromUTF8(error.what()).substring(0,256);
}
sockaddr_in endpoint(const juce::String& ip,int port)
{
    sockaddr_in address{};address.sin_family=AF_INET;address.sin_port=htons(static_cast<unsigned short>(port));
    if(inet_pton(AF_INET,ip.toRawUTF8(),&address.sin_addr)!=1)throw std::runtime_error("Literal IPv4 endpoint required");return address;
}
void nonblocking(mbedtls_net_context& net){detail::requireTls(mbedtls_net_set_nonblock(&net),"Nonblocking LAN socket");}
struct Net
{
    mbedtls_net_context value;
    Net(){mbedtls_net_init(&value);}~Net(){mbedtls_net_free(&value);}
    void close(){mbedtls_net_free(&value);}
};
struct SocketRuntime
{
    SocketRuntime(){
       #if JUCE_WINDOWS
        WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data)!=0)throw std::runtime_error("LAN socket initialization failed");
       #endif
    }
    ~SocketRuntime(){
       #if JUCE_WINDOWS
        WSACleanup();
       #endif
    }
};
void openBound(Net& net,const juce::String& address,int port)
{
    net.value.fd=int(::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP));if(net.value.fd<0)throw std::runtime_error("Cannot create LAN socket");
   #if JUCE_WINDOWS
    const int exclusive=1;setsockopt(net.value.fd,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof(exclusive));
   #else
    const int enabled=1;setsockopt(net.value.fd,SOL_SOCKET,SO_REUSEADDR,&enabled,sizeof(enabled));
   #endif
    const auto local=endpoint(address,port);if(::bind(net.value.fd,reinterpret_cast<const sockaddr*>(&local),sizeof(local))!=0)throw std::runtime_error("Cannot bind selected LAN address/port");nonblocking(net.value);
   #if defined(SO_NOSIGPIPE)
    const int noSignal=1;setsockopt(net.value.fd,SOL_SOCKET,SO_NOSIGPIPE,&noSignal,sizeof(noSignal));
   #endif
}
struct Record
{
    Peer peer;Node node;Json extension;ConnectionState state{ConnectionState::disconnected};
    juce::String error,handshake{"not_started"},sessionId;std::uint64_t lastHeartbeat{},lastHeartbeatUtc{},rtt{},nextAttempt{},authentications{};int attempts{};
};
struct Session
{
    Net net;mbedtls_ssl_context ssl;mbedtls_ssl_config tls;mbedtls_x509_crt trust;
    std::size_t index{};bool tcpPending{},tlsReady{},helloReceived{},registered{},dead{},bulkConfigured{};std::uint64_t audioUntilMs{};
    std::uint64_t created{},frameStarted{},lastHeartbeat{},lastPing{},pingSequence{},pingSent{},txSequence{},rxSequence{};
    juce::String localNonce,remoteNonce;Json remoteExtension;
    std::array<unsigned char,frameLimit+4> rx{};std::size_t received{},expected{4};
    std::deque<std::vector<unsigned char>> tx;std::size_t sent{};
    Session(){mbedtls_ssl_init(&ssl);mbedtls_ssl_config_init(&tls);mbedtls_x509_crt_init(&trust);}
    ~Session(){mbedtls_ssl_free(&ssl);mbedtls_ssl_config_free(&tls);mbedtls_x509_crt_free(&trust);}
    void send(Json message)
    {
        if(message[audioKeys::type].toString()=="c35-meters" && tx.size()>=24)return; // Reserve queue capacity for live/control traffic.
        if(message[audioKeys::type].toString()=="c34-audio")audioUntilMs=nowMs()+1000;
        const auto caps=remoteExtension[audioKeys::c34MasterSync];
        const bool bulk=registered && (int(caps[audioKeys::contents])==1 || int(caps[audioKeys::performance])==1);
        if(tx.size()>=std::size_t(bulk?32:4))throw std::runtime_error("Bounded cluster send queue is full");
        message.getDynamicObject()->setProperty(audioKeys::sequence,id(++txSequence));const auto text=detail::encodeTransport(message);const auto count=text.getNumBytesAsUTF8();
        if(count==0||count>frameLimit)throw std::runtime_error("Outgoing cluster frame exceeds limit");
        std::vector<unsigned char> bytes(count+4);bytes[0]=static_cast<unsigned char>(count>>24);bytes[1]=static_cast<unsigned char>(count>>16);bytes[2]=static_cast<unsigned char>(count>>8);bytes[3]=static_cast<unsigned char>(count);
        std::memcpy(bytes.data()+4,text.toRawUTF8(),count);tx.push_back(std::move(bytes));
    }
};
}
const char* stateName(ConnectionState s) noexcept
{
    switch(s){case ConnectionState::disabled:return "Disabled";case ConnectionState::disconnected:return "Disconnected";case ConnectionState::connecting:return "Connecting";case ConnectionState::authenticating:return "Authenticating";case ConnectionState::connected:return "Connected";case ConnectionState::incompatible:return "Incompatible";case ConnectionState::error:return "Error";case ConnectionState::blocked:return "Blocked";}return "Error";
}
Json disabledStatus(const juce::String& nodeId)
{
    return object({{"enabled",false},{"state","Disabled"},{"nodeId",nodeId},{"port",47500},{"listening",false},{"bind",""},{"interface",""},{"wireMajor",wireMajor},{"wireMinor",wireMinor},{"nodes",array()},{"lastError",""},{"remoteAudio",false},{"jobsEnabled",false},{"authenticatedCapabilities",Json()},{"workerSlots",0}});
}
struct Service::Impl
{
    std::filesystem::path storage;juce::String localId;Role role;std::string configurationName;
    struct Update{Configuration next;std::optional<std::uint64_t> expectedRevision;};
    mutable std::mutex mutex;Configuration current;std::optional<Update> pending;bool applying{};std::vector<juce::String> reconnectPeers;
    Json snapshot,card;std::atomic<bool> stopping{},reconnectRequested{};std::thread thread;std::shared_ptr<Extension> extension;
    Configuration active;bool resumeSaved{};std::vector<Record> records;std::vector<std::unique_ptr<Session>> sessions;
    Net listener;std::unique_ptr<detail::Identity> identity;juce::String error,configurationError,lastChange;bool listening{},identityReady{};std::uint64_t listenerGeneration{};
   #if JUCE_MAC
    std::unique_ptr<juce::ScopedLowPowerModeDisabler> backgroundActivity;
   #endif
    std::uint64_t lastRouteCheck{},nextLanProbe{},lastDataPublication{};int lanRecoveryAttempts{};bool lanUnavailable{};Node local;

    Impl(std::filesystem::path dir,juce::String id,Role r,bool resume,std::shared_ptr<Extension> ext,bool hostWorkerProfile):storage(std::move(dir)),localId(std::move(id)),role(r),configurationName(hostWorkerProfile?"worker-configuration.json":"configuration.json"),snapshot(disabledStatus(localId)),extension(std::move(ext)),resumeSaved(resume)
    {thread=std::thread([this]{run();});}
    ~Impl(){stopping=true;if(thread.joinable())thread.join();}
    void publish()
    {
       #if JUCE_MAC
        // App Nap otherwise coalesces a hidden worker's timers after about
        // 30 seconds. Keep only an explicitly enabled LAN session active;
        // disabling/stopping releases the activity and still allows idle sleep.
        if(active.enabled&&!backgroundActivity)backgroundActivity=std::make_unique<juce::ScopedLowPowerModeDisabler>();
        if(!active.enabled)backgroundActivity.reset();
       #endif
        auto json=disabledStatus(localId);auto* out=json.getDynamicObject();out->setProperty("initialized",identityReady);out->setProperty("certificateValid",identityReady&&!mbedtls_x509_time_is_past(&identity->certificate.valid_to)&&!mbedtls_x509_time_is_future(&identity->certificate.valid_from));out->setProperty("enabled",active.enabled);out->setProperty("port",active.port);out->setProperty("bind",active.bindAddress);out->setProperty("interface",active.interfaceName);out->setProperty("listening",listening);out->setProperty("lastError",error);out->setProperty("lanRecoveryAttempts",lanRecoveryAttempts);
        out->setProperty("configurationRevision",id(active.revision));out->setProperty("configurationError",configurationError);if(configurationError.isNotEmpty())out->setProperty("lastError",configurationError);out->setProperty("configurationChange",lastChange);out->setProperty("listenerGeneration",id(listenerGeneration));out->setProperty("maxNodes",int(maxNodes));
        auto state=active.enabled?(error.isNotEmpty()?ConnectionState::error:ConnectionState::disconnected):ConnectionState::disabled;
        auto nodes=array();for(const auto& r:records)
        {
            if(r.state==ConnectionState::connected)state=ConnectionState::connected;
            else if(state!=ConnectionState::connected&&(r.state==ConnectionState::authenticating||r.state==ConnectionState::connecting))state=r.state;
            nodes.append(object({{"authorizedRole",role==Role::controller?"worker":"master"},{"authenticatedRole",active.enabled&&r.state==ConnectionState::connected?(role==Role::controller?"worker":"master"):""},{"nodeId",r.peer.id},{"name",r.peer.name},{"address",r.peer.address},{"port",active.port},{"registered",true},{"registrationState","Registered"},{"pairingState","Trusted"},{"trusted",true},{"connectionEnabled",r.peer.enabled},{"activationState",r.peer.enabled?"Enabled":"Disabled"},{"allowlistAllowed",std::any_of(active.allowedSubnets.begin(),active.allowedSubnets.end(),[&](const auto& subnet){return inSubnet(r.peer.address,subnet);})},{"state",stateName(active.enabled?r.state:ConnectionState::disabled)},{"online",active.enabled&&r.state==ConnectionState::connected},{"authenticatedNodeId",r.state==ConnectionState::connected?r.node.id:juce::String{}},{"sessionId",r.state==ConnectionState::connected?r.sessionId:juce::String{}},{"authentications",id(r.authentications)},{"handshake",r.handshake},{"wireMajor",wireMajor},{"wireMinor",wireMinor},{"lastHeartbeatMonotonicMs",id(r.lastHeartbeat)},{"lastHeartbeatUtcMs",id(r.lastHeartbeatUtc)},{"rttMs",id(r.rtt)},{"reconnectAttempts",r.attempts},{"nextReconnectMonotonicMs",id(r.nextAttempt)},{"lastError",r.error},{"capabilities",r.node.id.isNotEmpty()?serialize(r.node):Json()},{"authenticatedCapabilities",r.state==ConnectionState::connected?r.extension.clone():Json()},{"workerSlots",0},{"freeWorkerSlots",0}}));
            for(const auto& session:sessions)if(session->index==std::size_t(&r-records.data()) && !session->dead)
            {auto* row=nodes.getArray()->getReference(nodes.size()-1).getDynamicObject();row->setProperty("txSequence",id(session->txSequence));row->setProperty("rxSequence",id(session->rxSequence));row->setProperty("queuedFrames",int(session->tx.size()));break;}
        }out->setProperty("state",stateName(state));out->setProperty("nodes",nodes);out->setProperty("role",role==Role::controller?"controller":"worker");
        std::lock_guard lock(mutex);snapshot=std::move(json);current=active;
    }
    void reset()
    {
        for(auto& s:sessions)if(s->registered)
        {
            if(extension)extension->disconnected(records[s->index].peer.id);
            // Best effort only: socket/TLS is nonblocking and shutdown never
            // waits for a remote acknowledgement or drains an unbounded queue.
            if(s->tx.empty())try{s->send(object({{"type","disconnect"}}));const auto& frame=s->tx.front();(void)mbedtls_ssl_write(&s->ssl,frame.data(),frame.size());}catch(...){}
            (void)mbedtls_ssl_close_notify(&s->ssl);
        }
        sessions.clear();listener.close();listening=false;lastRouteCheck=0;
    }
    void apply(Configuration next,bool persist)
    {
        const auto interfaces=lanInterfaces();const auto invalid=validateConfiguration(next,role,interfaces);
        if(invalid.isNotEmpty())throw std::runtime_error(invalid.toStdString());
        // Validate the persisted trust cards even while disabled. A copied name or
        // fingerprint never replaces cryptographic binding to the certificate.
        for(const auto& p:next.peers)
        {
            Peer parsed;juce::String issue;
            if(p.id==localId||!parseCard(publicCard(p.id,p.name,role==Role::controller?Role::worker:Role::controller,p.certificate),role==Role::controller?Role::worker:Role::controller,parsed,issue)||parsed.fingerprint!=p.fingerprint)
            throw std::runtime_error("Invalid or expired trusted peer certificate");
        }
        if(active.revision==UINT64_MAX)throw std::runtime_error("Configuration revision exhausted");
        next.revision=active.revision+1;
        const bool endpointChanged=active.bindAddress!=next.bindAddress||active.port!=next.port;
        const bool global=active.enabled!=next.enabled||endpointChanged||active.interfaceName!=next.interfaceName||active.lanReviewed!=next.lanReviewed||active.heartbeatMs!=next.heartbeatMs||active.timeoutMs!=next.timeoutMs||active.handshakeMs!=next.handshakeMs||active.maxReconnects!=next.maxReconnects;
        // Prepare and bind a replacement before committing disk or touching a
        // live session. The unchanged exact endpoint keeps its existing socket.
        Net prepared;const bool replace=next.enabled&&role==Role::controller&&(!listening||endpointChanged);
        if(replace)
        {
            openBound(prepared,next.bindAddress,next.port);if(::listen(prepared.value.fd,int(maxNodes))!=0)throw std::runtime_error("Cannot listen on configured LAN port");
        }
        std::vector<Record> replacement;replacement.reserve(next.peers.size());std::vector<std::size_t> remap(records.size(),maxNodes);
        for(const auto& peer:next.peers)
        {
            const auto found=std::find_if(records.begin(),records.end(),[&](const auto& r){return r.peer.id==peer.id;});
            const bool unchanged=found!=records.end()&&found->peer.address==peer.address&&found->peer.certificate==peer.certificate&&found->peer.fingerprint==peer.fingerprint&&found->peer.enabled==peer.enabled;
            Record r;if(unchanged)r=*found;r.peer=peer;
            const auto blocked=peerAccessError(next,peer,interfaces);
            if(!global&&unchanged&&peer.enabled&&blocked.isEmpty())remap[std::size_t(found-records.begin())]=replacement.size();
            if(!next.enabled||!peer.enabled){r.state=ConnectionState::disabled;r.error.clear();r.node.connected=false;r.node.status=NodeStatus::offline;r.handshake="not_started";r.sessionId.clear();}
            else if(blocked.isNotEmpty()){r.state=ConnectionState::blocked;r.error=blocked;r.node.connected=false;r.node.status=NodeStatus::offline;r.handshake="blocked_before_tls";r.sessionId.clear();}
            else if(global||!unchanged){r.state=ConnectionState::disconnected;r.error.clear();r.node.connected=false;r.node.status=NodeStatus::offline;r.handshake="not_started";r.sessionId.clear();r.nextAttempt=0;r.attempts=0;}
            replacement.push_back(std::move(r));
        }
        // Atomic private-file replacement can fail. No runtime state has been
        // changed yet, and the temporary replacement socket closes on failure.
        if(persist)detail::writePrivate(storage/configurationName,encode(configurationJson(next)).toStdString());
        for(auto& s:sessions)if(s->index>=remap.size()||remap[s->index]==maxNodes)
        {
            if(s->registered&&extension)extension->disconnected(records[s->index].peer.id);
            s->registered=false;s->dead=true;(void)mbedtls_ssl_close_notify(&s->ssl);
        }
        std::erase_if(sessions,[](const auto& s){return s->dead;});for(auto& s:sessions)s->index=remap[s->index];
        if(!next.enabled){listener.close();listening=false;}
        else if(replace){listener.close();listener.value.fd=prepared.value.fd;prepared.value.fd=-1;listening=true;++listenerGeneration;}
        records=std::move(replacement);active=std::move(next);configurationError.clear();
        // A validated replacement may also finish recovery after a physical
        // LAN outage. Do not leave that bound socket in the old retry state.
        if(global||replace){error.clear();lanUnavailable=false;lanRecoveryAttempts=0;nextLanProbe=0;lastRouteCheck=0;}
        lastChange=global?"Global network settings applied; affected sessions restarted":"Peer configuration applied; unrelated TLS sessions preserved";
        publish();
    }
    void setupTls(Session& session)
    {
        auto& peer=records.at(session.index).peer;
        detail::requireTls(mbedtls_x509_crt_parse(&session.trust,reinterpret_cast<const unsigned char*>(peer.certificate.toRawUTF8()),peer.certificate.getNumBytesAsUTF8()+1),"Load explicitly paired certificate");
        detail::requireTls(mbedtls_ssl_config_defaults(&session.tls,role==Role::controller?MBEDTLS_SSL_IS_SERVER:MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT),"TLS configuration");
        mbedtls_ssl_conf_authmode(&session.tls,MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&session.tls,&session.trust,nullptr);
        mbedtls_ssl_conf_rng(&session.tls,mbedtls_ctr_drbg_random,&identity->random);
        // Full fresh ECDHE handshake for every connection; no 0-RTT, tickets,
        // resumption or renegotiation. TLS 1.2 AES-GCM with ECDSA only.
        static const int suites[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
        mbedtls_ssl_conf_ciphersuites(&session.tls,suites);
        mbedtls_ssl_conf_min_tls_version(&session.tls,MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_max_tls_version(&session.tls,MBEDTLS_SSL_VERSION_TLS1_2);
       #if defined(MBEDTLS_SSL_SESSION_TICKETS)
        mbedtls_ssl_conf_session_tickets(&session.tls,MBEDTLS_SSL_SESSION_TICKETS_DISABLED);
       #endif
       #if defined(MBEDTLS_SSL_RENEGOTIATION)
        mbedtls_ssl_conf_renegotiation(&session.tls,MBEDTLS_SSL_RENEGOTIATION_DISABLED);
       #endif
        detail::requireTls(mbedtls_ssl_conf_own_cert(&session.tls,&identity->certificate,&identity->key),"Mutual TLS identity");
        detail::requireTls(mbedtls_ssl_setup(&session.ssl,&session.tls),"TLS session");
        if(role==Role::worker)detail::requireTls(mbedtls_ssl_set_hostname(&session.ssl,peer.id.toRawUTF8()),"Expected controller UUID");
        mbedtls_ssl_set_bio(&session.ssl,&session.net.value,tlsSend,mbedtls_net_recv,nullptr);
        session.localNonce=identity->nonce();session.created=nowMs();records[session.index].state=ConnectionState::authenticating;records[session.index].handshake="tls_pending";
    }
    bool permitted(std::size_t index)
    {
        if(index>=records.size()||!records[index].peer.enabled)return false;
        return peerAccessError(active,records[index].peer,lanInterfaces()).isEmpty();
    }
    void acceptOne()
    {
        sockaddr_in remote{};
       #if JUCE_WINDOWS
        int length=sizeof(remote);
       #else
        socklen_t length=sizeof(remote);
       #endif
        Net incoming;incoming.value.fd=int(::accept(listener.value.fd,reinterpret_cast<sockaddr*>(&remote),&length));if(incoming.value.fd<0)return;
        char ip[INET_ADDRSTRLEN]{};inet_ntop(AF_INET,&remote.sin_addr,ip,sizeof(ip));
        const auto it=std::find_if(records.begin(),records.end(),[&](const auto& r){return r.peer.address==ip&&r.peer.enabled;});
        if(it==records.end()||sessions.size()>=maxNodes)return;const auto index=std::size_t(it-records.begin());
        if(!permitted(index)||std::any_of(sessions.begin(),sessions.end(),[&](const auto& s){return s->index==index;}))return;
        auto session=std::make_unique<Session>();session->index=index;session->net.value.fd=incoming.value.fd;incoming.value.fd=-1;nonblocking(session->net.value);
        try{setupTls(*session);sessions.push_back(std::move(session));}catch(const std::exception& e){it->state=ConnectionState::error;it->error=diagnosticError(e);}publish();
    }
    void connectWorker()
    {
        if(records.empty()||!records[0].peer.enabled||!sessions.empty()||nowMs()<records[0].nextAttempt)return;
        auto& record=records[0];if(record.state==ConnectionState::incompatible)return;
        // One bounded retry cycle, then a 60-second cooling period. A successful
        // authenticated registration starts a fresh budget; failures never spin.
        if(record.attempts>active.maxReconnects)record.attempts=0;
        if(!permitted(0)){record.state=ConnectionState::blocked;record.error=peerAccessError(active,record.peer,lanInterfaces());record.nextAttempt=nowMs()+30000;publish();return;}
        auto session=std::make_unique<Session>();session->index=0;session->created=nowMs();record.state=ConnectionState::connecting;++record.attempts;record.error.clear();
        try
        {
            openBound(session->net,active.bindAddress,0);const auto remote=endpoint(record.peer.address,active.port);
            const auto rc=::connect(session->net.value.fd,reinterpret_cast<const sockaddr*>(&remote),sizeof(remote));
           #if JUCE_WINDOWS
            if(rc!=0&&WSAGetLastError()!=WSAEWOULDBLOCK&&WSAGetLastError()!=WSAEINPROGRESS)throw std::runtime_error("Controller TCP connection failed");
           #else
            if(rc!=0&&errno!=EINPROGRESS)throw std::runtime_error("Controller TCP connection failed");
           #endif
            session->tcpPending=rc!=0;if(!session->tcpPending)setupTls(*session);sessions.push_back(std::move(session));
        }catch(const std::exception& e){record.state=ConnectionState::error;record.error=diagnosticError(e);scheduleRetry(record);}publish();
    }
    void scheduleRetry(Record& record)
    {
        const auto shift=std::clamp(record.attempts-1,0,5);record.nextAttempt=nowMs()+std::uint64_t(std::min(30000,1000<<shift));
        if(record.attempts>active.maxReconnects){record.nextAttempt=nowMs()+60000;record.error="Reconnect cycle exhausted; retry in 60 seconds or reconnect locally";}
    }
    void fail(Session& session,const juce::String& message,bool incompatible=false)
    {
        if(session.registered&&extension)extension->disconnected(records[session.index].peer.id);
        auto& r=records[session.index];r.state=incompatible?ConnectionState::incompatible:ConnectionState::error;r.error=message;r.node.connected=false;r.node.status=NodeStatus::offline;r.handshake=session.registered?"disconnected":(incompatible?"incompatible":"rejected");session.dead=true;
        if(role==Role::worker)scheduleRetry(r);publish();
    }
    void message(Session& session,const Json& json)
    {
        if(!json[audioKeys::type].isString())throw std::runtime_error("Missing message type");
        std::uint64_t sequence{};if(!unsignedId(json[audioKeys::sequence],sequence)||sequence!=session.rxSequence+1)throw std::runtime_error("Replayed or out-of-order message sequence");session.rxSequence=sequence;
        const auto type=json[audioKeys::type].toString();auto& r=records[session.index];
        if(!session.helloReceived)
        {
            if(type!="hello"||sequence!=1)throw std::runtime_error("Registration must start with a fresh hello");
            if(!json["wireMajor"].isInt()||!json["wireMinor"].isInt()||int(json["wireMajor"])!=wireMajor||int(json["wireMinor"])!=wireMinor){fail(session,"Incompatible C1 protocol version",true);return;}
            Node node;if(!deserialize(json["node"],node)||!compatible(node)||node.id!=r.peer.id||json["role"].toString()!=(role==Role::controller?"worker":"controller"))throw std::runtime_error("Registered node identity, role or Foundation version mismatch");
            const auto nonce=json["nonce"].toString();if(!json["nonce"].isString()||nonce.length()!=64||nonce.containsOnly("0123456789abcdef")==false||nonce==session.localNonce)throw std::runtime_error("Invalid fresh session nonce");
            restrictCapabilities(node);r.node=std::move(node);r.node.connected=false;r.node.status=NodeStatus::connecting;session.remoteNonce=nonce;session.helloReceived=true;
            if(json[audioKeys::offline].isObject()&&int(json[audioKeys::offline][audioKeys::version])==1)session.remoteExtension=json[audioKeys::offline].clone();
            session.send(object({{"type","registered"},{"echo",nonce},{"nonce",session.localNonce}}));return;
        }
        if(!session.registered)
        {
            if(type!="registered"||sequence!=2||json["echo"].toString()!=session.localNonce||json["nonce"].toString()!=session.remoteNonce)throw std::runtime_error("Registration nonce confirmation failed");
            session.registered=true;session.lastHeartbeat=nowMs();r.state=ConnectionState::connected;r.handshake="mutual_tls_and_registration_ok";r.error.clear();r.node.connected=true;r.node.status=NodeStatus::ready;r.attempts=0;r.nextAttempt=0;r.sessionId=juce::Uuid().toString();++r.authentications;
            r.extension=session.remoteExtension.clone();
            if(extension&&session.remoteExtension.isObject())extension->connected(r.peer.id,session.remoteExtension.clone());
            r.lastHeartbeat=session.lastHeartbeat;r.lastHeartbeatUtc=std::uint64_t(juce::Time::getCurrentTime().toMilliseconds());publish();return;
        }
        if(type=="ping")
        {
            session.lastHeartbeat=nowMs();r.lastHeartbeat=session.lastHeartbeat;r.lastHeartbeatUtc=std::uint64_t(juce::Time::getCurrentTime().toMilliseconds());
            session.send(object({{"type","pong"},{"replyTo",id(sequence)}}));
        }
        else if(type=="pong")
        {
            std::uint64_t reply{};if(!unsignedId(json["replyTo"],reply)||!session.pingSequence||reply!=session.pingSequence)throw std::runtime_error("Stale or unsolicited heartbeat response");
            session.lastHeartbeat=nowMs();r.lastHeartbeat=session.lastHeartbeat;r.lastHeartbeatUtc=std::uint64_t(juce::Time::getCurrentTime().toMilliseconds());r.rtt=nowMs()-session.pingSent;session.pingSequence=0;
            r.node.heartbeatSequence=sequence;r.node.lastHeartbeatMs=r.lastHeartbeat;
        }
        else if(type=="disconnect"){fail(session,"Peer disconnected");return;}
        else if(type=="status_request")session.send(object({{"type","status"},{"node",serialize(local)}}));
        else if(type=="status")
        {Node node;if(!deserialize(json["node"],node)||node.id!=r.peer.id||!compatible(node))throw std::runtime_error("Invalid node status");restrictCapabilities(node);node.connected=true;node.status=NodeStatus::ready;r.node=std::move(node);}
        else if((type=="c2" || type=="c34" || type=="c34-content" || type=="c34-audio" || type=="c35-meters" || type=="c36-project"
            || type=="c38-display" && int(session.remoteExtension[audioKeys::c34MasterSync]["unifiedHost"])==1
            || type=="c38-editor" && int(session.remoteExtension[audioKeys::c34MasterSync]["remoteEditorWire"])==1)&&extension&&session.remoteExtension.isObject())
        {if(!extension->receive(r.peer.id,json))throw std::runtime_error("Offline protocol queue full or message rejected");
            // PCM does not change connection state. Rebuilding every node/status
            // object for every 512-frame packet consumes the live wire budget.
            // Heartbeats and all connection/error changes still publish immediately.
            if(type=="c35-meters" || type=="c38-display" || type=="c38-editor")return;
            if(type=="c34-audio"){const auto now=nowMs();if(now-lastDataPublication<50)return;lastDataPublication=now;}}
        else throw std::runtime_error("Unsupported C1 message; execution/jobs are not permitted");
        publish();
    }
    void restrictCapabilities(Node& node)
    {
        if(!node.audioFormats.empty()||!node.pluginFormats.empty()||!node.plugins.empty()||node.services.size()>2||std::any_of(node.services.begin(),node.services.end(),[](const auto& s){return s!="cluster.status"&&s!="cluster.heartbeat";}))throw std::runtime_error("Peer advertises services outside C1 status/heartbeat scope");
        // Remote diagnostics are not trusted log text. Keep the maximum 16-node
        // GUI/MCP snapshot within the existing 64 KiB bridge response budget.
        node.diagnostics.clear();
    }
    void tick(Session& session)
    {
        if(!session.registered&&nowMs()-session.created>std::uint64_t(active.handshakeMs))throw std::runtime_error("TCP/TLS/registration handshake timeout");
        if(session.tcpPending)
        {
            fd_set set;FD_ZERO(&set);FD_SET(session.net.value.fd,&set);timeval wait{};const auto ready=select(session.net.value.fd+1,nullptr,&set,nullptr,&wait);if(ready<0)throw std::runtime_error("TCP connection poll failed");if(!ready)return;
            int code{};
           #if JUCE_WINDOWS
            int length=sizeof(code);
           #else
            socklen_t length=sizeof(code);
           #endif
            if(getsockopt(session.net.value.fd,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&code),&length)!=0||code!=0)throw std::runtime_error("Controller TCP connection rejected");session.tcpPending=false;setupTls(session);
        }
        if(!session.tlsReady)
        {
            const auto rc=mbedtls_ssl_handshake(&session.ssl);if(wantsIo(rc))return;detail::requireTls(rc,"Mutual TLS handshake");
            const auto* certificate=mbedtls_ssl_get_peer_cert(&session.ssl);
            if(mbedtls_ssl_get_verify_result(&session.ssl)!=0||!certificate||detail::certificateFingerprint(*certificate)!=records[session.index].peer.fingerprint||detail::certificateId(*certificate)!=records[session.index].peer.id)throw std::runtime_error("Peer certificate is not the explicitly paired identity");
            session.tlsReady=true;auto hello=object({{"type","hello"},{"wireMajor",wireMajor},{"wireMinor",wireMinor},{"role",role==Role::controller?"controller":"worker"},{"nonce",session.localNonce},{"node",serialize(local)}});if(extension)hello.getDynamicObject()->setProperty(audioKeys::offline,extension->capabilities());session.send(std::move(hello));
        }
        const auto capabilities=session.remoteExtension[audioKeys::c34MasterSync];
        const bool bulk=session.registered && (int(capabilities[audioKeys::contents])==1 || int(capabilities[audioKeys::performance])==1);
        if(bulk && !session.bulkConfigured)
        {
            const int enabled=1,buffer=262144;
            if(setsockopt(session.net.value.fd,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&enabled),sizeof(enabled))!=0)throw std::runtime_error("Cannot configure low-latency cluster socket");
            (void)setsockopt(session.net.value.fd,SOL_SOCKET,SO_SNDBUF,reinterpret_cast<const char*>(&buffer),sizeof(buffer));
            (void)setsockopt(session.net.value.fd,SOL_SOCKET,SO_RCVBUF,reinterpret_cast<const char*>(&buffer),sizeof(buffer));session.bulkConfigured=true;
        }
        if(session.registered)
        {
            if(extension&&session.remoteExtension.isObject())
                for(int n=0;n<(bulk?16:1) && session.tx.size()<std::size_t(bulk?16:2);++n)
                {if(auto message=extension->outgoing(records[session.index].peer.id))session.send(std::move(*message));else break;}
            if(nowMs()-session.lastHeartbeat>std::uint64_t(active.timeoutMs))throw std::runtime_error("Heartbeat timeout; node offline");
            if(!session.pingSequence&&nowMs()-session.lastPing>=std::uint64_t(active.heartbeatMs))
            {session.send(object({{"type","ping"}}));session.pingSequence=session.txSequence;session.pingSent=session.lastPing=nowMs();}
        }
        // Negotiated content/audio peers need multiple frames per 10 ms cycle.
        // Keep both work and queued memory bounded; legacy peers retain their budget.
        for(int budget=0;budget<(bulk?16:4)&&!session.tx.empty();++budget)
        {
            auto& frame=session.tx.front();const auto rc=mbedtls_ssl_write(&session.ssl,frame.data()+session.sent,frame.size()-session.sent);if(wantsIo(rc))break;if(rc<=0)throw std::runtime_error("TLS write failed");session.sent+=std::size_t(rc);
            if(session.sent==frame.size()){session.tx.pop_front();session.sent=0;}
        }
        for(int budget=0;budget<(bulk?64:4);++budget)
        {
            if(session.registered && extension && !extension->canReceive(records[session.index].peer.id))break;
            const auto rc=mbedtls_ssl_read(&session.ssl,session.rx.data()+session.received,session.expected-session.received);
            if(wantsIo(rc))break;if(rc<=0)throw std::runtime_error("TLS peer closed or read failed");
            if(session.received==0)session.frameStarted=nowMs();session.received+=std::size_t(rc);
            if(session.received==4&&session.expected==4)
            {const auto count=(std::uint32_t(session.rx[0])<<24)|(std::uint32_t(session.rx[1])<<16)|(std::uint32_t(session.rx[2])<<8)|session.rx[3];if(count==0||count>frameLimit)throw std::runtime_error("Incoming message size limit exceeded");session.expected=count+4;}
            else if(session.received==session.expected)
            {
                const auto size=session.expected-4;const auto* bytes=reinterpret_cast<const char*>(session.rx.data()+4);
                if(std::memchr(bytes,0,size)||!juce::CharPointer_UTF8::isValidString(bytes,int(size)))throw std::runtime_error("Invalid UTF-8 message");
                Json json;if(!detail::decodeTransport(bytes,size,json))throw std::runtime_error("Invalid bounded cluster JSON");message(session,json);session.received=0;session.expected=4;session.frameStarted=0;if(session.dead)return;
            }
        }
        if(session.frameStarted&&nowMs()-session.frameStarted>std::uint64_t(active.handshakeMs))throw std::runtime_error("Incomplete cluster message timeout");
    }
    void run()
    {
        try
        {
            NodeLease lease(localId);SocketRuntime runtime;identity=std::make_unique<detail::Identity>();identity->load(storage,localId);identityReady=true;
            local=localNode(localId);local.diagnostics.clear();local.services={"cluster.status","cluster.heartbeat"};local.audioFormats.clear();local.pluginFormats.clear();local.plugins.clear();
            {std::lock_guard lock(mutex);card=publicCard(localId,local.hostname,role,identity->pem);}
            if(std::filesystem::exists(storage/configurationName))
            {
                Json json;Configuration loaded;const auto bytes=detail::readPrivate(storage/configurationName);
                if(!juce::JSON::parse(juce::String::fromUTF8(bytes.c_str()),json).wasOk()||!parseConfiguration(json,loaded)){error="Stored cluster configuration is invalid; disabled";publish();}
                else{if(!resumeSaved)loaded.enabled=false;try{apply(std::move(loaded),false);}catch(const std::exception& e){configurationError=diagnosticError(e);publish();}}
            }
            else publish();
            while(!stopping)
            {
                std::optional<Update> update;std::vector<juce::String> reconnect;
                {std::lock_guard lock(mutex);update=std::move(pending);pending.reset();applying=bool(update);reconnect=std::move(reconnectPeers);reconnectPeers.clear();}
                if(update)
                {
                    try{if(update->expectedRevision&&*update->expectedRevision!=active.revision)throw std::runtime_error("Stale configuration revision; refresh and retry");apply(std::move(update->next),true);}
                    catch(const std::exception& e){configurationError=diagnosticError(e);publish();}
                    {std::lock_guard lock(mutex);applying=false;}
                }
                const bool all=reconnectRequested.exchange(false);
                if(all||!reconnect.empty())
                {
                    for(auto& s:sessions)if(all||std::find(reconnect.begin(),reconnect.end(),records[s->index].peer.id)!=reconnect.end())fail(*s,"Explicit local peer reconnect");
                    std::erase_if(sessions,[](const auto& s){return s->dead;});
                    for(auto& r:records)if(all||std::find(reconnect.begin(),reconnect.end(),r.peer.id)!=reconnect.end()){r.attempts=0;r.nextAttempt=0;if(r.peer.enabled&&r.state!=ConnectionState::blocked)r.state=ConnectionState::disconnected;}
                    if(all)nextLanProbe=0;publish();
                }
                if(active.enabled&&(!lanUnavailable||nowMs()>=nextLanProbe))
                {
                    // Recheck routes/interfaces during established connections;
                    // a LAN link loss or route change immediately closes sessions.
                    if(nowMs()-lastRouteCheck>=1000)
                    {
                        lastRouteCheck=nowMs();const auto interfaces=lanInterfaces();const auto invalid=validateConfiguration(active,role,interfaces);
                        if(invalid.isNotEmpty())
                        {
                            reset();lanUnavailable=true;++lanRecoveryAttempts;error=invalid;
                            for(auto& r:records){r.state=ConnectionState::disconnected;r.error=invalid;r.node.connected=false;r.node.status=NodeStatus::offline;}
                            nextLanProbe=nowMs()+(lanRecoveryAttempts>active.maxReconnects?60000:std::uint64_t(std::min(30000,1000<<std::clamp(lanRecoveryAttempts-1,0,5))));
                            if(lanRecoveryAttempts>active.maxReconnects){error="LAN recovery cooling down for 60 seconds; local reconnect available";lanRecoveryAttempts=0;}
                            publish();std::this_thread::sleep_for(std::chrono::milliseconds(10));continue;
                        }
                        if(lanUnavailable)
                        {
                            lanUnavailable=false;error.clear();lanRecoveryAttempts=0;
                            if(role==Role::controller){openBound(listener,active.bindAddress,active.port);if(::listen(listener.value.fd,int(maxNodes))!=0)throw std::runtime_error("Cannot restore selected LAN listener");listening=true;++listenerGeneration;}
                            publish();
                        }
                        // A peer route or allowlist failure affects only that
                        // peer. Never feed it into the global LAN reset path.
                        for(std::size_t index=0;index<records.size();++index)
                        {
                            auto& r=records[index];if(!r.peer.enabled)continue;
                            const auto issue=peerAccessError(active,r.peer,interfaces);
                            if(issue.isNotEmpty())
                            {
                                for(auto& s:sessions)if(s->index==index&&!s->dead)fail(*s,issue);
                                r.state=ConnectionState::blocked;r.error=issue;r.handshake="blocked_before_tls";
                            }
                            else if(r.state==ConnectionState::blocked){r.state=ConnectionState::disconnected;r.error.clear();r.nextAttempt=0;}
                        }
                        std::erase_if(sessions,[](const auto& s){return s->dead;});publish();
                    }
                    if(listening)acceptOne();if(role==Role::worker)connectWorker();
                    for(auto& session:sessions)try{tick(*session);}catch(const std::exception& e){fail(*session,diagnosticError(e));}
                    std::erase_if(sessions,[](const auto& s){return s->dead;});
                }
                const auto now=nowMs();const bool live=std::any_of(sessions.begin(),sessions.end(),[&](const auto& session){return !session->dead && session->audioUntilMs>now;});
                std::this_thread::sleep_for(std::chrono::milliseconds(live?2:10));
            }
            reset();active.enabled=false;publish();
        }
        catch(const std::exception& e){reset();active.enabled=false;error=diagnosticError(e);stopping=true;publish();}
    }
};
Service::Service(std::filesystem::path storage,juce::String id,Role role,bool resume,std::shared_ptr<Extension> ext,bool profile):impl_(std::make_unique<Impl>(std::move(storage),std::move(id),role,resume,std::move(ext),profile)){}
Service::~Service()=default;
bool Service::configure(Configuration c)
{
    if(c.peers.size()>maxNodes||c.allowedSubnets.size()>maxNodes||impl_->stopping)return false;
    std::lock_guard lock(impl_->mutex);impl_->pending=Impl::Update{std::move(c),std::nullopt};return true;
}
bool Service::configure(Configuration c,std::uint64_t expectedRevision)
{
    if(c.peers.size()>maxNodes||c.allowedSubnets.size()>maxNodes||impl_->stopping)return false;
    std::lock_guard lock(impl_->mutex);
    if(impl_->pending||impl_->applying||impl_->current.revision!=expectedRevision)return false;
    impl_->pending=Impl::Update{std::move(c),expectedRevision};return true;
}
Configuration Service::configuration()const{std::lock_guard lock(impl_->mutex);return impl_->current;}
Json Service::status()const{std::lock_guard lock(impl_->mutex);auto result=impl_->snapshot.clone();result.getDynamicObject()->setProperty("configurationPending",bool(impl_->pending)||impl_->applying);return result;}
Json Service::pairingCard()const{std::lock_guard lock(impl_->mutex);return impl_->card.clone();}
bool Service::reconnect(){if(impl_->stopping)return false;impl_->reconnectRequested=true;return true;}
bool Service::reconnect(const juce::String& peerId)
{
    if(impl_->stopping)return false;std::lock_guard lock(impl_->mutex);
    if(std::none_of(impl_->current.peers.begin(),impl_->current.peers.end(),[&](const auto& p){return p.id==peerId&&p.enabled;})||impl_->reconnectPeers.size()>=maxNodes)return false;
    if(std::find(impl_->reconnectPeers.begin(),impl_->reconnectPeers.end(),peerId)==impl_->reconnectPeers.end())impl_->reconnectPeers.push_back(peerId);return true;
}
void Service::stop(){impl_->stopping=true;if(impl_->thread.joinable())impl_->thread.join();}
}
