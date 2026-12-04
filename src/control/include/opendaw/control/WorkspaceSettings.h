#pragma once
#include <opendaw/control/Result.h>
#include <filesystem>
namespace opendaw::control
{
enum class Workspace {classic,pattern,groups,session};
struct WorkspacePreference {Result result;Workspace workspace{Workspace::classic};int middleCOctave{4};int automationHeight{220};};
WorkspacePreference readWorkspacePreference(const std::filesystem::path&);
Result writeWorkspacePreference(const std::filesystem::path&,Workspace,int middleCOctave=4,int automationHeight=220);
}
