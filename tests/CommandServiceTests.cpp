#include <opendaw/control/CommandService.h>

#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}
}

int main()
{
    using namespace opendaw::control;
    try
    {
        opendaw::engine::AudioEngine engine;
        CommandService service(engine);
        require(!service.snapshot().playing, "New session must be stopped");
        require(service.snapshot().project.tempoBpm == 120.0, "Default tempo");
        require(service.execute(Play {}).ok() && engine.isPlaying(), "Play must reach engine");
        require(service.execute(Play {}).ok() && engine.isPlaying(), "Play must be idempotent");
        require(service.execute(Stop {}).ok() && !engine.isPlaying(), "Stop must reach engine");
        require(service.execute(Stop {}).ok() && !engine.isPlaying(), "Stop must be idempotent");
        require(service.execute(SetTempo { 137.5 }).ok(), "Fractional tempo accepted");

        for (const auto bpm : { 19.9, 400.1, -1.0, std::numeric_limits<double>::infinity(),
                                -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN() })
        {
            require(service.execute(SetTempo { bpm }).error == Error::invalidTempo, "Invalid tempo rejected");
            require(service.snapshot().project.tempoBpm == 137.5, "Rejected tempo must not mutate model");
        }
        for (const auto bpm : { 20.0, 400.0 })
            require(service.execute(SetTempo { bpm }).ok(), "Tempo boundaries included");

        auto detached = service.snapshot();
        detached.project.name = "External mutation";
        require(service.snapshot().project.name == "Untitled", "Snapshots must be detached");

        std::array<Command, CommandService::maxBatchSize + 1> oversized;
        std::array<Result, CommandService::maxBatchSize + 1> results;
        auto batch = service.executeBatch(oversized, results);
        require(batch.result.error == Error::batchTooLarge && batch.processed == 0, "Oversized batch rejected");
        require(!engine.isPlaying(), "Rejected envelope must not execute commands");

        const std::array<Command, 4> ordered { Play {}, SetTempo { 0.0 }, SetTempo { 99.0 }, Stop {} };
        batch = service.executeBatch(ordered, std::span<Result>(results).first(3));
        require(batch.result.error == Error::resultBufferTooSmall && batch.processed == 0,
                "Short result buffer rejected");
        require(!engine.isPlaying() && service.snapshot().project.tempoBpm == 400.0,
                "Short result buffer must cause no side effects");
        batch = service.executeBatch(ordered, results);
        require(batch.result.ok() && batch.processed == 4, "Ordered batch accepted");
        require(results[0].ok() && results[1].error == Error::invalidTempo && results[2].ok() && results[3].ok(),
                "Per-command errors returned; batch continues");
        require(!engine.isPlaying() && service.snapshot().project.tempoBpm == 99.0, "Batch order retained");

        batch = service.executeBatch(std::span<const Command>(oversized).first(CommandService::maxBatchSize), results);
        require(batch.result.ok() && batch.processed == 64 && engine.isPlaying(), "Maximum batch accepted");
        batch = service.executeBatch({}, {});
        require(batch.result.ok() && batch.processed == 0, "Empty batch is a no-op");
        std::cout << "All command API checks passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
