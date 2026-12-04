#pragma once
#include <opendaw/model/ProjectState.h>
#include <chrono>
#include <string>
#include <vector>
namespace opendaw::control
{
enum class PluginOperationState {idle,running,cancelling,completed,cancelled,failed};
inline std::uint64_t pluginProgressClock() noexcept
{return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
struct PluginScanProgress
{
    PluginOperationState state{PluginOperationState::idle};
    std::string operationId,phase,currentPlugin,reportId;
    std::uint64_t startedMs{},finishedMs{};
    std::size_t total{},processed{},successful{},failed{},skipped{},cached{};
    bool totalKnown{},searchLimited{},terminationUnconfirmed{};
};
struct PluginLoadProgress
{
    model::ObjectId slot{};std::uint64_t revision{},startedMs{},finishedMs{};
    std::string operationId,name,phase,reportId,message;
    PluginOperationState state{PluginOperationState::idle};bool nativeCallActive{};
    std::string editorPhase;PluginOperationState editorState{PluginOperationState::idle};
    std::uint64_t editorStartedMs{},editorFinishedMs{};
};
using PluginLoadProgressSnapshot=std::vector<PluginLoadProgress>;
}
