#pragma once
#include <opendaw/model/ProjectState.h>
#include <memory>
namespace opendaw::model
{
inline constexpr std::size_t maxExpandedCycles=4096;
// Control/graph worker only. No mutable song or expansion work reaches the callback.
struct PatternExpansion {std::unique_ptr<ProjectState> project;std::string error;};
PatternExpansion expandPatterns(const ProjectState&);
}
