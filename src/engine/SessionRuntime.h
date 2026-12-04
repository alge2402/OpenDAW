#pragma once
#include <opendaw/engine/AudioEngine.h>
namespace opendaw::engine
{
struct AudioEngine::SessionRuntime
{
    struct Cursor
    {
        model::ObjectId trackId{},slot{},pendingSlot{};std::uint32_t source{};std::uint16_t track{};
        std::uint64_t fingerprint{},cycle{},epoch{},pendingJob{},pendingRevision{};double origin{},pendingTick{};std::size_t next{};
        bool pending{},stop{};
    };
    struct Published {std::atomic<model::ObjectId> track{},slot{},pending{};std::atomic<bool> stop{};std::atomic<double> tick{};};
    SpscRing<LaunchRequest,32> requests;std::atomic<std::uint64_t> sequence{},lastId{},lastRevision{},lastFrame{},dropped{},publishedGeneration{};
    std::atomic<LaunchPhase> phase{LaunchPhase::idle};std::atomic<double> lastTick{};std::atomic<PlaybackMode> mode{PlaybackMode::arranger};
    std::array<Cursor,64> cursors{};std::array<Published,model::maxTracks> published{};
    LaunchRequest held{};bool hasHeld{},modePending{};LaunchRequest modeRequest{};double modeTick{};
    std::array<ChannelState,model::maxTracks*16> scratch{};
};
}
