#pragma once
#include <opendaw/bridge/Protocol.h>
#include <functional>
#include <memory>
namespace opendaw::bridge
{
enum class LocalChannel { bridge, accessPing };

// Framed local transport, separate from the MCP stdio adapter and the command dispatcher.
class LocalServer final
{
public:
    using Handler=std::function<Json(const Json&,std::uint64_t)>;
    LocalServer();~LocalServer();
    bool start(Handler, LocalChannel channel = LocalChannel::bridge);void stop();bool running() const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
juce::String localEndpoint(LocalChannel channel = LocalChannel::bridge);
Json localExchange(const Json&, unsigned timeoutMs = 5000, LocalChannel channel = LocalChannel::bridge);
}
