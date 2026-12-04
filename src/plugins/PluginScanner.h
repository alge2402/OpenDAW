#pragma once
#include <opendaw/control/PluginCommands.h>
#include <filesystem>
#include <chrono>
#include <memory>
#include <optional>
namespace opendaw::plugins
{
class Scanner
{
public:
    // Optional default search roots allow isolated tests without inspecting any
    // installed plugins. Production resolves platform defaults on the worker.
    Scanner(std::filesystem::path,std::filesystem::path,std::optional<std::vector<std::string>> defaultPaths={});
    ~Scanner();
    // Call after all Scanner owners are destroyed, before JUCE shutdown.
    // Normal owner destruction remains nonblocking.
    static bool drainWorkersForShutdown(std::chrono::milliseconds timeout=std::chrono::seconds(10));
    control::Result start(std::vector<std::string>,bool force=false);
    void cancel();
    void acknowledgeUi();
    std::vector<control::PluginEntry> entries() const;
    std::shared_ptr<const std::vector<control::PluginEntry>> entriesView() const;
    std::uint64_t catalogGeneration() const noexcept;
    std::string status() const;
    control::PluginScanProgress progress() const;
    void skipAutomatic(const std::string&,bool);
    void favourite(const std::string&,bool);
    std::uint64_t generation() const noexcept;
    void setTimeout(std::chrono::milliseconds);
    void setInactivityTimeout(std::chrono::milliseconds);
    void setParallelism(int); // Clamped to 1..4; captured by the next request.
    void setSerialPlugins(std::vector<std::string>); // Exact module basenames; exclusive helper execution.
    bool running() const noexcept;
    std::uint32_t activeProcessId() const noexcept;
private:
    struct State;
    // Worker owns only State, never Scanner, Vst3Host, JUCE UI or AudioEngine.
    std::shared_ptr<State> state_;
};
}
