#pragma once
#include <opendaw/instruments/InternalInstrument.h>
#include <opendaw/engine/WaveFile.h>
#include <opendaw/engine/SampleStreaming.h>
namespace opendaw::engine
{
struct PreparedSamplerZone {model::SamplerZone zone;std::shared_ptr<const WaveData> audio;};
class SamplerSynth final:public instruments::InternalInstrument
{
public:
    SamplerSynth(std::shared_ptr<const WaveData>,const model::SamplerSettings&);
    SamplerSynth(std::vector<PreparedSamplerZone>,const model::SamplerSettings&);
    ~SamplerSynth() override;
    void sampleRate(double) noexcept override;
    bool noteOn(model::ObjectId,int channel,int pitch,int velocity) noexcept override;
    void noteOff(model::ObjectId) noexcept override;
    void midi(model::MidiEventKind,int channel,int number,int value) noexcept override;
    void silence(int channel=0) noexcept override;
    void defaults() noexcept override;
    void releaseAll() noexcept override;
    bool warmOffline(int,std::stop_token) override;
    std::array<float,2> render() noexcept override;
    bool handles(model::MidiEventKind,int) const noexcept override;
    std::size_t activeVoices() const noexcept;
    model::ObjectId voiceZone(model::ObjectId noteId) const noexcept;
private:
    struct Voice {model::ObjectId id{};std::uint64_t age{};double position{},step{};float velocity{},envelope{},releaseStep{};int channel{},pitch{};std::size_t zone{};bool active{},keyDown{},sustained{},releasing{};std::array<float,2> last{},tail{};StreamCursor cursor;float streamGain{1};};
    struct Channel {float volume{1},expression{1},pan{};double bend{1};bool sustain{};};
    void release(Voice&) noexcept;
    void speed(Voice&) noexcept;
    void start(model::ObjectId,int,int,int,std::size_t) noexcept;
    std::vector<PreparedSamplerZone> zones_; // Prepared once on the graph worker, immutable in the callback.
    std::uint32_t consumerBase_{};int streamLease_{-1};
    int voiceLimit_{16};model::SamplerOverlap overlap_{};
    std::array<std::array<std::array<std::uint32_t,model::maxSamplerRoundRobinGroups>,128>,16> roundRobin_{};
    std::array<std::array<std::uint8_t,model::maxSamplerZones>,model::maxSamplerRoundRobinGroups> groupMembers_{};
    std::array<std::size_t,model::maxSamplerRoundRobinGroups> groupSizes_{};
    std::array<Voice,model::maxSamplerVoices> voices_{};
    std::array<Channel,16> channels_{};
    double rate_{48000};float attack_{1.0f/240},releaseFrames_{960},tailDecay_{0.996f};std::uint64_t age_{};
};
}
