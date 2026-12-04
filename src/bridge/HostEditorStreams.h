#pragma once
#include <opendaw/bridge/HostResources.h>
namespace opendaw::bridge::cluster
{
// Message-thread protocol adapter. Native window authority is held by the
// target PluginController; transport threads never call native editor methods.
class HostEditorStreams
{
public:
    HostEditorStreams(control::CommandService&,juce::String,HostResources::Sender,HostResources::Authorizer);
    ~HostEditorStreams();
    Json open(const juce::String& peer,std::uint64_t connection,model::ObjectId slot,const juce::String& fingerprint={},const juce::String& hostName={});
    bool watch(const juce::String& host,const juce::String& request,const juce::String& session);
    Json status(const juce::String&) const;
    std::shared_ptr<const control::EditorFrame> frame(const juce::String&) const;
    control::Result input(const juce::String&,const control::EditorInput&);
    void close(const juce::String&);
    void receive(const juce::String&,std::uint64_t,const Json&);
    void pump();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
