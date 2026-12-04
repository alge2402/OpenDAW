#pragma once
#include <opendaw/bridge/Cluster.h>
#include <opendaw/control/CommandService.h>
#include <deque>
#include <map>

namespace opendaw::bridge::cluster
{
// Part of MasterSync; it owns no socket, identity, audio device or project file.
// All methods run on the existing control/message-thread owner.
class TransportSync final
{
public:
    struct Peer {juce::String node,binding;bool online{};};
    using Send=std::function<bool(const juce::String&,const Json&)>;
    struct AudioRoute
    {
        juce::String phase, problem;
        std::uint64_t connection{}, epoch{};
    };
    using RouteStatus=std::function<AudioRoute(model::ObjectId)>;
    using ClockSource=std::function<std::uint64_t()>;
    TransportSync(control::CommandService&,juce::String,bool,std::filesystem::path,Send,RouteStatus={},ClockSource={});
    ~TransportSync();
    void peers(std::vector<Peer>);
    void receive(const juce::String&,const Json&);
    void pump();
    Json status() const;
    control::Result setTimeDisplay(int);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
