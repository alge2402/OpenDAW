#pragma once
#include "ClusterProjectStore.h"
#include <opendaw/control/CommandService.h>
namespace opendaw::bridge::cluster
{
// Private restart checkpoint, independent of user project formats. A pending
// serial is persisted before capture; a stale checkpoint can never look current.
class ProjectRecovery final
{
public:
    ProjectRecovery(control::CommandService&,juce::String node,std::filesystem::path,bool coordinator=false);
    ~ProjectRecovery();
    void observe(const model::ProjectIdentity&,const juce::String& operation,const juce::String& session,bool active);
    void flush(const model::ProjectIdentity&,const juce::String& operation,const juce::String& session);
    bool beginRestore(const model::ProjectIdentity&,const juce::String& operation);
    std::shared_ptr<const model::ProjectState> restored() const;
    Json descriptor() const;
    juce::String error() const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
