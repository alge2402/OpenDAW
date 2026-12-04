#pragma once
#include <opendaw/bridge/Cluster.h>
#include <opendaw/control/CommandService.h>
#include <functional>

namespace opendaw::bridge::cluster
{
class SharedAssets;
// A view replica uses the existing CommandService. Authority and processing
// remain at the selected host, with one revision-checked commit per request.
class RemoteHostControl final
{
public:
    using Sender=std::function<bool(const juce::String&,const Json&)>;
    using Authorizer=std::function<std::uint64_t(const juce::String&)>;
    RemoteHostControl(control::CommandService&,SharedAssets&,std::filesystem::path,Sender,Authorizer,juce::String owner={});
    ~RemoteHostControl();
    juce::String select(const juce::String& peer);
    void home();
    void pump();
    void receive(const juce::String&,std::uint64_t,const Json&);
    bool sendAsset(const std::string& scope,const Json&);
    bool submit(std::shared_ptr<const model::ProjectState>,std::uint64_t expectedRevision);
    juce::String submitCommands(Json,std::uint64_t expectedRevision,std::uint64_t expectedGeneration,const juce::String& song,bool destructive);
    juce::String submitUiCommand(const control::Command&,std::uint64_t expectedRevision);
    std::shared_ptr<const model::ProjectState> project() const;
    Json status() const;
    std::optional<engine::MixerChannelState> channel(model::ObjectId) const;
    juce::String assetPeer(const std::string&) const;
    void pauseAssets(bool);
    void setCommandAuthorization(std::function<bool(const juce::String&,unsigned)>);
    using RemoteFileHandler=std::function<void(bool,std::function<bool()>,std::function<void(control::Result)>)>;
    void setRemoteFileHandler(RemoteFileHandler);
    juce::String submitRemoteFile(bool open);
    void setRemoteAuthorization(std::function<bool(const juce::String&,unsigned)>,std::function<bool(const juce::String&)>);
    using GatewayHandler=std::function<Json(const juce::String&,const Json&)>;
    void setGatewayHandler(GatewayHandler);
    juce::String submitGateway(const juce::String& tool,Json arguments,const juce::String& client,std::uint64_t revision,std::uint64_t generation,const juce::String& song,bool criticalApproved);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
