#pragma once
#include <opendaw/bridge/ClusterExtension.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/bridge/HostResources.h>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <tuple>

namespace opendaw::bridge::cluster
{
// Authenticated control messages only. Never referenced by the audio callback.
class MasterSyncWire final:public Extension
{
public:
    MasterSyncWire(bool worker,std::shared_ptr<Extension> offline={}):worker_(worker),offline_(std::move(offline)){}
    Json capabilities() const override;
    void connected(const juce::String&,const Json&) override;
    void disconnected(const juce::String&) override;
    bool receive(const juce::String&,const Json&) override;
    bool canReceive(const juce::String&) const override;
    using AudioReceiver=std::function<bool(const juce::String&,const Json&)>;
    using AudioEnqueue=std::function<bool(const juce::String&,const Json&)>;
    using AudioProducer=std::function<void(const AudioEnqueue&)>;
    void setAudioTransport(AudioReceiver,AudioProducer={}); // Owner; waits for bounded in-flight callbacks before replacing/clearing.
    std::optional<Json> outgoing(const juce::String&) override;
    bool send(const juce::String&,const Json&,std::uint64_t expectedConnection=0);
    bool sendMeters(const juce::String&,const Json&,std::uint64_t expectedConnection);
    struct MeterMessage {juce::String peer;Json body;double received{};std::uint64_t connection{};};
    std::vector<MeterMessage> drainMeters();
    Json meterDiagnostics() const;
    struct Message {juce::String peer;Json body;std::uint64_t connection{};};
    std::vector<Message> drain();
    bool online(const juce::String&) const;
    std::uint64_t connection(const juce::String&) const;
    bool tracksSupported(const juce::String&) const;
    bool contentsSupported(const juce::String&) const;
    bool performanceSupported(const juce::String&) const;
    bool loopFrameSupported(const juce::String& peer) const;
    juce::String performanceError(const juce::String&) const;
    bool presentationSupported(const juce::String&) const;
    bool transportSupported(const juce::String&) const;
    bool projectSupported(const juce::String&) const;
    bool remoteSupported(const juce::String&) const;
    bool unifiedSupported(const juce::String&) const;
    bool editorSupported(const juce::String&) const;
    std::vector<juce::String> projectPeerIds(bool compatibleOnly=true) const;
    struct ProjectMessage {juce::String peer;Json body;std::uint64_t connection{};};
    bool sendProject(const juce::String&,const Json&);
    std::vector<ProjectMessage> drainProjects();
    void invalidateProjectAudio();
private:
    bool worker_{},turn_{};std::shared_ptr<Extension> offline_;
    AudioReceiver audioReceiver_;
    AudioProducer audioProducer_;
    mutable std::mutex mutex_;
    std::set<juce::String> peers_;
    std::uint64_t connectionSerial_{};
    std::map<juce::String,std::uint64_t> connections_;
    std::map<juce::String,juce::String> performanceErrors_;
    std::map<juce::String,std::uint64_t> audioConnections_;
    std::set<juce::String> trackPeers_;
    std::set<juce::String> contentPeers_;
    std::set<juce::String> performancePeers_,loopFramePeers_;
    std::set<juce::String> presentationPeers_;
    std::set<juce::String> transportPeers_;
    std::set<juce::String> meterPeers_;
    std::set<juce::String> projectPeers_;
    std::set<juce::String> remotePeers_,unifiedPeers_;
    std::set<juce::String> editorPeers_;
    std::map<juce::String,std::deque<MeterMessage>> editorControl_;
    std::map<juce::String,std::map<juce::String,std::deque<MeterMessage>>> editorFrames_;
    std::deque<ProjectMessage> projectsIn_;
    std::map<juce::String,std::deque<Json>> projectsOut_;
    struct MeterPacket {Json body;double time{};std::uint64_t connection{};};
    std::map<juce::String,std::map<juce::String,MeterPacket>> metersIn_,metersOut_;
    std::map<juce::String,std::map<int,MeterPacket>> displayOut_;
    std::uint64_t metersSent_{},metersBytes_{},metersReceived_{};
    std::uint64_t editorJsonSent_{},editorJsonReceived_{},editorChunksSent_{},editorChunksDropped_{};
    using AudioStamp=std::tuple<juce::String,juce::String,std::uint64_t,std::uint64_t>;
    struct AudioTiming {std::map<AudioStamp,double> pending;std::deque<double> samples;std::uint64_t count{};double sum{},minimum{},maximum{};};
    std::map<juce::String,AudioTiming> audioTimings_;
    void measureAudioRequest(const juce::String&,const Json&); // Wire mutex held; never an audio-callback method.
    Json lastMeterSample_; // Bounded diagnostic sample; never used for routing or display.
    bool audioTurn_{};std::map<juce::String,std::deque<Json>> audio_;
    struct Extended {juce::String transfer;std::vector<juce::String> chunks;std::size_t next{},bytes{};};
    std::map<juce::String,Extended> extended_;
    std::size_t extendedBytes_{};
    std::deque<Message> incoming_;
    std::deque<Message> editorImagesIn_;
    std::map<juce::String,std::deque<Json>> outgoing_;
};

// Owned/pumped exclusively by the JUCE message thread. One object per GUI role.
class MasterSync final
{
public:
    MasterSync(control::CommandService&,juce::String node,bool worker,std::filesystem::path,std::shared_ptr<MasterSyncWire>,bool transport=false);
    ~MasterSync();
    void setCommandAuthorization(std::function<bool(const juce::String&,unsigned)>);
    using RemoteFileHandler=std::function<void(bool,std::function<bool()>,std::function<void(control::Result)>)>;
    void setRemoteFileHandler(RemoteFileHandler);
    juce::String submitRemoteFile(bool open);
    void setRemoteAuthorization(std::function<bool(const juce::String&,unsigned)>,std::function<bool(const juce::String&)>);
    void setGatewayHandler(std::function<Json(const juce::String&,const Json&)>);
    juce::String submitRemoteGateway(const juce::String&,Json,const juce::String&,std::uint64_t,std::uint64_t,const juce::String&,bool);
    juce::String offer(model::ObjectId host);
    juce::String accept(const juce::String& link,model::ObjectId existingSubmix=0,const juce::String& expectedGeneration={});
    void detach(model::ObjectId);
    void setCouplingStrategy(int); // User preference; never edits project mappings.
    void setBindingAuthorization(std::function<bool(const juce::String&,const model::ClusterMasterLink&,bool)>,
                                 std::function<void(const juce::String&,const model::ClusterMasterLink&)>);
    void pump();
    void prepareShutdown();
    void setAutomaticRecovery(bool);
    Json status() const;
    void drainQaAudioTrace(std::ostream&);
    void pauseAssetTransfers(bool);
    Json assetProgress() const;
    Json lifecycleStatus() const;
    Json transportStatus() const;
    juce::String selectRemoteHost(const juce::String&);
    void home();
    Json remoteStatus() const;
    HostResources& hostResources();
    const HostResources& hostResources() const;
    std::shared_ptr<const model::ProjectState> remoteProject() const;
    bool submitRemoteProject(std::shared_ptr<const model::ProjectState>,std::uint64_t expectedRevision);
    juce::String submitRemoteCommands(Json,std::uint64_t revision,std::uint64_t generation,const juce::String& song,bool destructive);
    juce::String submitRemoteUiCommand(const control::Command&,std::uint64_t revision);
    std::optional<engine::MixerChannelState> remoteChannel(model::ObjectId) const;
    juce::String newSong();
    juce::String decideNewSong(const juce::String& operation,int choice);
    juce::String saveClusterProject(std::filesystem::path={},bool saveAs=false);
    juce::String setClusterSavePath(const juce::String& operation,std::filesystem::path);
    juce::String openClusterProject(std::filesystem::path={});
    juce::String setClusterOpenPath(const juce::String& operation,std::filesystem::path);
    juce::String closeClusterProject();
    control::Result setTimeDisplay(int);
    juce::String channelState(model::ObjectId) const;
    juce::String setPlayback(model::ObjectId,model::ClusterPlaybackMode);
    juce::String render(model::ObjectId);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
