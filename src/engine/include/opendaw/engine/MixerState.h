#pragma once
#include <opendaw/model/ProjectState.h>
#include <cmath>
namespace opendaw::engine
{
enum class MeterTap {postFader}; // Pre-fader can be added at the raw track accumulator.
struct StereoMeter
{
    std::array<float,2> peak{},rms{},hold{};
    std::array<bool,2> clipping{};
    MeterTap tap{MeterTap::postFader};
    // Finite floor for external serialization; zero is displayed as -inf in UI.
    static float dbFS(float amplitude) noexcept{return amplitude>1e-6f?20*std::log10(amplitude):-120.0f;}
    std::array<float,2> peakDbFS() const noexcept{return {dbFS(peak[0]),dbFS(peak[1])};}
    std::array<float,2> rmsDbFS() const noexcept{return {dbFS(rms[0]),dbFS(rms[1])};}
};
struct MixerChannelState
{
    model::ObjectId id{};std::uint64_t revision{},sampleFrame{};double tick{},volume{1},pan{};bool mute{};
    model::AutomationMode mode{model::AutomationMode::read};StereoMeter meter;
};
enum class WritePhase {begin,update,end,cancel,clearClip};
struct AutomationGesture
{
    std::uint64_t token{},revision{};model::ObjectId channel{};model::AutomationTarget target{};double value{};WritePhase phase{};
};
struct AutomationWriteRecord : AutomationGesture {double tick{};std::uint64_t sampleFrame{};};
}
