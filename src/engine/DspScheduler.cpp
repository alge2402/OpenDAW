#include <opendaw/engine/DspScheduler.h>
#include <opendaw/engine/RenderGraph.h>
#include "DspQuantum.h"
#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace opendaw::engine
{
namespace
{
std::vector<std::size_t> routingOrder(const RenderGraph& graph)
{
    const auto count = graph.tracks.size();
    if (count > model::maxTracks)
        throw std::invalid_argument("DSP routing exceeds track capacity");
    for (const auto& track : graph.tracks)
        if (track.output != model::maxTracks &&
            (track.output >= count || !graph.tracks[track.output].submix))
            throw std::invalid_argument("Invalid DSP routing destination");

    // Validate before walking chains in the supplied serial order. The model
    // already rejects cycles, but plans can also be built from render fixtures.
    for (std::size_t track = 0; track < count; ++track)
    {
        auto parent = graph.tracks[track].output;
        for (std::size_t depth = 0; parent != model::maxTracks; ++depth)
        {
            if (depth == count)
                throw std::invalid_argument("DSP routing cycle");
            parent = graph.tracks[parent].output;
        }
    }

    auto order = graph.mixerOrder;
    if (order.size() != count)
        throw std::invalid_argument("Incomplete DSP mixer order");
    std::vector<bool> fed(count);
    for (const auto track : order)
    {
        if (track >= count || fed[track])
            throw std::invalid_argument("Invalid DSP mixer order");
        const auto parent = graph.tracks[track].output;
        if (parent != model::maxTracks && fed[parent])
            throw std::invalid_argument("DSP mixer order violates routing");
        fed[track] = true;
    }
    return order;
}

struct PlanBuilder
{
    DspExecutionPlan plan;
    std::vector<std::size_t> levels;
    std::unordered_map<const void*, std::pair<std::size_t, std::size_t>> resourceUsers;

    std::size_t add(DspNodeKind kind, std::size_t track, bool coordinator,
                    std::vector<std::size_t> inputs = {}, const void* resource = nullptr,
                    std::uint64_t slot = 0)
    {
        const auto id = plan.nodes.size();
        DspNode node{kind, track, slot, coordinator, noDspNode, std::move(inputs), {}};
        node.prerequisites = node.audioInputs;
        if (resource)
        {
            // The first user is the resource's ownership key. Aliases share
            // that key and get causal edges, never an extra audio contribution.
            auto [entry, first] = resourceUsers.try_emplace(resource, id, id);
            node.resourceOwner = entry->second.first;
            auto& previous = entry->second.second;
            if (!first && std::find(node.prerequisites.begin(), node.prerequisites.end(), previous)
                          == node.prerequisites.end())
                node.prerequisites.push_back(previous);
            previous = id;
        }
        std::size_t level = 0;
        for (auto dependency : node.prerequisites)
            level = std::max(level, levels[dependency] + 1);
        if (level == plan.groups.size())
            plan.groups.emplace_back();
        plan.groups[level].push_back(id);
        levels.push_back(level);
        plan.nodes.push_back(std::move(node));
        return id;
    }
};

DspPlanSummary summarize(const DspExecutionPlan& plan) noexcept
{
    DspPlanSummary result{plan.nodes.size(), plan.groups.size(), 0};
    for (const auto& group : plan.groups)
    {
        const auto width = static_cast<std::size_t>(std::count_if(group.begin(), group.end(),
            [&](const auto node) { return !plan.nodes[node].coordinatorOnly; }));
        result.largestWorkerGroup = std::max(result.largestWorkerGroup, width);
    }
    return result;
}
}

std::unique_ptr<DspExecution> makeDspExecution(const RenderGraph& graph)
{
    const auto order = routingOrder(graph);
    const auto count = graph.tracks.size();
    PlanBuilder builder;
    builder.plan.revision = graph.revision;
    std::vector<std::vector<std::size_t>> mixerInputs(count);
    std::vector<std::size_t> direct, returns;
    std::vector<std::size_t> regionCounts(count);
    std::vector<std::size_t> singleRegion(count, noDspNode);
    std::vector<std::size_t> residentIndices(count, noDspNode);
    for (std::size_t i = 0; i < graph.audio.size(); ++i)
    {
        const auto& region = graph.audio[i];
        if (region.track < count && ++regionCounts[region.track] == 1 &&
            region.audio && !region.audio->stream)
            singleRegion[region.track] = i;
    }

    for (const auto index : order)
    {
        const auto& track = graph.tracks[index];
        if (track.clusterExternal)
            continue;
        if (track.clusterLive)
        {
            returns.push_back(builder.add(DspNodeKind::clusterReturn, index, true));
            continue;
        }

        const auto clip = !track.submix && !track.midiInput && !track.instrument && regionCounts[index] == 1
            ? singleRegion[index] : noDspNode;
        auto node = track.submix
            ? builder.add(DspNodeKind::submixInput, index, true, std::move(mixerInputs[index]))
            : builder.add(track.midiInput ? DspNodeKind::midiSource : DspNodeKind::audioSource, index, clip == noDspNode);
        DspExecutionPlan::ResidentSource* resident = nullptr;
        if (clip != noDspNode)
        {
            residentIndices[index] = builder.plan.residentSources.size();
            resident = &builder.plan.residentSources.emplace_back(DspExecutionPlan::ResidentSource{node, clip, {}});
            resident->inserts.reserve(track.plugins.size());
        }
        DspExecutionPlan::ResidentSubmix* submix = nullptr;
        if (track.submix && !track.plugins.empty() && !track.midiInput && !track.instrument &&
            !track.pluginInstrument.id && !regionCounts[index] && !builder.plan.nodes[node].audioInputs.empty())
            submix = &builder.plan.residentSubmixes.emplace_back(DspExecutionPlan::ResidentSubmix{node, {}});
        if (track.instrument && track.baseInstrument.kind == model::InstrumentKind::sampler)
            node = builder.add(DspNodeKind::sampler, index, false, {node}, track.instrument.get());
        if (track.instrument && track.baseInstrument.kind == model::InstrumentKind::soundFont)
            node = builder.add(DspNodeKind::soundFont, index, false, {node}, track.instrument.get());
        if (track.pluginInstrument.id)
            node = builder.add(DspNodeKind::vst3Instrument, index, !track.pluginInstrument.processor,
                               {node}, track.pluginInstrument.processor.get(), track.pluginInstrument.id);
        for (std::size_t i = 0; i < track.plugins.size(); ++i)
        {
            const auto& effect = track.plugins[i];
            node = builder.add(DspNodeKind::insert, index, !effect.processor,
                               {node}, effect.processor.get(), effect.id);
            builder.plan.nodes[node].processorIndex = i;
            if (resident)
                resident->inserts.push_back(node);
            if (submix)
                submix->inserts.push_back(node);
        }

        node = builder.add(DspNodeKind::trackOutput, index, false, {node});
        // Iterate the legacy order so fan-in preserves its floating-point addition order.
        if (track.output == model::maxTracks)
            direct.push_back(node);
        else
            mixerInputs[track.output].push_back(node);
    }

    auto node = builder.add(DspNodeKind::masterInput, noDspNode, true, std::move(direct));
    if (!returns.empty())
    {
        returns.insert(returns.begin(), node);
        node = builder.add(DspNodeKind::clusterMix, noDspNode, true, std::move(returns));
    }
    for (const auto& effect : graph.masterPlugins)
        node = builder.add(DspNodeKind::insert, noDspNode, !effect.processor,
                           {node}, effect.processor.get(), effect.id);
    builder.plan.output = builder.add(DspNodeKind::masterOutput, noDspNode, true, {node});
    for (std::size_t i = 0; i < builder.plan.nodes.size(); ++i)
    {
        const auto& source = builder.plan.nodes[i];
        if (source.kind != DspNodeKind::sampler && source.kind != DspNodeKind::soundFont &&
            source.kind != DspNodeKind::vst3Instrument)
            continue;
        const auto& track = graph.tracks[source.track];
        const void* resource = source.kind == DspNodeKind::vst3Instrument ?
            static_cast<const void*>(track.pluginInstrument.processor.get()) : track.instrument.get();
        if (!resource || track.clusterGain || track.clusterProxy || track.workerReturn)
            continue;
        const auto ownership = builder.resourceUsers.at(resource);
        if (ownership.first != ownership.second || source.prerequisites.size() != 1 ||
            builder.plan.nodes[source.prerequisites.front()].kind != DspNodeKind::midiSource)
            continue;
        if (source.kind == DspNodeKind::sampler &&
            std::any_of(graph.samplers.begin(), graph.samplers.end(), [&](const auto& sampler)
            {
                return sampler.trackId == track.id && std::any_of(sampler.zones.begin(), sampler.zones.end(),
                    [](const auto& zone) { return zone.streaming; });
            }))
            continue;
        builder.plan.independentInstruments.push_back(i);
        auto& work = builder.plan.workload;
        switch (source.kind)
        {
            case DspNodeKind::sampler: ++work.sampler; break;
            case DspNodeKind::soundFont: ++work.soundFont; break;
            case DspNodeKind::vst3Instrument: ++work.vst3Instruments; break;
            default: break;
        }
    }
    auto localInserts = [&](const RenderTrack& track)
    {
        return graph.hasPlugins && !track.pluginInstrument.id && !track.clusterGain &&
            !track.clusterProxy && !track.workerReturn &&
            std::all_of(track.plugins.begin(), track.plugins.end(), [&](const auto& effect)
            {
                if (!effect.processor)
                    return false;
                const auto owner = builder.resourceUsers.at(effect.processor.get());
                return owner.first == owner.second;
            });
    };
    for (auto& clip : builder.plan.residentSources)
    {
        if (clip.inserts.empty())
            continue;
        const auto& track = graph.tracks[builder.plan.nodes[clip.node].track];
        if (localInserts(track))
            ++builder.plan.workload.vst3Effects;
        else
            clip.inserts.clear();
    }
    std::erase_if(builder.plan.residentSubmixes, [&](const auto& submix)
    {
        const auto& input = builder.plan.nodes[submix.input];
        if (!localInserts(graph.tracks[input.track]))
            return true;
        return std::any_of(input.audioInputs.begin(), input.audioInputs.end(), [&](auto node)
        {
            const auto trackIndex = builder.plan.nodes[node].track;
            const auto& track = graph.tracks[trackIndex];
            const auto clip = residentIndices[trackIndex];
            return clip == noDspNode || !localInserts(track) || !track.compensation.data.empty() ||
                (track.mode != model::AutomationMode::off &&
                    std::any_of(track.automation.begin(), track.automation.end(),
                        [](const auto& curve) { return !curve.points.empty(); }));
        });
    });
    // Independent buses have no shared processor leases. Start longer chains
    // first while keeping the legacy order of their inputs and final mix.
    std::stable_sort(builder.plan.residentSubmixes.begin(), builder.plan.residentSubmixes.end(),
        [](const auto& a, const auto& b) { return a.inserts.size() > b.inserts.size(); });
    for (const auto& submix : builder.plan.residentSubmixes)
        builder.plan.nodes[submix.input].coordinatorOnly = false;
    builder.plan.workload.vst3Effects += static_cast<unsigned>(builder.plan.residentSubmixes.size());
    auto& work = builder.plan.workload;
    work.nodes = static_cast<unsigned>(builder.plan.nodes.size());
    work.audioTracks = static_cast<unsigned>(builder.plan.residentSources.size());
    return std::unique_ptr<DspExecution>(new DspExecution(std::move(builder.plan)));
}

DspExecution::DspExecution(DspExecutionPlan plan)
    : plan_(std::move(plan)), summary_(summarize(plan_)),
      states_(std::make_unique<std::atomic<State>[]>(plan_.nodes.size())),
      audio_(plan_.nodes.size() * dspQuantumCapacity(plan_))
{
    static_assert(std::atomic<State>::is_always_lock_free);
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    static_assert(std::atomic<bool>::is_always_lock_free);
}

DspExecution::~DspExecution()
{
    assert(quiescent());
}

bool DspExecution::beginBlock(std::size_t frames) noexcept
{
    if (!frames || frames > dspQuantumCapacity(plan_) || !quiescent() ||
        (accepting_.load(std::memory_order_relaxed) && result().empty()))
        return false;
    frames_ = frames;
    for (std::size_t node = 0; node < plan_.nodes.size(); ++node)
        states_[node].store(State::ready, std::memory_order_relaxed);
    accepting_.store(true, std::memory_order_release);
    return true;
}

DspExecution::Task DspExecution::tryClaim(std::size_t node) noexcept
{
    if (!accepting_.load(std::memory_order_acquire) || node >= plan_.nodes.size())
        return {};
    for (const auto dependency : plan_.nodes[node].prerequisites)
        if (states_[dependency].load(std::memory_order_acquire) != State::complete)
            return {};

    auto ready = State::ready;
    if (!states_[node].compare_exchange_strong(ready, State::claimed, std::memory_order_relaxed))
        return {};
    inFlight_.fetch_add(1, std::memory_order_relaxed);
    auto output = buffer(node);
    std::fill(output.begin(), output.end(), DspFrame{});
    return Task(this, node);
}

std::span<const DspFrame> DspExecution::result() const noexcept
{
    if (!accepting_.load(std::memory_order_relaxed) || !quiescent() ||
        states_[plan_.output].load(std::memory_order_acquire) != State::complete)
        return {};
    for (std::size_t node = 0; node < plan_.nodes.size(); ++node)
        if (states_[node].load(std::memory_order_acquire) != State::complete)
            return {};
    return buffer(plan_.output);
}

std::span<const DspFrame> DspExecution::completedOutput(std::size_t node) const noexcept
{
    if (!accepting_.load(std::memory_order_relaxed) || !quiescent() || node >= plan_.nodes.size() ||
        states_[node].load(std::memory_order_acquire) != State::complete)
        return {};
    return buffer(node);
}

std::span<DspFrame> DspExecution::buffer(std::size_t node) noexcept
{
    return std::span(audio_).subspan(node * dspQuantumCapacity(plan_), frames_);
}

std::span<const DspFrame> DspExecution::buffer(std::size_t node) const noexcept
{
    return std::span(audio_).subspan(node * dspQuantumCapacity(plan_), frames_);
}

void DspExecution::finish(std::size_t node, State state) noexcept
{
    states_[node].store(state, std::memory_order_release);
    // Last access by the lease. Reuse/retirement must observe quiescence.
    inFlight_.fetch_sub(1, std::memory_order_acq_rel);
}

DspExecution::Task::Task(Task&& other) noexcept
    : owner_(std::exchange(other.owner_, nullptr)), node_(other.node_)
{
}

DspExecution::Task::~Task()
{
    if (owner_)
        owner_->finish(node_, State::failed);
}

bool DspExecution::Task::cancelled() const noexcept
{
    return !owner_ || !owner_->accepting_.load(std::memory_order_acquire);
}

std::span<DspFrame> DspExecution::Task::output() const noexcept
{
    return owner_ ? owner_->buffer(node_) : std::span<DspFrame>{};
}

void DspExecution::Task::sumAudioInputs() const noexcept
{
    if (!owner_)
        return;
    auto destination = output();
    std::fill(destination.begin(), destination.end(), DspFrame{});
    for (const auto input : owner_->plan_.nodes[node_].audioInputs)
    {
        const auto from = owner_->buffer(input);
        for (std::size_t frame = 0; frame < destination.size(); ++frame)
        {
            destination[frame][0] += from[frame][0];
            destination[frame][1] += from[frame][1];
        }
    }
}

void DspExecution::Task::complete() noexcept
{
    if (auto* owner = std::exchange(owner_, nullptr))
        owner->finish(node_, State::complete);
}
}

namespace opendaw::engine
{
DspGraphDetails::DspGraphDetails(const DspExecutionPlan& source)
    : plan(source), group(plan.nodes.size(), noDspNode), workerEligible(plan.nodes.size())
{
    for (std::size_t index = 0; index < plan.groups.size(); ++index)
        for (const auto node : plan.groups[index])
            group[node] = index;

    const auto mark = [this](std::size_t node)
    {
        if (!workerEligible[node] && !plan.nodes[node].coordinatorOnly)
        {
            workerEligible[node] = true;
            ++parallelNodes;
        }
    };
    for (const auto& source : plan.residentSources)
        mark(source.node);
    for (const auto node : plan.independentInstruments)
        mark(node);
    for (const auto& source : plan.residentSources)
        for (const auto node : source.inserts)
            mark(node);
    for (const auto& submix : plan.residentSubmixes)
    {
        mark(submix.input);
        for (const auto node : submix.inserts)
            mark(node);
    }
}
}
