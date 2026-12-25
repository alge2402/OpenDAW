#include <opendaw/engine/AudioEngine.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/control/PluginCommands.h>
#include <opendaw/engine/AudioExport.h>
#include <opendaw/engine/CpuTopology.h>
#include <opendaw/engine/DspDispatch.h>
#include <opendaw/engine/SamplerSynth.h>
#include <opendaw/model/Diagnostics.h>
#include "SoundFontFixtures.h"
#include "WaveFixtures.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string_view>
#include <thread>
#ifdef _WIN32
#include <malloc.h>
#endif

using namespace opendaw;
using namespace opendaw::engine;
using namespace std::chrono_literals;

namespace
{
std::atomic<unsigned> realtimeAllocations{}, realtimeFrees{};
}

void* operator new(std::size_t n)
{
    if (diagnostics::isRealtimeThread())
        ++realtimeAllocations;
    if (auto* memory = std::malloc(std::max(n, std::size_t{1})))
        return memory;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* memory) noexcept
{
    if (memory && diagnostics::isRealtimeThread())
        ++realtimeFrees;
    std::free(memory);
}
void operator delete[](void* memory) noexcept { ::operator delete(memory); }
void operator delete(void* memory, std::size_t) noexcept { ::operator delete(memory); }
void operator delete[](void* memory, std::size_t) noexcept { ::operator delete(memory); }
void* operator new(std::size_t n, std::align_val_t alignment)
{
    if (diagnostics::isRealtimeThread())
        ++realtimeAllocations;
    const auto a = static_cast<std::size_t>(alignment);
#ifdef _WIN32
    auto* memory = _aligned_malloc(std::max(n, std::size_t{1}), a);
#else
    auto* memory = std::aligned_alloc(a, ((std::max(n, std::size_t{1}) + a - 1) / a) * a);
#endif
    if (memory)
        return memory;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n, std::align_val_t alignment) { return ::operator new(n, alignment); }
void operator delete(void* memory, std::align_val_t) noexcept
{
    if (memory && diagnostics::isRealtimeThread())
        ++realtimeFrees;
#ifdef _WIN32
    _aligned_free(memory);
#else
    std::free(memory);
#endif
}
void operator delete[](void* memory, std::align_val_t alignment) noexcept { ::operator delete(memory, alignment); }
void operator delete(void* memory, std::size_t, std::align_val_t alignment) noexcept { ::operator delete(memory, alignment); }
void operator delete[](void* memory, std::size_t, std::align_val_t alignment) noexcept { ::operator delete(memory, alignment); }

namespace
{
void check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void topology()
{
    const auto cpu = queryCpuTopology();
    check(cpu.systemLogical && cpu.processLogical && cpu.processLogical <= cpu.systemLogical,
          "Available CPU count must respect the system CPU count");
    if (cpu.physicalKnown)
        check(cpu.systemPhysical && cpu.systemPhysical <= cpu.systemLogical, "One or more logical CPUs per core");
    unsigned available = 0;
    for (const auto& core : cpu.processCores)
    {
        check(!core.logicalProcessors.empty(), "Available cores must have logical CPUs");
        available += static_cast<unsigned>(core.logicalProcessors.size());
    }
    if (cpu.affinityKnown && !cpu.processCores.empty())
        check(available == cpu.processLogical, "CPU affinity and processor enumeration agree");
    std::cout << "CPU " << cpu.systemPhysical << ' ' << cpu.systemLogical << ' ' << cpu.systemGroups
              << ' ' << cpu.processCores.size() << ' ' << cpu.processLogical << ' ' << cpu.processGroups
              << ' ' << cpu.smt << ' ' << cpu.heterogeneous << ' ' << cpu.affinityKnown << '\n';
}

std::unique_ptr<RenderGraph> fixture(unsigned tracks, bool clips, bool loop = false)
{
    auto graph = std::make_unique<RenderGraph>();
    graph->revision = 1;
    graph->hasOutMarker = true;
    graph->songRegion = {0, 9600, loop};
    graph->tracks.resize(tracks + 2);
    graph->mixerOrder.resize(tracks + 2);
    std::iota(graph->mixerOrder.begin(), graph->mixerOrder.end(), 0);
    for (unsigned i = 0; i < graph->tracks.size(); ++i)
    {
        auto& track = graph->tracks[i];
        track.id = i + 1;
        track.left = track.right = 1;
        track.base.volume = .7 + (i % 5) * .03;
        track.base.pan = ((i % 17) / 8.0) - 1;
        track.submix = i >= tracks;
        if (i <= tracks)
            track.output = i == tracks ? tracks + 1 : tracks + (i % 3 == 0 ? 1 : 0);
    }
    if (!clips)
        return graph;

    auto wave = std::make_shared<WaveData>();
    wave->sampleRate = 44100;
    wave->channels = 2;
    wave->frames = wave->sampleRate * 6;
    wave->samples.resize(wave->frames * 2);
    for (std::size_t n = 0; n < wave->samples.size(); ++n)
        wave->samples[n] = static_cast<float>(std::sin(n * .00971) * .002 + std::cos(n * .0357) * .003);
    for (unsigned i = 0; i < tracks; ++i)
        graph->audio.push_back({1000 + i, 0, 9600, static_cast<std::uint16_t>(i),
                                wave, i * 19, wave->frames - i * 19, .5f + .01f * (i % 47)});
    return graph;
}

struct TestProcessor final : PluginProcessor
{
    float gain{};
    bool synth{}, syncToLoop{};
    int parameterIndex(const std::string&) const override { return -1; }
    void parameter(int, double) noexcept override {}
    void midi(std::uint8_t, std::span<const std::uint8_t>) noexcept override {}
    void process(float& left, float& right, const PluginContext& ctx) noexcept override
    {
        if (inUse.exchange(true, std::memory_order_acq_rel))
            overlapping.store(true, std::memory_order_relaxed);
        calls.fetch_add(1, std::memory_order_relaxed);
        while (gate && !gate->load(std::memory_order_acquire))
            std::this_thread::yield();
        if (synth)
        {
            left = ctx.playing ? static_cast<float>((ctx.frame % 61) * .001) : 0;
            right = -left;
        }
        if (syncToLoop && ctx.playing)
        {
            if (!ctx.looping || ctx.tick < ctx.loopStartTick - 1e-7 || ctx.tick >= ctx.loopEndTick - 1e-7)
                invalidLoopContext.store(true, std::memory_order_relaxed);
            const auto phase = (ctx.tick - ctx.loopStartTick) / (ctx.loopEndTick - ctx.loopStartTick);
            left *= static_cast<float>(phase);
            right *= static_cast<float>(phase);
        }
        left *= gain;
        right *= gain;
        inUse.store(false, std::memory_order_release);
    }
    void stop() noexcept override
    {
        if(inUse.load(std::memory_order_acquire))
            overlapping.store(true,std::memory_order_relaxed);
        ++stops;
    }
    int latency() const noexcept override { return 0; }
    std::atomic<bool>* gate{};
    std::atomic<unsigned> calls{}, stops{};
    std::atomic<bool> inUse{}, overlapping{}, invalidLoopContext{};
};

void addEffect(RenderTrack& track, model::ObjectId id, const std::shared_ptr<TestProcessor>& effect)
{
    track.plugins.emplace_back();
    track.plugins.back().id = id;
    track.plugins.back().processor = effect;
}

struct RenderNodes
{
    const RenderGraph* graph{};
    const DspExecutionPlan* plan{};

    static void process(void* context, std::size_t id, DspExecution::Task& task) noexcept
    {
        const auto& self = *static_cast<RenderNodes*>(context);
        const auto& node = self.plan->nodes[id];
        auto output = task.output();
        if (node.kind == DspNodeKind::audioSource)
            for (std::size_t i = 0; i < output.size(); ++i)
                output[i] = {node.track * .001 + i * .00001, node.track * -.001 - i * .00002};
        if (node.kind == DspNodeKind::insert)
            for (auto& sample : output)
            {
                float l = static_cast<float>(sample[0]), r = static_cast<float>(sample[1]);
                self.graph->tracks[node.track].plugins.front().processor->process(l, r, {});
                sample = {l, r};
            }
    }
};

void graph()
{
    auto model = fixture(16, true);
    auto shared = std::make_shared<TestProcessor>();
    shared->gain = .75f;
    addEffect(model->tracks[0], 101, shared);
    addEffect(model->tracks[1], 102, shared);
    auto execution = makeDspExecution(*model);
    DspDispatch dispatch(execution->plan().nodes.size());
    RenderNodes nodes{model.get(), &execution->plan()};
    check(dispatch.runPlan(*execution, 64, nullptr, RenderNodes::process, &nodes,
                           DspWorkerPool::Clock::now() + 1s), "Serial DAG failed");
    const std::vector<DspFrame> expected(execution->result().begin(), execution->result().end());
    for (unsigned workers : {1u, 2u, 4u, 8u})
    {
        DspWorkerPool pool(workers);
        for (unsigned n = 0; n < 20; ++n)
        {
            check(dispatch.runPlan(*execution, 64, &pool, RenderNodes::process, &nodes,
                                   DspWorkerPool::Clock::now() + 100ms), "Parallel DAG failed");
            check(std::equal(expected.begin(), expected.end(), execution->result().begin()),
                  "DAG output differs with worker dispatch");
        }
        std::uint64_t total = 0;
        for (unsigned i = 0; i < workers; ++i)
            total += pool.stats(i).tasks;
        check(total > 0 && pool.size() == workers && pool.peakParallelism() <= workers,
              "Worker pool dispatch statistics");
    }
    check(shared->calls == 81 * 2 * 64 && !shared->overlapping, "One owner per mutable plugin");
}

void overload()
{
    auto model = fixture(16, true);
    auto processor = std::make_shared<TestProcessor>();
    processor->gain = 1;
    std::atomic<bool> release{};
    processor->gate = &release;
    for (unsigned i = 0; i < 16; ++i)
    {
        // Distinct instances would be able to run together. Aliases receive
        // causal edges; suspend one shared call across the coordinator timeout.
        addEffect(model->tracks[i], 100 + i, processor);
    }
    auto execution = makeDspExecution(*model);
    RenderNodes nodes{model.get(), &execution->plan()};
    DspDispatch dispatch(execution->plan().nodes.size());
    DspWorkerPool pool(2);
    struct Release { std::atomic<bool>& flag; ~Release() { flag.store(true, std::memory_order_release); } } guard{release};
    const auto start = DspWorkerPool::Clock::now();
    const auto finished = dispatch.runPlan(*execution, 1, &pool, RenderNodes::process, &nodes, start + 15ms);
    check(!finished && pool.deadlineMisses() == 1, "Late native call must fail the block");
    check(DspWorkerPool::Clock::now() - start < 100ms, "Coordinator waited for the native call");
    check(!pool.idle() && !execution->quiescent() && processor->calls == 1 &&
          !execution->beginBlock(1) && execution->result().empty(), "Late call holds its lease exclusively");
    check(!dispatch.runPlan(*execution, 1, &pool, RenderNodes::process, &nodes,
                            DspWorkerPool::Clock::now() + 100ms), "Second dispatch cannot reuse occupied state");
    release.store(true, std::memory_order_release);
    const auto bound = DspWorkerPool::Clock::now() + 1s;
    while (!pool.idle() && DspWorkerPool::Clock::now() < bound)
        std::this_thread::sleep_for(1ms);
    check(pool.idle() && execution->quiescent() && execution->result().empty(),
          "Late output was discarded and its storage is reusable");
    check(dispatch.runPlan(*execution, 1, nullptr, RenderNodes::process, &nodes, bound) &&
          processor->calls == 17 && !processor->overlapping, "Safe serial fallback after the call returns");
    const auto slow = +[](void*, unsigned) noexcept { std::this_thread::sleep_for(25ms); };
    check(pool.run(1, slow, nullptr, DspWorkerPool::Clock::now() + 200ms,
                   DspWorkerPool::WaitPolicy::offline).complete, "Detached offline wait permits a slow call");
}

struct AudioMeasurement
{
    std::vector<double> callbackUs;
    std::uint64_t hash = 14695981039346656037ull;
    AudioEngine::DspTestStats stats;
    double seconds{};
    bool playing{};
    double tick{};
    double peak{};
    std::vector<std::array<std::uint64_t, 4>> workers;
};

AudioMeasurement render(unsigned tracks, unsigned workers, unsigned blocks, bool loop = false, int frames = 480,
                        std::unique_ptr<RenderGraph> input = {},
                        AudioEngine::DspTestSources sources = AudioEngine::DspTestSources::residentAudio)
{
    auto engine = std::make_unique<AudioEngine>();
    check(engine->configureDspTestWorkers(workers, sources), "Configure detached QA worker pool");
    check(engine->prepare(48000), "Prepare audio engine");
    check(engine->installOfflineGraph(input ? std::move(input) : fixture(tracks, true, loop)), "Install private audio graph");
    if (!loop)
        engine->setOfflineEnd(9600);
    engine->setPlaying(true);
    std::array<float, 2048> left{}, right{};
    AudioMeasurement result;
    result.callbackUs.reserve(blocks);
    const auto start = DspWorkerPool::Clock::now();
    for (unsigned i = 0; i < blocks; ++i)
    {
        const auto begin = DspWorkerPool::Clock::now();
        engine->render(left.data(), right.data(), frames);
        result.callbackUs.push_back(std::chrono::duration<double, std::micro>(DspWorkerPool::Clock::now() - begin).count());
        for (int n = 0; n < frames; ++n)
        {
            check(std::isfinite(left[n]) && std::isfinite(right[n]), "Finite PCM");
            result.hash = (result.hash ^ std::bit_cast<std::uint32_t>(left[n])) * 1099511628211ull;
            result.hash = (result.hash ^ std::bit_cast<std::uint32_t>(right[n])) * 1099511628211ull;
            result.peak = std::max(result.peak, std::abs(static_cast<double>(left[n])));
        }
    }
    result.seconds = std::chrono::duration<double>(DspWorkerPool::Clock::now() - start).count();
    result.stats = engine->dspTestStats();
    result.playing = engine->isPlaying();
    result.tick = engine->telemetry().positionTicks;
    for (unsigned i = 0; i < workers; ++i)
        result.workers.push_back(engine->dspTestWorkerStats(i));
    engine->setPlaying(false);
    engine->render(left.data(), right.data(), frames);
    check(!engine->telemetry().playing, "Manual stop");
    engine->shutdown();
    return result;
}

void audio()
{
    const auto serial = render(8, 0, 506);
    const auto parallel = render(8, 2, 506);
    check(serial.hash == parallel.hash && parallel.stats.quanta && !parallel.stats.misses,
          "Resident audio through nested buses is sample-identical");
    check(parallel.playing && parallel.tick > 9600, "Offline end keeps the explicit tail render running");
    const auto serialLoop = render(8, 0, 506, true);
    const auto parallelLoop = render(8, 2, 506, true);
    check(serialLoop.hash == parallelLoop.hash && parallelLoop.playing && parallelLoop.tick < 9600 &&
          parallelLoop.stats.quanta && !parallelLoop.stats.misses, "Loop dispatches sources and wraps at OUT");
}

void submixInserts()
{
    auto measure = [](unsigned workers, bool childInserts, bool automate, int frames)
    {
        auto graph = fixture(4, true, true);
        graph->songRegion.out = 96;
        graph->hasPlugins = true;
        for (std::size_t i = 0; i < 4; ++i)
            graph->tracks[i].output = 4 + i % 2;
        graph->tracks[4].output = model::maxTracks;
        graph->tracks[1].base.mute = true;
        std::array<std::shared_ptr<TestProcessor>, 4> processors;
        for (std::size_t i = 0; i < processors.size(); ++i)
        {
            auto& effect = processors[i];
            effect = std::make_shared<TestProcessor>();
            effect->gain = .51f + .11f * static_cast<float>(i);
            effect->syncToLoop = true;
            addEffect(graph->tracks[4 + i % 2], 100 + i, effect);
        }
        if (childInserts)
            addEffect(graph->tracks[1], 200, std::make_shared<TestProcessor>());
        if (automate)
        {
            auto& curve = graph->tracks[2].automation[0];
            curve.enabled = true;
            curve.points.push_back({240, 0, .35});
        }
        graph->dsp = makeDspExecution(*graph);
        check(graph->dsp->plan().residentSubmixes.size() == (automate ? 1u : 2u),
              "Only buses with fixed resident feeders are eligible");
        const auto result = render(4, workers, 24, true, frames, std::move(graph), AudioEngine::DspTestSources::vst3Effects);
        check(result.peak > 0 && result.playing && !result.stats.misses, "Submix signal played through the loop");
        for (const auto& effect : processors)
        {
            const auto calls = effect->calls.load();
            if (calls != 25u * static_cast<unsigned>(frames) || effect->overlapping || effect->invalidLoopContext)
                std::cerr << "Submix frames=" << frames << " workers=" << workers << " feeder inserts=" << childInserts
                          << " automation=" << automate << " calls=" << calls << " overlapping=" << effect->overlapping.load()
                          << " invalid loop context=" << effect->invalidLoopContext.load() << '\n';
            check(calls == 25u * static_cast<unsigned>(frames) && !effect->overlapping && !effect->invalidLoopContext,
                  "Each bus insert ran exactly once per sample with correct loop context");
        }
        return result;
    };
    for (const auto frames : {479, 1279})
        for (const auto childInserts : {false, true})
        {
            const auto serial = measure(0, childInserts, false, frames);
            const auto parallel = measure(2, childInserts, false, frames);
            check(serial.hash == parallel.hash && parallel.stats.quanta &&
                  parallel.workers[0][0] && parallel.workers[1][0], "Independent bus worker output matches serial PCM");
        }
    check(measure(0, false, true, 479).hash == measure(2, false, true, 479).hash,
          "A feeder with automation remains on the coordinator");
}

void instrumentsTest(bool soundFont, const std::filesystem::path& dir)
{
    const auto sources = soundFont ? AudioEngine::DspTestSources::soundFont : AudioEngine::DspTestSources::sampler;
    std::shared_ptr<instruments::SoundFontBank> bank;
    if (soundFont)
    {
        std::filesystem::create_directories(dir);
        const auto path = dir / "worker.sf2";
        sfFixtures::write(path, sfFixtures::font(false, {}));
        bank = instruments::loadSoundFont(path).bank;
        check(bool(bank), "Load private deterministic SoundFont fixture");
    }
    const auto build = [&](bool loop)
    {
        auto graph = fixture(4, true, loop);
        if (loop)
            graph->songRegion = {11, 361, true};
        const auto wave = graph->audio.front().audio;
        graph->audio.clear();
        for (unsigned i = 0; i < 4; ++i)
        {
            auto& track = graph->tracks[i];
            track.midiInput = true;
            track.baseInstrument.kind = soundFont ? model::InstrumentKind::soundFont : model::InstrumentKind::sampler;
            if (soundFont)
            {
                auto synth = std::make_shared<instruments::SoundFontSynth>(bank, 0, static_cast<int>(i));
                check(synth->valid(), "Instantiate SoundFont");
                track.instrument = std::move(synth);
            }
            else
            {
                model::SamplerSettings settings;
                settings.path = fixtures::utf8(std::filesystem::absolute(dir / "resident-qa.wav"));
                settings.frames = wave->frames;
                settings.sampleRate = wave->sampleRate;
                settings.channels = wave->channels;
                settings.loopEnd = wave->frames;
                track.instrument = std::make_shared<SamplerSynth>(wave, settings);
            }
            model::Tick tick = 13 + i * 7;
            const auto pitch = static_cast<std::uint8_t>(60 + i);
            const auto end = tick + (loop && i % 2 == 0 ? 105 : 721);
            graph->notes.push_back({100 + i, tick, end, static_cast<std::uint16_t>(i), pitch, 100, 1});
            graph->events.push_back({tick, i, true});
            graph->events.push_back({end, i, false});
        }
        std::sort(graph->events.begin(), graph->events.end(), [](const auto& a, const auto& b) { return a.tick < b.tick; });
        return graph;
    };
    for (const bool loop : {false, true})
    {
        const auto serial = render(4, 0, 60, loop, 479, build(loop), sources);
        const auto parallel = render(4, 2, 60, loop, 479, build(loop), sources);
        check(serial.peak > .00001 && parallel.stats.quanta && !parallel.stats.misses &&
              parallel.hash == serial.hash, "Internal instruments agree across note events and loop wraps");
    }
}

std::unique_ptr<RenderGraph> pluginFixture(bool synth,
    const std::array<std::shared_ptr<TestProcessor>, 4>& processors)
{
    auto graph = fixture(4, !synth);
    graph->hasPlugins = true;
    for (unsigned i = 0; i < processors.size(); ++i)
    {
        auto& track = graph->tracks[i];
        auto& p = processors[i];
        p->synth = synth;
        p->gain = .75f;
        if (synth)
        {
            track.midiInput = true;
            track.pluginInstrument.id = 200 + i;
            track.pluginInstrument.instrument = true;
            track.pluginInstrument.processor = p;
        }
        else
        {
            addEffect(track, 200 + i, p);
            auto second = std::make_shared<TestProcessor>();
            second->gain = .5f;
            addEffect(track, 300 + i, second);
        }
    }
    return graph;
}

void vst3Graph(bool synth)
{
    const auto sources = synth ? AudioEngine::DspTestSources::vst3Instruments : AudioEngine::DspTestSources::vst3Effects;
    const auto build = [&]
    {
        std::array<std::shared_ptr<TestProcessor>, 4> processors;
        for (auto& proc : processors)
            proc = std::make_shared<TestProcessor>();
        return pluginFixture(synth, processors);
    };
    const auto serial = render(4, 0, 40, false, 480, build(), sources);
    const auto parallel = render(4, 2, 40, false, 480, build(), sources);
    check(serial.peak > .00001 && parallel.stats.quanta && !parallel.stats.misses &&
          parallel.hash == serial.hash, "VST3 processing contract and ordered inserts agree");
}

void loopAudio()
{
    constexpr int frames = 127;
    constexpr unsigned blocks = 18;
    constexpr double tempo = 137;
    for (const auto length : {1, 7, 29})
    {
        auto measure = [&](unsigned workers)
        {
            std::array<std::shared_ptr<TestProcessor>,4> processors;
            for (auto& processor : processors)
            {
                processor = std::make_shared<TestProcessor>();
                processor->syncToLoop = true;
            }
            auto graph = pluginFixture(false, processors);
            graph->tempo = tempo;
            graph->songRegion = {17, 17 + length, true};
            auto master = std::make_shared<TestProcessor>();
            master->gain = .75f;
            graph->masterPlugins.emplace_back().processor = master;
            graph->tracks[0].automation[0].points = {{501, 17, .3}, {502, 17 + length, .8}};
            const auto output = render(4, workers, blocks, true, frames, std::move(graph),
                                       AudioEngine::DspTestSources::vst3Effects);
            for (const auto& processor : processors)
                check(!processor->overlapping && !processor->invalidLoopContext,
                      "Exclusive effect access and current loop context");
            const auto expected = 17 + std::fmod(frames * blocks * tempo * 960 / (60 * 48000), length);
            check(output.playing && std::abs(output.tick - expected) < 1e-7,
                  "Fractional sample overshoot is preserved across repeated wraps");
            return output;
        };
        const auto serial = measure(0);
        for (const auto workers : {2u, 4u, 6u, 8u})
        {
            const auto parallel = measure(workers);
            check(serial.hash == parallel.hash && serial.peak > 0 && parallel.stats.quanta &&
                  !parallel.stats.misses && std::ranges::any_of(parallel.workers, [](const auto& worker) { return worker[0] > 0; }),
                  "Short loop PCM agrees with SERIAL and actually starts worker tasks");
        }
    }
}

void loopMidi()
{
    for (const auto workers : {0u, 2u})
    {
        auto graph = fixture(4, true, true);
        graph->songRegion = {4, 11, true};
        auto instrument = std::make_shared<TestProcessor>();
        instrument->synth = true;
        instrument->gain = .75f;
        graph->tracks[0].pluginInstrument.id = 200;
        graph->tracks[0].pluginInstrument.instrument = true;
        graph->tracks[0].pluginInstrument.processor = instrument;
        graph->notes = {{101, 4, 6, 0, 60, 100, 1}, {102, 7, 14, 0, 64, 100, 1}};
        graph->events = {{4, 0, true}, {6, 0, false}, {7, 1, true}, {14, 1, false}};
        AudioEngine audio;
        check(audio.configureDspTestWorkers(workers) && audio.prepare(48000) &&
              audio.installOfflineGraph(std::move(graph)), "Install short private MIDI loop");
        audio.setPlaying(true);
        std::array<float,127> left{},right{};
        for (int n=0;n<3;++n)
            audio.render(left.data(),right.data(),127);
        audio.setPlaying(false);
        audio.render(nullptr,nullptr,0);
        using Expected = std::tuple<std::uint64_t, model::ObjectId, bool>;
        const std::array<Expected,10> expected{{
            {0,101,true}, {50,101,false}, {75,102,true}, {175,102,false},
            {175,101,true}, {225,101,false}, {250,102,true}, {350,102,false},
            {350,101,true}, {381,101,false}}};
        std::array<MidiRecord,20> events;
        check(audio.drainMidi(events)==expected.size(), "No missing or duplicate notes around loop and Stop");
        for (std::size_t n=0;n<expected.size();++n)
            check(Expected(events[n].sampleFrame,events[n].noteId,events[n].on)==expected[n],
                  "MIDI Note On and Off occur at exact device frame through callback split");
        check(!audio.telemetry().activeVoices && !instrument->overlapping &&
              (!workers || (audio.dspTestStats().quanta && !audio.dspTestStats().misses)),
              "Central Stop releases held notes after the parallel loop");
    }
}

void lateEngine()
{
    auto audio = std::make_unique<AudioEngine>();
    std::array<std::shared_ptr<TestProcessor>, 4> processors;
    std::atomic<bool> release{};
    for (auto& proc : processors)
    {
        proc = std::make_shared<TestProcessor>();
        proc->gate = &release;
    }
    struct Release { std::atomic<bool>& flag; ~Release() { flag.store(true, std::memory_order_release); } } guard{release};
    check(audio->configureDspTestWorkers(2, AudioEngine::DspTestSources::vst3Instruments) &&
          audio->prepare(48000) && audio->installOfflineGraph(pluginFixture(true, processors)), "Start native-call fixture");
    // Installation runs a zero-frame boundary. Start while both slots are ready.
    audio->setPlaying(true);
    std::array<float, 480> left{}, right{};
    const auto start = DspWorkerPool::Clock::now();
    audio->render(left.data(), right.data(), 480);
    check(DspWorkerPool::Clock::now() - start < 500ms && audio->dspTestStats().misses == 1 &&
          audio->lastStopReason() == TransportStopReason::engineFault, "Bounded offline response and active stop request");
    const auto claimed = std::count_if(processors.begin(), processors.end(),
        [](const auto& proc) { return proc->inUse.load(std::memory_order_acquire); });
    check(claimed > 0 && claimed <= 2, "Unclaimed tasks are cancelled on overload");
    audio->render(left.data(), right.data(), 480);
    check(audio->dspTestStats().blockedFrames == 960 &&
          std::all_of(left.begin(), left.end(), [](auto n) { return n == 0; }) &&
          std::all_of(right.begin(), right.end(), [](auto n) { return n == 0; }), "Old worker output never enters another block");
    release.store(true, std::memory_order_release);
    audio->render(left.data(), right.data(), 480);
    check(audio->dspTestStats().blockedFrames == 1440 &&
          !audio->prepare(48000) && !audio->seekOffline(0), "Native instance stays quarantined for detached shutdown");
    audio->shutdown();
    for (const auto& proc : processors)
        check(proc->calls <= 1 && !proc->inUse && !proc->overlapping, "Shutdown joins workers and never replays a late call");
}

void project(const std::filesystem::path& dir)
{
    std::filesystem::create_directories(dir);
    const auto source = dir / "private-audio.wav";
    std::vector<float> sample(48000, .03125f);
    fixtures::wave(source, 48000, 2, sample);
    model::ProjectState project;
    project.songRegion = {0, 192, false};
    for (unsigned i = 0; i < 4; ++i)
    {
        model::Track track;
        track.id = project.nextId++;
        track.name = "DSP audio " + std::to_string(i + 1);
        track.kind = model::TrackKind::audio;
        track.audioClips.push_back({project.nextId++, "Source", {1, 1, 0}, 960, 48000, 2, sample.size() / 2,
                                    fixtures::utf8(source)});
        project.tracks.push_back(std::move(track));
    }
    const auto filename = dir / "private.opendaw";
    check(control::writeProjectFile(filename, project, project.nextId).ok(), "Save test project");
    auto reopened = std::make_shared<model::ProjectState>();
    check(control::readProjectFile(filename, *reopened).ok() && reopened->songRegion == project.songRegion,
          "Reopen saved test project");

    auto audio = std::make_unique<AudioEngine>();
    check(audio->configureDspTestWorkers(2) && audio->prepare(48000), "Start private render engine");
    check(audio->submitProject(reopened, 10) && audio->waitForGraph(10, 4s), "Prepare copied project graph");
    audio->render(nullptr, nullptr, 0);
    audio->setAutoStopAtOut(true);
    audio->setPlaying(true);
    std::array<float, 480> left{}, right{};
    for (unsigned i = 0; i < 12; ++i)
        audio->render(left.data(), right.data(), 480);
    check(audio->dspTestStats().quanta && !audio->dspTestStats().misses &&
          audio->telemetry().positionTicks == 192 && !audio->telemetry().playing &&
          audio->lastStopReason() == TransportStopReason::outMarker,
          "Parallel live engine stops exactly at OUT");
    auto replacement = std::make_shared<model::ProjectState>(*reopened);
    replacement->tracks[0].mixer.mute = true;
    PreparedAsset newProject;
    newProject.newPluginSession = true;
    check(audio->submitProject(replacement, 11, newProject) && audio->waitForGraph(11, 4s), "Prepare project replacement");
    audio->render(nullptr, nullptr, 0);
    check(audio->telemetry().activeRevision == 11 && audio->seek(0), "Adopt replacement at boundary");
    audio->setPlaying(true);
    audio->render(left.data(), right.data(), 480);
    check(audio->telemetry().playing, "Restart after project change");
    audio->shutdown();

    AudioExportOptions options;
    options.region = true;
    options.encoding = WaveEncoding::float32;
    options.path = dir / "private-serial.wav";
    std::filesystem::remove(options.path);
    const auto serial = exportAudio(*reopened, options, nullptr);
    const auto expected = sfFixtures::read(options.path);
    options.path = dir / "private-workers.wav";
    std::filesystem::remove(options.path);
    const auto parallel = exportAudioDspTest(*reopened, options, nullptr, 2, AudioEngine::DspTestSources::residentAudio);
    check(serial.ok && parallel.ok && serial.frames == 4800 && serial.frames == parallel.frames &&
          serial.peak > .01 && expected == sfFixtures::read(options.path), "Byte-identical WAV export from reopened project");
}

void verifyConfiguration()
{
    const auto cpu=queryCpuTopology();
    const auto limit=dspWorkerLimit(cpu,false);
    check(limit >= 2, "DSP qualification fixture needs two worker CPUs");
    AudioEngine audio;
    check(audio.prepare(48000, 480), "Prepare the callback geometry");
    auto project=std::make_shared<model::ProjectState>();
    project->songRegion={0,63,true};
    check(audio.submitProject(project,15) && audio.waitForGraph(15,4s), "Install first project");
    audio.render(nullptr,nullptr,0);
    check(audio.dspStatus().appliedMode==DspMode::serial && !audio.dspStatus().effectiveWorkers,
        "An existing installation starts serially");
    DspConfiguration config;
    config.realtime.manualWorkers=1000;
    audio.configureDsp(config);
    check(audio.dspConfiguration().realtime.manualWorkers==limit, "Validate manual count against affinity");
    audio.render(nullptr,nullptr,0);
    for (const auto mode:{DspMode::automatic,DspMode::manual,DspMode::serial,DspMode::manual,
                         DspMode::automatic,DspMode::serial})
    {
        config.realtime={mode,2};
        audio.configureDsp(config);
        audio.render(nullptr,nullptr,0);
        const auto status=audio.dspStatus();
        check(status.change==DspChangeState::applied && status.appliedMode==mode &&
            status.effectiveWorkers==(mode==DspMode::manual?2u:0u), "Stopped mode change applied at boundary");
    }
    audio.setPlaying(true);
    std::array<float,480> left{},right{};
    audio.render(left.data(),right.data(),480);
    config.realtime={DspMode::manual,1};
    audio.configureDsp(config);
    audio.render(left.data(),right.data(),480);
    check(audio.dspStatus().change==DspChangeState::awaitingStop &&
        audio.dspStatus().appliedMode==DspMode::serial, "Deferred live change is visible");
    audio.setPlaying(false);
    audio.render(left.data(),right.data(),480);
    audio.render(left.data(),right.data(),480);
    check(audio.dspStatus().effectiveWorkers==1 && !audio.telemetry().playing, "Apply after central transport stop");
    audio.setPlaying(true);
    audio.render(left.data(),right.data(),480);
    const auto positionBefore=audio.telemetry().positionTicks;
    config.realtime.manualWorkers=2;
    audio.configureDsp(config,true);
    audio.render(left.data(),right.data(),480);
    check(audio.dspStatus().effectiveWorkers==2 && audio.telemetry().playing &&
          positionBefore+19.2>=63.0 &&
          std::abs(audio.telemetry().positionTicks-std::fmod(positionBefore+19.2,63.0))<1e-7,
          "Live worker count across the loop boundary without transport reset");
    check(audio.seek(0), "Seek for OUT fixture");
    auto replacement=std::make_shared<model::ProjectState>(*project);
    replacement->songRegion={0,192,false};
    audio.setPlaying(false);
    check(audio.submitProject(replacement,16) && audio.waitForGraph(16,4s), "Prepare replacement project");
    audio.render(nullptr,nullptr,0);
    check(audio.telemetry().activeRevision==16 && audio.dspStatus().effectiveWorkers==2, "Project switch preserves manual pool");
    audio.setAutoStopAtOut(true);
    audio.setPlaying(true);
    for (int n=0;n<12;++n)
        audio.render(left.data(),right.data(),480);
    check(audio.lastStopReason()==TransportStopReason::outMarker && audio.telemetry().positionTicks==192,
        "Configured engine still reaches OUT");
    const DspWorkload small{30,4}, large{120,4,0,0,6,0};
    check(selectDspWorkers({DspMode::automatic}, {}, cpu, small, 48000,480,false)==0 &&
          selectDspWorkers({DspMode::automatic}, {}, cpu, large, 48000,32,false)==0,
        "Automatic selection considers graph and callback time budget");
    const DspWorkload residentAudio{200,64}, internal{70,0,0,14}, native{120,0,0,0,10};
    check(selectDspWorkers({DspMode::automatic}, {}, cpu, residentAudio, 48000,64,true)==0 &&
          selectDspWorkers({DspMode::automatic}, {}, cpu, internal, 48000,64,true)<=4 &&
          selectDspWorkers({DspMode::automatic}, {}, cpu, native, 48000,64,true)>=2,
        "Offline AUTO reserves wide pools for independent native DSP");
    audio.shutdown();
}

void mixedDsp()
{
    struct MixedResult { std::vector<std::array<float,2>> pcm; unsigned parallel{}, effectCalls{}, instrumentCalls{}; };
    auto renderMix=[](DspMode mode,DspCategories categories)
    {
        std::array<std::shared_ptr<TestProcessor>,4> processors;
        for (auto& proc:processors)
            proc=std::make_shared<TestProcessor>();
        auto graph=pluginFixture(false,processors);
        auto instrument=std::make_shared<TestProcessor>();
        instrument->synth=true;instrument->gain=.6f;
        auto& midi=graph->tracks.emplace_back();
        midi.id=40;midi.midiInput=true;
        midi.pluginInstrument.id=400;midi.pluginInstrument.instrument=true;midi.pluginInstrument.processor=instrument;
        midi.output=model::maxTracks;
        graph->mixerOrder.push_back(graph->tracks.size()-1);
        AudioEngine audio;
        check(audio.prepare(48000) && audio.installOfflineGraph(std::move(graph)) &&
              audio.configureOfflineDsp({mode,2},categories,64), "Prepare configured offline engine");
        audio.setPlaying(true);
        MixedResult result;
        for (unsigned block=0;block<15;++block)
        {
            std::array<float,64> l{},r{};
            audio.render(l.data(),r.data(),64);
            for (std::size_t n=0;n<l.size();++n)
                result.pcm.push_back({l[n],r[n]});
        }
        check(!audio.dspTestStats().misses, "Configured export engine met all deadlines");
        result.parallel=static_cast<unsigned>(audio.dspTestStats().quanta);
        result.effectCalls=processors[0]->calls;
        result.instrumentCalls=instrument->calls;
        return result;
    };
    const auto serial=renderMix(DspMode::serial,{});
    DspCategories flags;
    flags.audioTracks=false;
    const auto mixed=renderMix(DspMode::manual,flags);
    const auto automatic=renderMix(DspMode::automatic,{});
    check(mixed.parallel && automatic.parallel && serial.pcm==mixed.pcm && serial.pcm==automatic.pcm &&
          serial.effectCalls==mixed.effectCalls && serial.instrumentCalls==mixed.instrumentCalls,
          "Serial audio, parallel inserts and instrument execute once and mix identically");
}

void deferredDsp()
{
    AudioEngine audio;
    std::array<std::shared_ptr<TestProcessor>,4> processors;
    std::atomic<bool> release{};
    for (auto& proc:processors)
    {
        proc=std::make_shared<TestProcessor>();
        proc->gate=&release;
    }
    struct Release { std::atomic<bool>& flag; ~Release() { flag.store(true,std::memory_order_release); } } guard{release};
    DspConfiguration config;
    config.realtime={DspMode::manual,2};
    check(audio.prepare(48000,480) && audio.installOfflineGraph(pluginFixture(true,processors)), "Install late plugin");
    audio.configureDsp(config,true);
    audio.setPlaying(true);
    std::array<float,480> left{},right{};
    audio.render(left.data(),right.data(),480);
    check(audio.dspTestStats().misses==1 && audio.lastStopReason()==TransportStopReason::engineFault,
        "Stateful deadline violation requests central stop");
    config.realtime.mode=DspMode::serial;
    audio.configureDsp(config,true);
    audio.render(left.data(),right.data(),480);
    check(audio.dspStatus().change==DspChangeState::awaitingWorker &&
          audio.dspStatus().effectiveWorkers==2 && !audio.prepare(44100,128),
        "Serial mode and device restart wait for the late lease");
    auto inFlight=std::count_if(processors.begin(),processors.end(),[](const auto& proc){return proc->inUse.load();});
    check(inFlight>0 && inFlight<=2, "Only the original tasks own the plugin instances");
    release.store(true,std::memory_order_release);
    const auto until=std::chrono::steady_clock::now()+2s;
    while (audio.dspStatus().change!=DspChangeState::applied && std::chrono::steady_clock::now()<until)
    {
        audio.render(left.data(),right.data(),480);
        std::this_thread::yield();
    }
    check(audio.dspStatus().appliedMode==DspMode::serial && audio.prepare(44100,128),
        "Apply serial only after worker and plan are both quiescent");
    check(std::none_of(processors.begin(),processors.end(),[](const auto& proc){return proc->overlapping.load();}),
        "A late plugin instance never ran twice concurrently");
    audio.shutdown();
}

void liveDeadlineRecovery()
{
    struct Factory final : PluginFactory
    {
        std::array<std::shared_ptr<TestProcessor>,4> processors;
        std::atomic<unsigned> created{};
        std::shared_ptr<PluginProcessor> create(const model::PluginSlot& slot,double,
            std::string&,std::stop_token) override
        {
            ++created;
            return processors[(slot.channel-1)/2];
        }
    };
    auto factory=std::make_shared<Factory>();
    auto project=std::make_shared<model::ProjectState>();
    std::atomic<bool> release{true};
    AudioEngine audio;
    struct Release {std::atomic<bool>& flag;~Release(){flag.store(true,std::memory_order_release);}} guard{release};
    for (auto& proc:factory->processors)
    {
        proc=std::make_shared<TestProcessor>();
        proc->synth=true;proc->gain=.75f;proc->gate=&release;
        auto& track=project->tracks.emplace_back();
        track.id=project->nextId++;track.name="DSP deadline fixture";
        auto& slot=project->plugins.emplace_back();
        slot.id=project->nextId++;slot.channel=track.id;slot.instrument=true;slot.inputs=0;
        slot.description={"vst3:dsp-fixture","DSP deadline fixture","OpenDAW QA","fixture.vst3","Instrument",1,true,0,2};
    }
    check(model::validProject(*project), "Valid native deadline project");
    audio.setPluginFactory(factory);
    DspConfiguration config;
    config.realtime={DspMode::manual,2};
    audio.configureDsp(config);
    check(audio.prepare(48000,480) && audio.submitProject(project,1) && audio.waitForGraph(1,4s),
        "Prepare configured live native graph");
    audio.render(nullptr,nullptr,0);
    audio.setPlaying(true);
    std::array<float,480> left{},right{};
    release.store(false,std::memory_order_release);
    audio.render(left.data(),right.data(),480);
    check(audio.isPlaying() && audio.dspTestStats().misses==1 && audio.telemetry().positionTicks>0,
        "An isolated late quantum discards the callback while advancing transport");
    release.store(true,std::memory_order_release);
    const auto until=std::chrono::steady_clock::now()+2s;
    while (std::any_of(factory->processors.begin(),factory->processors.end(),
        [](const auto& proc){return proc->inUse.load(std::memory_order_acquire);}) && std::chrono::steady_clock::now()<until)
        std::this_thread::yield();
    std::this_thread::sleep_for(2ms);
    audio.render(left.data(),right.data(),480);
    check(audio.isPlaying() && audio.dspStatus().effectiveWorkers==2 && audio.dspTestStats().quanta,
        "Next callback can keep the pool once all late leases and the batch have returned");
    config.realtime.mode=DspMode::serial;
    audio.configureDsp(config,true);
    audio.render(left.data(),right.data(),480);
    check(audio.isPlaying() && audio.dspStatus().appliedMode==DspMode::serial, "Live switch to serial");
    config.realtime.mode=DspMode::manual;
    audio.configureDsp(config,true);
    audio.render(left.data(),right.data(),480);
    check(audio.isPlaying() && audio.dspStatus().effectiveWorkers==2 && factory->created==factory->processors.size(),
        "Worker mode changes preserve the four original plugin instances");
    release.store(false,std::memory_order_release);
    audio.render(left.data(),right.data(),480);
    check(audio.isPlaying(), "The new pool may also recover once at a safe boundary");
    audio.render(left.data(),right.data(),480);
    check(!audio.isPlaying() && audio.dspStatus().change==DspChangeState::awaitingWorker &&
          audio.lastStopReason()==TransportStopReason::engineFault, "Held plugin escalates to central stop");
    audio.renderOutputs(nullptr,-1,480);
    check(std::none_of(factory->processors.begin(),factory->processors.end(),
          [](const auto& proc){return proc->overlapping.load();}),"An invalid device callback cannot reset a running plugin");
    // A poll ceiling may stop waiting before wall time expires. Hold the call
    // long enough to verify the independent late-completion measurement.
    std::this_thread::sleep_for(12ms);
    release.store(true,std::memory_order_release);
    const auto drainUntil=std::chrono::steady_clock::now()+2s;
    do
    {
        audio.render(nullptr,nullptr,0);
        if(audio.dspStatus().change==DspChangeState::suspended)break;
        std::this_thread::yield();
    }while(std::chrono::steady_clock::now()<drainUntil);
    check(!audio.isPlaying() && !audio.dspStatus().effectiveWorkers &&
          audio.dspStatus().change==DspChangeState::suspended, "Drained pool remains explicitly suspended until Play");
    const auto telemetry=audio.dspMonitorSnapshot();
    check(telemetry.lastWaitFailure!=DspWaitFailure::none &&
          std::any_of(telemetry.worker.begin(),telemetry.worker.end(),[](const auto& worker){
              return worker.lateTask.identity.slot && worker.lateTask.startedUs &&
                  worker.lateTask.finishedUs>=worker.lateTask.deadlineUs;
          }), "Deadline retains a VST3 slot and its worker timing");
    audio.setPlaying(true);
    audio.render(left.data(),right.data(),480);
    check(audio.isPlaying() && audio.dspStatus().effectiveWorkers==2 &&
          audio.dspMonitorSnapshot().poolId==telemetry.poolId && factory->created==factory->processors.size(),
          "Explicit Play re-arms the drained pool without recreating plugin instances");
    audio.shutdown();
    for (const auto& proc:factory->processors)
        check(!proc->overlapping, "Recovery never overlaps a native plugin call");
}

void slotCapacity(const std::filesystem::path& dir)
{
    std::filesystem::create_directories(dir);
    struct Factory final : PluginFactory
    {
        std::shared_ptr<PluginProcessor> create(const model::PluginSlot&,double,std::string&,std::stop_token) override
        { return std::make_shared<TestProcessor>(); }
    };
    model::ProjectState project;
    constexpr std::array<unsigned,6> levels{64,128,256,384,512,1024};
    const model::PluginDescription description{"vst3:capacity","Capacity FX","OpenDAW QA","capacity.vst3","Fx",1,false,2,2,"1.0.0"};
    for (unsigned level : levels)
    {
        while (project.plugins.size()<level)
        {
            if (project.tracks.empty() || project.tracks.back().effects.size()>=16)
            {
                auto& track=project.tracks.emplace_back();
                track.id=project.nextId++;
                track.name="Capacity FX track";
            }
            check(control::applyPluginTransaction(project,control::PluginTransaction{{control::LoadPlugin{
                project.tracks.back().id,0,false,description,"F1234567890123456789012345678901"}}}).ok(),"Add VST3 slot");
        }
        const auto path=dir/("capacity-"+std::to_string(level)+".opendaw");
        check(control::writeProjectFile(path,project,project.nextId).ok(),"Save scaled VST3 project");
        auto reopened=std::make_shared<model::ProjectState>();
        check(control::readProjectFile(path,*reopened).ok() && reopened->plugins==project.plugins,
            "Scaled project preserves slot identities and version metadata");
        AudioEngine audio;
        audio.setPluginFactory(std::make_shared<Factory>());
        check(audio.prepare(48000,480) && audio.submitProject(reopened,level) && audio.waitForGraph(level,10s),
            "Prepare scaled VST3 render graph");
        audio.render(nullptr,nullptr,0);
        const auto details=audio.buildStatus()->dspDetails;
        check(static_cast<bool>(details),"Prepare scaled graph details");
        const auto& nodes=details->plan.nodes;
        const auto effects=std::count_if(nodes.begin(),nodes.end(),[](const auto& node){
            return node.kind==DspNodeKind::insert && node.slot && !node.coordinatorOnly;
        });
        check(effects==level,"The render plan retains every prepared VST3 insert");
        audio.shutdown();
        std::cout << "capacity=" << level << " graph=pass\\n";
    }
    check(control::applyPluginTransaction(project,control::PluginTransaction{{control::LoadPlugin{
        project.tracks.back().id,0,false,description,{}}}}).error==control::Error::limitExceeded,"Project-wide slot cap remains explicit");
}

void offlineModesAndCancel(const std::filesystem::path& dir)
{
    project(dir);
    model::ProjectState restored;
    check(control::readProjectFile(dir/"private.opendaw",restored).ok(), "Reopen export test input");
    AudioExportOptions options;
    options.region=true;
    options.encoding=WaveEncoding::float32;
    const auto serial=sfFixtures::read(dir/"private-serial.wav");
    for (const auto mode:{DspMode::automatic,DspMode::manual})
    {
        options.offlineDsp={mode,2};
        options.path=dir/(mode==DspMode::manual?"manual.wav":"auto.wav");
        std::filesystem::remove(options.path);
        const auto exportResult=exportAudio(restored,options,nullptr);
        check(exportResult.ok && sfFixtures::read(options.path)==serial, "The normal export uses separate DSP options");
    }
    options.path=dir/"cancelled.wav";
    std::filesystem::remove(options.path);
    std::stop_source stop;
    const auto cancelled=exportAudio(restored,options,nullptr,stop.get_token(),
        [&](auto done,auto total){if (done && done<total) stop.request_stop();});
    check(cancelled.cancelled && !cancelled.ok && !std::filesystem::exists(options.path),
        "Cancellation never publishes a partial audio file");
}

void benchmark(unsigned tracks, unsigned workers, unsigned blocks, int frames)
{
    auto result = render(tracks, workers, blocks, false, frames);
    std::sort(result.callbackUs.begin(), result.callbackUs.end());
    const auto percentile = [&](double p)
    {
        return result.callbackUs[static_cast<std::size_t>(std::ceil(result.callbackUs.size() * p)) - 1];
    };
    const auto overBudget = std::count_if(result.callbackUs.begin(), result.callbackUs.end(),
                                         [&](double t) { return t > frames / .048; });
    std::cout << "{\"tracks\":" << tracks << ",\"workers\":" << workers << ",\"blocks\":" << blocks
              << ",\"frames\":" << frames << ",\"p50_us\":" << percentile(.50) << ",\"p95_us\":" << percentile(.95)
              << ",\"p99_us\":" << percentile(.99) << ",\"max_us\":" << result.callbackUs.back()
              << ",\"callbacks_over_budget\":" << overBudget << ",\"quanta\":" << result.stats.quanta
              << ",\"deadline_misses\":" << result.stats.misses << ",\"dropped_source_frames\":" << result.stats.droppedFrames
              << ",\"blocked_frames\":" << result.stats.blockedFrames << ",\"peak_parallelism\":" << result.stats.peakParallelism
              << ",\"dispatch_ns\":" << result.stats.dispatchNanoseconds
              << ",\"offline_wall_seconds\":" << result.seconds << ",\"pcm_checksum\":\"" << result.hash << "\",\"worker_stats\":[";
    for (std::size_t i = 0; i < result.workers.size(); ++i)
    {
        const auto& worker = result.workers[i];
        if (i)
            std::cout << ',';
        std::cout << "{\"tasks\":" << worker[0] << ",\"busy_ns\":" << worker[1]
                  << ",\"queued_ns\":" << worker[2] << ",\"realtime_priority\":" << worker[3] << '}';
    }
    std::cout << "]}\n";
}
}

int main(int argc, char** argv)
{
    try
    {
        const std::string_view mode = argc > 1 ? argv[1] : "";
        if (mode == "topology") topology();
        else if (mode == "graph") graph();
        else if (mode == "overload") overload();
        else if (mode == "audio") audio();
        else if (mode == "submix_inserts") submixInserts();
        else if (mode == "loop_audio") loopAudio();
        else if (mode == "loop_midi") loopMidi();
        else if (mode == "sampler" && argc == 3) instrumentsTest(false, argv[2]);
        else if (mode == "soundfont" && argc == 3) instrumentsTest(true, argv[2]);
        else if (mode == "project" && argc == 3) project(argv[2]);
        else if (mode == "instrument") vst3Graph(true);
        else if (mode == "effects") vst3Graph(false);
        else if (mode == "late_engine") lateEngine();
        else if (mode == "configuration") verifyConfiguration();
        else if (mode == "mixed") mixedDsp();
        else if (mode == "deferred") deferredDsp();
        else if (mode == "live_recovery") liveDeadlineRecovery();
        else if (mode == "slot_capacity" && argc == 3) slotCapacity(argv[2]);
        else if (mode == "offline_modes" && argc == 3) offlineModesAndCancel(argv[2]);
        else if (mode == "benchmark" && argc == 6)
        {
            const auto tracks = std::stoul(argv[2]), workers = std::stoul(argv[3]), blocks = std::stoul(argv[4]);
            const auto frames = std::stoi(argv[5]);
            check(tracks && tracks <= model::maxTracks - 2 && workers <= DspWorkerPool::maxWorkers &&
                  blocks && frames > 0 && frames <= 480, "Invalid QA dimensions");
            benchmark(static_cast<unsigned>(tracks), static_cast<unsigned>(workers), static_cast<unsigned>(blocks), frames);
        }
        else throw std::runtime_error("Select topology, graph, overload, audio or benchmark");
        check(!realtimeAllocations && !realtimeFrees, "Audio callback or worker used the C++ heap");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

