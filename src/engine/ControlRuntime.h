#pragma once
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/SpscRing.h>
namespace opendaw::engine
{
struct AudioEngine::ControlRuntime
{
    SpscRing<ControlPreview,256> queue;
    std::array<ControlPreview,maxControlPreviews> values{};
    struct MixerValue {double volume{},pan{};bool mute{},solo{};unsigned flags{};};
    std::array<MixerValue,model::maxTracks+1> mixer{};
    std::array<bool,model::maxTracks> soloMuted{};
    bool soloPreview{};
    std::uint64_t revision{};
};
}
