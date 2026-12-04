#pragma once
#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/engine/AudioExport.h>
#include <opendaw/engine/SignalDiagnosis.h>
#include <juce_core/juce_core.h>
#include <atomic>
#include <memory>
#include <optional>
#include <thread>
#include <stdexcept>

namespace opendaw::analyzer
{
// Preserve a machine-readable reason without exposing arbitrary exception text
// from decoder/file APIs through an isolated worker.
struct AudioAnalysisError:std::runtime_error
{
    AudioAnalysisError(const char* c,const char* p,const std::string& text):std::runtime_error(text),code(c),phase(p){}
    const char* code;const char* phase;
};
inline constexpr std::size_t maxAnalysisTracks=16, maxFindings=2048, maxHarmonyFrames=4096;
inline constexpr double maxDurationSeconds=1800;
inline constexpr std::array<double,9> bandEdges{20,60,120,250,500,2000,5000,10000,24000};
enum class Mode {audio,midi,combined};
enum class Timing {quantized,human,swing,free};
struct Options
{
    bool signalDiagnosis{};double signalStartTick{},signalSeconds{5};
    Mode mode{Mode::combined};std::vector<model::ObjectId> tracks;
    bool master{true},includeTracks{true},region{},pitch{},masterEffectsOnStems{},respectMuteSolo{true};
    std::filesystem::path externalFile;
    std::shared_ptr<model::DirectoryAccess> directoryAccess;
    int keyRoot{-1};bool minor{};Timing timing{Timing::human};
    model::Tick gridTicks{240},toleranceTicks{40};
    int rangeLow{-1},rangeHigh{-1};
};
struct Finding
{
    std::uint64_t id{};std::string category,code,message,reason,suggestion,context;
    model::ObjectId track{},otherTrack{},clip{},note{};model::Tick tick{},endTick{};
    model::MusicalPosition position;int pitch{-1},soundingPitch{-1};
    double seconds{},endSeconds{},confidence{},value{},frequencyLow{},frequencyHigh{};
    bool objective{};
};
struct Window
{
    double seconds{},duration{},peak{},rms{},momentary{-160},shortTerm{-160};
    std::array<double,8> bands{};
    double frequency{},midiPitch{},cents{},pitchConfidence{};
};
struct AudioMetrics
{
    model::ObjectId track{};std::string name,processing;
    unsigned sampleRate{},channels{},bits{};std::uint64_t frames{},fullScaleSamples{},nonFiniteSamples{};
    double startSeconds{},duration{},samplePeakDb{-160},truePeakDb{-160},rmsDb{-160},crestDb{};
    double truePeakSeconds{};
    std::array<double,2> channelRmsDb{-160,-160},channelPeakDb{-160,-160};
    std::optional<double> integratedLufs,shortTermMaxLufs,loudnessRange,correlation;
    bool loudnessReliable{},lraReliable{},seriesReduced{};
    std::array<double,8> bandEnergy{};
    std::array<double,128> spectrumDb{};
    std::vector<Window> windows;
    std::vector<std::string> limitations;
};
struct HarmonyFrame
{
    model::Tick tick{},endTick{};std::vector<std::string> candidates;
    int root{-1},bass{-1};double confidence{};bool ambiguous{true};
};
struct KeyCandidate {int root{};bool minor{};double score{},confidence{};};
struct Report
{
    std::shared_ptr<const engine::SignalReport> signal;
    std::uint64_t id{},revision{},songGeneration{};Options options;
    model::Tick inTick{},outTick{};double startSeconds{},endSeconds{};
    bool external{},truncated{};std::size_t notesAnalyzed{},drumNotesExcluded{};
    std::vector<Finding> findings;std::vector<AudioMetrics> audio;
    std::vector<HarmonyFrame> harmony;std::vector<KeyCandidate> keys;
    std::vector<std::string> limitations;
};
void addFinding(Report&,Finding);
void analyzeMidi(const model::ProjectState&,Report&,std::stop_token);
AudioMetrics analyzeAudioFile(const std::filesystem::path&,bool pitch,std::stop_token={},std::function<void(double)> progress={});
void compareAudio(const model::ProjectState&,Report&,std::stop_token);
void combineMidiAudio(const model::ProjectState&,Report&,std::stop_token);
juce::var findingJson(const Finding&);
juce::var metricsJson(const AudioMetrics&);
juce::var windowJson(const Window&);
juce::var harmonyJson(const HarmonyFrame&);
juce::var summaryJson(const Report&,bool stale);
juce::var reportJson(const Report&,bool stale);
juce::var signalReportJson(const engine::SignalReport&,std::size_t offset=0,std::size_t limit=8);
double spectrumFrequency(std::size_t index) noexcept;

struct Status
{
    std::uint64_t id{},revision{},songGeneration{};bool running{},done{},cancelled{};
    double progress{};std::string error;std::shared_ptr<const Report> report;
};
// Owner-thread coordinator, one worker, at most four retained compact reports.
// Workers own their project snapshot and never call the GUI, Bridge or live engine.
class Service final
{
public:
    ~Service();
    std::uint64_t start(std::shared_ptr<const model::ProjectState>,std::uint64_t revision,std::uint64_t generation,Options,std::shared_ptr<engine::PluginFactory> factory={});
    Status status(std::uint64_t id=0) const;
    bool cancel(std::uint64_t id=0);
    void shutdown();
private:
    struct Job;std::vector<std::shared_ptr<Job>> jobs_;std::uint64_t nextId_{1};
};
}
