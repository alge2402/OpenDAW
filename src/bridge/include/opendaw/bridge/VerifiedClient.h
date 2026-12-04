#pragma once
#include <opendaw/bridge/Protocol.h>
#include <filesystem>
namespace opendaw::bridge
{
// Authentication source is the OS peer PID, never an envelope field or client label.
// The trust boundary is the current OS account; same-account process injection
// and replacement of the DAW itself are outside this application permission model.
std::uint64_t localProcessStart(std::uint64_t transportPeerPid);
Json verifiedLocalClient(std::uint64_t transportPeerPid);
juce::String verifiedClientId(const Json& verifiedIdentity);
}
