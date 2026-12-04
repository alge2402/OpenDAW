#pragma once
#include <opendaw/engine/SpscRing.h>
#include <opendaw/engine/RenderGraph.h>
#include <memory>
#include <span>
#include <iosfwd>
namespace opendaw::engine
{
inline constexpr unsigned clusterBlockFrames=512,clusterStreamSlots=16;
struct ClusterAudioRequest
{
    model::ObjectId track{};std::uint64_t epoch{},frame{};double tick{},sampleRate{};bool playing{true};
    std::uint64_t connection{};
    std::uint64_t loopFrame{}; // Latest natural loop boundary since the previous request, if any.
};
struct ClusterMidiMessage
{
    model::ObjectId owner{},track{};std::uint64_t epoch{},frame{};std::uint8_t status{},first{},second{},source{};
    std::uint64_t connection{};
};
struct ClusterAudioBlock
{
    model::ObjectId track{};std::uint64_t epoch{},frame{};
    std::array<float,clusterBlockFrames*2> pcm{};
    std::uint64_t connection{};
};
enum class ClusterAudioState : unsigned {inactive,offline,buffering,ready};
struct ClusterAudioRoute
{
    model::ObjectId track{};
    std::uint64_t connection{}; // Local authenticated connection ID, never supplied by the remote PCM packet.
    bool online{};
    bool operator==(const ClusterAudioRoute&) const=default;
};
struct ClusterStreamStats
{
    std::uint64_t epoch{},underruns{},late{},overflows{},received{};unsigned latencyFrames{};
    std::uint64_t discardedOnReset{},resets{};unsigned bufferedFrames{},bufferCapacityFrames{},activeStreams{};
    double sampleRate{},inputPeak{},inputRms{},outputPeak{},outputRms{},arrivalJitterMs{},roundTripMs{},maxRoundTripMs{};
    bool playing{};
    std::uint64_t missing{},offlineBlocks{},bufferingBlocks{},disconnects{},reconnects{},recoveries{};
};
struct QaAudioTraceEntry
{
    enum class Stage { reset, transport, midi, request, received, playout, mixer, device, workerCallback,
                       workerBlock, workerSend, dropped, fader, route, firstPlayout, firstSignal, midiPanic, workerMidi };
    Stage stage{};
    std::uint64_t atUs{},epoch{},frame{},channel{};
    std::uint32_t frames{},elapsedUs{},budgetUs{},flags{};
    float peak{};
    std::uint64_t connection{}, change{}, graphRevision{}, underruns{};
    double tick{}, gainBefore{}, gainAfter{};
    unsigned bufferedFrames{};
};
void writeQaAudioTraceEntry(std::ostream&,const QaAudioTraceEntry&);
// One authenticated wire producer per incoming queue, one audio consumer.
// Requests/MIDI have one background consumer per stream. All storage is allocated at construction.
// Playback follows the master's sample counter: no independent worker clock drift.
class ClusterStream final
{
public:
    ClusterStream();~ClusterStream();
    void prepare(double) noexcept; // Device detached.
    bool request(ClusterAudioRequest&) noexcept;
    bool midi(ClusterMidiMessage&) noexcept;
    bool midiRouteAvailable(model::ObjectId) const noexcept; // Audio consumer only.
    bool forwardMidi(model::ObjectId owner,model::ObjectId track,std::uint8_t status,std::uint8_t first,std::uint8_t second,std::uint8_t source=0) noexcept; // Audio producer only.
    void begin(const RenderGraph&,bool playing) noexcept; // Audio consumer, before live MIDI dispatch.
    void publishRoutes(std::span<const ClusterAudioRoute>) noexcept; // Single control owner.
    ClusterAudioState state(model::ObjectId) const noexcept;
    std::uint64_t routeEpoch(model::ObjectId) const noexcept;
    bool playbackReady(model::ObjectId) const noexcept;
    void failMidi() noexcept; // Background consumer: request fail-closed panic at next callback.
    bool receive(const ClusterAudioBlock&) noexcept;
    ClusterStreamStats stats() const noexcept;
    void enableQaTrace(); // QA owner only, before device and transport start.
    bool qaTraceEnabled() const noexcept;
    void traceFader(const QaAudioTraceEntry&) noexcept; // QA control owner only.
    void drainQaTrace(std::ostream&); // QA owner only.
    void traceCallback(QaAudioTraceEntry::Stage,std::uint64_t atUs,unsigned frames,
                       unsigned elapsedUs,unsigned budgetUs,float peak,unsigned flags) noexcept;
    std::uint64_t publishedFrame() const noexcept; // Read-only timeline bound for lossy display telemetry.
    unsigned latencyFrames() const noexcept;
    std::array<float,2> sample(model::ObjectId) const noexcept; // Audio consumer only, current post-worker bus sample.
    void reset() noexcept; // Audio consumer only.
    void markLoopWrap() noexcept; // Audio consumer only. Does not reset PCM.
    std::array<float,2> mix(const RenderGraph&,double tick,bool playing,std::array<float,2> local,std::span<const double> solo={}) noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
