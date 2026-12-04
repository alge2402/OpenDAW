#pragma once
#include <opendaw/bridge/ClusterExtension.h>
#include <filesystem>
#include <functional>
#include <memory>
#include <stop_token>

namespace opendaw::bridge::cluster
{
inline constexpr int jobVersion=1;
inline constexpr std::size_t chunkBytes=16384,maxRetainedJobs=64;
const char* jobEngineRevision() noexcept;
enum class JobState {Queued,Preparing,Transferring,Running,Completed,Failed,Cancelled,WorkerLost};
const char* jobStateName(JobState) noexcept;
bool terminal(JobState) noexcept;
bool canTransition(JobState,JobState) noexcept;
struct JobLimits
{
    unsigned slots{2},cpuPercent{25},maxSeconds{300};
    std::uint64_t ramPerJob{512ull<<20},totalRam{1024ull<<20},tempBytes{2ull<<30},transferBytes{512ull<<20},cacheBytes{1ull<<30};
};
struct JobRequest
{
    juce::String jobId,worker,type; // analysis or render; UUID IDs, never paths
    Json parameters;
    std::vector<std::filesystem::path> inputs;
    std::uint64_t ramBytes{512ull<<20};unsigned timeoutSeconds{300};int priority{};
    bool localFallback{};
    std::uint64_t projectRevision{}; // C3 local project authority; never a project edit
    std::function<bool()> permitted; // revocable MCP directory grant
    std::function<void(JobRequest&)> prepare; // background-only immutable request expansion
};
using JobExecutor=std::function<void(const Json&,const std::vector<std::filesystem::path>&,
    const std::filesystem::path&,std::stop_token,std::function<void(double)>)>;
using ResultValidator=std::function<Json(const Json&,const std::filesystem::path&)>;
juce::String contentHash(const std::filesystem::path&,std::uint64_t limit,std::stop_token={});
bool validContentHash(const juce::String&) noexcept;
bool validJobId(const juce::String&) noexcept;
Json jobLimitsJson(const JobLimits&);

// Detached background coordinator. The TLS loop exchanges only bounded messages;
// preparation, cache I/O and job execution never touch the live audio callback.
class Jobs final:public Extension
{
public:
    Jobs(std::filesystem::path root,juce::String localId,bool worker,JobExecutor,ResultValidator,JobLimits={},Json hostControl={});
    ~Jobs() override;
    Json capabilities() const override;
    void connected(const juce::String&,const Json&) override;
    void disconnected(const juce::String&) override;
    bool receive(const juce::String&,const Json&) override;
    std::optional<Json> outgoing(const juce::String&) override;
    juce::String submit(JobRequest); // queues only; no file or network I/O
    bool cancel(const juce::String&);
    juce::String retryLocal(const juce::String&);
    Json status() const;
    bool hasActiveJobs() const; // includes queued submissions and incoming offers
    Json get(const juce::String&) const;
    std::filesystem::path resultFile(const juce::String&) const;
    bool eraseCache(const juce::String& hash); // idle only, explicit digest
    bool cleanup(const juce::String& jobId); // terminal artifacts only; keep consumed-ID tombstone
    void shutdown();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
