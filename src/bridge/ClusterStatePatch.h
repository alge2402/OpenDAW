#pragma once
#include <opendaw/bridge/Cluster.h>
namespace opendaw::bridge::cluster
{
juce::String stateDigest(const Json&);
std::optional<Json> makeStatePatch(const Json& base,const Json& next);
bool applyStatePatch(const Json& base,const Json& patch,Json& result,bool rebase=false);
}
