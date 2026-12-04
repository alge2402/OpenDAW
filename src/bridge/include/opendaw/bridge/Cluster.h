#pragma once
#include <opendaw/bridge/Protocol.h>
namespace opendaw::bridge::cluster
{
inline constexpr int protocolMajor=1,protocolMinor=0;
enum class NodeStatus {offline,connecting,ready,stale,failed};
struct Resources{std::uint64_t totalRam{},availableRam{};unsigned cpuCores{};};
struct Plugin{juce::String id,version,platform,architecture,format;bool loadable{},licenseKnown{};std::vector<juce::String> presets;};
struct Node
{
    juce::String id,hostname,os,architecture,applicationVersion;
    int major{protocolMajor},minor{protocolMinor};Resources resources;
    NodeStatus status{NodeStatus::offline};bool connected{};
    std::uint64_t heartbeatSequence{},lastHeartbeatMs{};
    std::vector<juce::String> audioFormats,pluginFormats,services,diagnostics;
    std::vector<Plugin> plugins;
};
Node localNode(const juce::String& persistentId);
Json serialize(const Node&);
bool deserialize(const Json&,Node&);
bool compatible(const Node&) noexcept;
NodeStatus heartbeatStatus(bool connected,std::uint64_t now,std::uint64_t last) noexcept;
bool pluginMatches(const Plugin&,const Node&) noexcept;
// C1 extends the Foundation. No job, audio or plugin execution is authorized.
struct Peer
{
    juce::String id,name,address,certificate,fingerprint;
    bool enabled{true};
};
struct Configuration
{
    // Process-local optimistic concurrency token; never part of the wire or disk format.
    std::uint64_t revision{};
    bool enabled{false},lanReviewed{false};
    juce::String interfaceName,bindAddress;
    int port{47500},heartbeatMs{1000},timeoutMs{5000},handshakeMs{5000},maxReconnects{6};
    std::vector<juce::String> allowedSubnets;
    std::vector<Peer> peers;
};
}
