#pragma once
#include <opendaw/model/ProjectState.h>
#include <array>
#include <filesystem>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <vector>
namespace opendaw::instruments
{
// Editing data is independent of DAW projects and of immutable source files.
inline constexpr std::size_t maxSf2EditorSamples=8192,maxSf2EditorInstruments=2048,maxSf2EditorPresets=2048,maxSf2EditorZones=32768;
inline constexpr std::uint64_t maxSf2EditorPcmBytes=128ull*1024*1024,maxSf2OutputBytes=256ull*1024*1024;
struct Sf2Pcm
{
    std::uint32_t sampleRate{},channels{};
    std::uint64_t frames{};
    std::vector<std::int16_t> interleaved;
};
struct Sf2Sample
{
    model::ObjectId id{};std::string name,sourcePath;
    std::shared_ptr<const Sf2Pcm> pcm;
    std::array<std::array<float,2>,512> peaks{};
};
struct Sf2Generator {int kind{},amount{};bool operator==(const Sf2Generator&) const=default;};
struct Sf2Envelope
{
    int delay{-12000},attack{-7973},hold{-12000},decay{-7973},sustain{},release{-6773};
    bool operator==(const Sf2Envelope&) const=default;
};
struct Sf2Zone
{
    model::ObjectId id{},sampleId{};std::string name;bool enabled{true};
    int keyLow{},keyHigh{127},velocityLow{1},velocityHigh{127},rootKey{60},coarseTune{},fineTune{},attenuation{},pan{};
    std::uint64_t start{},end{},loopStart{},loopEnd{};int loopMode{}; // Source frame offsets; end is exclusive. Modes 0/1/3.
    Sf2Envelope envelope;
    std::vector<Sf2Generator> generators;
    bool operator==(const Sf2Zone&) const=default;
};
struct Sf2Instrument {model::ObjectId id{};std::string name;std::vector<Sf2Zone> zones;};
struct Sf2Preset {model::ObjectId id{};std::string name;int bank{},program{};std::vector<model::ObjectId> instruments;bool operator==(const Sf2Preset&) const=default;};
struct Sf2Archive;
struct Sf2Project
{
    std::string name{"OpenDAW SoundFont"},author,description;
    std::vector<Sf2Sample> samples;
    std::vector<Sf2Instrument> instruments;
    std::vector<Sf2Preset> presets;
    model::ObjectId nextId{1};
    std::shared_ptr<const Sf2Archive> archive; // Preserves foreign generators, modulators and metadata.
};
enum class Sf2Error {none,metadata,missingSample,keyRange,loop,limit,bankCollision,invalidRiff,unsupported,io,cancelled};
struct Sf2Status
{
    Sf2Error error{Sf2Error::none};std::string detail;model::ObjectId id{};
    bool ok() const noexcept{return error==Sf2Error::none;}
};
struct Sf2Encoded {Sf2Status status;std::vector<std::uint8_t> bytes;};
Sf2Status validateSf2Project(const Sf2Project&,bool forExport=false);
Sf2Encoded encodeSf2(const Sf2Project&,std::stop_token={}); // Worker only; no file writes.
struct Sf2InspectedSample
{
    std::string name;std::uint32_t start{},end{},loopStart{},loopEnd{},sampleRate{};int rootKey{},correction{},link{},type{};
};
struct Sf2InspectedZone {std::size_t instrument{},sample{};std::vector<Sf2Generator> generators;bool global{};};
struct Sf2InspectedPresetZone {int instrument{-1};std::vector<Sf2Generator> generators;};
struct Sf2InspectedPreset {std::string name;int bank{},program{};std::vector<std::size_t> instruments;std::vector<Sf2InspectedPresetZone> zones;};
struct Sf2Inspection
{
    Sf2Status status;std::string name,author,description;
    std::vector<Sf2InspectedPreset> presets;
    std::vector<std::string> instruments;
    std::vector<Sf2InspectedSample> samples;
    std::vector<Sf2InspectedZone> zones;
    std::vector<int> unsupportedGenerators;
    bool hasModulators{},readOnly{true};
    std::uint64_t fileBytes{},samplePoints{};
};
// Reads only metadata, even for large existing banks. Never reconstructs/rewrites an imported SF2.
Sf2Inspection inspectSf2(const std::filesystem::path&,std::stop_token={});
}
