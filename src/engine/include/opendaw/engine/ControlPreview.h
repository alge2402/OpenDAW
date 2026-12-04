#pragma once
#include <opendaw/model/ProjectState.h>
namespace opendaw::engine
{
enum class ControlKind {trackVolume,trackPan,masterVolume,masterPan,trackMute,trackSolo,pluginParameter,pluginBypass};
inline constexpr std::size_t maxControlPreviews=64;
struct ControlPreview
{
    std::uint64_t revision{};model::ObjectId object{};ControlKind kind{};
    double value{};int parameterIndex{-1};std::uint8_t slot{};bool active{true};
};
}
