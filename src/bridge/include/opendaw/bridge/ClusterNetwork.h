#pragma once
#include <opendaw/bridge/Cluster.h>
#include <opendaw/bridge/ClusterExtension.h>
#include <filesystem>
#include <memory>

namespace opendaw::bridge::cluster
{
inline constexpr int wireMajor=1,wireMinor=0;
inline constexpr std::size_t maxNodes=16,frameLimit=32768;
enum class Role {controller,worker};
enum class ConnectionState {disabled,disconnected,connecting,authenticating,connected,incompatible,error,blocked};
const char* stateName(ConnectionState) noexcept;
struct LanInterface {juce::String name,address;unsigned prefix{};};
std::vector<LanInterface> lanInterfaces();
bool privateIPv4(const juce::String&) noexcept;
bool inSubnet(const juce::String& address,const juce::String& subnet) noexcept;
bool directLanRoute(const LanInterface&,const juce::String& peer);
juce::String validateConfiguration(const Configuration&,Role,const std::vector<LanInterface>&);
juce::String peerAccessError(const Configuration&,const Peer&,const std::vector<LanInterface>&);
Json configurationJson(const Configuration&);
bool parseConfiguration(const Json&,Configuration&);

// Public pairing cards contain no secret. Trust requires a matching fingerprint
// entered/compared locally; merely importing or receiving a card grants nothing.
Json publicCard(const juce::String& nodeId,const juce::String& name,Role,const juce::String& certificate);
bool parseCard(const Json&,Role expected,Peer&,juce::String& error);
bool confirmPeer(const Json& card,Role expected,const juce::String& comparedFingerprint,
                 const juce::String& address,Peer&,juce::String& error);

// All key generation, configuration writes, sockets, TLS and shutdown happen on
// one bounded background event loop. GUI/MCP receive detached value snapshots.
class Service final
{
public:
    Service(std::filesystem::path storage,juce::String localId,Role,bool resumeSaved=true,std::shared_ptr<Extension> extension={},bool hostWorkerProfile=false);
    ~Service();
    Service(const Service&)=delete;Service& operator=(const Service&)=delete;
    bool configure(Configuration); // latest pending update; never network I/O
    bool configure(Configuration,std::uint64_t expectedRevision); // local GUI compare-and-swap
    Configuration configuration() const;
    Json status() const;
    Json pairingCard() const;
    bool reconnect(); // explicit local action; preserves identity, pins and allowlist
    bool reconnect(const juce::String& peerId); // only this peer; listener and other peers survive
    void stop();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
Json disabledStatus(const juce::String& nodeId);
}
