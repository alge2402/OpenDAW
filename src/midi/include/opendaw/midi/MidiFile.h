#pragma once
#include <opendaw/model/ProjectState.h>
#include <filesystem>
namespace opendaw::midi
{
inline constexpr std::size_t maxSmfBytes=16*1024*1024;
enum class FileError {none,io,invalid,unsupported,limit,quantization};
struct FileReport
{
    struct ProgramHint {std::string track;int channel{},bankMsb{},bankLsb{},program{-1};};
    FileError error{};std::string message;
    std::uint32_t format{},ppq{};
    std::size_t roundedPositions{},opaqueEvents{},unmatchedNotes{},mapConflicts{};
    std::vector<std::string> warnings;
    std::vector<ProgramHint> programs; // Bounded display hints, never instrument assignments.
    bool ok() const noexcept{return error==FileError::none;}
};
struct ImportResult {FileReport report;model::ProjectState project;};
// Lossless file-track layout remains available for existing low-level clients.
// Song layout removes conductor-only lanes and splits type 0 by MIDI channel.
enum class TrackLayout {fileTracks,song};
ImportResult readSmf(const std::filesystem::path&,TrackLayout=TrackLayout::fileTracks);
std::string songInformation(const model::ProjectState&);
std::string channelProgramName(const model::MidiClip&,int channel);
// Exports effective track + instrument transpose once into wire pitches.
// Input project stays immutable; imported SMFs have zero host transpose.
FileReport writeSmf(const std::filesystem::path&,const model::ProjectState&,unsigned format=1,unsigned ppq=960);
}
