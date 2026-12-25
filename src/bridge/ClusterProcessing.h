#pragma once
#include <opendaw/bridge/Cluster.h>
#include <opendaw/engine/AudioEngine.h>
#include <map>
#include <memory>
#include <mutex>
namespace opendaw::bridge::cluster
{
juce::String workerMasterDigest(const model::ProjectState&);
// DSP uses the existing offline graph/export path and independent worker-native
// plugin factories. This coordinator has no project synchronization authority.
class Processing final
{
public:
    explicit Processing(std::filesystem::path);~Processing();
    struct Meters {std::uint64_t epoch{},frame{};double measuredMs{};bool valid{};std::vector<engine::MixerChannelState> channels;};
    struct Configuration
    {
        std::shared_ptr<const model::ProjectState> project;std::shared_ptr<engine::PluginFactory> factory;
        model::ObjectId channel{};juce::String fingerprint;
        std::function<bool(const engine::ClusterAudioBlock&)> audioSink; // Background transport, no project access.
        std::function<void(const Meters&)> meterSink; // Optional display data, background DSP only.
        bool qaTrace{};
        std::uint64_t connection{}, channelSequence{};
        engine::DspConfiguration localDsp;
    };
    bool configure(const std::string& token,Configuration);
    void setLocalDspConfiguration(const engine::DspConfiguration&);
    bool updateMixer(const std::string& token,std::shared_ptr<const engine::AudioEngine::OfflineTrackMixer>,std::uint64_t change);
    bool render(const std::string& token,const juce::String& request);
    bool live(const std::string& token,const engine::ClusterAudioRequest&);
    bool midi(const std::string& token,const engine::ClusterMidiMessage&,bool local=false);
    struct Output {std::string token;juce::String request,fingerprint,error;double progress{};std::string path;std::optional<engine::ClusterAudioBlock> audio;std::uint64_t liveEpoch{},connection{},channelSequence{};juce::String livePhase;};
    std::vector<Output> drain();
    Json diagnostics() const;
    void drainQaTrace(std::ostream&);
    void revoke(const std::string&);void revoke();
private:
    struct Session;
    struct Budget;
    std::shared_ptr<Budget> budget_;
    std::filesystem::path root_;
    mutable std::mutex sessionsMutex_;
    engine::DspConfiguration localDsp_;
    std::map<std::string,std::unique_ptr<Session>> sessions_;
};
Json clockPayload(const model::ProjectState&);
bool applyClock(model::ProjectState&,const Json&);
juce::String musicalDigest(const Json&);
}
