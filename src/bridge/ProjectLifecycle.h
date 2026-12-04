#pragma once
#include <opendaw/bridge/ClusterMasterSync.h>

namespace opendaw::bridge::cluster
{
class SharedAssets;
// Control/message thread only. All traffic uses the existing authenticated wire.
class ProjectLifecycle final
{
public:
    ProjectLifecycle(control::CommandService&,juce::String node,bool worker,std::filesystem::path,std::shared_ptr<MasterSyncWire>);
    ~ProjectLifecycle();
    void participants(std::vector<juce::String>,std::function<juce::String()> blocker);
    void pump();
    void prepareShutdown();
    void setAutomaticRecovery(bool);
    juce::String newSong();
    juce::String decide(const juce::String& operation,int choice);
    juce::String saveProject(std::filesystem::path={},bool saveAs=false);
    juce::String savePath(const juce::String& operation,std::filesystem::path);
    void receivePayload(const juce::String&,const Json&);
    juce::String openProject(std::filesystem::path={});
    juce::String openPath(const juce::String& operation,std::filesystem::path);
    juce::String closeProject();
    Json status() const;
    void setSharedAssets(SharedAssets&);
    bool sendAsset(const std::string& token,const Json&);
    juce::String assetPeer(const std::string& token) const;
    void pauseAssets(bool);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
