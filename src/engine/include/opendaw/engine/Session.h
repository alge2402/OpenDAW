#pragma once
#include <opendaw/model/ProjectState.h>
#include <cstdint>
namespace opendaw::engine
{
enum class PlaybackMode {arranger,session};
enum class LaunchAction {scene,clip,stopClip,arranger,stopAll};
enum class LaunchPhase {idle,queued,applied,rejected};
struct LaunchRequest {std::uint64_t id{},revision{};LaunchAction action{};model::ObjectId target{};model::LaunchQuantization quantization{model::LaunchQuantization::bar};};
struct LaunchState {std::uint64_t id{},revision{},sampleFrame{};LaunchPhase phase{};double tick{};};
struct LiveTrackState {model::ObjectId trackId{},activeSlot{},queuedSlot{};bool queuedStop{};double queuedTick{};};
struct SessionStatus {PlaybackMode mode{};LaunchState last;std::uint64_t dropped{};};
}
