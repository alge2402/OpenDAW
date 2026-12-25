#pragma once
#include <opendaw/bridge/LocalIpc.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/bridge/ClusterNetwork.h>
#include <opendaw/bridge/ClusterJobs.h>
#include <opendaw/bridge/ClusterHost.h>
#include <opendaw/bridge/ClusterMasterSync.h>
#include <opendaw/model/DirectoryAccess.h>
#include <condition_variable>
#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <set>
namespace opendaw::engine {class SampleCatalog;}
namespace opendaw::bridge
{
class Kontakt8State;class BindingPermissions;class McpPermissions;class PersistentMcp;class PersistentMcpCredentials;class RemotePermissions;
struct Policy{bool enabled{},allowEdit{},allowDestructive{},allowExternal{};std::filesystem::path directory;std::vector<std::filesystem::path> directories;bool sessionGate{};int writeMode{};};
class Pending final
{
public:
    Json wait(std::chrono::milliseconds timeout=std::chrono::seconds(4));
    bool ready()const;void cancel();
private:
    friend class Bridge;mutable std::mutex mutex_;std::condition_variable cv_;Json result_;bool done_{};
    std::atomic<bool> cancelled_{};std::atomic<bool> executing_{};Request request_;
    std::chrono::steady_clock::time_point deadline_;
    void finish(Json);
};
// Owned and pumped by the JUCE message thread. post()/Pending::wait are worker-safe.
// No Bridge method is registered with or called by AudioEngine::render.
class Bridge final
{
public:
    explicit Bridge(control::CommandService&,std::filesystem::path nodeIdentityFile={});~Bridge();
    void setPolicy(Policy);const Policy& policy()const{return policy_;}
    bool saveMcpSettings(bool automaticCluster, bool recoverClusterProject);
    int mcpSessionTimeoutMinutes() const;
    void setMcpSessionTimeoutMinutes(int minutes);
    bool startMcpAccessPingListener();
    std::optional<juce::String> takeMcpAccessPing();
    const juce::String& mcpSettingsError() const { return mcpSettingsError_; }
    const juce::String& mcpClientError() const { return mcpClientError_; }
    Json mcpPermissionStatus();
    Json savedMcpStatus() const;
    bool saveMcpClient(const juce::String& session,unsigned groups,bool automatic);
    // Local GUI only. Profile: 1 Read, 2 Music, 3 Production, 4 Custom.
    // Features: 1 effects, 2 render, 4 save, 8 new files, 16 overwrite project.
    bool grantMcpProfile(const juce::String& session,int profile,unsigned groups,unsigned features,bool persist,bool automatic);
    bool revokeMcpClient(const juce::String& session);
    bool revokeMcpSession(const juce::String& session);
    struct HttpMcpContext { juce::String reference; int port{}; bool running{}; };
    juce::String configureHttpMcp(std::function<HttpMcpContext()> context);
    HttpMcpContext httpMcpContext() const;
    juce::String issueHttpMcpKey();
    bool saveHttpMcpGrant(const juce::String& client, const juce::String& session, unsigned groups,
                          unsigned features, bool destructive, bool external);
    bool revokeHttpMcpGrant(const juce::String& client);
    juce::String issueStdioMcpKey();
    bool saveStdioMcpGrant(const juce::String& client, const juce::String& session, unsigned groups,
                           unsigned features, bool destructive, bool external);
    bool revokeStdioMcpGrant(const juce::String& client);
    bool saveMcpPeer(const juce::String& peer,unsigned groups,bool automatic,bool bindings);
    bool revokeMcpPeer(const juce::String& peer);
    const juce::String& mcpPeerError()const{return mcpPeerError_;}
    bool revokeSavedMcp();
    Json remotePermissionStatus() const;
    bool setRemotePermission(const juce::String& peer,bool view,unsigned groups,bool persist,bool restore);
    bool revokeRemotePermission(const juce::String& peer);
    bool remotePeerAllowed(const juce::String& peer,unsigned groups) const;
    bool remoteViewAllowed(const juce::String& peer) const;
    bool grantMcpSession(const juce::String&,unsigned groups);
    bool decideMcpOperation(const juce::String&,bool allow);
    void revokeMcpSessions();
    const juce::String& epoch()const{return epoch_;}
    const juce::String& localNodeId()const{return nodeId_;}
    cluster::Service& clusterService(); // local GUI entry; never dispatched by MCP
    Json clusterStatus() const;
    cluster::Jobs& clusterJobs();
    Json clusterJobsStatus() const;
    bool updateWorkActive() const;
    cluster::MasterSync& clusterMasterSync();
    Json clusterMasterSyncStatus() const{return clusterSync_?clusterSync_->status():object({{"channels",array()},{"offers",array()},{"submixes",array()}});}
    Json clusterAssetProgress() const{return clusterSync_?clusterSync_->assetProgress():Json();}
    Json clusterLifecycleStatus() const{return clusterSync_?clusterSync_->lifecycleStatus():Json();}
    Json clusterTransportStatus() const{return clusterSync_?clusterSync_->transportStatus():Json();}
    juce::String clusterSelectedPeer() const{return clusterSync_?clusterSync_->remoteStatus()["peer"].toString():juce::String{};}
    juce::String clusterMasterChannelState(model::ObjectId track) const{return clusterSync_?clusterSync_->channelState(track):juce::String("inactive");}
    cluster::HostSettings clusterHostSettings() const{return clusterHostSettings_;}
    std::uint64_t clusterProjectRevision() const{return commands_.snapshot().revision;}
    std::uint64_t clusterProjectGeneration() const{return commands_.projectGeneration();}
    juce::String setClusterHostSettings(cluster::HostSettings,const juce::String& expectedEpoch,bool locallyConfirmed);
    juce::String stopClusterWorker();
    juce::String setWorkerAudioOutput(int);
    juce::String setClusterCouplingStrategy(int);
    juce::String setAutoBindingPermission(const juce::String& peer,bool allow,bool locallyConfirmed);
    bool autoBindingPermission(const juce::String& peer) const;
    juce::String revokeAutoBindingPermissions(bool locallyConfirmed);
    std::vector<control::EditorStatus> activeRemoteEditors() const{return commands_.activeRemoteEditors();}
    control::RemotePluginPreferences& remotePluginPreferences(){return commands_.remotePluginPreferences;}
    std::shared_ptr<Pending> post(const Json&,std::chrono::milliseconds deadline=std::chrono::seconds(3),std::uint64_t peerPid=0);
    engine::SampleCatalog& sampleCatalog();
    std::shared_ptr<model::DirectoryAccess> sampleLibraryAccess() const {return sampleLibraryAccess_;}
    void pump(std::size_t maximum=4);void shutdown();
    Json diagnostics()const;
private:
    struct Job;control::CommandService& commands_;Policy policy_;juce::String epoch_,writer_,nodeId_;std::uint64_t pumpSerial_{};
    std::filesystem::path clusterStorage_;std::unique_ptr<cluster::Service> cluster_;
    std::filesystem::path clusterJobStorage_;std::shared_ptr<cluster::Jobs> clusterJobs_;
    std::shared_ptr<cluster::MasterSyncWire> clusterSyncWire_;
    std::unique_ptr<cluster::MasterSync> clusterSync_;
    cluster::HostSettings clusterHostSettings_;bool clusterResume_{};
    std::unique_ptr<BindingPermissions> bindingPermissions_;
    std::unique_ptr<McpPermissions> mcpPermissions_;
    std::unique_ptr<PersistentMcp> persistentMcp_;
    std::unique_ptr<PersistentMcpCredentials> persistentHttpMcp_, persistentStdioMcp_;
    std::function<HttpMcpContext()> httpMcpContext_;
    juce::String httpMcpProof_, httpMcpReference_, writerCredentialId_;
    void syncHttpMcpContext();
    void refreshMcpCredentialClient(const juce::String& id, const Json& identity, bool stdio);
    bool saveMcpCredentialGrant(const juce::String& id, const juce::String& session, unsigned groups,
                                unsigned features, bool destructive, bool external, bool stdio);
    bool revokeMcpCredentialGrant(const juce::String& id, bool stdio);
    juce::String mcpPeerError_, mcpSettingsError_, mcpClientError_;
    bool mcpAutomaticCluster_{}, mcpRecoverClusterProject_{};
    std::unique_ptr<RemotePermissions> remotePermissions_;
    juce::String pairedFingerprint(const juce::String&,bool authenticated) const;
    juce::String gatewayPeerFingerprint(const juce::String&,bool authenticated) const;
    bool gatewayPeerAllowed(const juce::String&,unsigned) const;
    bool bindingAuthorized(const juce::String&,const model::ClusterMasterLink&,bool fresh) const;
    bool bindingOfferPreauthorized(const juce::String&) const;
    void rememberBinding(const juce::String&,const model::ClusterMasterLink&);
    juce::String clusterControlEpoch_{juce::Uuid().toString()};
    std::map<juce::String,std::pair<juce::String,juce::String>> clusterJobOwners_;
    std::atomic<bool> localMcpAccessPing_{};
    std::optional<juce::String> pendingMcpAccessPing_;
    std::chrono::steady_clock::time_point nextMcpAccessPing_{};
    LocalServer accessPingIpc_;
    LocalServer ipc_;std::atomic<bool> accepting_{};mutable std::mutex queueMutex_;std::deque<std::shared_ptr<Pending>> queue_;
    std::map<juce::String,Json> completed_;std::deque<juce::String> completionOrder_;std::set<juce::String> consumed_;
    std::map<juce::String,juce::String> inFlight_;
    std::map<juce::String,std::chrono::steady_clock::time_point> clients_;
    std::map<juce::String,std::chrono::steady_clock::time_point> connectedMcpClients_;
    void releaseMcpClient(const juce::String& client);
    std::deque<juce::String> audit_;
    std::shared_ptr<model::DirectoryAccess> exportDirectoryAccess_;
    juce::String exportClient_,exportEpoch_;std::uint64_t exportId_{};
    std::map<juce::String,std::shared_ptr<Job>> jobs_;
    std::map<std::uint64_t,std::pair<juce::String,juce::String>> analysisOwners_;
    std::shared_ptr<model::DirectoryAccess> directoryAccess_;
    Json dispatch(const Request&);Json execute(const control::Command&,const Request&);
    bool coordinatedProject() const;
    Json startNewProject(const Request&);
    Json dispatchSampleTools(const Request&);
    Json dispatchSamplerTools(const Request&);
    Json beginSamplerLoad(const Request&,std::vector<std::pair<std::filesystem::path,model::SamplerZone>>);
    std::unique_ptr<engine::SampleCatalog> sampleCatalog_;
    std::shared_ptr<model::DirectoryAccess> sampleLibraryAccess_;
    std::filesystem::path sampleCatalogPath_;
    juce::String sampleOperationOwner_,sampleOperationClient_;
    juce::String samplerPresetClient_,samplerPresetEpoch_;
    std::uint64_t samplerPresetOperation_{};
    juce::String sfPreviewClient_,sfPreviewSession_;
    std::uint64_t sfPreviewJob_{};
    void releaseSoundFontPreview();
    Json dispatchStyle(const Request&);Json dispatchAutomation(const Request&);Json dispatchClips(const Request&);
    Json dispatchAnalyzer(const Request&);
    Json dispatchDsp(const Request&);
    void observeDspTransition();
    struct DspOperation
    {
        std::uint64_t id{}, realtimeRevision{};
        engine::DspMode requested{}, offline{};
        juce::String state, reason;
        bool terminal{};
    };
    std::deque<DspOperation> dspOperations_;
    Json dispatchCluster(const Request&);
    Json dispatchC39(const Request&);
    Json dispatchC310(const Request&);
    Json dispatchHotfix2(const Request&);
    Json dispatchKontakt8(const Request&);
    void pollKontakt8();
    void discardKontaktLoad();
    Json dispatchVst3Presets(const Request&);
    std::unique_ptr<Kontakt8State> kontakt8_;
    struct Vst3PresetWork;
    std::shared_ptr<Vst3PresetWork> vst3Catalog_,vst3File_;
    std::uint64_t mcpAuthorityRevision_{};
    Json dispatchGatewayOwner(const juce::String&,const Json&);
    struct HostDraft;
    struct EditorOperation
    {
        juce::String session, selectedView;
        std::shared_ptr<const control::EditorFrame> issuedFrame;
        double submittedMs{};
        control::Error rejection{control::Error::none};
        bool closed{};
    };
    struct HostOperation{juce::String client,epoch,kind,peer,request,editor,view,song;std::uint64_t serial{},generation{},revision{};std::shared_ptr<HostDraft> draft;Json ownerResult;juce::String gatewayTool,nestedId,pollTool;Json gatewayArguments,nestedResult;bool gatewayRead{},gatewayObserved{};std::optional<EditorOperation> window;};
    juce::String editorSession(const Request&);
    bool editorTargetCurrent(const HostOperation&) const;
    void closeEditorOperation(HostOperation&,bool dismiss=false);
    std::map<juce::String,HostOperation> hostOperations_;
    Json dispatchTrackFx(const Request&);
    Json dispatchDj(const Request&);Json dispatchDjCollections(const Request&);Json dispatchPhase5(const Request&);
    std::uint64_t sfJob_{};juce::String sfJobClient_,sfJobEpoch_;
    std::shared_ptr<std::atomic<bool>> sfJobPermit_;
    std::uint64_t djAutomixOwned_{};
    bool djPathAllowed(const std::filesystem::path&,bool directory=false) const;
    std::uint64_t djJob_{};juce::String djJobClient_,djJobEpoch_;
    std::filesystem::path djRecordingPath_;std::uint64_t djLibraryRevision_{};
    Json beginFile(const Request&);void pollJobs();void remember(const juce::String&,const Json&);
    Json transport()const;std::optional<control::TrackSummary> track(std::uint64_t)const;
};
}
