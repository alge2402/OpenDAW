#include <opendaw/BuildInfo.h>
#include <opendaw/UpdateGate.h>
#include <opendaw/bridge/Bridge.h>
#include <opendaw/bridge/ManagedMcpSettings.h>
#include "BindingPermissions.h"
#include "McpPermissions.h"
#include "Kontakt8State.h"
#include "PersistentMcp.h"
#include "PersistentHttpMcp.h"
extern "C" {
#include <mbedtls/constant_time.h>
}
#include "RemotePermissions.h"
#include <opendaw/bridge/VerifiedClient.h>
#include <opendaw/model/Diagnostics.h>
#include <opendaw/bridge/Cluster.h>
#include <opendaw/bridge/HostResources.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/engine/DjAutomix.h>
#include <opendaw/engine/SampleCatalog.h>
#include <opendaw/engine/SampleStreaming.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/control/SoundFontEditor.h>
#include "ClusterSecurity.h"
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#endif

namespace opendaw::bridge
{
namespace
{
Json success(Json v=object({})){return object({{"ok",true},{"data",v}});}
std::uint64_t numberId(const Json& args,const char* k){std::uint64_t n{};unsignedId(args[k],n);return n;}
model::Tick tick(const Json& args,const char* k){return static_cast<model::Tick>(double(args[k]));}
std::string text(const Json& args,const char* k){return args[k].toString().toStdString();}
Json result(const control::Result& r){if(r.ok())return success(object({{"id",id(r.id)}}));auto code=r.error==control::Error::staleRevision?"stale_revision":r.error==control::Error::busy?"busy":r.error==control::Error::trackNotFound||r.error==control::Error::clipNotFound||r.error==control::Error::noteNotFound?"not_found":"command_failed";auto j=failure(code,juce::String::fromUTF8(r.message.empty()?control::errorMessage(r.error):r.message.c_str()));j.getDynamicObject()->setProperty("control_code",int(r.error));return j;}
Json position(model::MusicalPosition p){return object({{"bar",id(std::uint64_t(p.bar))},{"beat",p.beat},{"tick",p.tick}});}
Json instrument(const model::InstrumentState& s){return object({{"kind",int(s.kind)},{"soundfont_id",id(s.soundFontId)},{"bank",s.bank},{"program",s.program}});}
Json trackJson(const control::TrackSummary& t){return object({{"id",id(t.id)},{"name",juce::String::fromUTF8(t.name.c_str())},{"kind",t.kind==model::TrackKind::clusterHost?"cluster_host":t.kind==model::TrackKind::submix?"submix":t.kind==model::TrackKind::midi?"midi":"audio"},{"submix_id",id(t.submixId)},{"submix_collapsed",t.submixCollapsed},{"colour",double(t.colour)},{"clip_count",int(t.clipCount)},{"volume",t.mixer.volume},{"pan",t.mixer.pan},{"mute",t.mixer.mute},{"solo",t.mixer.solo},{"instrument",instrument(t.instrument)}});}
template<class T,class F>Json page(const control::Page<T>& p,F convert){if(!p.result.ok())return result(p.result);auto items=array();for(const auto& x:p.items)items.append(convert(x));return success(object({{"items",items},{"revision",id(p.revision)},{"next_offset",p.nextOffset?Json(int(*p.nextOffset)):Json()}}));}
bool contained(const std::filesystem::path& path,const std::filesystem::path& root,bool allowRoot=false)
{
    if(root.empty()||!path.is_absolute())return false;
   #if JUCE_WINDOWS
    const auto native=path.native();if(native.starts_with(L"\\\\")||native.find(L':',2)!=std::wstring::npos)return false;
   #endif
    std::error_code ec;const auto canonicalRoot=std::filesystem::canonical(root,ec);if(ec)return false;
    const auto canonicalPath=std::filesystem::weakly_canonical(path,ec);if(ec)return false;
    const auto relative=canonicalPath.lexically_relative(canonicalRoot);
    if(relative.empty()||*relative.begin()=="..")return false;if(relative==".")return allowRoot;return true;
}
enum class Publication {preparing,committing,aborted};
control::Result writeSnapshot(const std::filesystem::path& path,const control::ProjectSaveSnapshot& snapshot,
    bool overwrite,const juce::String& job,std::atomic<Publication>& phase,
    std::chrono::steady_clock::time_point deadline,const std::shared_ptr<model::DirectoryAccess>& access)
{
    const auto staged=path.parent_path()/std::filesystem::u8path(".opendaw-ai-"+job.toStdString()+".opendaw");
    if(std::filesystem::exists(staged))return {control::Error::ioFailure};
    struct Cleanup{std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove(path,ec);}} cleanup{staged};
    if(phase.load()==Publication::aborted || !access->allows(staged))return {control::Error::operationCancelled};
    auto written=control::writeProjectFile(staged,*snapshot.project,snapshot.nextId);if(!written.ok())return written;
    if(!access->allows(path))return {control::Error::operationCancelled};
    auto publication=model::DirectoryAccess::publication(path);
    auto expected=Publication::preparing;
    if(std::chrono::steady_clock::now()>=deadline ||
        !phase.compare_exchange_strong(expected,Publication::committing))
        return {control::Error::operationCancelled};
   #if JUCE_WINDOWS
    if(!MoveFileExW(staged.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|(overwrite?MOVEFILE_REPLACE_EXISTING:0)))return {control::Error::ioFailure};
   #else
    std::error_code ec;if(overwrite)std::filesystem::rename(staged,path,ec);else std::filesystem::create_hard_link(staged,path,ec);if(ec)return {control::Error::ioFailure};
   #endif
    return {};
}
}
void Pending::finish(Json j){{std::lock_guard lock(mutex_);if(done_)return;result_=std::move(j);done_=true;}cv_.notify_all();}
bool Pending::ready()const{std::lock_guard lock(mutex_);return done_;}
void Pending::cancel(){cancelled_=true;}
Json Pending::wait(std::chrono::milliseconds timeout){std::unique_lock lock(mutex_);if(!cv_.wait_for(lock,timeout,[&]{return done_;})){cancelled_=true;return failure(executing_?"outcome_unknown":"timeout",executing_?"Request was dispatched; retain its ID and do not blindly retry":"Request expired before dispatch");}return result_;}
struct Bridge::Job
{
    juce::String id,client,epoch,kind;std::uint64_t revision{};std::filesystem::path path;std::shared_ptr<model::DirectoryAccess> access;
    bool overwrite{},saving{},committed{};
    std::atomic<bool> done{};
    std::atomic<Publication> phase{Publication::preparing};
    std::atomic<std::size_t> preparedSamples{};
    control::Result result;juce::String code,message;Json outcome;
    control::ProjectSaveSnapshot save;std::shared_ptr<model::ProjectState> loaded;std::shared_ptr<midi::ImportResult> midi;
    model::ObjectId samplerTrack{};
    std::vector<std::pair<std::filesystem::path,model::SamplerZone>> samplerSamples;
    std::stop_source stop;
    control::ImportMidiFile import;std::chrono::steady_clock::time_point started,deadline,finished;std::uint64_t createdPump{};
    bool cancel()
    {
        auto expected=Publication::preparing;
        if(!phase.compare_exchange_strong(expected,Publication::aborted) && expected==Publication::committing)return false;
        stop.request_stop();
        return true;
    }
};
Bridge::Bridge(control::CommandService& commands,std::filesystem::path identity):commands_(commands),epoch_(juce::Uuid().toString()),nodeId_(juce::Uuid().toString())
{
    sampleCatalogPath_=identity.empty()
        ? std::filesystem::temp_directory_path()/("OpenDAW-samples-"+nodeId_.toStdString()+".sqlite3")
        : identity.parent_path()/"sample-index.sqlite3";
    kontakt8_=std::make_unique<Kontakt8State>();
    bindingPermissions_=std::make_unique<BindingPermissions>();mcpPermissions_=std::make_unique<McpPermissions>();persistentMcp_=std::make_unique<PersistentMcp>();remotePermissions_=std::make_unique<RemotePermissions>();
    persistentHttpMcp_=std::make_unique<PersistentMcpCredentials>();
    persistentStdioMcp_=std::make_unique<PersistentMcpCredentials>(true);
    mcpPermissions_->setIdentityResolver(verifiedLocalClient,[this](const Json& identity){return persistentMcp_->clientGroups(identity);});
    mcpPermissions_->setProfileResolver([this](const Json& identity){return persistentMcp_->clientProfile(identity);});
    mcpPermissions_->setDestinationResolver([this]{const auto utf=commands_.snapshot().filePath.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(utf.data()),int(utf.size()));});
    if(!identity.empty())
    {
        const auto u=identity.u8string();juce::File file(juce::String::fromUTF8(reinterpret_cast<const char*>(u.c_str())));
        if(file.existsAsFile()&&file.getSize()<128){auto stored=file.loadFileAsString().trim();if(!juce::Uuid(stored).isNull())nodeId_=stored;}
        else if(file.getParentDirectory().createDirectory().wasOk())(void)file.replaceWithText(nodeId_+"\n");
        clusterStorage_=identity.parent_path()/"cluster-c1";clusterJobStorage_=identity.parent_path()/"cluster-c2";
        commands_.remotePluginPreferences.initialise(juce::File(juce::String((clusterStorage_/"remote-plugins.json").string())));
        bindingPermissions_->initialise(clusterStorage_/"binding-permissions.json",nodeId_);
        persistentMcp_->initialise(clusterStorage_/"mcp-trust.json",nodeId_);
        persistentHttpMcp_->initialise(clusterStorage_/"mcp-http-trust.dat",nodeId_);
        persistentStdioMcp_->initialise(clusterStorage_/"mcp-stdio-trust.dat",nodeId_);
        remotePermissions_->initialise(clusterStorage_/"remote-control.json",nodeId_);
        // Hotfix5 stored explicit host GUI consent in mcp-trust. Import only saved
        // peer grants once; never import local MCP clients or session grants.
        if(!remotePermissions_->present())
        {
            const auto legacy=persistentMcp_->status();
            for(const auto& row:*legacy["peers"].getArray())
            {
                unsigned groups=unsigned(int(row["groups"]));if(bool(persistentMcp_->options()["destructive"]))groups|=64;
                if(!remotePermissions_->set(row["peer"].toString(),row["fingerprint"].toString(),true,groups,true,true))diagnostics::record("cluster_remote","LEGACY_PERMISSION_IMPORT_FAILED");
            }
        }
        const auto preferences=clusterStorage_/"host-settings.json";
        if(std::filesystem::exists(preferences))
        {
            Json settings;
            if(!decode(juce::String(cluster::detail::readPrivate(preferences,false,4096)),settings)||!cluster::parseHostSettings(settings,clusterHostSettings_))throw std::runtime_error("Invalid C3 host settings; refusing cluster activation");
        }
        else if(std::filesystem::exists(clusterStorage_/"configuration.json"))clusterHostSettings_.role=cluster::HostRole::master;
        const bool legacyGrants = persistentMcp_->configured();
        const auto legacy = persistentMcp_->options();
        Policy startup{legacyGrants, legacyGrants, bool(legacy["destructive"]), bool(legacy["external"]), {}, {}, true, legacyGrants ? 2 : 0};
        auto directories = legacy["directories"];
        mcpAutomaticCluster_ = persistentMcp_->present() ? persistentMcp_->automatic()
                                                       : clusterHostSettings_.role != cluster::HostRole::standalone;
        mcpRecoverClusterProject_ = persistentMcp_->automatic();
        const auto settings = clusterStorage_ / "mcp-read-startup.json";
        try
        {
            if (std::filesystem::exists(settings))
            {
                Json saved;
                if (!decode(juce::String::fromUTF8(cluster::detail::readPrivate(settings, false, 262144).c_str()), saved)
                    || !saved["enabled"].isBool())
                    throw std::runtime_error("Invalid local MCP settings");

                if (saved["sessionIdleMinutes"].isInt())
                    setMcpSessionTimeoutMinutes(int(saved["sessionIdleMinutes"]));

                if (saved.hasProperty("mode"))
                {
                    if (!saved["mode"].isInt() || int(saved["mode"]) < 0 || int(saved["mode"]) > 2
                        || !saved["automaticCluster"].isBool() || !saved["external"].isBool()
                        || !saved["destructive"].isBool() || !saved["directories"].isArray()
                        || saved["directories"].size() > 16)
                        throw std::runtime_error("Invalid local MCP policy");

                    startup.enabled = bool(saved["enabled"]);
                    startup.writeMode = int(saved["mode"]);
                    startup.allowEdit = startup.writeMode > 0;
                    startup.allowExternal = bool(saved["external"]);
                    startup.allowDestructive = bool(saved["destructive"]);
                    directories = saved["directories"];
                    mcpAutomaticCluster_ = bool(saved["automaticCluster"]);
                    if (saved["recoverClusterProject"].isBool())
                        mcpRecoverClusterProject_ = bool(saved["recoverClusterProject"]);
                }
                else if (!legacyGrants)
                    startup.enabled = bool(saved["enabled"]);
            }
        }
        catch (...)
        {
            startup = {false, false, false, false, {}, {}, true, 0};
            directories = Json{};
            mcpAutomaticCluster_ = mcpRecoverClusterProject_ = false;
            diagnostics::record("mcp", "MCP_SETTINGS_READ_FAILED");
        }

        if (directories.isArray())
            for (const auto& root : *directories.getArray())
                if (root.isString() && root.toString().length() <= 4096)
                    startup.directories.push_back(std::filesystem::u8path(root.toString().toStdString()));
        setPolicy(std::move(startup));

        clusterResume_ = mcpAutomaticCluster_ && clusterHostSettings_.role != cluster::HostRole::standalone;
        const auto network = clusterStorage_ / (clusterHostSettings_.role == cluster::HostRole::worker ? "worker-configuration.json" : "configuration.json");
        if (clusterResume_ && std::filesystem::exists(network))
            clusterService();
    }
}
cluster::Service& Bridge::clusterService()
{
    if(clusterStorage_.empty())throw std::runtime_error("Persistent local settings directory required for cluster activation");
    if(!cluster_){clusterJobs();clusterMasterSync();const bool worker=clusterHostSettings_.role==cluster::HostRole::worker;cluster_=std::make_unique<cluster::Service>(clusterStorage_,nodeId_,worker?cluster::Role::worker:cluster::Role::controller,clusterResume_,clusterSyncWire_,worker);}return *cluster_;
}
Json Bridge::clusterStatus()const
{
    auto status=cluster_?cluster_->status():cluster::disabledStatus(nodeId_);
    status.getDynamicObject()->setProperty("hostRole",cluster::hostRoleName(clusterHostSettings_.role));
    status.getDynamicObject()->setProperty("hostGeneration",id(clusterHostSettings_.generation));
    status.getDynamicObject()->setProperty("integratedWorker",clusterHostSettings_.role==cluster::HostRole::worker);
    const auto workers=clusterJobsStatus()["workers"];auto nodes=status["nodes"].clone();
    if(nodes.isArray())for(auto& node:*nodes.getArray())
    {
        Json capability=node["authenticatedCapabilities"].clone();
        const auto hello=capability.clone();bool resourcesReceived{};
        if(bool(node["online"]) && workers.isArray())for(const auto& row:*workers.getArray())if(row["nodeId"].toString()==node["nodeId"].toString())
        {
            const auto latest=row["capabilities"];
            if(latest["version"]==hello["version"] && latest["worker"]==hello["worker"] && latest["engineRevision"]==hello["engineRevision"] && encode(latest["c3Control"])==encode(hello["c3Control"]))
            {capability=latest.clone();resourcesReceived=latest["freeSlots"].isInt();}break;
        }
        const auto readiness=cluster::computeReadiness(node,capability);
        const bool compatible=bool(readiness["computeCompatible"]);
        auto* out=node.getDynamicObject();out->setProperty("compute",capability);out->setProperty("resourceAnnouncementReceived",resourcesReceived);
        for(const auto& property:readiness.getDynamicObject()->getProperties())out->setProperty(property.name,property.value);
        const bool syncReady=bool(readiness["authenticated"]) && clusterSyncWire_ && clusterSyncWire_->online(node["nodeId"].toString());
        out->setProperty("masterSyncReady",syncReady);out->setProperty("masterSyncState",syncReady?"Ready":bool(node["online"])?"Unavailable":"Offline");
        out->setProperty("workerSlots",compatible?int(capability["limits"]["slots"]):0);out->setProperty("freeWorkerSlots",compatible?int(capability["freeSlots"]):0);
    }
    status.getDynamicObject()->setProperty("nodes",nodes);
    status.getDynamicObject()->setProperty("projectControl",object({{"version",1},{"ownerNodeId",clusterHostSettings_.role==cluster::HostRole::master?nodeId_:clusterJobsStatus()["authority"]["owner"].toString()},{"hostEpoch",clusterControlEpoch_},{"projectRevision",id(commands_.snapshot().revision)},{"automaticFailover",false}}));
    return status;
}
juce::String Bridge::setClusterHostSettings(cluster::HostSettings next,const juce::String& expectedEpoch,bool confirmed)
{
    if(!confirmed)return "Local user confirmation required";
    if(expectedEpoch!=epoch_||next.generation!=clusterHostSettings_.generation)return "Stale role epoch or generation; refresh host status";
    cluster::HostSettings validated;
    if(!cluster::parseHostSettings(cluster::hostSettingsJson(next),validated)||validated.role!=next.role||next.generation==UINT64_MAX)return "Invalid host role or resource limits";
    if(clusterStorage_.empty())return "Persistent local settings required";
    if(clusterJobs_&&clusterJobs_->hasActiveJobs())return "Finish or cancel active offline jobs before changing role or limits";
    // Closing TLS first prevents new offers during the final idle check.
    if(cluster_)cluster_->stop();
    if(clusterJobs_&&clusterJobs_->hasActiveJobs()){cluster_.reset();clusterResume_=false;return "A job arrived during role preparation; finish it and retry";}
    try
    {
        ++next.generation;cluster::detail::secureDirectory(clusterStorage_);
        cluster::detail::writePrivate(clusterStorage_/"host-settings.json",encode(cluster::hostSettingsJson(next)).toStdString());
    }
    catch(...){cluster_.reset();clusterResume_=false;return "Cannot save host settings; network stopped";}
    cluster_.reset();clusterSync_.reset();clusterSyncWire_.reset();if(clusterJobs_)clusterJobs_->shutdown();clusterJobs_.reset();clusterJobOwners_.clear();
    clusterHostSettings_=next;clusterResume_=false;
    // All local MCP write leases and queued requests belong to the old epoch.
    setPolicy(policy_);clusterControlEpoch_=juce::Uuid().toString();return {};
}
juce::String Bridge::stopClusterWorker()
{
    if(clusterHostSettings_.role!=cluster::HostRole::worker)return "Select Worker-Host first";
    std::optional<cluster::Configuration> stopped;if(cluster_)stopped=cluster_->configuration();
    if(cluster_)cluster_->stop();cluster_.reset();
    clusterSync_.reset();clusterSyncWire_.reset();if(clusterJobs_)clusterJobs_->shutdown();clusterJobs_.reset();clusterResume_=false;
    try
    {
        // A normal application shutdown preserves the running preference.
        // The explicit Stop button must also remain stopped after a restart.
        // Read after joining the service so its last committed peer settings
        // cannot be overwritten by an older in-memory configuration snapshot.
        const auto path=clusterStorage_/"worker-configuration.json";
        if(std::filesystem::exists(path))
        {
            Json saved;cluster::Configuration current;
            if(juce::JSON::parse(juce::String::fromUTF8(cluster::detail::readPrivate(path,false,262144).c_str()),saved).failed() || !cluster::parseConfiguration(saved,current))return "Worker stopped; cannot read saved worker configuration";
            stopped=std::move(current);
        }
        if(stopped){stopped->enabled=false;cluster::detail::secureDirectory(clusterStorage_);cluster::detail::writePrivate(path,encode(cluster::configurationJson(*stopped)).toStdString());}
    }
    catch(...){return "Worker stopped; cannot save disabled startup state";}
    return {};
}
juce::String Bridge::setWorkerAudioOutput(int mode)
{
    if(mode<0 || mode>2 || clusterStorage_.empty())return juce::String::fromUTF8("Ungültiger lokaler Worker-Audioausgang.");
    auto next=clusterHostSettings_;next.workerAudioOutput=mode;
    try{cluster::detail::secureDirectory(clusterStorage_);cluster::detail::writePrivate(clusterStorage_/"host-settings.json",encode(cluster::hostSettingsJson(next)).toStdString());}
    catch(...){return "Worker-Audioausgang konnte nicht gespeichert werden.";}
    clusterHostSettings_=next;commands_.clusterAudioEngine().setWorkerAudioOutput(mode);return {};
}
Bridge::~Bridge(){shutdown();}
juce::String Bridge::setClusterCouplingStrategy(int mode)
{
    if(mode<0 || mode>2 || clusterStorage_.empty())return juce::String::fromUTF8("Ungültige Kopplungsstrategie.");
    auto next=clusterHostSettings_;next.couplingStrategy=mode;
    try{cluster::detail::secureDirectory(clusterStorage_);cluster::detail::writePrivate(clusterStorage_/"host-settings.json",encode(cluster::hostSettingsJson(next)).toStdString());}
    catch(...){return "Kopplungsstrategie konnte nicht gespeichert werden.";}
    clusterHostSettings_=next;if(clusterSync_)clusterSync_->setCouplingStrategy(mode);return {};
}
juce::String Bridge::pairedFingerprint(const juce::String& peer,bool authenticated) const
{
    if(!cluster_ || clusterHostSettings_.role!=cluster::HostRole::worker)return {};
    const auto configuration=cluster_->configuration();
    const auto found=std::find_if(configuration.peers.begin(),configuration.peers.end(),[&](const auto& p){return p.id==peer && p.enabled;});
    if(found==configuration.peers.end())return {};
    if(authenticated)
    {
        bool verified{};const auto nodes=clusterStatus()["nodes"];
        if(nodes.isArray())for(const auto& row:*nodes.getArray())
            if(row["nodeId"].toString()==peer && row["authenticatedNodeId"].toString()==peer && bool(row["online"]) && bool(row["trusted"]) && row["authenticatedRole"].toString()=="master" && bool(row["masterSyncReady"]))verified=true;
        if(!verified)return {};
    }
    return found->fingerprint.toLowerCase();
}
bool Bridge::bindingAuthorized(const juce::String& peer,const model::ClusterMasterLink& link,bool fresh) const
{return bindingPermissions_ && bindingPermissions_->allows(peer,pairedFingerprint(peer,true),link,fresh);}
bool Bridge::bindingOfferPreauthorized(const juce::String& offer)const
{
    if(clusterHostSettings_.role!=cluster::HostRole::worker || !clusterSync_)return false;
    const auto pending=clusterSync_->status()["offers"];
    if(pending.isArray())for(const auto& row:*pending.getArray())if(row["id"].toString()==offer)
    {
        const auto peer=row["peer"].toString(),pin=pairedFingerprint(peer,true);if(pin.isEmpty())return false;
        if(bindingPermissions_->createAllowed(peer,pin))return true;
        model::ClusterMasterLink link;link.id=offer.toStdString();link.masterNode=peer.toStdString();link.workerNode=nodeId_.toStdString();if(!unsignedId(row["masterTrack"],link.masterTrack))return false;
        return bindingPermissions_->allows(peer,pin,link,false);
    }
    return false;
}
void Bridge::rememberBinding(const juce::String& peer,const model::ClusterMasterLink& link)
{if(bindingPermissions_ && !bindingPermissions_->remember(peer,pairedFingerprint(peer,true),link))diagnostics::record("cluster", "BINDING_PERMISSION_SAVE_FAILED");}
bool Bridge::autoBindingPermission(const juce::String& peer) const
{return bindingPermissions_ && bindingPermissions_->createAllowed(peer,pairedFingerprint(peer,false));}
juce::String Bridge::setAutoBindingPermission(const juce::String& peer,bool allow,bool locallyConfirmed)
{
    if(!locallyConfirmed)return "Local user confirmation required";
    const auto pin=pairedFingerprint(peer,false);
    if(pin.isEmpty())return "Paired enabled master required";
    if(!bindingPermissions_->setCreate(peer,pin,allow))return "Cannot save binding permission";
    return {};
}
juce::String Bridge::revokeAutoBindingPermissions(bool locallyConfirmed)
{
    if(!locallyConfirmed)return "Local user confirmation required";
    return bindingPermissions_->revoke()?juce::String{}:juce::String("Cannot save binding revocation");
}
bool Bridge::updateWorkActive() const
{
    if(clusterJobs_ && clusterJobs_->hasActiveJobs())return true;
    if(std::any_of(jobs_.begin(),jobs_.end(),[](const auto& job){return !job.second->committed;}))return true;
    if(!clusterSync_)return false;
    const auto status=clusterSync_->status();
    const auto channels=status["channels"];
    if(const auto* rows=channels.getArray())
        for(const auto& row:*rows)if(bool(row["rendering"]))return true;
    return false;
}
bool Bridge::djPathAllowed(const std::filesystem::path& path,bool directory) const{return policy_.allowExternal && directoryAccess_ && directoryAccess_->allows(path,directory);}
void Bridge::setPolicy(Policy next)
{
    releaseSoundFontPreview();
    if(sampleCatalog_)sampleCatalog_->cancel();
    sampleOperationOwner_.clear();sampleOperationClient_.clear();
    if(sampleLibraryAccess_)sampleLibraryAccess_->revoke();
    if(clusterSync_)clusterSync_->hostResources().cancelLocalSoundFontAssignment();
    if(next.sessionGate){if(next.writeMode<0 || next.writeMode>2)next.writeMode=0;next.allowEdit=next.allowEdit && next.writeMode>0;}
    for(auto& [key,op]:hostOperations_)if(op.window)closeEditorOperation(op);
    hostOperations_.clear();
    discardKontaktLoad();
    if(directoryAccess_)directoryAccess_->revoke();if(exportDirectoryAccess_)exportDirectoryAccess_->revoke();
    // The legacy single-root member remains a source-compatible input for local
    // callers. The GUI always supplies the list and leaves that member empty.
    auto roots=next.directory.empty()?next.directories:std::vector<std::filesystem::path>{next.directory};
    directoryAccess_=std::make_shared<model::DirectoryAccess>(roots);
    sampleLibraryAccess_=std::make_shared<model::DirectoryAccess>(roots,true);
    next.directories=sampleLibraryAccess_->roots();
    if(sfJobPermit_)sfJobPermit_->store(false);
    if(sfJob_)if(auto* editor=commands_.soundFontEditorIfCreated();editor && editor->status().job==sfJob_)editor->cancel();sfJob_=0;sfJobClient_.clear();sfJobEpoch_.clear();sfJobPermit_.reset();
    if(djAutomixOwned_)if(auto* workspace=commands_.djWorkspaceIfCreated();workspace && workspace->automix().status().runToken==djAutomixOwned_)workspace->automix().stop();djAutomixOwned_=0;
    if(!djRecordingPath_.empty())if(auto* dj=commands_.djIfCreated();dj && dj->recordingPath()==djRecordingPath_)dj->stopRecording();djRecordingPath_.clear();
    if(djLibraryRevision_)if(auto* workspace=commands_.djWorkspaceIfCreated();workspace && workspace->library().snapshot()->revision==djLibraryRevision_)workspace->library().cancel();djLibraryRevision_=0;
    if(djJob_)if(auto* workspace=commands_.djWorkspaceIfCreated();workspace && workspace->status().job==djJob_)workspace->cancel();djJob_=0;djJobClient_.clear();djJobEpoch_.clear();
    accepting_=false;{std::lock_guard lock(queueMutex_);for(auto& p:queue_)p->finish(failure("permissions_changed","Local user changed Bridge permissions"));queue_.clear();}
    for(auto& [key,j]:jobs_)if(!j->committed)j->cancel();
    if(exportId_)commands_.cancelAudioExport(exportId_);exportClient_.clear();exportEpoch_.clear();exportId_=0;
    mcpPermissions_->policyChanged();policy_=std::move(next);epoch_=juce::Uuid().toString();writer_.clear();writerCredentialId_.clear();completed_.clear();completionOrder_.clear();consumed_.clear();inFlight_.clear();clients_.clear();connectedMcpClients_.clear();
    for(const auto& [id,owner]:analysisOwners_)commands_.analyzer().cancel(id);analysisOwners_.clear();
    if(clusterJobs_)for(const auto& [id,owner]:clusterJobOwners_)clusterJobs_->cancel(id);clusterJobOwners_.clear();
    if(!policy_.enabled)ipc_.stop();else if(!ipc_.running())policy_.enabled=ipc_.start([this](const Json& v,std::uint64_t pid){return post(v,std::chrono::seconds(3),pid)->wait();});
    accepting_=policy_.enabled;
    audit_.push_back(policy_.enabled?"Local user enabled/reconfigured Bridge":"Local user disabled Bridge");if(audit_.size()>32)audit_.pop_front();
}
bool Bridge::saveMcpSettings(bool automaticCluster, bool recoverClusterProject)
{
    mcpSettingsError_.clear();
    if (clusterStorage_.empty())
    {
        mcpSettingsError_ = "No local profile directory";
        return false;
    }
    const auto paths = McpProfile::make(McpProfile::readOnly, 0, policy_.directories)["roots"];
    const auto settings = object({{"enabled", policy_.enabled}, {"mode", policy_.sessionGate ? policy_.writeMode : 0},
        {"destructive", policy_.allowDestructive}, {"external", policy_.allowExternal}, {"directories", paths},
        {"automaticCluster", automaticCluster}, {"recoverClusterProject", recoverClusterProject},
        {"sessionIdleMinutes", mcpSessionTimeoutMinutes()}});
    try
    {
        cluster::detail::secureDirectory(clusterStorage_);
        cluster::detail::writePrivate(clusterStorage_ / "mcp-read-startup.json", encode(settings).toStdString());
    }
    catch (const std::exception& e)
    {
        mcpSettingsError_ = juce::String::fromUTF8(e.what());
        return false;
    }
    mcpAutomaticCluster_ = automaticCluster;
    if (mcpRecoverClusterProject_ != recoverClusterProject)
    {
        mcpRecoverClusterProject_ = recoverClusterProject;
        if (clusterSync_)
            clusterSync_->setAutomaticRecovery(recoverClusterProject);
    }
    return true;
}
int Bridge::mcpSessionTimeoutMinutes() const
{
    return mcpPermissions_->idleTimeoutMinutes();
}

void Bridge::setMcpSessionTimeoutMinutes(int minutes)
{
    mcpPermissions_->setIdleTimeoutMinutes(minutes);
}

bool Bridge::startMcpAccessPingListener()
{
    return accessPingIpc_.start([this](const Json& request, std::uint64_t)
    {
        if (!request.isObject() || request.getDynamicObject()->getProperties().size() != 1)
            return failure("invalid_request", "Invalid local access endpoint request");
        const auto command = request["command"].toString();
        if (command == mcpIdlePolicyCommand)
            return success(object({{"minutes", mcpSessionTimeoutMinutes()}}));
        if (command == managedMcp::readinessCommand)
            return success(object({{"enabled", accepting_.load(std::memory_order_acquire)}}));
        if (command != mcpAccessPingTool)
            return failure("invalid_request", "Invalid local access endpoint request");
        localMcpAccessPing_ = true;
        return success(object({{"dialog_requested", true}, {"session_registered", false},
            {"message", "If AI Bridge is disabled, enable it in the dialog. Send the access ping again to register your session."}}));
    }, LocalChannel::accessPing);
}

std::optional<juce::String> Bridge::takeMcpAccessPing()
{
    const auto now = std::chrono::steady_clock::now();
    if (now < nextMcpAccessPing_) return {};
    const bool local = localMcpAccessPing_.exchange(false);
    if (!pendingMcpAccessPing_ && !local) return {};
    nextMcpAccessPing_ = now + std::chrono::seconds(5);
    auto session = pendingMcpAccessPing_.value_or(juce::String{});
    pendingMcpAccessPing_.reset();
    return session;
}

Json Bridge::mcpPermissionStatus()
{
    syncHttpMcpContext();
    mcpPermissions_->generation(commands_.projectGeneration());
    auto status = mcpPermissions_->status();
    status.getDynamicObject()->setProperty("mode", policy_.writeMode);
    for (auto& session : *status["sessions"].getArray())
    {
        const auto identity = session[session["httpTransport"].toString().isEmpty() ? "stdioIdentity" : "httpIdentity"];
        const auto legacy = session["verifiedIdentity"];
        auto* fields = session.getDynamicObject();
        fields->setProperty("saved", persistentMcp_->hasClient(legacy) || identity["credentialState"].toString() == "active");
        fields->setProperty("persistentClientId", identity.isObject() ? identity["id"].toString() : verifiedClientId(legacy));
        fields->setProperty("savedGroups", identity.isObject() ? int(identity["groups"]) : int(persistentMcp_->clientGroups(legacy)));
    }
    return status;
}
bool Bridge::grantMcpSession(const juce::String& id,unsigned groups){mcpPermissions_->generation(commands_.projectGeneration());if(!policy_.sessionGate || policy_.writeMode!=2)return false;const auto status=mcpPermissions_->status();for(const auto& row:*status["sessions"].getArray())if(row["id"].toString()==id && (unsigned(int(row["groups"])) & ~groups)!=0){setPolicy(policy_);break;}return mcpPermissions_->grant(id,groups);}
bool Bridge::decideMcpOperation(const juce::String& id,bool allow){mcpPermissions_->generation(commands_.projectGeneration());return policy_.sessionGate && mcpPermissions_->decide(id,allow);}
Json Bridge::savedMcpStatus() const
{
    auto status=persistentMcp_->status().clone();
    status.getDynamicObject()->setProperty("stdioClients", persistentStdioMcp_->status(PersistentMcpCredentials::stdioReference));
    status.getDynamicObject()->setProperty("httpClients", persistentHttpMcp_->status(httpMcpContext().reference));
    status.getDynamicObject()->setProperty("automatic", mcpAutomaticCluster_);
    status.getDynamicObject()->setProperty("recoverClusterProject", mcpRecoverClusterProject_);
    for (auto& peer : *status["peers"].getArray())
    {
        const auto id = peer["peer"].toString();
        const auto pin = gatewayPeerFingerprint(id, false);
        peer.getDynamicObject()->setProperty("pinChanged", pin.isNotEmpty() && pin != peer["fingerprint"].toString());
        peer.getDynamicObject()->setProperty("active", gatewayPeerAllowed(id, unsigned(int(peer["groups"]))));
    }
    return status;
}

juce::String Bridge::configureHttpMcp(std::function<HttpMcpContext()> context)
{
    httpMcpContext_ = std::move(context);
    if (httpMcpProof_.isEmpty()) httpMcpProof_ = httpIdentity::randomKey();
    return httpMcpProof_;
}

Bridge::HttpMcpContext Bridge::httpMcpContext() const
{ return httpMcpContext_ ? httpMcpContext_() : HttpMcpContext{}; }

juce::String Bridge::issueHttpMcpKey()
{
    const auto context = httpMcpContext();
    if (!context.running || !httpIdentity::isReference(context.reference) || httpMcpProof_.isEmpty())
    {
        mcpClientError_ = "Start the writable, Bearer-authenticated loopback HTTP listener";
        return {};
    }
    const auto key = persistentHttpMcp_->issue(context.reference);
    mcpClientError_ = persistentHttpMcp_->error();
    return key;
}

juce::String Bridge::issueStdioMcpKey()
{
    const auto key = persistentStdioMcp_->issue(PersistentMcpCredentials::stdioReference);
    mcpClientError_ = persistentStdioMcp_->error();
    return key;
}

void Bridge::refreshMcpCredentialClient(const juce::String& id, const Json& identity, bool stdio)
{
    ++mcpAuthorityRevision_;
    if(kontakt8_->load && kontakt8_->load->principal==(stdio?"stdio:":"http:")+id)discardKontaktLoad();
    const auto sessions = mcpPermissions_->status()["sessions"];
    for (const auto& session : *sessions.getArray())
        if (session[stdio ? "stdioIdentity" : "httpIdentity"]["id"].toString() == id)
            releaseMcpClient(session["client"].toString());
    mcpPermissions_->updateCredentialClient(id,identity,!stdio);
}

void Bridge::syncHttpMcpContext()
{
    const auto reference = httpMcpContext().reference;
    if (httpMcpReference_ == reference) return;
    httpMcpReference_ = reference;
    const auto records = persistentHttpMcp_->status(reference);
    for (const auto& entry : *records.getArray()) refreshMcpCredentialClient(entry["id"].toString(),entry,false);
}

bool Bridge::saveHttpMcpGrant(const juce::String& id, const juce::String& session, unsigned groups,
                             unsigned features, bool destructive, bool external)
{
    return saveMcpCredentialGrant(id,session,groups,features,destructive,external,false);
}

bool Bridge::saveStdioMcpGrant(const juce::String& id, const juce::String& session, unsigned groups,
                               unsigned features, bool destructive, bool external)
{
    return saveMcpCredentialGrant(id,session,groups,features,destructive,external,true);
}

bool Bridge::saveMcpCredentialGrant(const juce::String& id, const juce::String& session, unsigned groups,
                                    unsigned features, bool destructive, bool external, bool stdio)
{
    const auto context = httpMcpContext();
    const auto reference = stdio ? juce::String(PersistentMcpCredentials::stdioReference) : context.reference;
    auto& store = stdio ? *persistentStdioMcp_ : *persistentHttpMcp_;
    const auto* identity = stdio ? "stdioIdentity" : "httpIdentity";
    const auto records = store.status(reference);
    for (const auto& entry : *records.getArray())
    {
        if (entry["id"].toString() != id) continue;
        const auto state = entry["credentialState"].toString();
        juce::String name;
        if (state == "pending")
        {
            const auto permissions = mcpPermissionStatus();
            for (const auto& row : *permissions["sessions"].getArray())
                if (row["id"].toString() == session && row[identity]["id"].toString() == id
                    && row[identity]["credentialState"].toString() == "pending"
                    && !bool(row["transportReadOnly"]) && (!stdio || mcpPermissions_->liveLocalSession(session)))
                    name = row["reportedName"].toString();
            if ((!stdio && !context.running) || name.isEmpty() || !policy_.enabled || !policy_.sessionGate || policy_.writeMode != 2)
            {
                mcpClientError_ = "Select the connected client presenting this key in DAW group mode";
                return false;
            }
        }
        if ((state != "active" && state != "pending") || groups == 0 || (groups & ~191u) || (features & ~31u))
        {
            mcpClientError_ = "Select a verified client and at least one action group";
            return false;
        }
        if (state == "pending" && !saveMcpSettings(mcpAutomaticCluster_,mcpRecoverClusterProject_))
        {
            mcpClientError_ = mcpSettingsError_;
            return false;
        }
        // A client grant narrows global permissions; its controls never enable
        // destructive or external operations for other Bridge users.
        const auto profile = McpProfile::make(McpProfile::custom,features,
            external ? policy_.directories : std::vector<std::filesystem::path>{});
        if (!store.saveGrant(id,reference,name,groups,profile,destructive,external))
        {
            mcpClientError_ = store.error();
            return false;
        }
        const auto updated = store.status(reference);
        for (const auto& row : *updated.getArray())
            if (row["id"].toString() == id) refreshMcpCredentialClient(id,row,stdio);
        mcpClientError_.clear();
        return true;
    }
    mcpClientError_ = "Unknown MCP client authorization";
    return false;
}

bool Bridge::revokeHttpMcpGrant(const juce::String& id)
{
    return revokeMcpCredentialGrant(id,false);
}

bool Bridge::revokeStdioMcpGrant(const juce::String& id)
{
    return revokeMcpCredentialGrant(id,true);
}

bool Bridge::revokeMcpCredentialGrant(const juce::String& id, bool stdio)
{
    auto& store = stdio ? *persistentStdioMcp_ : *persistentHttpMcp_;
    if (!store.revoke(id))
    {
        mcpClientError_ = store.error();
        return false;
    }
    const auto records = store.status(stdio ? juce::String(PersistentMcpCredentials::stdioReference) : httpMcpContext().reference);
    for (const auto& row : *records.getArray())
        if (row["id"].toString() == id) refreshMcpCredentialClient(id,row,stdio);
    mcpClientError_.clear();
    return true;
}
bool Bridge::saveMcpClient(const juce::String& session, unsigned groups, bool automatic)
{
    mcpClientError_ = "Select a verified client with a writable transport";
    const auto status = mcpPermissionStatus();
    for (const auto& row : *status["sessions"].getArray())
    {
        if (row["id"].toString() != session || bool(row["transportReadOnly"]) || row["httpTransport"].toString().isNotEmpty())
            continue;
        std::uint64_t pid{};
        if (!unsignedId(row["pid"], pid))
            return false;
        const auto identity = verifiedLocalClient(pid);
        if (!bool(identity["verified"]) || PersistentMcp::clientKey(identity) != PersistentMcp::clientKey(row["verifiedIdentity"]))
            return false;
        const auto roots = McpProfile::make(McpProfile::readOnly, 0, policy_.directories)["roots"];
        if (!persistentMcp_->saveClient(identity, groups, automatic,
                object({{"destructive", policy_.allowDestructive}, {"external", policy_.allowExternal}, {"directories", roots}})))
        {
            mcpClientError_ = persistentMcp_->lastError();
            return false;
        }
        auto policy = policy_;
        policy.enabled = policy.allowEdit = policy.sessionGate = true;
        policy.writeMode = 2;
        if (!policy_.enabled || !policy_.allowEdit || !policy_.sessionGate || policy_.writeMode != 2)
            setPolicy(std::move(policy));
        releaseMcpClient(row["client"].toString());
        (void)mcpPermissions_->grant(session, groups, true);
        mcpClientError_.clear();
        return true;
    }
    return false;
}

bool Bridge::grantMcpProfile(const juce::String& session,int profile,unsigned groups,unsigned features,bool persist,bool automatic)
{
    mcpClientError_ = "Invalid permission profile or action groups";
    if(profile<1 || profile>4 || (groups&~191u) || (features&~31u))return false;
    if(profile==1){groups=0;features=0;}else if(profile==2){groups=143;features=0;}else if(profile==3){groups=175;features|=7;}
    const auto status=mcpPermissionStatus();Json selected;
    for(const auto& row:*status["sessions"].getArray())if(row["id"].toString()==session){selected=row;break;}
    mcpClientError_ = "Select a current session on a transport that supports the requested profile";
    if(!selected.isObject() || (bool(selected["transportReadOnly"]) && profile!=1))return false;
    if (selected["httpTransport"].toString() == "loopback-http-session")
    {
        mcpClientError_ = "Token-free loopback sessions require approval for each exact operation";
        return false;
    }
    auto next=policy_;next.enabled=true;next.sessionGate=true;if(profile!=1){next.allowEdit=true;next.writeMode=2;}
    if (!selected["httpIdentity"].isObject() && !selected["stdioIdentity"].isObject())
    {
        if(features&8)next.allowExternal=true;
        if(features&16)next.allowDestructive=true;
    }
    const auto grant=McpProfile::make(profile,features,policy_.directories);
    if(persist)
    {
        mcpClientError_ = "Persistent permissions require a verified local client identity";
        std::uint64_t pid{};if(!unsignedId(selected["pid"],pid))return false;
        const auto identity=verifiedLocalClient(pid);
        if(!bool(identity["verified"]) || PersistentMcp::clientKey(identity)!=PersistentMcp::clientKey(selected["verifiedIdentity"]))return false;
        if(!persistentMcp_->saveClientProfile(identity,groups,grant,automatic,
                object({{"destructive",next.allowDestructive},{"external",next.allowExternal},{"directories",grant["roots"]}})))
        {
            mcpClientError_ = persistentMcp_->lastError();
            return false;
        }
    }
    if(next.enabled!=policy_.enabled || next.sessionGate!=policy_.sessionGate || next.allowEdit!=policy_.allowEdit || next.writeMode!=policy_.writeMode || next.allowExternal!=policy_.allowExternal || next.allowDestructive!=policy_.allowDestructive)setPolicy(next);
    releaseMcpClient(selected["client"].toString());
    const auto granted = mcpPermissions_->grantProfile(session,groups,grant,persist);
    mcpClientError_ = granted || persist ? juce::String{} : juce::String("The client session has ended");
    return granted || persist;
}

bool Bridge::revokeMcpSession(const juce::String& session)
{
    const auto status = mcpPermissionStatus();
    for (const auto& row : *status["sessions"].getArray())
        if (row["id"].toString() == session)
        {
            if(kontakt8_->load && kontakt8_->load->session==session)discardKontaktLoad();
            mcpPermissions_->revokeSession(session);
            releaseMcpClient(row["client"].toString());
            return true;
        }
    return false;
}

bool Bridge::revokeMcpClient(const juce::String& session)
{
    mcpClientError_ = "The client session has ended";
    const auto status = mcpPermissionStatus();
    for (const auto& row : *status["sessions"].getArray())
        if (row["id"].toString() == session)
        {
            if (!persistentMcp_->revokeClient(row["verifiedIdentity"]))
            {
                mcpClientError_ = persistentMcp_->lastError();
                return false;
            }
            if(kontakt8_->load && kontakt8_->load->principal=="local:"+verifiedClientId(row["verifiedIdentity"]))
                discardKontaktLoad();
            const auto identity = PersistentMcp::clientKey(row["verifiedIdentity"]);
            for (const auto& candidate : *status["sessions"].getArray())
                if (candidate["id"].toString() == session || (!identity.isEmpty() && PersistentMcp::clientKey(candidate["verifiedIdentity"]) == identity))
                {
                    mcpPermissions_->revokeSession(candidate["id"].toString());
                    releaseMcpClient(candidate["client"].toString());
                }
            mcpClientError_.clear();
            return true;
        }
    return false;
}
juce::String Bridge::editorSession(const Request& request)
{
    if(!policy_.enabled || !policy_.allowEdit) return {};
    return mcpPermissions_->editorSession(request,policy_.sessionGate?policy_.writeMode:1);
}

bool Bridge::editorTargetCurrent(const HostOperation& op) const
{
    return op.generation==commands_.projectGeneration() && !commands_.projectLifecycleLocked()
        && (op.kind=="local_editor" || (clusterSync_ && clusterSync_->remoteStatus()["view"].toString()==op.window->selectedView));
}

void Bridge::closeEditorOperation(HostOperation& op,bool dismiss)
{
    if(op.window->closed) return;
    op.window->closed=true;
    op.window->issuedFrame.reset();
    if(op.kind=="local_editor")
    {
        if(dismiss) commands_.dismissRemoteEditor(op.request.toStdString());
        else commands_.closeRemoteEditor(op.request.toStdString());
    }
    else if(clusterSync_ && op.editor.isNotEmpty()) clusterSync_->hostResources().closeEditor(op.editor);
}

void Bridge::releaseMcpClient(const juce::String& client)
{
    if(sfPreviewClient_==client)releaseSoundFontPreview();
    if(sfJobClient_==client)
    {
        if(sfJobPermit_)sfJobPermit_->store(false);
        if(auto* editor=commands_.soundFontEditorIfCreated();editor && editor->status().job==sfJob_)editor->cancel();
    }
    if(sampleCatalog_ && sampleOperationClient_==client)
    {sampleCatalog_->cancel();sampleOperationOwner_.clear();sampleOperationClient_.clear();}
    ++mcpAuthorityRevision_;
    if(writer_==client){writer_.clear();writerCredentialId_.clear();}
    for(auto& [key,op]:hostOperations_)if(op.window && op.client==client)closeEditorOperation(op);
    if(exportClient_==client){if(exportDirectoryAccess_)exportDirectoryAccess_->revoke();commands_.cancelAudioExport(exportId_);}
    for(auto& [id,job]:jobs_)if(job->client==client && !job->committed)job->cancel();
}
bool Bridge::saveMcpPeer(const juce::String& peer,unsigned groups,bool automatic,bool bindings)
{
    // The legacy bidirectional binding carries a complete musical snapshot.
    // It cannot enforce a partial musical mask; refuse partial gateway grants
    // rather than retaining a broader parallel write path. Files remain separate.
    mcpPeerError_.clear();
    if(!groups || (groups&~191u)){mcpPeerError_="Select at least one valid MCP action group";return false;}
    if(clusterHostSettings_.role==cluster::HostRole::worker && (groups&31u)!=31u){mcpPeerError_="A worker binding requires all musical groups (31)";return false;}
    const auto fingerprint=gatewayPeerFingerprint(peer,true);if(fingerprint.isEmpty()){mcpPeerError_="Target host is not currently authenticated with its pinned TLS identity";return false;}
    // A new H6 MCP-only host grant must never become legacy GUI consent on
    // restart. Mark the GUI store at this explicit local write, not during reads.
    if(!remotePermissions_->finishMigration()){mcpPeerError_="Cannot persist separation from remote GUI permissions";return false;}
    const bool oldBindings=autoBindingPermission(peer);
    if(clusterHostSettings_.role==cluster::HostRole::worker){const auto error=setAutoBindingPermission(peer,bindings,true);if(error.isNotEmpty()){mcpPeerError_=error;return false;}}
    auto roots=array();for(const auto& p:policy_.directories){const auto utf=p.u8string();roots.append(juce::String::fromUTF8(reinterpret_cast<const char*>(utf.data()),int(utf.size())));}
    const auto previous=persistentMcp_->peerGroups(peer,fingerprint);
    if(!persistentMcp_->savePeer(peer,fingerprint,groups,automatic,object({{"destructive",policy_.allowDestructive},{"external",policy_.allowExternal},{"directories",roots}}))){mcpPeerError_=persistentMcp_->lastError();if(clusterHostSettings_.role==cluster::HostRole::worker)(void)setAutoBindingPermission(peer,oldBindings,true);return false;}
    if(previous&~groups)setPolicy(policy_);return true;
}
bool Bridge::revokeMcpPeer(const juce::String& peer)
{
    mcpPeerError_.clear();
    // Revocation needs no online peer and never changes independent GUI consent.
    if(!persistentMcp_->revokePeer(peer)){mcpPeerError_=persistentMcp_->lastError();return false;}
    setPolicy(policy_);return true;
}
bool Bridge::revokeSavedMcp()
{
    const auto saved=persistentMcp_->revoke();const auto bindings=bindingPermissions_->revoke();
    const auto httpSaved = persistentHttpMcp_->revokeAll();
    const auto stdioSaved = persistentStdioMcp_->revokeAll();
    const auto stdioRecords = persistentStdioMcp_->status(PersistentMcpCredentials::stdioReference);
    for (const auto& entry : *stdioRecords.getArray()) refreshMcpCredentialClient(entry["id"].toString(),entry,true);
    const auto records = persistentHttpMcp_->status(httpMcpContext().reference);
    for (const auto& row : *records.getArray()) refreshMcpCredentialClient(row["id"].toString(),row,false);
    auto policy=policy_;policy.allowEdit=false;policy.writeMode=0;policy.allowExternal=false;policy.allowDestructive=false;policy.directory.clear();policy.directories.clear();setPolicy(std::move(policy));
    mcpAutomaticCluster_ = mcpRecoverClusterProject_ = false;
    if(clusterSync_)clusterSync_->setAutomaticRecovery(false);
    const auto settingsSaved = clusterStorage_.empty() || saveMcpSettings(false, false);
    // Stop every authenticated control path, including existing legacy bindings,
    // and discard their pending mailboxes. Revoking only the gateway mask would
    // leave the older bidirectional binding as a parallel controller write path.
    bool stopped=true;clusterResume_=false;
    if(cluster_)
    {
        auto config=cluster_->configuration();config.enabled=false;
        // Invalidate authorization and queues synchronously before the network
        // thread applies the disabled configuration. Keep the service object
        // alive so UI references and a later explicit local regrant stay valid.
        if(clusterSyncWire_)for(const auto& peer:config.peers)clusterSyncWire_->disconnected(peer.id);
        stopped=cluster_->configure(config);if(!stopped)cluster_->stop();
    }
    return saved && bindings && httpSaved && stdioSaved && stopped && settingsSaved;
}
juce::String Bridge::gatewayPeerFingerprint(const juce::String& peer,bool authenticated)const
{
    if(!cluster_ || clusterHostSettings_.role==cluster::HostRole::standalone || peer==nodeId_)return {};
    const auto config=cluster_->configuration();const auto at=std::find_if(config.peers.begin(),config.peers.end(),[&](const auto& row){return row.id==peer && row.enabled;});if(at==config.peers.end())return {};
    if(authenticated)
    {
        const auto role=clusterHostSettings_.role==cluster::HostRole::worker?"master":"worker";bool verified{};const auto nodes=clusterStatus()["nodes"];
        if(nodes.isArray())for(const auto& row:*nodes.getArray())if(row["nodeId"].toString()==peer && row["authenticatedNodeId"].toString()==peer && row["authenticatedRole"].toString()==role && bool(row["trusted"]) && bool(row["online"]) && clusterSyncWire_ && clusterSyncWire_->online(peer))verified=true;
        if(!verified)return {};
    }
    return at->fingerprint.toLowerCase();
}
bool Bridge::gatewayPeerAllowed(const juce::String& peer,unsigned groups)const
{
    if(groups && (!policy_.enabled || !policy_.allowEdit))return false;
    if((groups&~255u) || (groups&64u) && !policy_.allowDestructive)return false;
    const auto fingerprint=gatewayPeerFingerprint(peer,true);const auto ordinary=groups&191u;
    return fingerprint.isNotEmpty() && (persistentMcp_->peerGroups(peer,fingerprint)&ordinary)==ordinary;
}
Json Bridge::remotePermissionStatus() const
{
    auto rows=remotePermissions_->status();for(auto& row:*rows.getArray())row.getDynamicObject()->setProperty("active",remoteViewAllowed(row["peer"].toString()));return rows;
}
bool Bridge::remoteViewAllowed(const juce::String& peer)const
{const auto pin=gatewayPeerFingerprint(peer,true);return pin.isNotEmpty() && remotePermissions_->view(peer,pin);}
bool Bridge::remotePeerAllowed(const juce::String& peer,unsigned groups)const
{const auto pin=gatewayPeerFingerprint(peer,true);return pin.isNotEmpty() && remotePermissions_->allows(peer,pin,groups);}
bool Bridge::setRemotePermission(const juce::String& peer,bool view,unsigned groups,bool persist,bool restore)
{const auto pin=gatewayPeerFingerprint(peer,true);return pin.isNotEmpty() && remotePermissions_->set(peer,pin,view,groups,persist,restore);}
bool Bridge::revokeRemotePermission(const juce::String& peer)
{const auto pin=gatewayPeerFingerprint(peer,false);return pin.isNotEmpty() && remotePermissions_->revoke(peer,pin);}
void Bridge::revokeMcpSessions(){(void)revokeSavedMcp();}
void Bridge::shutdown(){accessPingIpc_.stop();if(clusterSync_)clusterSync_->prepareShutdown();if(cluster_)cluster_->stop();Policy off;setPolicy(off);if(clusterJobs_)clusterJobs_->shutdown();}
std::shared_ptr<Pending> Bridge::post(const Json& j,std::chrono::milliseconds deadline,std::uint64_t peerPid)
{
    auto pending=std::make_shared<Pending>();juce::String error;
    if(!parseRequest(j,pending->request_,error)){pending->finish(failure("invalid_request",error));return pending;}
    pending->request_.peerPid=peerPid;
    pending->deadline_=std::chrono::steady_clock::now()+std::clamp(deadline,std::chrono::milliseconds(1),std::chrono::milliseconds(3000));
    std::lock_guard lock(queueMutex_);if(!accepting_)pending->finish(failure("bridge_disabled","Enable AI Bridge in OpenDAW Options > KI / MCP"));
    else if(queue_.size()>=maxQueueSize)pending->finish(failure("queue_full","Bounded control queue is full"));else queue_.push_back(pending);return pending;
}
void Bridge::remember(const juce::String& key,const Json& response){completed_[key]=response;completionOrder_.push_back(key);if(completionOrder_.size()>128){completed_.erase(completionOrder_.front());completionOrder_.pop_front();}}
void Bridge::pump(std::size_t maximum)
{
    syncHttpMcpContext();
    commands_.pollDspTelemetry();
    if(policy_.enabled)observeDspTransition();
    commands_.clusterAudioEngine().setWorkerAudioOutput(clusterHostSettings_.role==cluster::HostRole::worker?clusterHostSettings_.workerAudioOutput:1);
    if(clusterSync_)clusterSync_->pump();
    if(clusterSync_)
    {
        const auto state=clusterSync_->remoteStatus();const auto result=state["commandResult"];
        if(result.isObject())for(auto& [key,op]:hostOperations_)
            if((op.kind=="c310" || op.kind=="gateway") && op.ownerResult.isVoid() && op.generation==commands_.projectGeneration() && op.peer==state["peer"].toString() && op.view==state["view"].toString() && op.request==result["request"].toString())op.ownerResult=result["reply"].clone();
    }
    for(auto& [key,op]:hostOperations_)
        if(op.window && !op.window->closed && !editorTargetCurrent(op)) closeEditorOperation(op);
    mcpPermissions_->generation(commands_.projectGeneration());
    const auto now=std::chrono::steady_clock::now();
    for (const auto& client : mcpPermissions_->reapDisconnected())
    {
        releaseMcpClient(client);
        connectedMcpClients_.erase(client);
        clients_.erase(client);
    }
    std::erase_if(connectedMcpClients_,[&](const auto& row)
    {
        if(now-row.second < std::chrono::minutes(mcpSessionTimeoutMinutes()) || mcpPermissions_->hasClient(row.first))return false;
        releaseMcpClient(row.first);
        clients_.erase(row.first);
        return true;
    });
    ++pumpSerial_;maximum=std::min(maximum,std::size_t(8));
    for(std::size_t i=0;i<maximum;++i)
    {
        std::shared_ptr<Pending> p;{std::lock_guard lock(queueMutex_);if(queue_.empty())break;p=std::move(queue_.front());queue_.pop_front();}
        bool expired{};{std::lock_guard lock(p->mutex_);expired=p->cancelled_||std::chrono::steady_clock::now()>p->deadline_;if(!expired)p->executing_=true;}
        if(expired){p->finish(failure("cancelled","Request cancelled or expired before dispatch"));continue;}
        auto& r=p->request_;
        const bool remote=remoteMcp(r);
        if(r.name==closeRemoteMcp)
        {
            if(mcpPermissions_->closeSession(r,true))
            {
                releaseMcpClient(r.clientId);
                connectedMcpClients_.erase(r.clientId);
                clients_.erase(r.clientId);
            }
            p->finish(success(object({})));
            continue;
        }
        const auto stdioCredential = r.session["stdioCredential"].toString();
        if (r.session.hasProperty("stdioCredential"))
            r.session.getDynamicObject()->removeProperty("stdioCredential");
        const bool dspRead=dspTool(r.name) && !dspWriteTool(r.name);
        const auto identity=remote || dspRead || stdioCredential.isNotEmpty()?Json{}:verifiedLocalClient(r.peerPid);
        if(persistentMcp_->clientGroups(identity))
        {
            const auto stable=verifiedClientId(identity);if(stable.isNotEmpty()){r.clientId=stable;r.durableIdentity=true;}
        }
        if (r.name == closeLocalMcp)
        {
            if (mcpPermissions_->closeSession(r,false))
            {
                releaseMcpClient(r.clientId);
                connectedMcpClients_.erase(r.clientId);
                clients_.erase(r.clientId);
            }
            p->finish(success(object({})));
            continue;
        }
        if(update::pending()){p->finish(failure("update_pending","The OpenDAW installation is being updated"));continue;}
        juce::String credentialWriter;
        bool invalidStdioCredential{}, invalidHttpCredential{};
        if (!remote && stdioCredential.isNotEmpty())
        {
            const auto reference = PersistentMcpCredentials::stdioReference;
            const auto verifier = r.peerPid ? httpIdentity::verifier(stdioCredential) : juce::String{};
            auto verified = persistentStdioMcp_->identify(verifier,reference);
            const auto state = verified["credentialState"].toString();
            invalidStdioCredential = state != "active" && state != "pending";
            if (!invalidStdioCredential)
            {
                persistentStdioMcp_->touch(verified["id"].toString());
                verified = persistentStdioMcp_->identify(verifier,reference);
            }
            r.session.getDynamicObject()->setProperty("verifiedStdio",verified);
            if (state == "active") credentialWriter = "stdio:" + verified["id"].toString();
        }
        if (const auto authorization = r.session["httpAuthorization"]; authorization.isObject())
        {
            const auto proof = authorization["proof"].toString();
            r.session.getDynamicObject()->removeProperty("httpAuthorization");
            if (httpMcpProof_.isEmpty() || !r.peerPid || !httpIdentity::isDigest(proof)
                || mbedtls_ct_memcmp(proof.toRawUTF8(),httpMcpProof_.toRawUTF8(),64) != 0)
            {
                p->finish(failure("permission_denied","HTTP client identity requires the trusted managed listener"));
                continue;
            }
            const auto context = httpMcpContext();
            const auto verified = persistentHttpMcp_->identify(authorization["verifier"].toString(),
                context.running && authorization["reference"].toString() == context.reference
                    ? context.reference : juce::String{});
            r.session.getDynamicObject()->setProperty("verifiedHttp",verified);
            const auto state = verified["credentialState"].toString();
            invalidHttpCredential = state != "active" && state != "pending";
            if (state == "active") credentialWriter = verified["id"].toString();
            if (!invalidHttpCredential) persistentHttpMcp_->touch(verified["id"].toString());
        }
        r.instrumentEditing=!dspRead && policy_.sessionGate && policy_.writeMode==2 && mcpPermissions_->canEditInstruments(r);
        Json response;auto effective=*tool(r.name);effective.access=effectiveToolAccess(effective,r.arguments,r.instrumentEditing);
        // Keep the published definition and the worker gateway conservative.
        // Only this message-thread owner can authorize a clean local switch.
        const bool clearsProject=r.name=="new_project" || r.name=="song_new" || r.name=="close_project";
        r.cleanProjectSwitch=clearsProject
            && !coordinatedProject() && !commands_.snapshot().dirty;
        if(r.cleanProjectSwitch)effective.access&=~destructive;
        const auto* t=&effective;
        const auto key=r.clientId+":"+(!r.durableIdentity && policy_.sessionGate?juce::String(r.peerPid)+":"+r.session["token"].toString()+":":juce::String{})+r.requestId;
        const auto fingerprint=r.durableIdentity?encode(object({{"command",r.name},{"arguments",r.arguments}})):encode(requestJson(r));
        if(!policy_.enabled)response=failure("bridge_disabled","Bridge disabled");
        else if(!clients_.contains(r.clientId)&&clients_.size()>=32)response=failure("client_limit","Local client table is full; reset permissions in DAW");
        else
        {
            clients_[r.clientId]=std::chrono::steady_clock::now();
            if(remote || (r.peerPid && r.session.isObject()))connectedMcpClients_[r.clientId]=clients_[r.clientId];
            if(dspRead && !invalidStdioCredential && !invalidHttpCredential)
                mcpPermissions_->touchDspReader(r);
            const auto session = dspRead ? juce::String{} : mcpPermissions_->observe(r);
            if(retiredLightGuideTool(r.name))response=dispatchStyle(r);
            else if(dspWriteTool(r.name) && !policy_.sessionGate)
                response=failure("permission_denied","Global DSP changes require verified local approval");
            else if(t->access&&remote&&!policy_.sessionGate)response=failure("permission_denied","HTTP(S) writes require session-gated DAW permissions");
            else if(t->access && !remote && stdioCredential.isNotEmpty() && !policy_.sessionGate)
                response=failure("permission_denied","Credential-based STDIO writes require session-gated DAW permissions");
            else if((t->access || dspTool(r.name) || r.name == mcpAccessPingTool)&&invalidStdioCredential)response=failure("stdio_client_credential_invalid",
                "STDIO client key is unknown, revoked or expired; enroll a new key in OpenDAW");
            else if((t->access || dspTool(r.name) || r.name == mcpAccessPingTool)&&invalidHttpCredential)response=failure("http_client_credential_invalid",
                "HTTP client key is unknown, revoked, expired or belongs to an old listener token; enroll a new key in OpenDAW");
            else if(r.name == mcpAccessPingTool)
            {
                if (session.isEmpty())
                    response = failure("no_session", "Send the access ping from an active MCP session");
                else
                {
                    pendingMcpAccessPing_ = session;
                    response = success(object({{"dialog_requested", true}, {"session_registered", true},
                        {"session_id", session}, {"session_idle_minutes", mcpSessionTimeoutMinutes()}}));
                }
            }
            else if(t->access&&r.epoch!=epoch_)response=failure("stale_epoch","Permissions changed; read application info again");
            else if(t->access&&completed_.contains(key)){const auto cached=completed_.at(key);response=cached["fingerprint"].toString()==fingerprint?cached["response"]:failure("request_id_conflict","Request ID already belongs to a different command");}
            else if(t->access&&inFlight_.contains(key))response=inFlight_.at(key)==fingerprint?
                failure("request_running","Request is already running; query with the same request ID"):
                failure("request_id_conflict","Request ID already belongs to a different command");
            else if(t->access&&consumed_.contains(key))response=failure("request_expired","Consumed request ID is outside result retention; it will not be executed again");
            else if(t->access&&(!policy_.allowEdit||((t->access&destructive)&&!policy_.allowDestructive && !(policy_.sessionGate && policy_.writeMode==2 && mcpPermissions_->profileAutomatic(r,*t)))||((t->access&external)&&!policy_.allowExternal)))response=McpProfile::denied(!policy_.allowEdit?"DAW_write_mode":(t->access&external)&&!policy_.allowExternal?"file_access_in_approved_folders":"destructive_permission");
            else if(t->access && djTool(r.name) && [&]{std::uint64_t expected{};return !unsignedId(r.arguments["expected_dj_revision"],expected) || expected!=(commands_.djIfCreated()?commands_.djIfCreated()->status().revision:0);}())response=failure("stale_dj_revision","DJ settings changed; refresh get_dj_status before editing");
            else if(t->access&&writer_.isNotEmpty()&&writer_!=r.clientId && (credentialWriter.isEmpty() || credentialWriter!=writerCredentialId_))response=failure("writer_conflict","Another local client owns the write lease; reset it in DAW Options");
            else if(r.revision&&*r.revision!=commands_.snapshot().revision)response=failure("stale_revision","Project changed; refresh state before editing");
            else if(t->access&&consumed_.size()>=1024)response=failure("request_limit","Idempotency table full; reset permissions in the DAW to start a new epoch");
            else
            {
                const auto authorization=t->access && policy_.sessionGate?mcpPermissions_->authorize(r,*t,policy_.writeMode,commands_.snapshot().revision,commands_.projectGeneration()):Json{};
                if(authorization.isObject())response=authorization;else
                {
                r.dspApproved=dspWriteTool(r.name) && policy_.sessionGate;
                r.projectDiscardApproved=clearsProject && policy_.sessionGate && policy_.allowDestructive && (t->access&destructive);
                if(t->access)
                {
                    if (!McpPermissions::onlyExactApproval(r))
                    {
                        writer_=r.clientId;
                        writerCredentialId_=credentialWriter;
                    }
                    consumed_.insert(key);
                    inFlight_.emplace(key,fingerprint);
                }
                try{model::DirectoryAccess::Scope access(policy_.allowExternal && (r.name=="soundfont_file" || r.name=="open_style" || r.name=="save_style" || djTool(r.name))?directoryAccess_:nullptr);response=dispatch(r);}catch(const std::bad_alloc&){response=failure("allocation_failure","Command allocation failed");}catch(...){response=failure("internal_error","Command failed safely");}
                if(t->access)
                {
                    if(r.epoch==epoch_)
                    {
                        inFlight_.erase(key);
                        remember(key,object({{"fingerprint",fingerprint},{"response",response}}));
                    }
                }
                }
            }
        }
        if(r.name=="host_import_audio" && response.isObject())
        {
            const auto code=response["code"].toString();
            if(code=="permission_denied" || code=="approval_required" || code=="path_denied")
            {
                const auto source=std::filesystem::u8path(r.arguments["path"].toString().toStdString());
                const auto folder=source.parent_path().u8string();
                auto decision=response["missing_group"];
                if(decision.isVoid())decision=code;
                response.getDynamicObject()->setProperty("file_access",object({
                    {"decision",decision},{"required_group","files"},{"target_host",r.arguments["host_id"]},
                    {"source_host",nodeId_},{"source_folder",juce::String::fromUTF8(reinterpret_cast<const char*>(folder.c_str()))},
                    {"access","read"},{"requires_exact_operation_approval",decision.toString()=="explicit_file_operation" || code=="approval_required"}}));
            }
        }
        if(response.isObject()){response.getDynamicObject()->setProperty("api_version",apiVersion);response.getDynamicObject()->setProperty("request_id",r.requestId);response.getDynamicObject()->setProperty("revision",id(commands_.snapshot().revision));response.getDynamicObject()->setProperty("bridge_epoch",epoch_);}
        if(response.isObject() && djTool(r.name))response.getDynamicObject()->setProperty("dj_revision",id(commands_.djIfCreated()?commands_.djIfCreated()->status().revision:0));
        const auto credentialAudit = r.session[remote ? "verifiedHttp" : "verifiedStdio"]["id"].toString();
        audit_.push_back(r.name+": "+(bool(response["ok"])?"ok":response["code"].toString())
            +(credentialAudit.isNotEmpty() ? (remote ? " | HTTP " : " | STDIO ")+credentialAudit : juce::String{}));
        if(audit_.size()>32)audit_.pop_front();
        if(encode(response).getNumBytesAsUTF8()>localReplyLimit(r.name)-512)response=failure("response_limit","Response exceeds the bounded transport budget; use smaller pages");p->finish(std::move(response));
    }
    pollKontakt8();pollJobs();if(auto* workspace=commands_.djWorkspaceIfCreated())workspace->tick();
}
Json Bridge::execute(const control::Command& c,const Request& r){return result(commands_.execute(c,r.revision));}
bool Bridge::coordinatedProject() const
{
    return commands_.clusterProject()->identity.type==model::ProjectType::cluster
        || (clusterSync_ && clusterSync_->status()["channels"].size()>0);
}
Json Bridge::startNewProject(const Request& r)
{
    // Both checks and install run within one message-thread dispatch. The
    // recording/export services are started by that same owner.
    if(const auto blocker=commands_.projectSwitchBlocker(true);!blocker.empty())
        return failure("busy",juce::String::fromUTF8(blocker.c_str()));
    if(std::any_of(jobs_.begin(),jobs_.end(),[](const auto& job){return !job.second->committed;}))
        return failure("busy","A project file operation is active");
    if(clusterJobs_ && clusterJobs_->hasActiveJobs())
        return failure("busy","A cluster offline job is active");
    if(commands_.snapshot().dirty && !r.projectDiscardApproved)
        return failure("permission_denied","Save the project or approve this specific discard in OpenDAW");
    return execute(control::NewProject{},r);
}
std::optional<control::TrackSummary> Bridge::track(std::uint64_t id)const{for(std::size_t at=0;;){const auto p=commands_.tracks(at,64);for(const auto& t:p.items)if(t.id==id)return t;if(!p.nextOffset)break;at=*p.nextOffset;}return {};}
Json Bridge::transport()const
{
    const auto e=commands_.engineTelemetry();const auto at=static_cast<model::Tick>(std::clamp(e.positionTicks,0.0,double(model::maxTimelineTicks)));
    const auto meter=commands_.musicalMeter(at);
    const auto region=commands_.loopRegion();
    const bool explicitOut=commands_.sharedTimeline().region.out>0;
    const bool recording=commands_.midiRecordingStatus().recording || commands_.audioRecordingStatus().busy || commands_.arrangerStatus().recording;
    const char* stopReason="none";
    switch(commands_.lastStopReason())
    {
        case engine::TransportStopReason::none:break;
        case engine::TransportStopReason::requested:stopReason="requested";break;
        case engine::TransportStopReason::outMarker:stopReason="out_marker";break;
        case engine::TransportStopReason::timelineLimit:stopReason="timeline_limit";break;
        case engine::TransportStopReason::engineFault:stopReason="engine_fault";break;
    }
    auto& audio=commands_.clusterAudioEngine();
    const auto requested=audio.requestedStop(),applied=audio.completedStop();
    const auto stream=audio.clusterStream().stats();
    const auto stop=object({{"requested",id(requested)},{"host_applied",id(applied)},
        {"status",requested==0?"idle":applied<requested?"pending":"applied"},
        {"active_notes_at_stop",int(audio.stoppedNotes())},{"active_notes",double(e.activeVoices)},
        {"host_pedals_reset",requested!=0 && applied==requested},
        {"pending_live_midi",double(audio.pendingMidiInput())},
        {"cluster_buffered_frames",double(stream.bufferedFrames)},{"cluster_discarded_blocks_total",id(stream.discardedOnReset)},
        {"output_peak",double(std::max(e.peakLeft,e.peakRight))}});
    return object({{"stop",stop},{"metronome",commands_.metronomeEnabled()},{"metronomeLocalOutput",commands_.metronomeLocalOutput()},
        {"playing",e.playing},{"recording",recording},{"prepared",e.prepared},{"tick",e.positionTicks},
        {"tempo",commands_.musicalTempo(at)},{"position",position(commands_.musicalPosition(at))},
        {"timecode",juce::String(commands_.timecode(at))},{"seconds",commands_.songSeconds(at)},
        {"meter_numerator",meter.numerator},{"meter_denominator",meter.denominator},
        {"in_tick",double(region.in)},{"out_tick",double(region.out)},{"out_marker_set",explicitOut},
        {"loop_enabled",region.loop},{"auto_stop_at_out",commands_.clusterAudioEngine().effectiveAutoStopAtOut()},
        {"auto_stop_preference",commands_.autoStopAtOut()},{"last_stop_reason",stopReason}});
}
Json Bridge::dispatch(const Request& r)
{
    using namespace control;const auto& a=r.arguments;const auto& n=r.name;const auto s=commands_.snapshot();
    if(n=="song_new" && !coordinatedProject())return startNewProject(r);
    if(n=="soundfont_import_samples" || n=="soundfont_editor_preview")
        return dispatchPhase5(r);
    if(n=="list_sample_libraries" || n=="get_sample_library_info" || n=="get_sample_index_status"
        || n=="scan_sample_library" || n=="cancel_sample_scan" || n=="search_samples"
        || n=="get_sample_info" || n=="analyze_sample")return dispatchSampleTools(r);
    if(n.contains("_sampler_"))if(auto sampler=dispatchSamplerTools(r);!sampler.isVoid())return sampler;
    if(dspTool(n))return dispatchDsp(r);
    if(n.startsWith("kontakt8_"))return dispatchKontakt8(r);
    if(n.contains("_vst3_"))return dispatchVst3Presets(r);
    if(auto reply=dispatchHotfix2(r);!reply.isVoid())return reply;
    if(auto reply=dispatchC310(r);!reply.isVoid())return reply;
    if(n.startsWith("cluster_") || n.startsWith("song_") || n.startsWith("host_") || n.startsWith("soundfont_") && n!="soundfont_file" || n.startsWith("plugin_"))return dispatchC39(r);
    if(coordinatedProject())
    {
        Request alias=r;
        if(n=="new_project")alias.name="song_new";else if(n=="open_project")alias.name="song_open";else if(n=="save_project")alias.name="song_save";else if(n=="save_project_as")alias.name="song_save_as";
        if(alias.name!=n)return dispatchC39(alias);
    }
    if(n=="list_cluster_jobs"||n=="get_cluster_job"||n=="get_cluster_worker_capabilities"||n=="submit_cluster_analysis"||n=="submit_cluster_render"||n=="cancel_cluster_job"||n=="get_cluster_job_result"||n=="retry_cluster_job_locally")return dispatchCluster(r);
    const auto at=a.hasProperty("offset")?std::size_t(int(a["offset"])):0;const auto limit=a.hasProperty("limit")?std::size_t(int(a["limit"])):maxPageSize;
    std::optional<std::uint64_t> rev;if(a.hasProperty("revision"))rev=numberId(a,"revision");
    if(n=="list_approved_directories")
    {
        if(rev && *rev!=s.revision)return failure("stale_revision","Project changed; refresh directory page");
        if(!policy_.allowExternal)return failure("permission_denied","Directory discovery requires External permission");
        auto items=array();const auto& roots=policy_.directories;const auto end=std::min(roots.size(),at+limit);
        for(auto i=at;i<end;++i){const auto u=roots[i].u8string();items.append(object({{"path",juce::String::fromUTF8(reinterpret_cast<const char*>(u.c_str()))},{"available",directoryAccess_->allows(roots[i],true)}}));}
        return success(object({{"items",items},{"count",int(roots.size())},{"session_only",true},{"next_offset",end<roots.size()?Json(int(end)):Json()}}));
    }
    if(n=="get_submix_group")
    {
        const auto group=track(numberId(a,"group_id"));if(!group || group->kind!=model::TrackKind::submix)return failure("not_found","Submix not found");
        auto out=trackJson(*group);auto members=array();
        for(std::size_t offset=0;;){const auto rows=commands_.tracks(offset,64);for(const auto& t:rows.items)if(t.submixId==group->id)members.append(id(t.id));if(!rows.nextOffset)break;offset=*rows.nextOffset;}
        out.getDynamicObject()->setProperty("member_ids",members);return success(out);
    }
    if(n=="create_submix_group" || n=="update_submix_group")
    {
        ConfigureSubmix edit;edit.group=n=="update_submix_group"?numberId(a,"group_id"):0;
        if(n=="update_submix_group" && !edit.group)return failure("not_found","Submix not found");
        if(a.hasProperty("name"))edit.name=text(a,"name");if(a.hasProperty("colour"))edit.colour=static_cast<std::uint32_t>(double(a["colour"]));if(a.hasProperty("index"))edit.index=std::size_t(int(a["index"]));
        if(a["track_ids"].isArray())for(const auto& value:*a["track_ids"].getArray()){std::uint64_t member{};unsignedId(value,member);edit.members.push_back(member);}
        if(a.hasProperty("volume"))edit.volume=double(a["volume"]);if(a.hasProperty("pan"))edit.pan=double(a["pan"]);if(a.hasProperty("mute"))edit.mute=bool(a["mute"]);if(a.hasProperty("solo"))edit.solo=bool(a["solo"]);
        const auto changed=commands_.execute(edit,r.revision);if(!changed.ok())return result(changed);
        auto out=trackJson(*track(changed.id));auto members=array();for(const auto member:edit.members)members.append(id(member));out.getDynamicObject()->setProperty("assigned_member_ids",members);return success(out);
    }
    if(n=="edit_submix")
    {
        const auto action=a["action"].toString();
        if(action=="create" && a.hasProperty("name"))return execute(AddTrack{model::TrackKind::submix,a["name"].toString().toStdString()},r);
        if(action=="assign" && a.hasProperty("track_id") && a.hasProperty("group_id"))return execute(MixerTransaction{{SetSubmixParent{numberId(a,"track_id"),numberId(a,"group_id")}}},r);
        if(action=="collapse" && a.hasProperty("group_id") && a.hasProperty("collapsed"))return execute(MixerTransaction{{SetSubmixCollapsed{numberId(a,"group_id"),bool(a["collapsed"])}}},r);
        if(action=="move" && a.hasProperty("track_id") && a.hasProperty("index"))return execute(MixerTransaction{{MoveTrack{numberId(a,"track_id"),std::size_t(int(a["index"]))}}},r);
        if((action=="dissolve" || action=="remove") && a.hasProperty("group_id"))
        {
            if(!policy_.allowDestructive && !(policy_.sessionGate && policy_.writeMode==2 && mcpPermissions_->profileAutomatic(r,*tool(r.name))))return failure("permission_denied","Removing a bus requires an authorized music profile or Destructive permission");
            const auto group=track(numberId(a,"group_id"));if(!group || group->kind!=model::TrackKind::submix)return failure("not_found","Submix not found");
            const auto info=commands_.channelAutomation(group->id).info;
            if(action=="dissolve" && (info.effectCount || std::any_of(info.pointCount.begin(),info.pointCount.end(),[](auto count){return count!=0;})))return failure("group_processing_present","Dissolve would discard bus FX or automation. Use action remove explicitly; member tracks are always retained, and Undo restores the entire bus.");
            return execute(DeleteTrack{group->id},r);
        }
        return failure("invalid_arguments","Unknown submix action or missing fields");
    }
    if(djTool(n))return dispatchDj(r);
    if(auto response=dispatchPhase5(r);!response.isVoid())return response;
    if(n=="list_track_fx" || n=="get_track_fx" || n=="list_available_fx_plugins" || n=="add_track_fx" || n=="remove_track_fx" || n=="replace_track_fx" || n=="move_track_fx" || n=="set_track_fx_bypass" || n=="get_track_fx_parameters" || n=="get_track_fx_state")return dispatchTrackFx(r);
    if(n=="start_midi_audio_diagnosis" || n=="get_midi_audio_diagnosis" || n=="get_analyzer_capabilities" || n=="start_audio_analysis" || n=="start_midi_analysis" || n=="start_combined_analysis" || n=="get_analysis_status" || n=="get_analysis_summary" || n=="list_analysis_findings" || n=="get_analysis_finding" || n=="get_track_audio_metrics" || n=="get_harmony_analysis" || n=="get_frequency_conflicts" || n=="cancel_analysis" || n=="get_analysis_series")return dispatchAnalyzer(r);
    if(n=="list_selected_clips" || n=="get_clip_editing_info" || n=="move_midi_clip" || n=="move_audio_clip" || n=="resize_midi_clip" || n=="resize_audio_clip" || n=="delete_midi_clip" || n=="delete_audio_clip" || n=="copy_clips" || n=="cut_clips" || n=="paste_clips" || n=="duplicate_clips" || n=="edit_clips")return dispatchClips(r);
    if(n=="list_automation_targets" || n=="list_automation_points" || n=="add_automation_point" || n=="update_automation_point" || n=="remove_automation_point" || n=="set_automation_points")return dispatchAutomation(r);
    if(n=="get_automation_curve_types")
    {
        auto types=array();for(unsigned i=0;i<model::automationCurveTypeCount;++i)types.append(object({{"curve_type",int(i)},{"name",model::automationShapeName(static_cast<model::AutomationCurveType>(i))},{"curve_amount",1.0}}));return success(object({{"items",types}}));
    }
    if(n=="list_automation_segments" || n=="get_automation_segment" || n=="set_automation_segment_curve")
    {
        const auto channel=numberId(a,"channel_id"),slot=numberId(a,"slot_id");const auto target=static_cast<model::AutomationTarget>(a.hasProperty("target")?int(a["target"]):0);const auto parameter=text(a,"parameter");
        if(slot && parameter.empty())return failure("invalid_arguments","A plugin slot requires a stable parameter ID");
        if(n=="set_automation_segment_curve")
        {
            const auto first=numberId(a,"first_point_id"),last=numberId(a,"last_point_id");const auto type=static_cast<model::AutomationCurveType>(int(a["curve_type"]));
            if(slot)return execute(PluginTransaction{{SetPluginSegmentCurve{slot,parameter,first,last,type}}},r);
            return execute(MixerTransaction{{SetAutomationSegmentCurve{channel,target,first,last,type}}},r);
        }
        auto convert=[](const AutomationSegment& seg){return object({{"first_point_id",id(seg.first.id)},{"last_point_id",id(seg.last.id)},{"start_tick",double(seg.first.tick)},{"end_tick",double(seg.last.tick)},{"start_value",seg.first.value},{"end_value",seg.last.value},{"curve_type",int(seg.first.curveType)},{"curve_amount",seg.first.curveAmount},{"curve_name",model::automationShapeName(seg.first.curveType)}});};
        if(n=="list_automation_segments")return page(commands_.automationSegments(channel,target,slot,parameter,at,limit,rev),convert);
        for(std::size_t offset=0;;){const auto p=commands_.automationSegments(channel,target,slot,parameter,offset,128,rev);if(!p.result.ok())return result(p.result);for(const auto& seg:p.items)if(seg.first.id==numberId(a,"first_point_id"))return success(convert(seg));if(!p.nextOffset)break;offset=*p.nextOffset;}
        return failure("not_found","Adjacent automation segment not found");
    }
    if(n=="get_metronome")return success(object({{"enabled",commands_.metronomeEnabled()},{"local_output",commands_.metronomeLocalOutput()},{"count_in_supported",false}}));
    if(n=="set_metronome")return execute(SetMetronome{bool(a["enabled"])},r);
    if(n=="set_metronome_output")return execute(SetMetronomeOutput{bool(a["local"])},r);
    if(n=="set_auto_stop_at_out")return execute(SetAutoStopAtOut{bool(a["enabled"])},r);
    if(n=="close_project")return coordinatedProject()?dispatchC39(r):startNewProject(r);
    if(n=="save_project_copy")
    {
        if(coordinatedProject())return failure("cluster_song_rejected","Use the coordinated Save As command to save all song participants");
        return beginFile(r);
    }
    if(n=="get_project_path")
    {
        if(s.filePath.empty())return success(object({{"path",Json()}}));
        if(!policy_.allowExternal || (policy_.sessionGate && !(unsigned(int(mcpPermissions_->current(r,policy_.writeMode)["groups"]))&McpPermissions::files)))
            return failure("permission_denied","Project paths require the file access grant");
        if(!directoryAccess_->allows(s.filePath) || !mcpPermissions_->canReadKontaktContent(r,s.filePath))
            return failure("path_denied","The project path is outside approved directories");
        const auto path=s.filePath.u8string();
        return success(object({{"path",juce::String::fromUTF8(reinterpret_cast<const char*>(path.c_str()))}}));
    }
    if(n=="stop_isolated_plugin")
        return execute(PluginAction{PluginActionKind::stopIsolated,numberId(a,"slot_id")},r);
    if(n=="retry_plugin_slot")
    {
        const auto slot=numberId(a,"slot_id");
        const auto project=commands_.clusterProject();
        const auto found=std::find_if(project->plugins.begin(),project->plugins.end(),[&](const auto& item){return item.id==slot;});
        if(found==project->plugins.end())return failure("not_found","Plugin slot not found");
        return execute(PluginTransaction{{RelinkPlugin{slot,found->description}}},r);
    }
    for(std::size_t i=89;i<tools().size();++i)if(n==tools()[i].name)return dispatchStyle(r);
    if(n=="get_application_info"){const auto permission=policy_.sessionGate?mcpPermissions_->current(r,policy_.writeMode):object({});return success(object({{"name","OpenDAW"},{"version",build::productVersion},{"api_version",apiVersion},{"project_format",int(projectFormatVersion)},{"compatible_formats","1-"+juce::String(projectFormatVersion)},{"bridge_epoch",epoch_},{"client_id",r.clientId},{"write_owner",writer_},{"tool_count",int(tools().size())},{"active_tool_count",int(tools().size())-4},{"unsupported_tool_count",4},{"access",object({{"read",policy_.enabled},{"edit",policy_.allowEdit && (!policy_.sessionGate || bool(permission["write_authorized"]))},{"destructive",policy_.allowDestructive},{"external",policy_.allowExternal},{"directory_selected",!policy_.directories.empty()},{"directory_count",int(policy_.directories.size())}})},{"mcp_permissions",permission},{"cluster_mode",clusterStatus()["state"].toString().toLowerCase()},{"cluster_status",clusterStatus()},{"cluster_readiness",object({{"status","offline_c2_available"},{"local_node",cluster::serialize(cluster::localNode(nodeId_))},{"project_format",int(projectFormatVersion)},{"offline_rendering","soundfont_sampler_audio_complete_graph"},{"analysis_jobs","external_audio"},{"network_audio",false},{"automatic_services",false},{"plan","docs/OPENDAW_CLUSTER_C2_ARCHITECTURE.md"}})}}));}
    if(n=="get_project_info")return success(object({{"name",juce::String::fromUTF8(s.projectDisplayName().c_str())},{"modified",s.dirty},{"revision",id(s.revision)},{"track_count",int(s.trackCount)},{"clip_count",int(s.clipCount)},{"note_count",int(s.noteCount)},{"can_undo",s.canUndo},{"can_redo",s.canRedo},{"transport",transport()}}));
    if(n=="get_project_modified_state")return success(object({{"modified",s.dirty}}));
    if(n=="get_arranger_status"||n=="get_arranger_chord")
    {
        const auto state=commands_.arrangerStatus();const auto& config=commands_.arrangerSettings();auto parts=array();for(std::size_t i=0;i<config.style.parts.size();++i)parts.append(object({{"part",int(i)},{"name",juce::String::fromUTF8(config.style.parts[i].name.c_str())},{"track_id",id(config.parts[i].trackId)},{"volume",config.parts[i].volume},{"enabled",config.parts[i].enabled},{"notes",id(state.activity[i])}}));
        return success(object({{"enabled",config.enabled},{"running",state.running},{"sync_armed",state.syncArmed},{"style_id",juce::String::fromUTF8(config.style.id.c_str())},{"section",int(state.section)},{"section_name",model::arrangerSectionName(state.section)},{"pending_section",state.pending},{"variation",state.variation},{"root",state.chord.root},{"chord_type",int(state.chord.type)},{"chord_suffix",model::chordSuffix(state.chord.type)},{"bass",state.chord.bass},{"chord_valid",state.chord.valid},{"ambiguous",state.chord.ambiguous},{"held",state.chordHeld},{"chord_low",config.low},{"chord_high",config.high},{"recording",state.recording},{"take_ready",state.takeReady},{"capture_failed",state.captureFailed},{"recorded_events",id(state.recordedEvents)},{"error_code",state.error},{"song_tick",state.tick},{"parts",parts}}));
    }
    if(n=="list_arranger_styles"){auto items=array();for(const auto& style:commands_.arrangerStyles())items.append(object({{"id",juce::String::fromUTF8(style.id.c_str())},{"name",juce::String::fromUTF8(style.name.c_str())},{"category",juce::String::fromUTF8(style.category.c_str())},{"default_tempo",style.tempo},{"numerator",4},{"denominator",4}}));return success(object({{"items",items}}));}
    if(n=="load_arranger_style")
    {if(bool(a["new_parts"])&&commands_.arrangerSettings().style.id==text(a,"style_id"))return execute(LoadArrangerStyle{{},true},r);for(const auto& style:commands_.arrangerStyles())if(style.id==text(a,"style_id")){if(!contained(style.path,commands_.arrangerStyleDirectory())&&(!policy_.allowExternal||!djPathAllowed(style.path)))return failure("path_denied","User styles require external permission and an approved directory");if(!contained(style.path,commands_.arrangerStyleDirectory())){model::DirectoryAccess::Scope access(directoryAccess_);const auto pin=model::DirectoryAccess::pinRead(style.path);return execute(LoadArrangerStyle{style.path,bool(a["new_parts"])},r);}return execute(LoadArrangerStyle{style.path,bool(a["new_parts"])},r);}return failure("not_found","Style ID not present in local catalog");}
    if(n=="set_arranger_mode"||n=="set_arranger_chord_control_region"||n=="set_arranger_variation"||n=="set_arranger_part_volume"||n=="set_arranger_volume")
    {
        auto settings=commands_.arrangerSettings();
        if(n=="set_arranger_mode")settings.enabled=bool(a["enabled"]);
        if(n=="set_arranger_chord_control_region"){settings.low=int(a["low"]);settings.high=int(a["high"]);if(a.hasProperty("input_channel"))settings.inputChannel=int(a["input_channel"]);if(a.hasProperty("hold_last"))settings.holdLast=bool(a["hold_last"]);if(a.hasProperty("stop_on_release"))settings.stopOnRelease=bool(a["stop_on_release"]);}
        if(n=="set_arranger_variation")settings.variation=int(a["variation"]);
        if(n=="set_arranger_volume")settings.volume=double(a["volume"]);
        if(n=="set_arranger_part_volume"){const int part=int(a["part"]);if(part>=int(settings.style.parts.size()))return failure("not_found","Arranger part absent");settings.parts[part].volume=double(a["volume"]);if(a.hasProperty("enabled"))settings.parts[part].enabled=bool(a["enabled"]);}
        return execute(ArrangerEdit{settings},r);
    }
    if(n=="set_arranger_part_instrument")
    {const auto& settings=commands_.arrangerSettings();const int part=int(a["part"]);if(part>=int(settings.style.parts.size()))return failure("not_found","Arranger part absent");auto mapped=r;mapped.name="assign_soundfont_instrument";mapped.arguments=object({{"track_id",id(settings.parts[part].trackId)},{"font_id",id(numberId(a,"soundfont_id"))},{"bank",a["bank"]},{"program",a["program"]}});return dispatch(mapped);}
    if(n=="commit_arranger_to_midi")
    {const auto result=commands_.execute(CommitArrangerToMidi{},r.revision);if(!result.ok())return bridge::result(result);const auto info=commands_.arrangerCommitInfo();return success(object({{"clips",int(info.clips)},{"generated_notes",int(info.generatedNotes)},{"input_notes",int(info.inputNotes)},{"controller_events",int(info.controllerEvents)},{"keyboard_notes",int(info.keyboardNotes)}}));}
    const std::array<std::pair<const char*,engine::ArrangerOperation>,10> arrangerActions{{{"arranger_start",engine::ArrangerOperation::start},{"arranger_stop",engine::ArrangerOperation::stop},{"arranger_sync_start",engine::ArrangerOperation::syncStart},{"arranger_trigger_intro",engine::ArrangerOperation::intro},{"arranger_trigger_fill",engine::ArrangerOperation::fill},{"arranger_trigger_break",engine::ArrangerOperation::breakSection},{"arranger_trigger_ending",engine::ArrangerOperation::ending},{"arranger_record_start",engine::ArrangerOperation::captureStart},{"arranger_record_stop",engine::ArrangerOperation::captureStop},{"discard_arranger_take",engine::ArrangerOperation::discardTake}}};
    for(const auto& [name,operation]:arrangerActions)if(n==name)return execute(ArrangerAction{operation},r);
    if(n=="get_keyboard_performance_status")return success(object({{"enabled",commands_.keyboardPerformance().enabled},{"name",juce::String::fromUTF8(commands_.keyboardPerformance().name.c_str())},{"zone_limit",int(model::maxKeyboardZones)},{"zone_count",int(commands_.keyboardPerformance().zones.size())},{"recording_strategy","one armed target after zone mapping, before track transpose"}}));
    if(n=="list_keyboard_zones")
    {
        auto items=array();for(const auto& z:commands_.keyboardPerformance().zones)items.append(object({{"zone_id",id(z.id)},{"track_id",id(z.trackId)},{"name",juce::String::fromUTF8(z.name.c_str())},{"enabled",z.enabled},{"low",z.low},{"high",z.high},{"octave",z.octave},{"transpose",z.transpose},{"volume",z.volume},{"pan",z.pan},{"velocity_low",z.velocityLow},{"velocity_high",z.velocityHigh},{"velocity_curve",int(z.curve)},{"velocity_gain",z.velocityGain},{"fixed_velocity",z.fixedVelocity},{"input_channel",z.inputChannel},{"output_channel",z.outputChannel}}));return success(object({{"items",items}}));
    }
    if(n=="list_performance_presets"){auto items=array();for(const auto& name:commands_.performancePresets())items.append(juce::String::fromUTF8(name.c_str()));return success(object({{"items",items}}));}
    if(n=="set_keyboard_mode" || n=="create_keyboard_zone" || n=="update_keyboard_zone" || n=="delete_keyboard_zone" || n=="set_keyboard_split")
    {
        KeyboardCommand c;using A=KeyboardCommand::Action;
        if(n=="set_keyboard_mode"){c.action=A::mode;c.enabled=bool(a["enabled"]);}
        else if(n=="set_keyboard_split"){c.action=A::split;c.split=int(a["note"]);}
        else if(n=="create_keyboard_zone"){c.action=A::create;c.zone.name=text(a,"name");c.zone.trackId=numberId(a,"track_id");}
        else
        {
            const auto& zones=commands_.keyboardPerformance().zones;auto z=std::find_if(zones.begin(),zones.end(),[&](const auto& z){return z.id==numberId(a,"zone_id");});if(z==zones.end())return failure("not_found","Keyboard zone not found");c.zone=*z;c.action=n=="delete_keyboard_zone"?A::remove:A::update;
            if(a.hasProperty("name"))c.zone.name=text(a,"name");if(a.hasProperty("enabled"))c.zone.enabled=bool(a["enabled"]);
            if(a.hasProperty("low"))c.zone.low=int(a["low"]);if(a.hasProperty("high"))c.zone.high=int(a["high"]);
            if(a.hasProperty("octave"))c.zone.octave=int(a["octave"]);if(a.hasProperty("transpose"))c.zone.transpose=int(a["transpose"]);
            if(a.hasProperty("volume"))c.zone.volume=double(a["volume"]);if(a.hasProperty("pan"))c.zone.pan=double(a["pan"]);
            if(a.hasProperty("velocity_low"))c.zone.velocityLow=int(a["velocity_low"]);if(a.hasProperty("velocity_high"))c.zone.velocityHigh=int(a["velocity_high"]);
            if(a.hasProperty("velocity_curve"))c.zone.curve=static_cast<model::VelocityCurve>(int(a["velocity_curve"]));if(a.hasProperty("velocity_gain"))c.zone.velocityGain=int(a["velocity_gain"]);
            if(a.hasProperty("fixed_velocity"))c.zone.fixedVelocity=int(a["fixed_velocity"]);if(a.hasProperty("input_channel"))c.zone.inputChannel=int(a["input_channel"]);if(a.hasProperty("output_channel"))c.zone.outputChannel=int(a["output_channel"]);
        }
        return execute(c,r);
    }
    if(n=="save_performance_preset" || n=="load_performance_preset" || n=="rename_performance_preset" || n=="duplicate_performance_preset")
    {
        using A=PerformancePreset::Action;const auto action=n=="save_performance_preset"?A::save:n=="load_performance_preset"?A::load:n=="rename_performance_preset"?A::rename:A::duplicate;
        return execute(PerformancePreset{action,text(a,"name"),text(a,"new_name")},r);
    }
    if(n=="get_loop_region"){const auto region=commands_.loopRegion();return success(object({{"in_tick",double(region.in)},{"out_tick",double(region.out)},{"loop_enabled",region.loop},{"content_end_tick",double(commands_.songContentEnd())},{"capture_suspends_loop",true}}));}
    if(n=="set_loop_region")return execute(SetLoopRegion{tick(a,"in_tick"),tick(a,"out_tick")},r);
    if(n=="set_loop_enabled")return execute(SetLoopEnabled{bool(a["enabled"])},r);
    if(n=="get_song_metadata")
    {
        const auto& metadata=commands_.songMetadata();const auto values=model::metadataFields(metadata);auto out=object({});auto truncated=array();
        if(a.hasProperty("field"))
        {
            const auto field=text(a,"field");const auto it=std::find_if(model::songMetadataKeys.begin(),model::songMetadataKeys.end(),[&](const char* key){return field==key;});if(it==model::songMetadataKeys.end())return failure("invalid_arguments","Unknown metadata field");
            const auto value=juce::String::fromUTF8(values[std::size_t(it-model::songMetadataKeys.begin())]->c_str());const int offset=a.hasProperty("offset")?int(a["offset"]):0,limit=a.hasProperty("limit")?int(a["limit"]):1024;if(offset>value.length())return failure("invalid_arguments","Metadata offset exceeds field length");
            out=object({{"field",juce::String(field)},{"value",value.substring(offset,offset+limit)},{"characters",value.length()},{"next_offset",offset+limit<value.length()?Json(offset+limit):Json{}}});
        }
        else
        {
            for(std::size_t i=0;i<values.size();++i){const auto value=juce::String::fromUTF8(values[i]->c_str());out.getDynamicObject()->setProperty(model::songMetadataKeys[i],value.substring(0,1024));if(value.length()>1024)truncated.append(model::songMetadataKeys[i]);}
            out.getDynamicObject()->setProperty("truncated_fields",truncated);
        }
        out.getDynamicObject()->setProperty("cover",metadata.cover?object({{"present",true},{"mime",juce::String(metadata.cover->mime())},{"bytes",double(metadata.cover->data().size())},{"width",int(metadata.cover->width())},{"height",int(metadata.cover->height())}}):object({{"present",false}}));return success(out);
    }
    if(n=="set_song_metadata")
    {
        auto metadata=commands_.songMetadata();const auto fields=model::metadataFields(metadata);for(std::size_t i=0;i<fields.size();++i)if(a.hasProperty(model::songMetadataKeys[i]))*fields[i]=text(a,model::songMetadataKeys[i]);if(bool(a["clear_cover"]))metadata.cover.reset();return execute(SetSongMetadata{std::move(metadata)},r);
    }
    if(n=="get_export_formats")
    {
        auto formats=array();formats.append(object({{"format","wav"},{"available",true},{"rates",Json(juce::Array<Json>{44100,48000,96000})},{"bits",Json(juce::Array<Json>{16,24,32})},{"channels",Json(juce::Array<Json>{1,2})},{"tags","UTF-8 RIFF INFO: title/artist/album/date/genre/track/comment/copyright; player compatibility varies"},{"cover",false}}));
        formats.append(object({{"format","flac"},{"available",true},{"rates",Json(juce::Array<Json>{44100,48000,96000})},{"bits",Json(juce::Array<Json>{16,24})},{"channels",Json(juce::Array<Json>{1,2})},{"compression_min",0},{"compression_max",8},{"tags","Vorbis Comments"},{"cover",true}}));
        formats.append(object({{"format","mp3"},{"available",engine::mp3EncoderAvailable()},{"encoder","LAME encoder DLL"},{"rates",Json(juce::Array<Json>{44100,48000})},{"bitrates",Json(juce::Array<Json>{128,192,256,320})},{"vbr_quality_min",0},{"vbr_quality_max",9},{"channels",Json(juce::Array<Json>{2})},{"tags","ID3v2.3 UTF-16"},{"cover",true},{"gapless","Xing/Info + LAME delay/padding; decoder support required"}}));return success(object({{"formats",formats},{"cover_max_bytes",int(model::maxCoverBytes)},{"default_stem_processing","track"},{"overwrite",false}}));
    }
    if(n=="list_exportable_tracks")return page(commands_.tracks(at,limit,rev),trackJson);
    if(n=="export_audio" || n=="export_stems")
    {
        engine::AudioExportOptions options;options.path=std::filesystem::u8path(text(a,"path"));options.allowedDirectory=directoryAccess_->rootFor(options.path);options.directoryAccess=std::make_shared<model::DirectoryAccess>(directoryAccess_->roots());
        options.sourceDirectoryAccess=sampleLibraryAccess();
        if(!djPathAllowed(options.path))return failure("path_denied","Export path outside user-approved local folder");
        const auto format=a.hasProperty("format")?juce::String(text(a,"format")).toLowerCase():juce::String("wav");
        if(format=="wav")options.format=engine::AudioExportFormat::wave;else if(format=="flac")options.format=engine::AudioExportFormat::flac;else if(format=="mp3")options.format=engine::AudioExportFormat::mp3;else return failure("invalid_arguments","Supported formats: wav/flac/mp3");
        options.stems=n=="export_stems";
        if(!options.stems && juce::String(options.path.extension().string()).toLowerCase()!=engine::exportExtension(options.format))return failure("invalid_path","Extension must match export format");
        options.channels=a.hasProperty("channels")?unsigned(int(a["channels"])):2;
        options.mp3Bitrate=a.hasProperty("bitrate")?unsigned(int(a["bitrate"])):320;options.mp3Vbr=bool(a["vbr"]);options.mp3VbrQuality=a.hasProperty("vbr_quality")?unsigned(int(a["vbr_quality"])):2;options.flacCompression=a.hasProperty("flac_compression")?unsigned(int(a["flac_compression"])):5;
        if(options.stems)
        {
            if(a.hasProperty("track_ids"))for(const auto& item:*a["track_ids"].getArray()){std::uint64_t value;if(!unsignedId(item,value) || !value)return failure("invalid_arguments","Invalid track ID");options.tracks.push_back(value);}
            const auto processing=a.hasProperty("processing")?text(a,"processing"):std::string("track");if(processing=="dry")options.stemProcessing=engine::StemProcessing::dry;else if(processing=="track")options.stemProcessing=engine::StemProcessing::track;else if(processing=="master")options.stemProcessing=engine::StemProcessing::master;else return failure("invalid_arguments","Stem processing: dry/track/master");
            options.respectMuteSolo=a.hasProperty("respect_mute_solo")?bool(a["respect_mute_solo"]):true;
        }
        options.region=bool(a["region"]);options.sampleRate=a.hasProperty("sample_rate")?unsigned(int(a["sample_rate"])):48000;
        const int bits=a.hasProperty("bits")?int(a["bits"]):24;if((bits!=16 && bits!=24 && bits!=32) || (options.sampleRate!=44100 && options.sampleRate!=48000 && options.sampleRate!=96000))return failure("invalid_arguments","Supported rates: 44100/48000/96000; bits: 16/24/32");
        options.encoding=bits==16?engine::WaveEncoding::pcm16:bits==24?engine::WaveEncoding::pcm24:engine::WaveEncoding::float32;
        if((options.format==engine::AudioExportFormat::flac && bits==32) || (options.format==engine::AudioExportFormat::mp3 && (options.sampleRate>48000 || options.channels!=2 || (options.mp3Bitrate!=128 && options.mp3Bitrate!=192 && options.mp3Bitrate!=256 && options.mp3Bitrate!=320))))return failure("invalid_arguments","Unsupported format options");
        options.tailSeconds=a.hasProperty("tail_seconds")?double(a["tail_seconds"]):commands_.exportTailSeconds();options.realtimePacing=a.hasProperty("realtime_pacing")?bool(a["realtime_pacing"]):!commands_.pluginSlots(0,1).items.empty();
        const auto started=commands_.execute(ExportAudio{options});if(!started.ok())return result(started);
        exportDirectoryAccess_=options.directoryAccess;exportId_=started.id;exportClient_=r.clientId;exportEpoch_=epoch_;
        return success(object({{"operation_id",id(exportId_)},{"status","pending"}}));
    }
    if(n=="get_export_status" || n=="cancel_export")
    {
        const auto operation=numberId(a,"operation_id");
        if(!operation || operation!=exportId_ || exportClient_!=r.clientId || exportEpoch_!=epoch_)return failure("not_found","Export not found for this client");
        auto status=commands_.audioExportStatus();if(status.id!=operation)return failure("not_found","Export replaced by a local operation");
        if(n=="cancel_export")return result(commands_.execute(CancelAudioExport{operation}));
        auto files=array();for(const auto& name:status.result.files)files.append(juce::String::fromUTF8(name.c_str()));
        return success(object({{"operation_id",id(operation)},{"files",files},{"stems",status.options.stems},{"channels",int(status.options.channels)},{"sample_rate",int(status.options.sampleRate)},{"status",status.running?"running":status.result.cancelled?"cancelled":status.result.ok?"completed":"failed"},
            {"progress_unit",status.options.stems?"normalized_stem_units":"rendered_frames"},{"file_count",int(status.result.files.size())},{"encoder_delay",int(status.result.encoderDelay)},{"encoder_padding",int(status.result.encoderPadding)},{"completed_frames",id(status.completedFrames)},{"total_frames",id(status.totalFrames)},{"frames",id(status.result.frames)},{"peak",status.result.peak},{"clipped_samples",id(status.result.clippedSamples)},
            {"ok",status.done && status.result.ok},{"code",status.running?"running":status.result.cancelled?"cancelled":status.result.ok?"ok":"render_failed"},
            {"reason",status.done && !status.result.ok && !status.result.cancelled?
                juce::String(status.result.failure.empty()?"invalid_export_options":status.result.failure):juce::String{}}}));
    }
    if(n=="get_transport")return success(transport());
    if(n=="new_project")return startNewProject(r);
    if(n=="open_project"||n=="save_project"||n=="save_project_as"||n=="import_midi_song")return beginFile(r);
    if(n=="play")return execute(Play{},r);if(n=="stop")return execute(Stop{},r);if(n=="set_song_position")return execute(Seek{tick(a,"tick")},r);if(n=="set_tempo")return execute(SetTempo{double(a["bpm"])},r);
    if(n=="get_tempo_map")return page(commands_.tempoMap(at,limit,rev),[](const auto& x){return object({{"tick",double(x.tick)},{"bpm",60000000.0/x.microseconds}});});
    if(n=="get_time_signature_map")return page(commands_.meterMap(at,limit,rev),[](const auto& x){return object({{"tick",double(x.tick)},{"numerator",x.meter.numerator},{"denominator",x.meter.denominator}});});
    if(n=="list_tracks")return page(commands_.tracks(at,limit,rev),trackJson);
    if(n=="get_track"||n=="get_track_instrument")
    {
        const auto t=track(numberId(a,"track_id"));if(!t)return failure("not_found","Track not found");auto value=trackJson(*t);auto plugins=array();
        const auto statuses=commands_.pluginStatuses();
        const auto progress=commands_.pluginLoadProgress();
        for(std::size_t offset=0;;){auto p=commands_.pluginSlots(offset,64);for(const auto& slot:p.items)if(slot.channel==t->id){auto info=object({{"id",id(slot.id)},{"name",juce::String::fromUTF8(slot.description.name.c_str())},{"instrument",slot.instrument},{"enabled",slot.enabled}});auto status=std::find_if(statuses.begin(),statuses.end(),[&](const auto& item){return item.slot==slot.id;});info.getDynamicObject()->setProperty("plugin_key",juce::String::fromUTF8(slot.description.key.c_str()));info.getDynamicObject()->setProperty("class_id",juce::String::fromUTF8(slot.classId.c_str()));info.getDynamicObject()->setProperty("runtime_known",status!=statuses.end());if(status!=statuses.end()){info.getDynamicObject()->setProperty("loaded",status->loaded);info.getDynamicObject()->setProperty("restore_message",juce::String::fromUTF8(status->message.c_str()));info.getDynamicObject()->setProperty("missing",status->missing);info.getDynamicObject()->setProperty("latency_samples",status->latency);info.getDynamicObject()->setProperty("execution_mode",juce::String(status->mode));info.getDynamicObject()->setProperty("host_pid",double(status->processId));if(!status->hostState.empty())info.getDynamicObject()->setProperty("host_state",juce::String(status->hostState));info.getDynamicObject()->setProperty("dropped_blocks_or_events",double(status->skipped));}
            if(progress)
            {
                const auto load=std::find_if(progress->begin(),progress->end(),[&](const auto& item){return item.slot==slot.id;});
                if(load!=progress->end())
                {
                    constexpr const char* states[]{"idle","running","cancelling","completed","cancelled","failed"};
                    const auto end=load->finishedMs?load->finishedMs:control::pluginProgressClock();
                    info.getDynamicObject()->setProperty("load",object({
                        {"operation_id",juce::String(load->operationId)},{"state",states[static_cast<std::size_t>(load->state)]},
                        {"phase",juce::String(load->phase)},{"report_id",juce::String(load->reportId)},
                        {"elapsed_ms",double(end>=load->startedMs?end-load->startedMs:0)},{"native_call_active",load->nativeCallActive}}));
                }
            }
            plugins.append(info);}if(!p.nextOffset)break;offset=*p.nextOffset;}
        value.getDynamicObject()->setProperty("plugins",plugins);return success(value);
    }
    if(n=="create_midi_track"||n=="create_audio_track")return execute(AddTrack{n=="create_midi_track"?model::TrackKind::midi:model::TrackKind::audio,text(a,"name")},r);
    if(n=="rename_track")return execute(RenameTrack{numberId(a,"track_id"),text(a,"name")},r);
    if(n.startsWith("set_track_")){auto param=n=="set_track_volume"?model::MixerParameter::volume:n=="set_track_pan"?model::MixerParameter::pan:n=="set_track_mute"?model::MixerParameter::mute:model::MixerParameter::solo;return execute(SetTrackMixerParameter{numberId(a,"track_id"),param,a["value"].isBool()?double(bool(a["value"])):double(a["value"])},r);}
    if(n=="list_midi_clips")return page(commands_.clips(numberId(a,"track_id"),at,limit,rev),[](const auto& x){return object({{"id",id(x.id)},{"name",juce::String::fromUTF8(x.name.c_str())},{"position",position(x.position)},{"length_ticks",double(x.lengthTicks)},{"source_offset_ticks",double(x.sourceOffsetTicks)},{"content_length_ticks",double(x.contentLengthTicks)},{"notes",int(x.noteCount)},{"events",int(x.eventCount)}});});
    if(n=="list_audio_clips")return page(commands_.audioClips(numberId(a,"track_id"),at,limit,rev),[](const auto& x){return object({{"id",id(x.id)},{"name",juce::String::fromUTF8(x.name.c_str())},{"position",position(x.position)},{"length_ticks",double(x.lengthTicks)}});});
    if(n=="get_midi_clip_notes")return page(commands_.notes(numberId(a,"clip_id"),at,limit,rev),[](const auto& x){return object({{"id",id(x.id)},{"pitch",x.pitch},{"start_tick",double(x.startTick)},{"length_ticks",double(x.lengthTicks)},{"velocity",x.velocity},{"channel",x.channel}});});
    auto musical=[&]{return model::MusicalPosition{static_cast<std::int64_t>(double(a["bar"])),a.hasProperty("beat")?int(a["beat"]):1,a.hasProperty("tick")?int(a["tick"]):0};};
    if(n=="create_midi_clip")return execute(AddMidiClip{numberId(a,"track_id"),musical(),tick(a,"length_ticks"),text(a,"name")},r);
    if(n=="add_midi_note")return execute(CreateNotes{numberId(a,"clip_id"),{{int(a["pitch"]),tick(a,"start_tick"),tick(a,"length_ticks"),int(a["velocity"]),a.hasProperty("channel")?int(a["channel"]):1}}},r);
    if(n=="remove_midi_note")return execute(DeleteNotes{numberId(a,"clip_id"),{numberId(a,"note_id")}},r);
    if(n=="set_midi_note_velocity")
    {
        for(std::size_t offset=0;;){auto p=commands_.notes(numberId(a,"clip_id"),offset,64);if(!p.result.ok())return result(p.result);for(auto note:p.items)if(note.id==numberId(a,"note_id")){note.velocity=int(a["velocity"]);return execute(UpdateNotes{numberId(a,"clip_id"),{note}},r);}if(!p.nextOffset)break;offset=*p.nextOffset;}return failure("not_found","Note not found");
    }
    if(n=="get_default_soundfont_status")
    {
        const auto f=commands_.defaultSoundFont();const auto u=instruments::fontUsage();auto filename=f.settings.path.filename().u8string();
        return success(object({{"phase",int(f.phase)},{"load_progress",int(f.progress)},{"available",bool(f.bank)},{"error_code",f.phase==DefaultFontPhase::failed?"default_unavailable":""},{"filename",juce::String::fromUTF8(reinterpret_cast<const char*>(filename.c_str()))},{"automatic",f.settings.automatic},{"shared_banks",int(u.banks)},{"file_bytes",id(u.files)},{"sample_bytes",id(u.samples)},{"ram_bytes",id(u.ram)},{"file_budget",id(u.limits.files)},{"sample_budget",id(u.limits.samples)},{"ram_budget",id(u.limits.ram)}}));
    }
    if(n=="list_soundfont_presets")
    {
        if(rev&&*rev!=s.revision)return failure("stale_revision","Project changed");const auto font=numberId(a,"font_id");
        if(font)return page(commands_.soundFontPresets(font,at,limit,rev),[](const auto& p){return object({{"name",juce::String::fromUTF8(p.name.c_str())},{"bank",p.bank},{"program",p.program}});});
        const auto f=commands_.defaultSoundFont();if(!f.bank)return failure("not_ready","Default SoundFont is not prepared");auto values=array();if(at>f.bank->presets.size())return failure("invalid_page","Offset exceeds preset count");const auto end=std::min(at+limit,f.bank->presets.size());for(auto i=at;i<end;++i){const auto& p=f.bank->presets[i];values.append(object({{"name",juce::String::fromUTF8(p.name.c_str())},{"bank",p.bank},{"program",p.program}}));}return success(object({{"items",values},{"next_offset",end<f.bank->presets.size()?Json(int(end)):Json()}}));
    }
    if(n=="assign_soundfont_instrument")
    {
        auto target=track(numberId(a,"track_id"));if(!target)return failure("not_found","Track not found");
        for(std::size_t offset=0;;){const auto p=commands_.pluginSlots(offset,64);for(const auto& slot:p.items)if(slot.channel==target->id&&slot.instrument&&!r.instrumentEditing&&!policy_.allowDestructive)return failure("permission_denied","Replacing an existing plugin instrument requires instrument editing or one-time destructive authorization");if(!p.nextOffset)break;offset=*p.nextOffset;}
        const auto font=numberId(a,"font_id");if(!font)return execute(AssignDefaultSoundFont{target->id,int(a["bank"]),int(a["program"])},r);
        const auto presets=commands_.soundFontPresets(font,0,128);bool found=false;for(std::size_t offset=0;;){auto p=commands_.soundFontPresets(font,offset,128);if(!p.result.ok())return result(p.result);for(const auto& preset:p.items)if(preset.bank==int(a["bank"])&&preset.program==int(a["program"]))found=true;if(!p.nextOffset)break;offset=*p.nextOffset;}if(!found)return failure("not_ready","Requested prepared preset is not available");
        return execute(SessionTransaction{{AssignInstrument{target->id,{model::InstrumentKind::soundFont,font,int(a["bank"]),int(a["program"])}}}},r);
    }
    if(n=="list_markers")return page(commands_.markers(at,limit,rev),[&](const auto& x){return object({{"id",id(x.id)},{"name",juce::String::fromUTF8(x.name.c_str())},{"tick",double(x.tick)},{"position",position(commands_.musicalPosition(x.tick))},{"timecode",juce::String(commands_.timecode(x.tick))}});});
    if(n=="add_marker"){auto atTick=commands_.musicalTick(musical());if(!atTick)return failure("invalid_position","Invalid musical position");return execute(AddMarker{*atTick,text(a,"name")},r);}
    if(n=="rename_marker"||n=="move_marker"||n=="delete_marker"||n=="jump_to_marker")
    {
        for(std::size_t offset=0;;){const auto p=commands_.markers(offset,64);for(auto marker:p.items)if(marker.id==numberId(a,"marker_id")){if(n=="delete_marker")return execute(DeleteMarker{marker.id},r);if(n=="jump_to_marker")return execute(Seek{marker.tick},r);if(n=="rename_marker")marker.name=text(a,"name");else marker.tick=tick(a,"tick");return execute(UpdateMarker{marker},r);}if(!p.nextOffset)break;offset=*p.nextOffset;}return failure("not_found","Marker not found");
    }
    if(n=="undo")return execute(Undo{},r);if(n=="redo")return execute(Redo{},r);
    if(n=="get_operation"||n=="cancel_operation")
    {
        const auto found=jobs_.find(a["operation_id"].toString());if(found==jobs_.end()||found->second->client!=r.clientId)return failure("not_found","Operation not found for this client");auto& j=*found->second;
        if(n=="cancel_operation")
        {
            if(j.committed)return failure("already_completed","Operation already completed");
            if(!j.cancel())return failure("not_cancellable","File publication has begun; poll the terminal result");
        }
        const auto now=std::chrono::steady_clock::now();
        auto data=object({{"operation_id",j.id},{"kind",j.kind},
            {"elapsed_ms",double(std::chrono::duration_cast<std::chrono::milliseconds>((j.committed?j.finished:now)-j.started).count())},
            {"remaining_ms",double(std::max(std::int64_t{0},std::int64_t(std::chrono::duration_cast<std::chrono::milliseconds>(j.deadline-now).count())))}});
        auto* fields=data.getDynamicObject();
        if(j.kind=="sampler_load")
        {
            fields->setProperty("prepared_items",int(j.preparedSamples.load()));
            fields->setProperty("total_items",int(j.samplerSamples.size()));
        }
        if(j.committed)
        {
            const auto code=j.outcome["code"].toString();
            fields->setProperty("status","completed");
            fields->setProperty("outcome",bool(j.outcome["ok"])?"succeeded":code=="cancelled"?"cancelled":code=="timeout"?"timed_out":"failed");
            fields->setProperty("result",j.outcome);
        }
        else
        {
            const auto phase=j.phase.load();
            fields->setProperty("status",phase==Publication::aborted?"cancelling":"running");
            fields->setProperty("phase",phase==Publication::committing?"publishing":j.done.load(std::memory_order_acquire)?"awaiting_commit":"preparing");
        }
        return success(data);
    }
    return failure("not_implemented","Unknown command");
}
Json Bridge::beginFile(const Request& r)
{
    if(policy_.directories.empty())return failure("permission_denied","Select an allowed file directory in the DAW first");
    if(r.name=="open_project"&&commands_.snapshot().dirty&&!policy_.allowDestructive)return failure("permission_denied","Opening would discard unsaved edits; save first or grant discard permission");
    if(r.name=="open_project")if(const auto blocker=commands_.projectSwitchBlocker(true);!blocker.empty())
        return failure("busy",juce::String::fromUTF8(blocker.c_str()));
    std::size_t active{};for(const auto& [key,j]:jobs_)if(!j->committed || !j->done.load(std::memory_order_acquire))++active;if(active)return failure("busy","A file operation is already active; poll its result before starting another");
    if(jobs_.size()>=64){auto oldest=std::find_if(jobs_.begin(),jobs_.end(),[](const auto& pair){return pair.second->committed;});if(oldest!=jobs_.end())jobs_.erase(oldest);else return failure("busy","Operation table full");}
    auto j=std::make_shared<Job>();j->id=juce::Uuid().toString();j->client=r.clientId;j->epoch=epoch_;j->revision=commands_.snapshot().revision;j->access=directoryAccess_;j->kind=r.name;j->overwrite=policy_.allowDestructive && r.name!="save_project_copy";j->saving=McpProfile::saveTool(r.name);j->started=std::chrono::steady_clock::now();j->deadline=j->started+std::chrono::seconds(120);
    const auto credential = r.session[remoteMcp(r) ? "verifiedHttp" : "verifiedStdio"];
    if (credential["credentialState"].toString()=="active")
        j->overwrite = j->overwrite && bool(credential["destructive"])
            && (unsigned(int(credential["profile"]["features"])) & McpProfile::overwriteFiles);
    j->path=r.name=="save_project"?commands_.snapshot().filePath:std::filesystem::u8path(text(r.arguments,"path"));if(j->path.empty())return failure("path_required","Use save_project_as for an unnamed project");
    if(j->saving){const auto prepared=commands_.prepareProjectSave(j->save);if(!prepared.ok())return result(prepared);}
    if(r.name=="import_midi_song")j->import={j->path,false,0,r.arguments.hasProperty("import_maps")?bool(r.arguments["import_maps"]):true};
    j->createdPump=pumpSerial_;jobs_[j->id]=j;
    try{std::thread([j]
    {
        try
        {
            model::DirectoryAccess::Scope access(j->access);
            if(j->stop.stop_requested()){j->code="cancelled";}
            else if(!j->access->allows(j->path)){j->code="path_denied";j->message="Path is outside the user-approved local directory";}
            else if(j->saving)
            {
                if(j->path.extension()!=".opendaw"){j->code="invalid_path";j->message="Projects require the .opendaw extension";}
                else if(std::filesystem::exists(j->path)&&!j->overwrite){j->code="overwrite_denied";j->message="The target exists; grant overwrite permission in DAW";}
                else j->result=writeSnapshot(j->path,j->save,j->overwrite,j->id,j->phase,j->deadline,j->access);
            }
            else if(j->kind=="open_project"){const auto pin=model::DirectoryAccess::pinRead(j->path);j->loaded=std::make_shared<model::ProjectState>();j->result=control::readProjectFile(j->path,*j->loaded);}
            else{const auto pin=model::DirectoryAccess::pinRead(j->path);j->midi=std::make_shared<midi::ImportResult>(midi::readSmf(j->path,midi::TrackLayout::song));if(!j->midi->report.ok())j->result={control::Error::invalidMidiFile};}
        }
        catch(const std::bad_alloc&){j->result={control::Error::allocationFailure};}catch(...){j->code="io_failure";j->message="File operation failed";}
        j->done.store(true,std::memory_order_release);
    }).detach();}catch(...){jobs_.erase(j->id);return failure("worker_unavailable","Cannot start the bounded file worker");}
    return success(object({{"operation_id",j->id},{"status","pending"}}));
}
Json Bridge::beginSamplerLoad(const Request& r,std::vector<std::pair<std::filesystem::path,model::SamplerZone>> samples)
{
    if(std::any_of(jobs_.begin(),jobs_.end(),[](const auto& job){return !job.second->committed || !job.second->done.load(std::memory_order_acquire);}))
        return failure("busy","A file or sampler load operation is already active");
    if(jobs_.size()>=64)jobs_.erase(jobs_.begin());
    const auto access=sampleLibraryAccess();
    const auto clientAccess=mcpPermissions_->clientContentScope(r);
    for(const auto& [path,zone]:samples)
        if(!access || !access->allows(path) || (clientAccess && !clientAccess->allows(path)))
            return failure("path_denied","Sampler sources require user-approved local directories");
    auto j=std::make_shared<Job>();j->id=juce::Uuid().toString();j->client=r.clientId;j->epoch=epoch_;
    j->revision=commands_.snapshot().revision;j->access=access;j->kind="sampler_load";j->samplerTrack=numberId(r.arguments,"track_id");
    j->samplerSamples=std::move(samples);j->started=std::chrono::steady_clock::now();j->deadline=j->started+std::chrono::seconds(120);
    j->createdPump=pumpSerial_;jobs_[j->id]=j;
    const auto cache=commands_.clusterAudioEngine().streamingCache();
    try
    {
        std::thread([j,cache]
        {
            try
            {
                model::DirectoryAccess::Scope scope(j->access);
                for(auto& [path,zone]:j->samplerSamples)
                {
                    if(j->stop.stop_requested() || !j->access->active()){j->code="cancelled";break;}
                    const auto decoded=engine::readSamplerFile(path,cache,j->stop.get_token());
                    if(!decoded.audio)
                    {
                        j->code=j->stop.stop_requested()?"cancelled":"invalid_audio";
                        j->message=juce::String::fromUTF8(decoded.message.c_str());
                        break;
                    }
                    const auto bytes=path.u8string();
                    zone.path.assign(reinterpret_cast<const char*>(bytes.data()),bytes.size());
                    zone.frames=decoded.audio->frames;zone.sampleRate=decoded.audio->sampleRate;zone.channels=decoded.audio->channels;
                    if(zone.loopEnd>zone.frames || zone.loopEnd<zone.loopStart+2){zone.loop=false;zone.loopStart=0;zone.loopEnd=zone.frames;}
                    ++j->preparedSamples;
                }
            }
            catch(...){j->code="invalid_audio";j->message="Sampler import failed";}
            j->done.store(true,std::memory_order_release);
        }).detach();
    }
    catch(...){jobs_.erase(j->id);return failure("worker_unavailable","Cannot start the sampler preparation worker");}
    return success(object({{"operation_id",j->id},{"status","pending"}}));
}
void Bridge::pollJobs()
{
    for(auto& [key,ptr]:jobs_)
    {
        auto& j=*ptr;
        if(j.committed || j.createdPump>=pumpSerial_)continue;
        const bool expired=std::chrono::steady_clock::now()>=j.deadline;
        const bool cancelled=j.stop.stop_requested() || j.epoch!=epoch_;
        if((expired || cancelled) && j.cancel())
        {
            j.outcome=cancelled?failure("cancelled","Operation cancelled before publication"):
                failure("timeout","Operation deadline exceeded before publication");
            j.finished=std::chrono::steady_clock::now();
            j.committed=true;
            continue;
        }
        if(!j.done.load(std::memory_order_acquire))continue;
        control::Result r=j.result;
        if(j.code.isNotEmpty())j.outcome=failure(j.code,j.message.isEmpty()?j.code:j.message);
        else if(!r.ok())j.outcome=result(r);
        else if(j.kind=="open_project"&&commands_.snapshot().dirty&&!policy_.allowDestructive)
            j.outcome=failure("permission_denied","Project acquired unsaved changes during preparation; load was not committed");
        else
        {
            if(j.saving)
            {
                if(j.kind!="save_project_copy" && j.epoch==epoch_)r=commands_.finishProjectSave(j.path,j.save);
            }
            else if(j.kind=="open_project")
            {
                if(const auto blocker=commands_.projectSwitchBlocker(true);!blocker.empty())
                    r={control::Error::busy,0,blocker};
                else r=commands_.installLoadedProject(j.path,j.loaded,j.revision);
            }
            else if(j.kind=="sampler_load")
            {
                control::SessionTransaction transaction;
                for(auto& [path,zone]:j.samplerSamples)
                {
                    if(!j.access->allows(path)){r={control::Error::ioFailure,0,"Sampler source grant expired"};break;}
                    if(zone.id)transaction.edits.emplace_back(control::UpdateSamplerZone{j.samplerTrack,std::move(zone)});
                    else transaction.edits.emplace_back(control::AddSamplerZone{j.samplerTrack,std::move(zone)});
                }
                if(r.ok())r=commands_.execute(transaction,j.revision);
            }
            else r=commands_.execute(control::ImportPreparedMidi{j.import,j.midi},j.revision);
            j.outcome=result(r);
        }
        j.finished=std::chrono::steady_clock::now();
        j.committed=true;
    }
}
Json Bridge::diagnostics()const
{
    auto clients=array();const auto now=std::chrono::steady_clock::now();for(const auto& [name,time]:clients_)clients.append(object({{"id",name},{"seen_ms_ago",double(std::chrono::duration_cast<std::chrono::milliseconds>(now-time).count())},{"writer",name==writer_}}));auto audit=array();for(const auto& line:audit_)audit.append(line);
    std::size_t queued{};{std::lock_guard lock(queueMutex_);queued=queue_.size();}
    return object({{"enabled",policy_.enabled},{"ipc_listening",ipc_.running()},{"api_version",apiVersion},{"epoch",epoch_},{"queue_size",int(queued)},{"queue_limit",int(maxQueueSize)},{"clients",clients},{"audit",audit},{"tool_count",int(tools().size())},{"active_tool_count",int(tools().size())-4},{"unsupported_tool_count",4},{"external_directory_selected",!policy_.directories.empty()},{"approved_directory_count",int(policy_.directories.size())}});
}
}
