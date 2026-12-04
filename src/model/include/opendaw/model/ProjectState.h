#pragma once

#include <string>
#include <cstdint>
#include <optional>
#include <vector>
#include <array>
#include <type_traits>
#include <opendaw/model/SongMetadata.h>
#include <opendaw/model/ProjectIdentity.h>
#include <opendaw/model/Arranger.h>

namespace opendaw::model
{
using ObjectId = std::uint64_t;
using Tick = std::int64_t;
inline constexpr Tick ticksPerQuarter = 960;
inline constexpr Tick maxTimelineTicks = 3'840'000'000;
inline constexpr std::size_t maxTracks = 256;
inline constexpr std::size_t maxClips = 4096;
inline constexpr std::size_t maxNameBytes = 128;
inline constexpr std::size_t maxMasterEffects = 32, maxAutomationPointsPerCurve = 1024;
inline constexpr std::size_t maxNotesPerClip = 4096, maxSongNotes = 65536;
inline constexpr std::size_t maxAudioClips = 256, maxSourcePathBytes = 4096;
inline constexpr std::size_t maxMidiEventsPerClip=8192,maxSongMidiEvents=65536,maxMidiBatch=4096;
inline constexpr std::size_t maxMidiPayload=65536,maxClipMidiBytes=1024*1024,maxSongMidiBytes=4*1024*1024,maxMidiBatchBytes=256*1024,maxMapPoints=1024;

enum class MixerParameter { volume, pan, mute, solo };
enum class MasterParameter { volume, pan };
enum class AutomationTarget {volume,pan,mute};
enum class AutomationMode {off,read,write}; // Touch/Latch require future explicit modes.
inline constexpr std::size_t maxSongAutomationPoints=16384;
struct MixerState
{
    double volume { 1.0 }; // Linear gain, 0..2; unity = 1.
    double pan {};
    bool mute {}, solo {};
    bool operator==(const MixerState&) const = default;
};
struct EffectSlot
{
    ObjectId id {};
    std::string name, identifier;
    bool bypassed {};
    bool operator==(const EffectSlot&) const = default;
};
enum class AutomationCurveType {linear,easeIn,easeOut,sCurve,exponential,logarithmic};
inline constexpr unsigned automationCurveTypeCount=6;
double automationShape(AutomationCurveType,double normalizedTime,double amount=1) noexcept;
bool validAutomationShape(AutomationCurveType,double amount) noexcept;
const char* automationShapeName(AutomationCurveType) noexcept;
struct AutomationPoint
{
    ObjectId id {};
    Tick tick {};
    double value {};
    AutomationCurveType curveType{AutomationCurveType::linear}; // Outgoing segment; stable point ID owns its shape.
    double curveAmount{1}; // Reserved strength: this format supports the fixed standard value 1.
    bool operator==(const AutomationPoint&) const = default;
};
struct AutomationCurve
{
    bool enabled { true };
    std::vector<AutomationPoint> points; // Strictly increasing ticks; outgoing shape stored on each left point.
    bool visible{};
    bool operator==(const AutomationCurve&) const = default;
};
AutomationPoint automationPointForInsert(const std::vector<AutomationPoint>&,ObjectId,Tick,double);
inline constexpr std::size_t maxPluginSlots=64,maxPluginParameters=4096,maxStoredPluginParameters=256;
inline constexpr std::size_t maxPluginStateBytes=16*1024*1024,maxSongPluginStateBytes=32*1024*1024;
struct PluginDescription
{
    std::string key,name,vendor,path,category;
    std::int32_t uid{};
    bool instrument{};
    int inputs{},outputs{2};
    bool operator==(const PluginDescription&) const = default;
};
struct PluginParameter
{
    std::string id,name;
    double value{};
    AutomationCurve automation;
    bool operator==(const PluginParameter&) const = default;
};
struct PluginSlot
{
    ObjectId id{},channel{}; // 0 = master. FX IDs refer to existing EffectSlots.
    bool instrument{},enabled{true};
    PluginDescription description;
    int inputs{2},outputs{2};
    std::vector<std::uint8_t> state;
    std::uint32_t stateCrc{};
    std::vector<PluginParameter> parameters;
    int midiTranspose{}; // Instrument input only; never an octave display offset.
    std::string classId; // Optional full VST3 component FUID, independent of installation path.
    bool operator==(const PluginSlot&) const = default;
};
std::uint32_t pluginStateCrc(const std::vector<std::uint8_t>&) noexcept;
bool validPluginDescription(const PluginDescription&) noexcept;
// Singleton routing destination, never an element of the removable tracks collection.
struct MasterBus
{
    double volume { 1.0 }, pan {};
    bool arrangerVisible { true };
    std::vector<EffectSlot> effects; // Metadata only. No plugins instantiated.
    std::array<AutomationCurve,2> automation;
    AutomationMode automationMode{AutomationMode::read};
    bool operator==(const MasterBus&) const = default;
};

struct TimeSignature
{
    int numerator { 4 };
    int denominator { 4 };
    bool operator==(const TimeSignature&) const = default;
};

// Bars and beats are one-based; tick is zero-based within the denominator beat.
struct MusicalPosition
{
    std::int64_t bar { 1 };
    int beat { 1 };
    int tick {};
    bool operator==(const MusicalPosition&) const = default;
};

enum class TrackKind { audio, midi, submix, clusterHost };
enum class ClusterExecution { automatic, local, worker };
struct ClusterAssignment
{
    unsigned version{1};
    ClusterExecution mode{ClusterExecution::automatic};
    std::string nodeId, displayName; // Public identity only; never addresses, trust grants or keys.
    bool operator==(const ClusterAssignment&) const = default;
};
bool validClusterAssignment(const ClusterAssignment&) noexcept;
struct ClusterPointIdentity
{
    ObjectId localId{};std::string key;
    bool operator==(const ClusterPointIdentity&) const = default;
};
struct ClusterMasterLink
{
    unsigned version{1};
    std::string id,masterNode,workerNode;
    ObjectId masterTrack{};
    bool worker{};
    std::vector<ClusterPointIdentity> points; // Wire identity -> existing local AutomationPoint ID.
    // Append-only identity ledger, including removed objects. Local Undo must not rewind it.
    std::vector<ClusterPointIdentity> objects;
    std::uint64_t sequence{};
    bool operator==(const ClusterMasterLink&) const = default;
};
inline constexpr std::size_t maxClusterObjects=262144;
bool validClusterMasterLink(const ClusterMasterLink&);
struct NoteData
{
    int pitch {60};
    Tick startTick {}, lengthTicks {ticksPerQuarter};
    int velocity {100}, channel {1};
    bool operator==(const NoteData&) const = default;
};
struct MidiNote : NoteData
{
    ObjectId id {};
    std::uint32_t onOrder{},offOrder{};
    int releaseVelocity{};
    bool zeroVelocityOff{};
    bool operator==(const MidiNote&) const = default;
};
enum class MidiEventKind {cc,pitchBend,programChange,channelPressure,polyPressure,sysEx,meta,rawChannel};
struct MidiEventData
{
    MidiEventKind kind{MidiEventKind::cc};
    Tick tick{};
    int channel{1},number{},value{};
    std::uint32_t order{};
    std::vector<std::uint8_t> payload; // SMF F0/F7 body, opaque meta body, or raw channel data.
    bool operator==(const MidiEventData&) const = default;
};
struct MidiEvent : MidiEventData {ObjectId id{};bool operator==(const MidiEvent&) const = default;};
struct MidiEventSummary
{
    ObjectId id{};MidiEventKind kind{};Tick tick{};int channel{},number{},value{};std::uint32_t order{};std::size_t payloadBytes{};
};
struct MidiClip
{
    ObjectId id {};
    std::string name { "MIDI Clip" };
    MusicalPosition position;
    Tick lengthTicks { ticksPerQuarter * 4 };
    std::vector<MidiNote> notes;
    std::vector<MidiEvent> events;
    std::optional<Tick> endOfTrackTick;
    Tick sourceOffsetTicks{},contentLengthTicks{}; // Non-destructive visible window; notes/events stay source-local.
    bool operator==(const MidiClip&) const = default;
};
inline Tick midiContentTicks(const MidiClip& c) noexcept {return c.contentLengthTicks?c.contentLengthTicks:c.lengthTicks;}
MidiClip visibleMidiClip(const MidiClip&); // Owner/worker projection only; never called in the audio callback.
// A lane owns one ordinary MIDI sequence. Instances hold references, never MIDI copies.
inline constexpr std::size_t maxPatterns=256, maxPatternLanes=16, maxGroups=64, maxSoundSlots=16, maxPatternInstances=4096;
struct PatternLane
{
    ObjectId trackId{};
    MidiClip sequence; // Neutral position; ID is the target of existing note/controller commands.
    int stepPitch{60},stepChannel{1};
    bool operator==(const PatternLane&) const = default;
};
struct Pattern
{
    ObjectId id{};
    std::string name;
    Tick lengthTicks{3840}, stepTicks{240};
    ObjectId groupId{};
    std::vector<PatternLane> lanes;
    bool operator==(const Pattern&) const = default;
};
struct PatternInstance
{
    ObjectId id{},patternId{};
    MusicalPosition position;
    Tick lengthTicks{3840}; // Repeats source, final partial cycle is clipped.
    bool operator==(const PatternInstance&) const = default;
};
struct SoundSlot
{
    ObjectId id{},trackId{};
    std::string name;
    int pitch{60},channel{1};
    bool operator==(const SoundSlot&) const = default;
};
struct Group
{
    ObjectId id{};
    std::string name;
    std::vector<SoundSlot> slots;
    bool operator==(const Group&) const = default;
};
// Bounded collection queries return metadata without copying every note.
struct MidiClipSummary
{
    ObjectId id {};
    std::string name;
    MusicalPosition position;
    Tick lengthTicks {};
    std::size_t noteCount {};
    std::size_t eventCount{};
    Tick sourceOffsetTicks{},contentLengthTicks{};
};
struct AudioClip
{
    ObjectId id{};
    std::string name;
    MusicalPosition position;
    Tick lengthTicks{};
    std::uint32_t sourceSampleRate{},sourceChannels{};
    std::uint64_t sourceFrames{};
    std::string sourcePath; // Absolute UTF-8 path; PCM lives only in prepared render graphs.
    std::uint64_t sourceOffsetFrames{},sourceLengthFrames{}; // Zero length = complete remaining source (legacy).
    double gain{1.0};
    bool enabled{true};
    std::string mediaHash;std::uint64_t mediaBytes{}; // Optional immutable shared resource, public content digest.
    bool operator==(const AudioClip&) const = default;
};
inline std::uint64_t audioClipFrames(const AudioClip& c) noexcept
{return c.sourceOffsetFrames<c.sourceFrames ? (c.sourceLengthFrames?c.sourceLengthFrames:c.sourceFrames-c.sourceOffsetFrames):0;}
enum class InstrumentKind {sine,soundFont,sampler};
inline constexpr std::size_t maxSamplerTracks=16,maxSamplerVoices=64;
enum class SamplerMode {gate,oneShot};
inline constexpr std::size_t maxSamplerZones=128,maxSamplerRoundRobinGroups=32;
enum class SamplerOverlap {layer,roundRobin,exclusive};
struct SamplerZone
{
    ObjectId id{}; // Stable within this instrument; never a list index.
    std::string path;
    std::uint64_t frames{},loopStart{},loopEnd{},loadSerial{};
    std::uint32_t sampleRate{},channels{};
    int rootKey{60},semitones{},keyLow{},keyHigh{127},velocityLow{1},velocityHigh{127};
    double gain{1},pan{},fineTune{};
    SamplerMode mode{SamplerMode::gate};bool loop{},enabled{true};
    int roundRobinGroup{},variant{},priority{};
    bool operator==(const SamplerZone&) const = default;
};
struct SamplerSettings
{
    std::string path; // External UTF-8 WAV resource. No PCM in the model.
    std::uint64_t frames{},loopStart{},loopEnd{},loadSerial{};
    std::uint32_t sampleRate{},channels{};
    int rootKey{60},semitones{},voices{16};double gain{1};
    SamplerMode mode{SamplerMode::gate};bool loop{};
    std::vector<SamplerZone> zones;
    ObjectId nextZoneId{1};
    SamplerOverlap overlap{SamplerOverlap::layer};bool drumkit{};
    bool operator==(const SamplerSettings&) const = default;
};
inline constexpr std::uint64_t maxSamplerDecodedBytes=1ull<<40;
bool samplerNeedsPhaseCFormat(const SamplerSettings&) noexcept;
bool validSampler(const SamplerSettings&) noexcept;
bool validSamplerZone(const SamplerZone&) noexcept;
SamplerZone legacySamplerZone(const SamplerSettings&);
inline bool samplerHasMapping(const SamplerSettings& s) noexcept {return !s.zones.empty() || s.nextZoneId!=1 || s.drumkit || s.overlap!=SamplerOverlap::layer;}
struct InstrumentState
{
    // Backend selection is model metadata, never decoded samples or a processor.
    // Decoded resources belong to the prepared render graph.
    InstrumentKind kind{InstrumentKind::sine};ObjectId soundFontId{};int bank{},program{};
    SamplerSettings sampler;
    bool operator==(const InstrumentState&) const = default;
};
struct SoundFontReference
{
    ObjectId id{};std::string name,path;
    std::string hostId,contentHash; // C3.8: local resource identity, never sample bytes.
    bool operator==(const SoundFontReference&) const = default;
};
enum class LaunchQuantization {immediate,quarter,beat,bar};
inline constexpr std::size_t maxSoundFonts=16,maxScenes=64,maxSceneSlots=32,maxSessionSlots=1024,maxSoundFontTracks=16;
struct SceneSlot
{
    ObjectId id{},trackId{},patternId{};
    bool operator==(const SceneSlot&) const = default;
};
struct Scene
{
    ObjectId id{};std::string name;std::vector<SceneSlot> slots;
    bool operator==(const Scene&) const = default;
};
enum class ClusterPlaybackMode { disabled,live,render };
struct ClusterRender
{
    ObjectId id{};std::string path,hash,sourceDigest;std::uint64_t bytes{},frames{};
    unsigned sampleRate{},channels{};bool stale{};
    bool operator==(const ClusterRender&) const = default;
};
struct ClusterPlayback
{
    ClusterPlaybackMode mode{};std::optional<ClusterRender> rendered;
    bool operator==(const ClusterPlayback&) const = default;
};
struct Track
{
    ObjectId id {};
    TrackKind kind { TrackKind::midi };
    std::string name;
    std::vector<MidiClip> clips;
    MixerState mixer;
    std::vector<AudioClip> audioClips;
    std::vector<PatternInstance> instances;
    InstrumentState instrument;
    std::array<AutomationCurve,3> automation;
    AutomationMode automationMode{AutomationMode::read};
    std::vector<EffectSlot> effects; // Insert metadata only, no DSP implied.
    std::uint32_t colour{}; // 0 selects a stable ID-derived palette colour.
    int midiTranspose{}; // Non-destructive MIDI output transpose, in semitones.
    ObjectId submixId{}; // 0 = master; validated acyclic bus hierarchy, stable track ID.
    bool submixCollapsed{}; // Presentation only; never removes musical data.
    bool arrangerControlData{}; // Recorded input annotation; audio-muted and excluded from default SMF export.
    ClusterAssignment cluster;
    ObjectId clusterHostId{}; // Offline execution metadata only; never signal routing or lane nesting.
    ClusterMasterLink clusterMaster;
    ClusterPlayback clusterPlayback;
    bool operator==(const Track&) const = default;
};
struct ProjectSettings
{
    std::string name { "Untitled" };
    double tempoBpm { 120.0 };
    TimeSignature timeSignature;
    bool operator==(const ProjectSettings&) const = default;
};
struct MixerLayout
{
    bool visible{true},expanded{true};int height{360};
    bool operator==(const MixerLayout&) const = default;
};
// Control-thread data only; never passed to an audio callback.
struct SongMarker
{
    ObjectId id{};std::string name;Tick tick{};std::uint32_t colour{0xffd5ae60};
    bool operator==(const SongMarker&) const = default;
};
inline constexpr std::size_t maxSongMarkers=65536; // File/memory bound, not a small UI slot count.
bool validTimecodeRate(int) noexcept;
std::string timecodeFromSeconds(double,int fps);
// Immutable import provenance, separate from the editable/active musical maps.
inline constexpr std::size_t maxMidiImports=64,maxImportMetaEvents=4096,maxImportMetadataBytes=1024*1024;
struct MidiSourceMeta
{
    unsigned track{};Tick tick{};int type{};std::vector<std::uint8_t> payload;
    bool operator==(const MidiSourceMeta&) const = default;
};
struct MidiImportInfo
{
    std::string filename;unsigned format{},sourceTracks{},ppq{},channelMask{};
    Tick offset{};bool mapsImported{true};
    std::vector<ObjectId> tracks; // Historical references; deletion/rename does not rewrite provenance.
    std::vector<MidiSourceMeta> events; // Original source ticks/bytes, including absent-name distinction.
    bool operator==(const MidiImportInfo&) const = default;
};
struct SongRegion
{
    Tick in{},out{}; // out==0: not yet defined, suggested from content; never an invented duration.
    bool loop{};
    bool operator==(const SongRegion&) const = default;
};
bool validSongRegion(const SongRegion&) noexcept;
// Four independent instruments share the existing track/voice/memory budgets.
inline constexpr std::size_t maxKeyboardZones=4;
enum class VelocityCurve { linear, soft, hard, fixed };
struct KeyboardZone
{
    ObjectId id{},trackId{};
    std::string name{"Zone"};
    bool enabled{true};
    int low{0},high{127}; // Both endpoints inclusive; split S = [0,S-1], [S,127].
    int octave{},transpose{},velocityLow{1},velocityHigh{127};
    VelocityCurve curve{VelocityCurve::linear};
    int velocityGain{100},fixedVelocity{100};
    int inputChannel{},outputChannel{}; // 0 = any input / preserve source channel.
    double volume{1},pan{};
    bool operator==(const KeyboardZone&) const = default;
};
struct KeyboardPerformance
{
    bool enabled{};
    std::string name{"Live Performance"};
    std::vector<KeyboardZone> zones;
    bool operator==(const KeyboardPerformance&) const = default;
};
bool validKeyboardPerformance(const KeyboardPerformance&,const std::vector<Track>&) noexcept;
int keyboardVelocity(const KeyboardZone&,int velocity) noexcept;
struct ProjectState : ProjectSettings
{
    ProjectIdentity identity;
    std::string clusterSaveRevision;
    std::vector<ClusterCheckpoint> clusterCheckpoints; // Opaque per-node documents; never adopted as local paths.
    ObjectId nextId { 1 };
    std::vector<Track> tracks;
    MasterBus master;
    struct TempoPoint {Tick tick{};std::uint32_t microseconds{500000};bool operator==(const TempoPoint&) const = default;};
    struct MeterPoint {Tick tick{};TimeSignature meter;int clocks{24},thirtySeconds{8};bool operator==(const MeterPoint&) const = default;};
    std::vector<TempoPoint> tempoMap;
    std::vector<MeterPoint> meterMap;
    std::vector<MidiImportInfo> midiImports;
    std::vector<Pattern> patterns;
    std::vector<Group> groups;
    std::vector<SoundFontReference> soundFonts;
    std::vector<Scene> scenes;
    LaunchQuantization launchQuantization{LaunchQuantization::bar};
    MixerLayout mixerLayout;
    std::vector<PluginSlot> plugins;
    std::vector<SongMarker> markers; // Ordered by (absolute musical tick, ID); independent of clip positions.
    SongRegion songRegion;
    SongMetadata songMetadata;
    KeyboardPerformance keyboard;
    ArrangerSettings arranger;
    int timecodeFps{25}; // Integer, non-drop-frame only.
    bool operator==(const ProjectState&) const = default;
};

template<class P,class F> void forEachSequence(P& p,F&& f)
{
    for(auto& t:p.tracks)for(auto& c:t.clips)f(c);
    for(auto& pattern:p.patterns)for(auto& lane:pattern.lanes)f(lane.sequence);
}
template<class P> auto* findSequence(P& p,ObjectId id)
{
    using Clip=std::conditional_t<std::is_const_v<P>,const MidiClip,MidiClip>;
    Clip* result=nullptr;forEachSequence(p,[&](auto& c){if(c.id==id)result=&c;});return result;
}
[[nodiscard]] Tick songContentEnd(const ProjectState&) noexcept;
[[nodiscard]] SongRegion effectiveSongRegion(const ProjectState&) noexcept;
[[nodiscard]] std::size_t instanceCount(const ProjectState&) noexcept;
bool validAutomationValue(AutomationTarget,double) noexcept;
double automationValue(const AutomationCurve&,AutomationTarget,double tick,double base) noexcept;
[[nodiscard]] bool validStepTicks(Tick) noexcept;
[[nodiscard]] bool validPatternPlaybackBudget(const ProjectState&) noexcept;
[[nodiscard]] bool validName(const std::string&) noexcept;
[[nodiscard]] bool validSourcePath(const std::string&) noexcept;
[[nodiscard]] std::optional<Tick> audioDurationTicks(std::uint64_t frames,std::uint32_t rate,double tempo) noexcept;
[[nodiscard]] std::size_t audioClipCount(const ProjectState&) noexcept;
[[nodiscard]] bool validTimeSignature(TimeSignature) noexcept;
[[nodiscard]] Tick ticksPerBeat(TimeSignature) noexcept;
[[nodiscard]] Tick ticksPerBar(TimeSignature) noexcept;
[[nodiscard]] std::optional<Tick> toTicks(MusicalPosition, TimeSignature) noexcept;
[[nodiscard]] MusicalPosition fromTicks(Tick, TimeSignature) noexcept;
[[nodiscard]] bool validClipRange(MusicalPosition, Tick length, TimeSignature) noexcept;
[[nodiscard]] bool validProject(const ProjectState&);
[[nodiscard]] bool trackDescendsFrom(const ProjectState&,ObjectId track,ObjectId ancestor) noexcept;
[[nodiscard]] bool validMasterParameter(MasterParameter) noexcept;
[[nodiscard]] bool validMasterValue(MasterParameter, double) noexcept;
[[nodiscard]] bool validMixer(const MixerState&) noexcept;
[[nodiscard]] std::size_t clipCount(const ProjectState&) noexcept;
[[nodiscard]] std::size_t estimatedBytes(const ProjectState&) noexcept;
[[nodiscard]] bool validNote(const NoteData&, Tick clipLength) noexcept;
[[nodiscard]] bool validMidiNote(const MidiNote&,Tick clipLength) noexcept;
[[nodiscard]] std::optional<Tick> quantizedStart(Tick start, Tick length, Tick clipLength, Tick grid) noexcept;
[[nodiscard]] std::size_t noteCount(const ProjectState&) noexcept;
[[nodiscard]] bool validMidiEvent(const MidiEventData&,Tick clipLength) noexcept;
[[nodiscard]] std::size_t midiEventCount(const ProjectState&) noexcept;
[[nodiscard]] std::size_t midiPayloadBytes(const ProjectState&) noexcept;
[[nodiscard]] bool validMaps(const ProjectState&) noexcept;
[[nodiscard]] double tempoAt(const ProjectState&,double tick) noexcept;
[[nodiscard]] double tickToSeconds(const ProjectState&,double tick) noexcept;
[[nodiscard]] double secondsToTick(const ProjectState&,double seconds) noexcept;
[[nodiscard]] std::optional<Tick> audioDurationTicks(const ProjectState&,MusicalPosition,std::uint64_t frames,std::uint32_t rate) noexcept;
[[nodiscard]] bool updateAudioLengths(ProjectState&) noexcept;
[[nodiscard]] TimeSignature meterAt(const ProjectState&,Tick) noexcept;
[[nodiscard]] MusicalPosition mappedPosition(const ProjectState&,Tick) noexcept;
[[nodiscard]] std::optional<Tick> mappedTick(const ProjectState&,MusicalPosition) noexcept;
}
