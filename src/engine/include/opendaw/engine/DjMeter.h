#pragma once
#include <array>
#include <cstdint>
namespace opendaw::engine
{
// Deck PFL: after gain, EQ and effects, before channel/cross/master faders.
// Sample peak; exponential RMS with 300 ms power averaging; 1.5 s peak hold.
struct DjMeterStatus
{
    std::array<float,2> peak{},rms{},hold{};
    std::array<bool,2> clipped{};
    std::uint64_t sampleFrames{};
};
}
