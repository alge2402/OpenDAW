#pragma once

#include <opendaw/engine/DspDispatch.h>
#include <opendaw/engine/RenderGraph.h>
#include "DspQuantum.h"
#include <algorithm>

namespace opendaw::engine
{
struct AudioEngine::DspAudioRuntime
{
    struct SampleState
    {
        double frame{};
        bool active{}, contributes{};
    };
    struct Source
    {
        std::size_t region{noDspNode};
        SampleState start;
        std::array<SampleState, dspSubmixQuantumFrames> states{};
        std::span<const DspFrame> samples, instrument, effects;
        bool submixFeed{}, renderSubmix{};
    };

    DspAudioRuntime(unsigned count, DspMode mode, DspCategories enabled, bool liveChange,
                    bool offline, bool qa = false)
        : dispatch(model::maxTracks), pool(count, !offline), mode(mode), enabled(enabled),
          liveChange(liveChange), qa(qa) {}

    static void renderSource(void* context, std::size_t node, DspExecution::Task& task) noexcept
    {
        auto& self = *static_cast<DspAudioRuntime*>(context);
        const auto& entry = self.graph->dsp->plan().nodes[node];
        auto output = task.output();
        if (entry.kind == DspNodeKind::submixInput)
            return; // Dispatch has reduced the feeder buffers in mixer order.
        if (entry.kind == DspNodeKind::insert)
        {
            const auto& effect = self.graph->tracks[entry.track].plugins[entry.processorIndex];
            for (std::size_t n = 0; n < output.size(); ++n)
            {
                if (task.cancelled())
                    return;
                auto l = static_cast<float>(output[n][0]), r = static_cast<float>(output[n][1]);
                effect.process(l,r,compensatedPluginContext(*self.graph,self.pluginContexts[n],effect.inputLatency));
                output[n] = {l, r};
            }
            return;
        }
        if (entry.kind == DspNodeKind::vst3Instrument)
        {
            const auto& plugin = self.graph->tracks[entry.track].pluginInstrument;
            for (std::size_t n = 0; n < output.size(); ++n)
            {
                if (task.cancelled())
                    return;
                float l = 0, r = 0;
                plugin.process(l, r, self.pluginContexts[n]);
                output[n] = {l, r};
            }
            return;
        }
        if (entry.kind != DspNodeKind::audioSource)
        {
            auto& instrument = *self.graph->tracks[entry.track].instrument;
            for (auto& sample : output)
            {
                if (task.cancelled())
                    return;
                const auto rendered = instrument.render();
                sample = {rendered[0], rendered[1]};
            }
            return;
        }
        auto& source = self.sources[entry.track];
        const auto& region = self.graph->audio[source.region];
        const auto& data = *region.audio;
        auto state = source.start;
        for (std::size_t n = 0; n < output.size(); ++n)
        {
            const auto tick = self.ticks[n];
            state.contributes = false;
            if (tick < region.start || tick >= region.end || (self.end && tick >= self.end - 1e-7))
                state.active = false;
            else
            {
                if (!state.active)
                {
                    state.active = true;
                    state.frame = region.offsetFrames + std::max(0.0, (graphTickSeconds(*self.graph, tick) -
                        graphTickSeconds(*self.graph, double(region.start))) * data.sampleRate);
                }
                if (state.frame < region.offsetFrames + region.lengthFrames && state.frame < data.frames)
                {
                    const auto frame = static_cast<std::uint64_t>(state.frame);
                    const auto next = std::min(frame + 1, region.offsetFrames + region.lengthFrames - 1);
                    const auto fraction = state.frame - frame;
                    for (unsigned ch = 0; ch < 2; ++ch)
                    {
                        const auto c = data.channels == 1 ? 0 : ch;
                        const auto x = data.samples[frame * data.channels + c];
                        const auto y = data.samples[next * data.channels + c];
                        output[n][ch] = (x * (1 - fraction) + y * fraction) * region.gain;
                    }
                    state.contributes = true;
                }
                state.frame += static_cast<double>(data.sampleRate) / self.rate;
            }
            source.states[n] = state;
        }
    }

    bool select(DspNodeKind kind) const noexcept
    {
        switch (kind)
        {
            case DspNodeKind::sampler: return enabled.sampler;
            case DspNodeKind::soundFont: return enabled.soundFont;
            case DspNodeKind::vst3Instrument: return enabled.vst3Instruments;
            default: return false;
        }
    }

    const RenderGraph* graph{};
    std::array<Source, model::maxTracks> sources{};
    std::array<double, dspSubmixQuantumFrames> ticks{};
    std::array<PluginContext, dspSubmixQuantumFrames> pluginContexts{};
    double rate{}, end{};
    bool disabled{}, statefulMiss{}, quarantineNative{}, recoverAfterMiss{};
    std::uint64_t nextRecoveryFrame{};
    std::atomic<bool> superseded{};
    std::atomic<std::uint64_t> quanta{}, droppedFrames{}, blockedFrames{}, dispatchNanoseconds{};
    DspDispatch dispatch;
    // Must join before disposing of dispatch, its context, or graph leases.
    DspWorkerPool pool;
    std::uint64_t monitorId{}, settingsRevision{}; // Assigned by control before publication.
    const DspMode mode;
    const DspCategories enabled;
    const bool liveChange, qa;
};
}
