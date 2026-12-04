#pragma once
#include <opendaw/bridge/Protocol.h>
#include <opendaw/control/CommandService.h>
namespace opendaw::bridge
{
bool ownerBatchTool(const juce::String&);
bool ownerRuntimeTool(const juce::String&);
bool ownerDestructiveTool(const juce::String&);
Json executeOwnerBatch(control::CommandService&,const juce::String& owner,const Json& operations,
                       std::uint64_t expected,bool allowDestructive);
Json readOwnerEvents(control::CommandService&,const Json&,std::optional<std::uint64_t> ownerRevision={});
}
