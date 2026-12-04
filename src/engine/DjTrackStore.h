#pragma once
#include <opendaw/engine/DjEngine.h>
#include <optional>
namespace opendaw::engine
{
struct DjStoredTrack
{
    double bpm{},firstBeat{};bool manualBpm{},manualGrid{},quantize{true};
    std::array<DjHotCue,8> cues;DjLoop loop;
    std::shared_ptr<const DjTempoAnalysis> analysis;
    std::shared_ptr<const DjPeaks> peaks;
};
std::optional<DjStoredTrack> readDjTrack(const std::filesystem::path& directory,const DjTrack&);
bool writeDjTrack(const std::filesystem::path& directory,const DjTrack&,const DjStoredTrack&);
struct DjTempoSummary {double bpm{},confidence{};bool manual{},uncertain{true};};
std::optional<DjTempoSummary> readDjTempoSummary(const std::filesystem::path& directory,const DjTrack&);
}
