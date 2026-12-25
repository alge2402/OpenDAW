#pragma once

#include <opendaw/engine/SpscRing.h>
#include <opendaw/engine/DspWorkerPool.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>

namespace opendaw::engine
{
class AudioEngine;

// Detached QA owner. Connect before any playback and destroy after the engine
// and its workers stop. Both queues are bounded and drained off the render path.
class DspProfiler final
{
public:
    using Clock = DspWorkerPool::Clock;
    struct IpcTiming
    {
        std::uint64_t pushNs{}, popNs{}, signalNs{};
        unsigned pushes{}, pops{}, signals{};
    };

    struct Callback
    {
        std::uint64_t startedNs{}, finishedNs{}, revision{}, firstFrame{};
        std::uint64_t transportNs{}, midiSampleNs{}, planNs{}, dispatchNs{};
        std::uint64_t trackInsertSampleNs{}, busRouteSampleNs{}, masterSampleNs{}, outputSampleNs{};
        unsigned frames{}, sampledFrames{};
        IpcTiming ipc;
    };

    struct Task
    {
        DspTaskIdentity first, last;
        std::uint64_t callbackNs{}, submittedNs{}, resumedNs{}, startedNs{}, finishedNs{}, deadlineNs{}, threadId{};
        unsigned batchIndex{}, worker{};
        bool afterSleep{};
        IpcTiming ipc;
    };

    explicit DspProfiler(const AudioEngine& engine) noexcept : engine_(&engine)
    {
        DspProfiler* empty = nullptr;
        connected_ = active_.compare_exchange_strong(empty, this, std::memory_order_release);
    }

    ~DspProfiler()
    {
        if (connected_)
            active_.store(nullptr, std::memory_order_release);
    }

    DspProfiler(const DspProfiler&) = delete;
    DspProfiler& operator=(const DspProfiler&) = delete;
    bool connected() const noexcept { return connected_; }
    bool pop(Callback& sample) noexcept { return callbacks_.pop(sample); }
    bool pop(unsigned worker, Task& sample) noexcept { return tasks_[worker].pop(sample); }
    std::uint64_t dropped() const noexcept { return dropped_.load(std::memory_order_relaxed); }

    static std::uint64_t ns(Clock::time_point time) noexcept
    {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count();
    }

    static Callback* current() noexcept { return callback_; }
    static DspProfiler* owner() noexcept { return owner_; }
    static bool enabled() noexcept { return active_.load(std::memory_order_relaxed) != nullptr; }

    void record(const Task& task) noexcept
    {
        if (!tasks_[task.worker].push(task))
            dropped_.fetch_add(1, std::memory_order_relaxed);
    }

    class Render final
    {
    public:
        Render(const AudioEngine& engine, int frames, std::uint64_t firstFrame,
               std::uint64_t revision) noexcept
        {
            auto* profiler = active_.load(std::memory_order_acquire);
            if (!profiler || profiler->engine_ != &engine || frames <= 0)
                return;
            profiler_ = profiler;
            sample_.emplace(Callback{});
            sample_->startedNs = ns(Clock::now());
            sample_->firstFrame = firstFrame;
            sample_->revision = revision;
            sample_->frames = static_cast<unsigned>(frames);
            owner_ = profiler;
            callback_ = &*sample_;
            ipc_ = &sample_->ipc;
        }

        ~Render()
        {
            if (!profiler_)
                return;
            sample_->finishedNs = ns(Clock::now());
            callback_ = nullptr;
            owner_ = nullptr;
            ipc_ = nullptr;
            if (!profiler_->callbacks_.push(*sample_))
                profiler_->dropped_.fetch_add(1, std::memory_order_relaxed);
        }

    private:
        DspProfiler* profiler_{};
        std::optional<Callback> sample_;
    };

    class Measure final
    {
    public:
        Measure(Callback* sample, std::uint64_t Callback::*field) noexcept
            : total_(sample ? &(sample->*field) : nullptr)
        {
            if (total_)
                started_ = Clock::now();
        }
        ~Measure() { finish(); }
        void finish() noexcept
        {
            if (total_)
            {
                *total_ += ns(Clock::now()) - ns(started_);
                total_ = nullptr;
            }
        }

    private:
        std::uint64_t* total_;
        Clock::time_point started_;
    };

    class Worker final
    {
    public:
        explicit Worker(IpcTiming* timing) noexcept { ipc_ = timing; }
        ~Worker() { ipc_ = nullptr; }
    };

    class MeasureIpc final
    {
    public:
        MeasureIpc(std::uint64_t IpcTiming::*time, unsigned IpcTiming::*count) noexcept
            : timing_(ipc_), time_(time), count_(count)
        {
            if (timing_)
                started_ = Clock::now();
        }
        ~MeasureIpc()
        {
            if (timing_)
            {
                timing_->*time_ += ns(Clock::now()) - ns(started_);
                ++(timing_->*count_);
            }
        }

    private:
        IpcTiming* timing_;
        std::uint64_t IpcTiming::*time_;
        unsigned IpcTiming::*count_;
        Clock::time_point started_;
    };

private:
    const AudioEngine* engine_;
    bool connected_{};
    SpscRing<Callback, 4096> callbacks_;
    std::array<SpscRing<Task, 8192>, DspWorkerPool::maxWorkers> tasks_;
    std::atomic<std::uint64_t> dropped_{};
    inline static std::atomic<DspProfiler*> active_{};
    inline static thread_local DspProfiler* owner_{};
    inline static thread_local Callback* callback_{};
    inline static thread_local IpcTiming* ipc_{};
};
}
