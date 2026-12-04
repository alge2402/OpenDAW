#pragma once
#include <opendaw/engine/AudioEngine.h>
namespace opendaw::engine
{
struct AudioEngine::MixerRuntime
{
    struct State
    {
        model::ObjectId id{};double volume{1},pan{},muteGain{1},soloGain{1};bool mute{},initialized{};
        std::array<float,2> peak{},rms{},hold{};std::array<double,2> energy{};
        std::array<std::uint32_t,2> holdFrames{};std::array<bool,2> clip{};std::uint32_t frames{};
    };
    struct Published
    {
        std::atomic<model::ObjectId> id{};std::atomic<std::uint64_t> revision{},frame{};
        std::atomic<double> tick{},volume{1},pan{};std::atomic<bool> mute{};
        std::atomic<model::AutomationMode> mode{model::AutomationMode::read};
        std::array<std::atomic<float>,2> peak{},rms{},hold{};std::array<std::atomic<bool>,2> clip{};
    };
    std::array<State,model::maxTracks+1> states{},scratch{};
    std::array<Published,model::maxTracks+1> published;
    std::array<double,model::maxTracks> left{},right{};
    double orphanLeft{},orphanRight{},smoothing{1},muteStep{1},decay{1};std::uint32_t rmsFrames{4410},holdLength{44100};
    std::atomic<std::uint64_t> generation{},dropped{};std::atomic<std::size_t> count{};
    SpscRing<AutomationGesture,128> gestures;SpscRing<AutomationWriteRecord,1024> records;
    AutomationGesture write{};bool active{},holding{};
    std::uint64_t writeStartFrame{};
    std::atomic<std::uint64_t> cancelThrough{};
};
}
