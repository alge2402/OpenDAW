#pragma once
#include <opendaw/engine/DjMeter.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <functional>
#include <opendaw/engine/DjAnalysis.h>
#include <opendaw/engine/AudioRecorder.h>
#include <opendaw/engine/DjEffects.h>

namespace opendaw::engine
{
struct DjSessionData;
enum class DjCurve {linear,equalPower};
enum class DjDeckPhase {empty,loading,ready,failed};
enum class DjTempoMode {varispeed,preservePitch};
struct DjHotCue {bool set{};double seconds{};std::string name;std::uint32_t colour{0xff4ed6bf};};
struct DjLoop {bool enabled{};double inSeconds{},outSeconds{};};
struct DjPeaks
{
    struct Bin {float minimum{},maximum{};};
    std::vector<Bin> bins;
    std::uint64_t frames{};
    unsigned sampleRate{};
};
struct DjTrack
{
    std::filesystem::path path;
    std::string title,artist,album,format,key;
    double taggedBpm{};bool metadataLimited{};
    std::uint64_t frames{},fileBytes{};
    std::int64_t modifiedStamp{};
    unsigned sampleRate{},channels{};
    double duration{};
};
struct DjDeckStatus
{
    DjDeckPhase phase{};
    std::shared_ptr<const DjTrack> track;
    std::shared_ptr<const DjPeaks> peaks;
    std::shared_ptr<const DjTempoAnalysis> analysis;
    bool playing{},ended{},waveformBusy{},sourceEof{},preparing{};
    double positionSeconds{},speed{1};
    double bpm{},firstBeatSeconds{},actualSpeed{1};
    bool manualBpm{},manualGrid{},quantize{true},syncAcquiring{};
    std::filesystem::path sourcePath;
    DjTempoMode tempoMode{DjTempoMode::varispeed};
    int syncMaster{-1};
    std::array<DjHotCue,8> hotCues;
    DjLoop loop;
    float gain{1},volume{1},peakLeft{},peakRight{};
    DjMeterStatus meters;
    std::array<float,3> eq{1,1,1};
    std::uint64_t underruns{},generation{},decodedFrames{},bufferedFrames{};
    std::string error;
};
struct DjStatus
{
    bool active{},storageError{};
    std::array<DjDeckStatus,2> decks;
    double crossfader{.5},masterVolume{.8};
    DjCurve curve{DjCurve::equalPower};
    unsigned tempoMaster{};
    float peakLeft{},peakRight{};
    std::uint64_t revision{};
    struct Routing
    {
        unsigned outputChannels{},masterPair{},cuePair{1},actualMasterPair{};
        bool deviceReady{},cueAvailable{},masterFallback{};
    } routing;
    std::array<bool,2> headphoneCue{};
    double headphoneVolume{.8};
    float headphonePeakLeft{},headphonePeakRight{};
    AudioCaptureStatus recording;
    std::filesystem::path recordingPath;
    struct Fade {bool scheduled{},running{},complete{},headroom{};double progress{};std::uint64_t token{};} fade;
};
// One GUI/control owner, independent decoder workers, one audio consumer. All
// ownership, decoding and destruction stay outside the device callback.
class DjEngine final
{
public:
    DjEngine();~DjEngine();
    DjEngine(const DjEngine&)=delete;DjEngine& operator=(const DjEngine&)=delete;
    void shutdown(); // Device detached, idempotent.
    void prepare(double sampleRate); // Device detached, no audio consumer.
    void setActive(bool);
    bool active() const noexcept;
    bool setStorageDirectory(const std::filesystem::path&); // Before loading tracks; non-RT.
    bool flushTrackSettings(); // Explicit save/shutdown barrier; non-RT.
    void setDeviceOutputs(unsigned count,bool running) noexcept; // Atomic device publication, not proof from prepare().
    DjStatus::Routing routing() const noexcept;
    bool setOutputRouting(unsigned masterPair,unsigned cuePair,bool allowUnavailable=false);
    bool setHeadphoneCue(unsigned,bool,bool allowUnavailable=false);
    bool setHeadphoneVolume(double);
    bool startRecording(const std::filesystem::path&,std::function<bool(const std::filesystem::path&)> sourceAllowed={}); // Exclusive new WAV; optional owner-only reference policy.
    void stopRecording() noexcept;
    AudioCaptureStatus recordingStatus() const noexcept;
    std::filesystem::path recordingPath() const; // Control owner only.
    void waitForRecording(); // Tests/shutdown, never GUI Stop.
    void setPluginFactory(std::shared_ptr<PluginFactory>);
    bool setEffects(unsigned,std::vector<DjEffectSlot>); // Both decks paused for chain/latency changes.
    bool setEffectParameter(unsigned,std::uint64_t,const std::string&,double);
    bool setEffectBypassed(unsigned,std::uint64_t,bool);
    DjEffects& effects() noexcept; // Non-RT metadata/state only.
    bool captureSession(DjSessionData&,std::string& error); // Owner thread, paused for native state.
    bool restoreSession(const DjSessionData&,std::string& error); // Fully validated, always paused.
    std::uint64_t dataRevision() const noexcept;
    void settingsChanged() noexcept; // Control-owner library reference edits.
    bool load(unsigned,const std::filesystem::path&,bool backgroundSave=false); // Bounded retired snapshots for automatic preload.
    bool relink(unsigned,const std::filesystem::path&); // Failed session reference; retains cues/grid/mixer.
    bool play(unsigned,bool);
    bool cue(unsigned); // Phase 3A: return to start, paused.
    bool seek(unsigned,double seconds);
    bool setSpeed(unsigned,double); // Varispeed: intentionally changes pitch.
    bool setTempoMode(unsigned,DjTempoMode);
    bool setBpm(unsigned,double);
    bool setFirstBeat(unsigned,double seconds);
    bool setQuantize(unsigned,bool);
    bool analyzeBpm(unsigned);
    bool setHotCue(unsigned,unsigned slot,double seconds,const std::string& name={},std::uint32_t colour=0xff4ed6bf);
    bool clearHotCue(unsigned,unsigned slot);
    bool renameHotCue(unsigned,unsigned slot,const std::string&);
    bool colourHotCue(unsigned,unsigned slot,std::uint32_t);
    bool triggerHotCue(unsigned,unsigned slot);
    bool setLoop(unsigned,double inSeconds,double outSeconds,bool enabled);
    bool setLoopIn(unsigned,double seconds);
    bool setLoopOut(unsigned,double seconds);
    bool setLoopEnabled(unsigned,bool);
    bool setLoopBeats(unsigned,double beats);
    bool scaleLoop(unsigned,double factor);
    bool setSync(unsigned slave,unsigned master,bool enabled);
    bool setTempoMaster(unsigned);
    bool setGain(unsigned,double);
    bool setVolume(unsigned,double);
    bool setEq(unsigned,unsigned band,double linearGain);
    bool setCrossfader(double);
    bool scheduleCrossfade(unsigned outgoing,double sourceSeconds,double seconds,double from,double to);
    void cancelCrossfade() noexcept;
    std::uint64_t manualControlSerial() const noexcept;
    bool setMasterVolume(double);
    bool setCurve(DjCurve);
    bool setMidiCrossfader(unsigned channel,int controller,bool reversed=false); // 0=omni, -1=disabled.
    std::array<int,3> midiCrossfader() const noexcept;
    bool handleMidiCc(unsigned channel,unsigned controller,unsigned value) noexcept;
    DjStatus status() const;
    bool resetDeckMeters(unsigned) noexcept;
    // Non-RT test/offline preparation only; a live device never waits.
    bool waitForBuffered(unsigned,unsigned minimumFrames=1024,unsigned timeoutMs=5000) const;
    void render(float* left,float* right,int frames,double sampleRate,float* cueLeft=nullptr,float* cueRight=nullptr) noexcept;
    static std::array<double,2> crossfaderGains(double,DjCurve) noexcept;
    static constexpr unsigned bufferFrames=8192;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
