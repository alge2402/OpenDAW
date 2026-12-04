#pragma once
#include <filesystem>
#include <string_view>
#include <string>
#include <vector>
#include <memory>
#include <chrono>
#include <cstdint>
namespace opendaw::diagnostics
{
enum class Level {debug,info,warn,error};
struct Options {std::size_t maxBytes{4*1024*1024},archives{3},queueCapacity{2048};bool childProcess{};std::size_t reportCount{64};};
// Control/worker threads only. Never call from the realtime render callback.
void configure(const std::filesystem::path& directory,Options options={});
void record(std::string_view component,std::string_view code,std::string_view detail={},std::string_view identity={}) noexcept;
void event(Level,std::string_view component,std::string_view code,std::string_view detail={},std::string_view errorCode={}) noexcept;
bool flush(std::chrono::milliseconds timeout=std::chrono::milliseconds(2000)) noexcept;
void shutdown() noexcept;
std::filesystem::path logPath();
std::vector<std::string> recent(); // bounded in-memory JSONL view; no disk reads
std::uint64_t dropped() noexcept;
std::uint64_t ioErrors() noexcept;
std::uint64_t realtimeViolations() noexcept;
bool isRealtimeThread() noexcept;
class RealtimeScope
{
public:
    RealtimeScope() noexcept;
    ~RealtimeScope();
private:bool previous_{};
};
std::string newOperationId();
std::uint64_t monotonicMicroseconds() noexcept;
// Propagates context across worker/message-thread callbacks by copying the ID.
// Each scope restores its predecessor; phase changes are visible to the watchdog.
class Operation
{
public:
    struct State;
    explicit Operation(std::string_view component,std::string id={},std::string parent={});
    ~Operation();
    Operation(const Operation&)=delete;
    void phase(std::string_view code,std::string_view detail={},std::string_view lastSuccessful={});
    void failure(std::string_view code,std::string_view description);
    void observe(std::string_view phase); // expose a GUI phase to the watchdog without high-frequency log traffic
    const std::string& id() const noexcept;
    static std::string currentId();
    static void currentPhase(std::string_view,std::string_view lastSuccessful={});
private:
    std::shared_ptr<State> state_,previous_;
    friend void event(Level,std::string_view,std::string_view,std::string_view,std::string_view) noexcept;
    friend class GuiOperation;
};
// Fresh invocation identity. Queue age, execution wall time and GUI-thread CPU
// are independent; the operation-entry stack is never called a live hang stack.
class GuiOperation
{
public:
    explicit GuiOperation(std::string_view phase,std::uint64_t queuedAtUs=0,std::string parent={},bool recordFast=false);
    ~GuiOperation();
    void phase(std::string_view);
    const std::string& id() const noexcept{return operation_.id();}
    GuiOperation(const GuiOperation&)=delete;
private:Operation operation_;bool recordFast_{};
};
enum class FailureKind {timeout,crash,cancelled,invalidData,initialization,unexpectedExit,hostError};
const char* failureCode(FailureKind) noexcept;
FailureKind classifyFailure(bool timedOut,bool cancelled,bool startFailed,std::uint32_t exitCode,bool invalidData=false) noexcept;
struct FailureReport
{
    FailureKind kind{FailureKind::hostError};
    std::string pluginName,vendor,pluginVersion,classId,hostVersion,os,operation{"scan"};
    std::string phase{"unavailable"},lastSuccessfulPhase{"unavailable"},proven,suspected,dumpStatus{"disabled"};
    std::uint32_t processId{},exitCode{};std::uint64_t durationMs{},cpu100ns{},peakMemoryBytes{};
    std::vector<std::uint32_t> threadIds;
};
// Same bounded queue, writer, JSONL schema and operation context as event().
// Returns a report ID. No filesystem operations on the calling thread.
std::string reportFailure(const FailureReport&) noexcept;
// Worker only: bounded disk enumeration/read, including previous sessions.
std::vector<std::filesystem::path> reportFiles();
std::string readReport(std::string_view id);
// Metadata only: never suspends threads, reads plugin state or attaches a debugger.
void captureHang(std::string_view reason,std::uint32_t processId=0) noexcept;
class Heartbeat
{
public:
    explicit Heartbeat(std::chrono::milliseconds threshold=std::chrono::milliseconds(2000));
    ~Heartbeat();
    void pulse() noexcept; // message thread: atomic counters only
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
// Log an asset's basename, never its containing directory or user profile.
std::string assetName(const std::filesystem::path&);
}
