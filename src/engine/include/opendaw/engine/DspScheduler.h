#pragma once

#include <opendaw/engine/DspConfiguration.h>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace opendaw::engine
{
struct RenderGraph;
inline constexpr std::size_t noDspNode = static_cast<std::size_t>(-1);
inline constexpr std::size_t dspQuantumFrames = 64;

enum class DspNodeKind
{
    midiSource, audioSource, sampler, soundFont, vst3Instrument, insert,
    submixInput, trackOutput, clusterReturn, clusterMix, masterInput, masterOutput
};

struct DspNode
{
    DspNodeKind kind{};
    std::size_t track{noDspNode};
    std::uint64_t slot{};
    bool coordinatorOnly{};
    std::size_t resourceOwner{noDspNode};
    std::vector<std::size_t> audioInputs;
    std::vector<std::size_t> prerequisites;
    std::size_t processorIndex{noDspNode};
};

struct DspExecutionPlan
{
    std::uint64_t revision{};
    // Node order is topological. Edges that carry audio retain the mixer reduction order.
    std::vector<DspNode> nodes;
    std::vector<std::vector<std::size_t>> groups;
    std::size_t output{noDspNode};
    // Independent resident clip sources that can be batched without moving
    // transport, MIDI or mixer state away from its original owner.
    struct ResidentSource
    {
        std::size_t node{}, region{};
        // Exclusive, same-track inserts in signal order. The source is not included.
        std::vector<std::size_t> inserts;
    };
    std::vector<ResidentSource> residentSources;
    struct ResidentSubmix
    {
        std::size_t input{};
        std::vector<std::size_t> inserts;
    };
    std::vector<ResidentSubmix> residentSubmixes;
    std::vector<std::size_t> independentInstruments;
    DspWorkload workload;
};

struct DspPlanSummary
{
    std::size_t nodes{}, groups{}, largestWorkerGroup{};
};

// Read-only metadata prepared on the graph builder. No DSP state or buffers.
struct DspGraphDetails
{
    explicit DspGraphDetails(const DspExecutionPlan&);
    const DspExecutionPlan plan;
    std::vector<std::size_t> group;
    std::vector<bool> workerEligible;
    std::size_t parallelNodes{};
};

using DspFrame = std::array<double, 2>;

class DspExecution final
{
public:
    class Task final
    {
    public:
        Task() noexcept = default;
        Task(Task&&) noexcept;
        Task(const Task&) = delete;
        Task& operator=(const Task&) = delete;
        Task& operator=(Task&&) = delete;
        ~Task();
        explicit operator bool() const noexcept { return owner_ != nullptr; }
        bool cancelled() const noexcept;
        std::span<DspFrame> output() const noexcept;
        void sumAudioInputs() const noexcept;
        void complete() noexcept;

    private:
        friend class DspExecution;
        Task(DspExecution* owner, std::size_t node) noexcept : owner_(owner), node_(node) {}
        DspExecution* owner_{};
        std::size_t node_{};
    };

    ~DspExecution();
    const DspExecutionPlan& plan() const noexcept { return plan_; }
    DspPlanSummary summary() const noexcept { return summary_; }

    // One coordinator owns block boundaries. It claims the initial task and
    // assigns any eligible, disjoint continuation nodes to that same worker.
    bool beginBlock(std::size_t frames) noexcept;
    Task tryClaim(std::size_t node) noexcept;
    void abandonBlock() noexcept { accepting_.store(false, std::memory_order_release); }
    // The coordinator reads the published view before beginning a new block.
    std::span<const DspFrame> result() const noexcept;
    std::span<const DspFrame> completedOutput(std::size_t node) const noexcept;
    bool quiescent() const noexcept { return inFlight_.load(std::memory_order_acquire) == 0; }

private:
    friend std::unique_ptr<DspExecution> makeDspExecution(const RenderGraph&);
    explicit DspExecution(DspExecutionPlan);
    enum class State : unsigned { ready, claimed, complete, failed };
    std::span<DspFrame> buffer(std::size_t node) noexcept;
    std::span<const DspFrame> buffer(std::size_t node) const noexcept;
    void finish(std::size_t node, State state) noexcept;

    const DspExecutionPlan plan_;
    const DspPlanSummary summary_;
    const std::unique_ptr<std::atomic<State>[]> states_;
    std::vector<DspFrame> audio_;
    std::atomic<unsigned> inFlight_{};
    std::size_t frames_{};
    std::atomic<bool> accepting_{};
};

// Compiles and reserves all memory on the graph owner. The mixer keeps
// using the RenderGraph and consumes completed local DSP outputs in order.
std::unique_ptr<DspExecution> makeDspExecution(const RenderGraph&);
}
