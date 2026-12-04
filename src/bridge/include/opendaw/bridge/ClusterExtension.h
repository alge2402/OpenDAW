#pragma once
#include <opendaw/bridge/Protocol.h>
#include <optional>

namespace opendaw::bridge::cluster
{
// Optional offline protocol negotiated only AFTER the existing mutual TLS and
// nonce/identity registration. Methods run on the network background thread;
// implementations must enqueue work, never execute audio on that thread.
class Extension
{
public:
    virtual ~Extension()=default;
    virtual Json capabilities() const=0;
    virtual void connected(const juce::String& peer,const Json& capabilities)=0;
    virtual void disconnected(const juce::String& peer)=0;
    virtual bool receive(const juce::String& peer,const Json& message)=0;
    virtual bool canReceive(const juce::String&) const{return true;} // Bounded mailbox backpressure, before reading another frame.
    virtual std::optional<Json> outgoing(const juce::String& peer)=0;
};
}
