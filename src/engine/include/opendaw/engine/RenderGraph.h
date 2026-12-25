#pragma once
#include <opendaw/engine/DspScheduler.h>
#include <opendaw/model/ProjectState.h>
#include <opendaw/engine/WaveFile.h>
#include <opendaw/engine/GraphReadiness.h>
#include <functional>
#include <opendaw/engine/SampleStreaming.h>
#include <opendaw/engine/PluginProcessor.h>
#include <opendaw/instruments/SoundFont.h>
#include <array>
#include <memory>
#include <stop_token>
#include <unordered_map>

namespace opendaw::engine
{
inline constexpr std::size_t maxVoices=128,maxEventsPerBlock=8192,maxMidiBytesPerBlock=256*1024,maxControllerLanes=8192;
struct RenderNote
{
    model::ObjectId id{};
    model::Tick start{},end{};
    std::uint16_t track{};
    std::uint8_t pitch{},velocity{},channel{};
    std::uint32_t onOrder{},offOrder{};
    std::uint8_t releaseVelocity{};bool zeroVelocityOff{};
    model::Tick chaseEnd{},gateEnd{};
};
struct ScheduledEvent {model::Tick tick{};std::uint32_t noteIndex{};bool on{},control{};std::uint32_t order{};int priority{};};
struct RenderTrack {float left{},right{};model::ObjectId id{};std::shared_ptr<instruments::InternalInstrument> instrument;model::InstrumentState baseInstrument;model::MixerState base;std::array<model::AutomationCurve,3> automation;model::AutomationMode mode{model::AutomationMode::read};bool soloMuted{};RenderPlugin pluginInstrument;std::vector<RenderPlugin> plugins;int pluginLatency{},mixerLatency{},midiTranspose{};bool midiInput{};model::ObjectId clusterOwner{};StereoDelay compensation;std::uint64_t midiFingerprint{1469598103934665603ull};bool submix{},clusterGain{},clusterProxy{},clusterLive{},clusterExternal{},workerReturn{};std::vector<std::size_t> soloPeers;std::size_t output{model::maxTracks};};
struct RenderMidiEvent
{
    model::ObjectId id{};model::Tick tick{};model::MidiEventKind kind{};
    std::uint16_t track{};std::uint8_t channel{},number{};std::uint16_t value{};std::uint32_t order{},offset{},length{};int presetBank{-1};
};
struct TempoSegment {double tick{},seconds{},ticksPerSecond{};bool operator==(const TempoSegment&) const = default;};
struct ControllerLane {std::vector<std::uint32_t> indices;};
struct AudioRegion
{
    model::ObjectId id{};
    model::Tick start{},end{};
    std::uint16_t track{};
    std::shared_ptr<const WaveData> audio;
    std::uint64_t offsetFrames{},lengthFrames{};
    float gain{1};
    std::uint64_t loopStartFrames{},loopEndFrames{}; // Precomputed on graph worker.
};
struct AudioClipInfo
{
    model::ObjectId clipId{};
    std::string error,format;
    bool streaming{};
    std::weak_ptr<SampleStream> streamResource;
    // Binary peak pyramid: leaf bins at [512,1024); root at 1. Fixed memory.
    std::array<std::array<float,2>,1024> peaks{};
};
struct SamplerZoneInfo {model::ObjectId zoneId{};std::string error;std::array<std::array<float,2>,512> peaks{};std::string format;std::uint64_t sourceBytes{},pcmBytes{};bool streaming{};std::weak_ptr<SampleStream> streamResource;};
struct SamplerInfo {model::ObjectId trackId{};std::string error;std::array<std::array<float,2>,512> peaks{};std::vector<SamplerZoneInfo> zones;std::size_t decodedBytes{};};
struct RenderGraph;
struct SessionSource
{
    model::ObjectId patternId{},trackId{};model::Tick length{};std::uint64_t fingerprint{};
    std::unique_ptr<RenderGraph> data;
};
struct SessionCell {model::ObjectId id{},sceneId{},trackId{};std::uint32_t source{};std::uint16_t track{};};
struct RenderGraph
{
    std::unique_ptr<DspExecution> dsp;
    std::uint64_t revision{};
    model::SongRegion songRegion;
    bool hasOutMarker{};
    model::KeyboardPerformance keyboard;
    model::ArrangerSettings arranger;
    std::uint64_t arrangerFingerprint{},arrangerRoutingFingerprint{};
    std::uint64_t keyboardContinuity{}; // Worker-certified unchanged timeline/instruments across routing edits.
    double tempo{120},masterVolume{1},masterPan{};
    model::AutomationMode masterMode{model::AutomationMode::read};
    std::array<model::AutomationCurve,2> automation;
    std::vector<RenderTrack> tracks;
    std::vector<std::size_t> mixerOrder; // Prepared children before parent; no graph traversal/allocation in callback.
    std::vector<RenderNote> notes; // Sorted by start, then ID.
    std::vector<std::uint32_t> notesById; // Binary lookup when retaining voices across edits.
    std::vector<ScheduledEvent> events; // Off before On at equal ticks.
    std::vector<model::Tick> maxEnds; // Interval tree for bounded note chasing.
    std::size_t treeLeaves{1};
    std::vector<AudioRegion> audio;
    std::vector<AudioClipInfo> audioClips;
    std::vector<TempoSegment> tempoSegments;
    std::vector<RenderMidiEvent> midi;
    std::vector<std::uint8_t> midiBytes;
    std::vector<ControllerLane> controllerLanes;
    std::vector<std::pair<model::ObjectId,std::uint8_t>> channels;
    std::size_t unsupportedBySynth{};
    std::vector<instruments::FontCatalog> fonts;
    std::vector<SamplerInfo> samplers;
    std::vector<std::string> warnings;
    GraphReadiness readiness;
    std::vector<model::ObjectId> sceneIds;
    std::vector<SessionSource> sessionSources;
    std::vector<SessionCell> sessionCells;
    std::vector<model::ProjectState::MeterPoint> meters;
    model::TimeSignature baseMeter;
    std::vector<RenderPlugin> masterPlugins;
    bool hasPlugins{};
    std::vector<model::ObjectId> clusterLiveTracks;StereoDelay clusterCompensation;
    int pluginLatency{};
};
struct AssetCache
{
    std::shared_ptr<StreamingCache> streaming;
    struct Entry {std::filesystem::file_time_type modified;std::uintmax_t size{};std::shared_ptr<const WaveData> audio;};
    std::unordered_map<std::string,Entry> entries;
    struct FontEntry {std::filesystem::file_time_type modified;std::uintmax_t size{};std::shared_ptr<instruments::SoundFontBank> bank;std::string error;instruments::FontError code{instruments::FontError::none};};
    std::unordered_map<std::string,FontEntry> fonts;
    struct RuntimeEntry {model::InstrumentState state;const instruments::SoundFontBank* source{};std::weak_ptr<instruments::SoundFontSynth> runtime;};
    std::unordered_map<model::ObjectId,RuntimeEntry> runtimes;
    struct SamplerRuntime {model::SamplerSettings state;std::vector<const WaveData*> sources;std::weak_ptr<instruments::InternalInstrument> runtime;};
    std::unordered_map<model::ObjectId,SamplerRuntime> samplers;
};
struct PreparedAsset {std::string path;std::shared_ptr<const WaveData> audio;bool reloadFonts{};model::ObjectId resetSamplerTrack{};bool resetProjectAssets{};bool newPluginSession{};std::vector<model::ObjectId> retryPlugins;};
struct GraphResult {std::unique_ptr<RenderGraph> graph;std::string error;std::string category{"graphBuild"};};
GraphResult buildRenderGraph(const model::ProjectState&,std::uint64_t,AssetCache&,std::stop_token={},PreparedAsset={});
std::array<float,2> panGains(double volume,double pan) noexcept;
double graphTickSeconds(const RenderGraph&,double tick) noexcept;
double graphSecondsTick(const RenderGraph&,double seconds) noexcept;
void applyPluginTempoAndMeter(const RenderGraph&,PluginContext&) noexcept;
PluginContext compensatedPluginContext(const RenderGraph&,PluginContext,int inputLatency) noexcept;
bool synthHandles(model::MidiEventKind,int number) noexcept;
struct PreparedPlugin
{
    std::shared_ptr<PluginProcessor> processor;
    std::string error;
    bool pending{};
};
using PluginLookup=std::function<PreparedPlugin(model::ObjectId)>;
void compilePlugins(RenderGraph&,const model::ProjectState&,PluginFactory*,double,std::stop_token,
    model::ObjectId requiredPlugin=0,const std::string& classId={},const PluginLookup& lookup={});
}
