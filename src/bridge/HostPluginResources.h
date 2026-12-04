#pragma once
#include <opendaw/bridge/Protocol.h>
#include <opendaw/control/CommandService.h>
namespace opendaw::bridge::cluster
{
bool pluginResourceType(const juce::String&);
bool validPluginResourceRow(const juce::String&,const Json&,const juce::String& host);
class HostPluginResources final
{
public:
    HostPluginResources(control::CommandService&,juce::String,std::filesystem::path);
    Json catalog(const juce::String&) const;
    Json execute(const Json& action);
private:
    control::CommandService& commands_;juce::String node_;std::filesystem::path storage_;Json presets_=array();bool busy_{};
    void persistPresets() const;
};
}
