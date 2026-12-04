#include "ProjectLifecycle.h"
#include "ClusterSecurity.h"
#include "ClusterProjectStore.h"
#include "ClusterSharedAssets.h"
#include "ProjectRecovery.h"
#include <opendaw/bridge/ClusterJobs.h>
#include <opendaw/control/ProjectFile.h>
#include <algorithm>
#include <map>
#include <set>
#include <thread>
#include <tuple>

namespace opendaw::bridge::cluster
{
namespace
{
using Type=model::ProjectType;
bool uuid(const Json& v){return v.isString() && model::projectUuid(v.toString().toStdString());}
double now(){return juce::Time::getMillisecondCounterHiRes();}
Json identity(const model::ProjectIdentity& p)
{
    auto nodes=array();for(const auto& n:p.participants)nodes.append(juce::String(n));
    return object({{"type",int(p.type)},{"songId",juce::String(p.songId)},{"songGeneration",juce::String(p.songGeneration)},{"coordinator",juce::String(p.coordinator)},{"participants",nodes}});
}
bool parseIdentity(const Json& v,model::ProjectIdentity& p)
{
    if(!v.isObject() || !v["type"].isInt() || int(v["type"])!=1 || !uuid(v["songId"]) || !uuid(v["songGeneration"]) || !uuid(v["coordinator"]) || !v["participants"].isArray() || v["participants"].size()>17)return false;
    p={Type::cluster,v["songId"].toString().toStdString(),v["songGeneration"].toString().toStdString(),v["coordinator"].toString().toStdString(),{}};
    for(const auto& n:*v["participants"].getArray()){if(!uuid(n))return false;p.participants.push_back(n.toString().toStdString());}
    return model::validProjectIdentity(p);
}
bool parseActual(const Json& v,model::ProjectIdentity& p)
{
    if(v["type"].isInt() && int(v["type"])==0 && uuid(v["songId"]) && uuid(v["songGeneration"]) && v["coordinator"].toString().isEmpty() && v["participants"].isArray() && v["participants"].size()==0)
    {p={Type::singleHost,v["songId"].toString().toStdString(),v["songGeneration"].toString().toStdString(),{},{}};return true;}
    return parseIdentity(v,p);
}
bool sameTimeline(const model::ProjectState& a,const model::ProjectState& b)
{
    if(a.tempoBpm!=b.tempoBpm || a.timeSignature!=b.timeSignature || a.tempoMap!=b.tempoMap || a.meterMap!=b.meterMap || a.songRegion!=b.songRegion || a.timecodeFps!=b.timecodeFps || a.markers.size()!=b.markers.size())return false;
    using Marker=std::tuple<model::Tick,std::string,std::uint32_t>;std::vector<Marker> left,right;
    for(const auto& m:a.markers)left.emplace_back(m.tick,m.name,m.colour);for(const auto& m:b.markers)right.emplace_back(m.tick,m.name,m.colour);
    std::sort(left.begin(),left.end());std::sort(right.begin(),right.end());return left==right;
}
}
struct ProjectLifecycle::Impl
{
    control::CommandService& commands;juce::String node;bool worker;std::filesystem::path directory;
    std::shared_ptr<MasterSyncWire> wire;juce::String session=juce::Uuid().toString();
    juce::String phase="Idle",operation,coordinator,requester,error,pendingRequest,action="new";
    model::ProjectIdentity target;std::vector<juce::String> linked,required;
    std::function<juce::String()> extraBlocker;
    struct Peer {juce::String session,token,phase,song,generation;std::uint64_t connection{};double received{};juce::String name;bool graphReady{};};
    std::map<juce::String,Peer> peers;
    std::unique_ptr<ProjectRecovery> restartRecovery;
    std::shared_ptr<const model::ProjectState> startupProject;model::ProjectIdentity startupTarget;
    juce::String startupOperation;std::uint64_t startupRevision{},startupGeneration{};bool startupRestore{},startupRestored{};
    struct ResumePeer{juce::String session,hash,operation;};std::map<juce::String,ResumePeer> knownRecovery;
    std::map<juce::String,Json> peerRecovery;
    struct Vote {juce::String session,token,reason,song,generation;bool dirty{},prepared{},installed{},active{};std::uint64_t connection{},revision{};};
    std::map<juce::String,Vote> votes;
    control::ProjectSaveSnapshot frozen;std::uint64_t revision{},localGeneration{},boundary{};
    double deadline{},lastHello{},lastRetry{};bool commitStarted{},localInstalled{},activationSent{},journalLoaded{};
    bool collecting{},saveBeforeNew{},savePathNeeded{},saveWritten{};juce::String saveRevision;
    model::ProjectIdentity saveIdentity;std::filesystem::path saveFile;
    std::shared_ptr<CheckpointTask> ownCheckpoint;
    std::map<juce::String,std::shared_ptr<CheckpointTask>> checkpointTasks;
    std::map<juce::String,model::ClusterCheckpoint> checkpoints;std::set<juce::String> saveAcks;
    struct WriteTask {std::atomic<bool> done{false};control::Result result;};std::shared_ptr<WriteTask> writeTask;
    bool previousUnresolved{},openPathNeeded{},loadSent{};juce::String openChoiceOperation,openRequester;
    std::filesystem::path openFile;
    struct ReadTask {std::atomic<bool> done{false};control::Result result;std::shared_ptr<model::ProjectState> project;std::uint64_t revision{},generation{};};
    std::shared_ptr<ReadTask> readTask;std::shared_ptr<model::ProjectState> loadDocument,loadedLocal;
    model::ProjectIdentity loadIdentity;juce::String loadRevision;
    std::map<juce::String,std::shared_ptr<CheckpointTask>> openChecks;
    std::shared_ptr<CheckpointTask> incomingLoad;
    SharedAssets* assets{};bool incomingMediaVerified{};
    std::map<juce::String,std::string> recoveryTokens;
    std::map<juce::String,juce::String> recoveryOperations;
    struct MediaOffer {juce::String operation;std::shared_ptr<CheckpointTask> task;double expires{};juce::String lastReady;double sent{};};
    std::map<juce::String,MediaOffer> mediaOffers;std::set<juce::String> mediaInvitations;
    std::map<juce::String,std::set<juce::String>> mediaAvailable;
    std::set<std::string> localRecoveryScopes;
    std::shared_ptr<CheckpointTask> masterMediaCheck;
    static std::vector<Json> audioAssets(const model::ProjectState& p)
    {
        std::vector<Json> rows;for(const auto& t:p.tracks)
        {
            for(const auto& c:t.audioClips)if(!c.mediaHash.empty())rows.push_back(object({{"sha256",juce::String(c.mediaHash)},{"bytes",id(c.mediaBytes)},{"frames",id(c.sourceFrames)},{"rate",id(c.sourceSampleRate)},{"channels",id(c.sourceChannels)}}));
            if(t.clusterPlayback.rendered){const auto& r=*t.clusterPlayback.rendered;rows.push_back(object({{"sha256",juce::String(r.hash)},{"bytes",id(r.bytes)},{"frames",id(r.frames)},{"rate",id(r.sampleRate)},{"channels",id(r.channels)}}));}
        }return rows;
    }
    bool assetActive(const juce::String& peer) const
    {
        const auto op=recoveryOperations.find(peer);if(op==recoveryOperations.end())return false;
        if(!worker && readTask && op->second==openChoiceOperation)return true;
        if(action=="open" && phase=="Preparing" && op->second==operation)return true;
        const auto offer=mediaOffers.find(peer);return worker && offer!=mediaOffers.end() && offer->second.operation==op->second && now()<offer->second.expires;
    }
    bool recoverAudio(const model::ProjectState& p,const std::string& scope)
    {
        if(!assets)return true;bool ready=true;
        for(const auto& descriptor:audioAssets(p))if(!assets->recover(descriptor,scope))ready=false;
        return ready;
    }
    std::set<juce::String> loadDispatched;
    double openDeadline{};
    Impl(control::CommandService& c,juce::String n,bool w,std::filesystem::path p,std::shared_ptr<MasterSyncWire> io):commands(c),node(std::move(n)),worker(w),directory(std::move(p)),wire(std::move(io)),localGeneration(c.projectGeneration())
    {
        if(worker)restartRecovery=std::make_unique<ProjectRecovery>(commands,node,directory/"restart");
        const auto journal=directory/"transition.json";
        if(std::filesystem::exists(journal))
        {
            journalLoaded=true;
            try
            {
                const auto data=juce::JSON::parse(juce::String(detail::readPrivate(journal)));
                if(!uuid(data["operation"]) || !parseIdentity(data["target"],target))throw std::runtime_error("invalid project journal");
                action=data["action"].isString()?data["action"].toString():juce::String("new");operation=data["operation"].toString();if(data["phase"].toString()=="Aborted"){phase="Aborted";journalLoaded=false;return;}coordinator=juce::String(target.coordinator);requester=data["requester"].toString();
                for(const auto& n:target.participants)if(n!=node.toStdString()){required.push_back(juce::String(n));if(!worker)votes[juce::String(n)].reason=juce::String::fromUTF8("Tatsächliche Generation nach Neustart unbekannt");}
                if(!worker && data.hasProperty("restartPeers"))
                {
                    if(!data["restartPeers"].isArray() || data["restartPeers"].size()>64)throw std::runtime_error("invalid restart peers");
                    for(const auto& row:*data["restartPeers"].getArray())
                    {
                        const auto peer=row["peer"].toString();
                        if(std::find(required.begin(),required.end(),peer)==required.end() || !uuid(row["session"]) || !validContentHash(row["sha256"].toString()) || row["operation"].toString()!=operation || knownRecovery.contains(peer))throw std::runtime_error("invalid restart evidence");
                        knownRecovery[peer]={row["session"].toString(),row["sha256"].toString(),operation};
                    }
                }
                phase="RecoveryRequired";error=juce::String::fromUTF8("Neustart: aktivierte Projektgeneration muss anhand des tatsächlichen Projektzustands abgeglichen werden.");
            }
            catch(...){phase="RecoveryRequired";error="Projektjournal ist nicht lesbar. Automatischer Projektwechsel gesperrt.";}
            commands.setProjectLifecycleLocked(true);
            if(worker && target.type==Type::cluster && phase=="RecoveryRequired" && commands.snapshot().revision==0 && commands.snapshot().trackCount==0 && !commands.snapshot().dirty)
            {startupProject=commands.clusterProject();startupTarget=target;startupOperation=operation;startupRevision=commands.snapshot().revision;startupGeneration=commands.projectGeneration();startupRestore=restartRecovery->beginRestore(target,operation);if(!startupRestore)error=restartRecovery->error();}
        }
    }
    juce::String token() const
    {return session+":"+id(commands.projectGeneration()).toString()+":"+id(boundary).toString()+":"+juce::String(commands.clusterProject()->identity.songGeneration);}
    bool contains(const juce::String& peer) const{return std::find(linked.begin(),linked.end(),peer)!=linked.end() || std::find(required.begin(),required.end(),peer)!=required.end();}
    bool locked() const{return phase=="Preparing" || phase=="Prepared" || phase=="Committing" || phase=="RecoveryRequired" || phase=="Offline";}
    bool persist()
    {
        try
        {
            detail::secureDirectory(directory);
            auto restartPeers=array();for(const auto& [peer,known]:knownRecovery)if(known.operation==operation && std::find(required.begin(),required.end(),peer)!=required.end())restartPeers.append(object({{"peer",peer},{"session",known.session},{"sha256",known.hash},{"operation",known.operation}}));
            detail::writePrivate(directory/"transition.json",juce::JSON::toString(object({{"version",1},{"operation",operation},{"phase",phase},{"requester",requester},{"action",action},{"saveRevision",saveRevision},{"target",identity(target)},{"actual",identity(commands.clusterProject()->identity)},{"commitStarted",commitStarted},{"restartPeers",restartPeers}}),true).toStdString());
            return true;
        }
        catch(...){phase="RecoveryRequired";error="Projektjournal konnte nicht atomar gespeichert werden.";commands.setProjectLifecycleLocked(true);return false;}
    }
    Json frame(const juce::String& kind,const juce::String& peer) const
    {
        auto v=object({{"version",1},{"kind",kind},{"origin",node},{"session",session},{"operation",operation},{"action",action},{"target",identity(target)},{"saveRevision",saveRevision},{"saveIdentity",identity(saveIdentity)},{"loadIdentity",identity(loadIdentity)},{"loadRevision",loadRevision}});
        const auto at=peers.find(peer);if(at!=peers.end())v.getDynamicObject()->setProperty("recipientSession",at->second.session);
        return v;
    }
    bool send(const juce::String& peer,const juce::String& kind)
    {return wire->sendProject(peer,frame(kind,peer));}
    juce::String blocker() const
    {
        const auto own=commands.projectSwitchBlocker(previousUnresolved);if(!own.empty())return juce::String(own);
        if(previousUnresolved)return {};
        return extraBlocker?extraBlocker():juce::String{};
    }
    bool freeze()
    {
        error=blocker();if(error.isNotEmpty())return false;
        commands.setProjectLifecycleLocked(true);
        const auto captured=commands.captureProjectForLifecycle(frozen);
        if(!captured.ok()){error="Plugin-/Projektzustand konnte nicht sicher erfasst werden: "+juce::String(juce::String::fromUTF8(control::errorMessage(captured.error)));commands.setProjectLifecycleLocked(false);return false;}
        revision=commands.snapshot().revision;return true;
    }
    void fail(const juce::String& reason,bool uncertain)
    {
        error=reason;
        if(!worker)for(auto& [peer,vote]:votes)if(!vote.prepared || uncertain && !vote.active)
        {if(vote.reason.isEmpty())vote.reason=!wire->online(peer)?"Offline":uncertain?juce::String::fromUTF8("Aktivierung nicht bestätigt"):juce::String::fromUTF8("Prepare nicht bestätigt");error+="\n - "+peer+": "+vote.reason;}
        phase=uncertain || previousUnresolved?"RecoveryRequired":"Aborted";
        if(!uncertain)
        {
            collecting=false;savePathNeeded=false;
            if(ownCheckpoint)ownCheckpoint->stop.request_stop();if(incomingLoad)incomingLoad->stop.request_stop();for(auto& [peer,task]:checkpointTasks)task->stop.request_stop();
            for(const auto& peer:required)send(peer,"abort");
            if(!operation.isEmpty() && model::validProjectIdentity(target) && target.type==Type::cluster){if(!persist())return;}
            commands.setProjectLifecycleLocked(previousUnresolved);if(!previousUnresolved)frozen={};++boundary;
        }
        else{commands.setProjectLifecycleLocked(true);if(!worker){for(auto& [peer,vote]:votes)vote.active=false;for(const auto& peer:required)send(peer,"recovery_required");}persist();}
    }
    void hello(const juce::String& peer)
    {
        const auto build=commands.audioBuildStatus();const bool ready=!build->building && build->revision==commands.snapshot().revision && build->error.empty() && build->readiness.ready();
        auto v=object({{"version",1},{"graphReady",ready},{"kind","hello"},{"hostName",juce::SystemStats::getComputerName()},{"origin",node},{"session",session},{"token",token()},{"phase",phase},{"operation",operation},{"actual",identity(commands.clusterProject()->identity)}});
        if(restartRecovery)v.getDynamicObject()->setProperty("restartCheckpoint",restartRecovery->descriptor());
        wire->sendProject(peer,v);
    }
    juce::String begin(const juce::String& initiator,const juce::String& op,const juce::String& requestedAction="new")
    {
        const bool recover=requestedAction=="open" && loadDocument && (phase=="RecoveryRequired" || phase=="Offline");
        if((locked() && !recover) || pendingRequest.isNotEmpty() || openPathNeeded)return "Ein Projektwechsel oder eine Wiederherstellung ist bereits aktiv.";
        if(worker)return "Nur der Master darf den Projektwechsel koordinieren.";
        if(initiator!=node && !wire->projectSupported(initiator))return "Anfragender Worker ist nicht authentifiziert oder inkompatibel.";
        if(requestedAction=="close" && initiator!=node && !contains(initiator))return juce::String::fromUTF8("Schließen erfordert eine aktuelle Projektbeteiligung.");
        // Validate proposed membership without changing the active operation.
        // A refused save/open must not make pump() compare newly linked hosts
        // against the identity of the preceding committed generation.
        auto proposed=linked;std::erase(proposed,node);std::sort(proposed.begin(),proposed.end());proposed.erase(std::unique(proposed.begin(),proposed.end()),proposed.end());
        if(requestedAction=="new" || requestedAction=="save" && commands.clusterProject()->identity.type==Type::singleHost)
        {for(const auto& peer:wire->projectPeerIds(false))if(std::find(proposed.begin(),proposed.end(),peer)==proposed.end())proposed.push_back(peer);}
        if(initiator!=node && requestedAction!="open" && std::find(proposed.begin(),proposed.end(),initiator)==proposed.end())proposed.push_back(initiator);
        if(requestedAction=="open")
        {
            if(!loadDocument)return "Kein validiertes zentrales Projekt vorhanden.";
            std::vector<juce::String> filePeers;for(const auto& n:loadDocument->identity.participants)if(n!=node.toStdString())filePeers.push_back(juce::String(n));
            for(const auto& p:proposed)if(std::find(filePeers.begin(),filePeers.end(),p)==filePeers.end())return juce::String::fromUTF8("Aktueller Teilnehmer fehlt im Zielprojekt. Bitte den aktuellen Cluster-Song zuerst gemeinsam schließen: ")+p;
            proposed=std::move(filePeers);
        }
        for(const auto& peer:proposed)
        {
            if(!wire->projectSupported(peer))return "Teilnehmer offline oder ohne C3.6-Protokoll: "+peer;
            const auto at=peers.find(peer);if(at==peers.end() || at->second.connection!=wire->connection(peer))return "Generationsabgleich steht aus: "+peer;
            if(at->second.phase=="RecoveryRequired" && requestedAction!="open")return juce::String::fromUTF8("Teilnehmer benötigt Wiederherstellung: ")+peer;
        }
        previousUnresolved=recover;
        if(!freeze())return error;
        required=std::move(proposed);
        operation=op;requester=initiator;coordinator=node;action=requestedAction;
        target={Type::cluster,juce::Uuid().toString().toStdString(),juce::Uuid().toString().toStdString(),node.toStdString(),{node.toStdString()}};
        for(const auto& peer:required)target.participants.push_back(peer.toStdString());
        if(action=="save" && commands.clusterProject()->identity.type==Type::cluster)
        {
            auto current=commands.clusterProject()->identity;auto before=current.participants,after=target.participants;std::sort(before.begin(),before.end());std::sort(after.begin(),after.end());
            if(before!=after){current.participants=target.participants;current.songGeneration=juce::Uuid().toString().toStdString();}target=std::move(current);
        }
        if(action=="open"){target=loadIdentity;target.songGeneration=juce::Uuid().toString().toStdString();}
        collecting=false;saveBeforeNew=false;savePathNeeded=false;saveWritten=false;saveRevision.clear();ownCheckpoint.reset();checkpointTasks.clear();checkpoints.clear();saveAcks.clear();writeTask.reset();
        votes.clear();for(const auto& peer:required){const auto& p=peers.at(peer);votes[peer]={p.session,p.token,{},{},{},false,false,false,false,p.connection};}
        phase="Preparing";commitStarted=false;localInstalled=false;activationSent=false;loadDispatched.clear();deadline=now()+(action=="open"?120000:5000);error.clear();
        if(!persist())return error;
        for(const auto& peer:required)
        {
            auto v=frame("prepare",peer);v.getDynamicObject()->setProperty("sourceToken",votes.at(peer).token);v.getDynamicObject()->setProperty("requester",requester);
            if(!wire->sendProject(peer,v)){fail("Prepare konnte nicht zugestellt werden: "+peer,false);return error;}
        }
        advance();return {};
    }
    bool localDirty() const{return commands.snapshot().dirty;}
    void preparedReply(const juce::String& peer)
    {
        auto v=frame("prepared",peer);v.getDynamicObject()->setProperty("dirty",localDirty());v.getDynamicObject()->setProperty("revision",id(revision));v.getDynamicObject()->setProperty("sourceToken",token());
        wire->sendProject(peer,v);
    }
    model::ProjectIdentity expectedActual() const
    {auto p=target;if(action=="close"){p.type=Type::singleHost;p.coordinator.clear();p.participants.clear();}return p;}
    bool actualTarget() const{return commands.clusterProject()->identity==expectedActual();}
    void installedReply(const juce::String& peer,const juce::String& kind)
    {
        auto v=frame(kind,peer);v.getDynamicObject()->setProperty("actual",identity(commands.clusterProject()->identity));v.getDynamicObject()->setProperty("sourceToken",token());wire->sendProject(peer,v);
    }
    Json labels() const
    {
        auto result=array();for(const auto& n:target.participants)
        {
            const juce::String peer(n);juce::String name=peer==node?juce::SystemStats::getComputerName():peers.contains(peer)?peers.at(peer).name:juce::String{};
            result.append(name.isNotEmpty()?name+" ("+peer+")":peer);
        }
        return result;
    }
    void decisionNotice()
    {
        if(requester==node)return;auto v=frame("decision_needed",requester);auto dirty=array();
        if(localDirty())dirty.append(node);for(const auto& [peer,vote]:votes)if(vote.dirty)dirty.append(peer);
        v.getDynamicObject()->setProperty("dirty",dirty);v.getDynamicObject()->setProperty("labels",labels());wire->sendProject(requester,v);
    }
    juce::String decide(int choice)
    {
        if(phase!="Prepared" || worker || action=="save" || collecting)return "Keine vorbereitete Master-Entscheidung.";
        if(choice==0){fail("Projektwechsel vom Benutzer abgebrochen.",false);return {};}
        if(choice==1)
        {
            auto saved=commands.clusterProject()->identity;auto path=commands.snapshot().filePath;
            if(saved.type!=Type::cluster)
            {
                saved={Type::cluster,juce::Uuid().toString().toStdString(),juce::Uuid().toString().toStdString(),node.toStdString(),target.participants};path.clear();
            }
            saveBeforeNew=true;startSave(saved,std::move(path));return {};
        }
        if(choice!=2)return juce::String::fromUTF8("Ungültige Benutzerentscheidung.");
        if(commands.snapshot().revision!=revision){fail(juce::String::fromUTF8("Projekt wurde nach Prepare geändert."),false);return error;}
        for(const auto& peer:required)if(!wire->online(peer) || wire->connection(peer)!=votes[peer].connection){fail(juce::String::fromUTF8("Verbindung nach Prepare geändert: ")+peer,false);return error;}
        phase="Committing";commitStarted=true;deadline=now()+10000;
        if(!persist())return error;
        for(const auto& peer:required)if(!send(peer,"commit")){fail("Commit-Zustellung ungeklaert: "+peer,true);return error;}
        install();return {};
    }
    void install()
    {
        if(localInstalled)return;
        if(commands.snapshot().revision!=revision){fail(juce::String::fromUTF8("Lokale Revision während Commit geändert."),true);return;}
        auto empty=action=="open" && loadedLocal?std::make_shared<model::ProjectState>(*loadedLocal):std::make_shared<model::ProjectState>();
        if(action=="open" && !loadedLocal){fail("Validierter lokaler Zielzustand fehlt.",true);return;}
        empty->nextId=std::max(empty->nextId,commands.nextClusterObjectId());empty->identity=expectedActual();
        const auto result=commands.installCoordinatedProject(empty,revision);
        if(!result.ok()){fail("Aktivierung fehlgeschlagen: "+juce::String(juce::String::fromUTF8(control::errorMessage(result.error))),true);return;}
        localInstalled=true;localGeneration=commands.projectGeneration();
        if(action=="open" && !worker){const control::ProjectSaveSnapshot saved{commands.clusterProject(),commands.nextClusterObjectId(),commands.projectGeneration()};(void)commands.finishProjectSave(openFile,saved);}
        if(!persist())return;
    }
    void advance()
    {
        if(!worker && phase=="Preparing" && std::all_of(votes.begin(),votes.end(),[](const auto& v){return v.second.prepared;}))
        {
            phase="Prepared";deadline=now()+120000;if(!persist())return;
            if(action=="save")startSave(target,saveFile);
            else if(!localDirty() && std::none_of(votes.begin(),votes.end(),[](const auto& v){return v.second.dirty;}))decide(2);else decisionNotice();
        }
        if(phase!="Committing" || !localInstalled)return;
        const auto build=commands.audioBuildStatus();if(build->building || build->revision!=commands.snapshot().revision)return;
        if(!build->error.empty()){fail(juce::String::fromUTF8("Neuer Audiograph nicht verfügbar: ")+juce::String(build->error),true);return;}
        if(action=="open" && !build->readiness.ready()){fail("Projektressourcen nach Aktivierung nicht bereit: "+juce::String(build->readiness.failure),true);return;}
        if(worker){if(now()-lastRetry>200){installedReply(coordinator,"installed");lastRetry=now();}return;}
        if(!activationSent && std::all_of(votes.begin(),votes.end(),[](const auto& v){return v.second.installed;}))
        {activationSent=true;for(const auto& peer:required)send(peer,"activate");}
        if(activationSent && std::all_of(votes.begin(),votes.end(),[](const auto& v){return v.second.active;}))
        {phase="Active";error.clear();previousUnresolved=false;journalLoaded=false;if(action=="save")collecting=false;if(persist()){commands.setProjectLifecycleLocked(false);frozen={};if(action=="close")finishClosed();}}
    }
    void finishClosed()
    {
        phase="Idle";previousUnresolved=false;required.clear();commands.setProjectLifecycleLocked(false);frozen={};
        std::error_code ec;std::filesystem::remove(directory/"transition.json",ec);
    }
    void captureOwnCheckpoint()
    {
        auto source=std::make_shared<model::ProjectState>(*frozen.project);source->nextId=frozen.nextId;
        ownCheckpoint=captureCheckpoint(std::move(source),node,saveIdentity,revision,directory/"checkpoints");
    }
    void startSave(const model::ProjectIdentity& savedIdentity,std::filesystem::path path)
    {
        if(collecting)return;
        saveIdentity=savedIdentity;saveRevision=juce::Uuid().toString();saveFile=std::move(path);collecting=true;saveWritten=false;savePathNeeded=saveFile.empty();
        deadline=now()+120000;checkpoints.clear();checkpointTasks.clear();saveAcks.clear();writeTask.reset();captureOwnCheckpoint();
        for(const auto& peer:required)send(peer,"snapshot_request");
    }
    bool markSavedLocal(std::filesystem::path path)
    {
        if(commands.snapshot().revision!=revision){error=juce::String::fromUTF8("Revision wurde während der gemeinsamen Speicherung geändert.");return false;}
        if(commands.clusterProject()->identity!=saveIdentity)
        {
            auto converted=std::make_shared<model::ProjectState>(*frozen.project);converted->nextId=frozen.nextId;converted->identity=saveIdentity;converted->clusterCheckpoints.clear();converted->clusterSaveRevision.clear();
            const auto installed=commands.installCoordinatedProject(converted,revision);if(!installed.ok()){error="Cluster-Konvertierung fehlgeschlagen.";return false;}
            revision=commands.snapshot().revision;localGeneration=commands.projectGeneration();
        }
        const control::ProjectSaveSnapshot saved{commands.clusterProject(),commands.nextClusterObjectId(),commands.projectGeneration()};
        if(!commands.finishProjectSave(std::move(path),saved).ok()){error=juce::String::fromUTF8("Gemeinsamer Speicherstand konnte nicht bestätigt werden.");return false;}
        return true;
    }
    bool checkpointSent{};std::uint64_t checkpointSentConnection{};
    void pollSave()
    {
        if(!collecting || !ownCheckpoint)return;
        if(!ownCheckpoint->done.load(std::memory_order_acquire))return;
        if(ownCheckpoint->error.isNotEmpty())
        {
            const auto reason=juce::String::fromUTF8("Checkpoint/Medien unvollständig: ")+node+" - "+ownCheckpoint->error;
            if(worker){collecting=false;auto v=frame("save_rejected",coordinator);v.getDynamicObject()->setProperty("reason",reason);wire->sendProject(coordinator,v);error=reason;return;}
            collecting=false;fail(reason,commitStarted);return;
        }
        if(worker)
        {
            if(!checkpointSent || checkpointSentConnection!=wire->connection(coordinator))
            {
                auto v=frame("project-checkpoint",coordinator);v.getDynamicObject()->setProperty("checkpoint",checkpointJson(ownCheckpoint->checkpoint));
                if(wire->send(coordinator,v)){checkpointSent=true;checkpointSentConnection=wire->connection(coordinator);}
            }
            return;
        }
        checkpoints[node]=ownCheckpoint->checkpoint;
        for(auto it=checkpointTasks.begin();it!=checkpointTasks.end();)
        {
            const auto& task=it->second;if(!task->done.load(std::memory_order_acquire)){++it;continue;}
            if(task->error.isNotEmpty()){collecting=false;fail(juce::String::fromUTF8("Worker-Checkpoint ungültig: ")+it->first+" - "+task->error,false);return;}
            if(!sameTimeline(*task->project,*frozen.project)){collecting=false;fail("Widerspruechliche gemeinsame Timeline: "+it->first,false);return;}
            checkpoints[it->first]=task->checkpoint;it=checkpointTasks.erase(it);
        }
        if(!writeTask && !savePathNeeded && checkpoints.size()==required.size()+1)
        {
            auto complete=std::make_shared<model::ProjectState>(*frozen.project);complete->identity=saveIdentity;complete->nextId=frozen.nextId;complete->clusterSaveRevision=saveRevision.toStdString();complete->clusterCheckpoints.clear();
            for(const auto& [peer,c]:checkpoints)complete->clusterCheckpoints.push_back(c);
            if(!model::validProject(*complete)){collecting=false;fail(juce::String::fromUTF8("Gemeinsames Projekt unvollständig oder Checkpoint-Größenlimit überschritten."),false);return;}
            phase="Committing";commitStarted=true;deadline=now()+120000;if(!persist())return;
            writeTask=std::make_shared<WriteTask>();const auto job=writeTask;const auto path=saveFile;commands.setProjectFileBusy(true);
            std::thread([job,path,complete]
            {
                try{job->result=control::writeProjectFile(path,*complete,complete->nextId);}catch(...){job->result={control::Error::ioFailure};}
                job->done.store(true,std::memory_order_release);
            }).detach();
        }
        if(writeTask && writeTask->done.load(std::memory_order_acquire) && !saveWritten)
        {
            commands.setProjectFileBusy(false);
            if(!writeTask->result.ok()){collecting=false;commitStarted=false;fail(juce::String::fromUTF8("Die vollständige zentrale Projektdatei konnte nicht atomar gespeichert werden. Kein erfolgreicher Save."),false);return;}
            if(!markSavedLocal(saveFile)){collecting=false;fail(error,true);return;}
            saveWritten=true;deadline=now()+10000;
            if(!saveBeforeNew)localInstalled=true;
            if(!persist())return;
            for(const auto& peer:required)send(peer,"save_commit");
        }
        if(saveWritten && saveBeforeNew && saveAcks.size()==required.size())
        {
            collecting=false;saveBeforeNew=false;phase="Prepared";commitStarted=false;decide(2);
        }
    }
    juce::String restoreBlocker(const model::ProjectState& p) const
    {
        for(const auto& slot:p.plugins)if(slot.enabled)
        {
            const auto track=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==slot.channel;});
            if(track!=p.tracks.end() && track->clusterHostId)
            {
                const auto root=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==track->clusterHostId;});
                if(root!=p.tracks.end() && root->clusterPlayback.mode!=model::ClusterPlaybackMode::disabled)continue;
            }
            bool found=false;
            for(std::size_t offset=0;;)
            {
                const auto page=commands.pluginCatalog(offset);
                for(const auto& entry:page.items)if(!entry.skipAutomatic && (entry.description.key==slot.description.key || !slot.classId.empty() && entry.classId==slot.classId))found=true;
                if(found || !page.nextOffset)break;offset=*page.nextOffset;
            }
            if(!found)return juce::String::fromUTF8("Plugin ist auf diesem Host nicht verfügbar oder gesperrt: ")+juce::String(slot.description.name);
        }
        return {};
    }
    void readOpen(std::filesystem::path path,const juce::String& initiator,const juce::String& op)
    {
        if(assets){for(const auto& [peer,scope]:recoveryTokens)assets->revoke(scope);for(const auto& scope:localRecoveryScopes)assets->revoke(scope);}recoveryTokens.clear();recoveryOperations.clear();mediaInvitations.clear();mediaAvailable.clear();localRecoveryScopes.clear();masterMediaCheck.reset();
        openFile=std::move(path);openRequester=initiator;openChoiceOperation=op;openPathNeeded=false;loadDocument.reset();loadedLocal.reset();openChecks.clear();loadDispatched.clear();
        readTask=std::make_shared<ReadTask>();readTask->revision=commands.snapshot().revision;readTask->generation=commands.projectGeneration();readTask->project=std::make_shared<model::ProjectState>();
        const auto job=readTask;const auto file=openFile;commands.setProjectFileBusy(true);openDeadline=now()+300000;
        std::thread([job,file]
        {
            try{job->result=control::readProjectFile(file,*job->project);}catch(...){job->result={control::Error::ioFailure};}
            job->done.store(true,std::memory_order_release);
        }).detach();
    }
    void openFailure(const juce::String& reason)
    {
        if(assets){for(const auto& [peer,scope]:recoveryTokens)assets->revoke(scope);for(const auto& scope:localRecoveryScopes)assets->revoke(scope);}recoveryTokens.clear();recoveryOperations.clear();localRecoveryScopes.clear();mediaAvailable.clear();
        error=juce::String::fromUTF8("Cluster-Projekt konnte nicht geöffnet werden: ")+reason;commands.setProjectFileBusy(false);readTask.reset();
        for(auto& [peer,task]:openChecks)task->stop.request_stop();openChecks.clear();loadDocument.reset();loadedLocal.reset();openPathNeeded=false;
    }
    void pollOpen()
    {
        if(readTask)
        {
            if(now()>openDeadline){openFailure(juce::String::fromUTF8("Dateiprüfung oder Teilnehmerabgleich abgelaufen."));return;}
            if(!readTask->done.load(std::memory_order_acquire))return;
            if(!readTask->result.ok()){openFailure(juce::String::fromUTF8("Ungültige oder nicht lesbare zentrale Datei."));return;}
            if(readTask->revision!=commands.snapshot().revision || readTask->generation!=commands.projectGeneration()){openFailure(juce::String::fromUTF8("Aktueller Song wurde während der Dateiprüfung geändert."));return;}
            if(!loadDocument)
            {
                loadDocument=readTask->project;
                if(loadDocument->identity.type!=Type::cluster || loadDocument->identity.coordinator!=node.toStdString() || loadDocument->clusterCheckpoints.size()!=loadDocument->identity.participants.size())
                {openFailure(juce::String::fromUTF8("Vollständige Cluster-Datei des aktuellen Masters erforderlich; keine automatische Identitätsumschreibung."));return;}
                if(openRequester!=node && std::find(loadDocument->identity.participants.begin(),loadDocument->identity.participants.end(),openRequester.toStdString())==loadDocument->identity.participants.end()){openFailure(juce::String::fromUTF8("Auslösender Worker ist kein Teilnehmer der gewählten zentralen Datei."));return;}
                loadIdentity=loadDocument->identity;loadRevision=juce::String(loadDocument->clusterSaveRevision);
                if(!model::projectUuid(loadDocument->clusterSaveRevision)){openFailure("Gemeinsame Speicherrevision fehlt.");return;}
                for(const auto& c:loadDocument->clusterCheckpoints)openChecks[juce::String(c.nodeId)]=verifyCheckpoint(c,loadIdentity,directory/"open",!assets && c.nodeId==node.toStdString());
            }
            for(const auto& [peer,task]:openChecks)
            {
                if(!task->done.load(std::memory_order_acquire))return;
                if(task->error.isNotEmpty()){openFailure(peer+" - "+task->error);return;}
                if(!sameTimeline(*task->project,*loadDocument)){openFailure("Widerspruechliche gemeinsame Timeline: "+peer);return;}
            }
            const auto own=openChecks.find(node);if(own==openChecks.end()){openFailure("Master-Checkpoint fehlt.");return;}
            auto expected=*loadDocument;expected.clusterCheckpoints.clear();expected.clusterSaveRevision.clear();
            if(expected!=*own->second->project){openFailure(juce::String::fromUTF8("Zentraler Master-Zustand stimmt nicht mit seinem Checkpoint überein."));return;}
            loadedLocal=own->second->project;
            for(const auto& n:loadIdentity.participants)if(n!=node.toStdString())
            {
                const juce::String peer(n);if(!wire->projectSupported(peer)){openFailure("Verpflichtender Teilnehmer offline oder inkompatibel: "+peer);return;}
                const auto at=peers.find(peer);if(at==peers.end() || at->second.connection!=wire->connection(peer))return;
            }
            if(assets)
            {
                for(const auto& [peer,task]:openChecks)if(peer!=node)
                {
                    recoveryTokens[peer]="open:"+openChoiceOperation.toStdString()+":"+peer.toStdString();recoveryOperations[peer]=openChoiceOperation;
                    if(!mediaInvitations.contains(peer))
                    {
                        auto v=frame("project-media",peer);v.getDynamicObject()->setProperty("operation",openChoiceOperation);v.getDynamicObject()->setProperty("sourceToken",peers.at(peer).token);v.getDynamicObject()->setProperty("checkpoint",checkpointJson(task->checkpoint));
                        if(wire->send(peer,v))mediaInvitations.insert(peer);
                    }
                }
                // Probe cache copies without requesting bytes from a host that
                // only lists an asset in its checkpoint but has lost that file.
                for(const auto& [peer,scope]:recoveryTokens)for(const auto& [node,task]:openChecks)
                    for(const auto& descriptor:audioAssets(*task->project))(void)assets->recover(descriptor,scope,false);
                const bool allReported=std::all_of(openChecks.begin(),openChecks.end(),[&](const auto& entry){return entry.first==node || mediaAvailable.contains(entry.first);});
                bool ready=true;
                for(const auto& descriptor:audioAssets(*loadedLocal))
                {
                    const auto hash=descriptor["sha256"].toString();const auto localScope="openlocal:"+openChoiceOperation.toStdString()+":"+hash.toStdString();localRecoveryScopes.insert(localScope);
                    if(assets->recover(descriptor,localScope,false))continue;
                    if(!assets->missing(descriptor,localScope)){ready=false;continue;}
                    juce::String provider;
                    for(const auto& [peer,available]:mediaAvailable)if(available.contains(hash)){provider=peer;break;}
                    if(provider.isEmpty()){if(allReported){openFailure(juce::String::fromUTF8("Medium fehlt auf allen geprüften Teilnehmern."));return;}ready=false;continue;}
                    if(!assets->recover(descriptor,recoveryTokens.at(provider),true))ready=false;
                }
                if(!ready)return;
                if(!masterMediaCheck){masterMediaCheck=verifyCheckpoint(own->second->checkpoint,loadIdentity,directory/"open",true);return;}
                if(!masterMediaCheck->done.load(std::memory_order_acquire))return;
                if(masterMediaCheck->error.isNotEmpty()){openFailure(masterMediaCheck->error);return;}
            }
            const auto unavailable=restoreBlocker(*loadedLocal);if(unavailable.isNotEmpty()){openFailure(unavailable);return;}
            commands.setProjectFileBusy(false);const auto result=begin(openRequester,openChoiceOperation,"open");
            if(result.isNotEmpty()){openFailure(result);return;}readTask.reset();
        }
        if(!worker && action=="open" && phase=="Preparing" && loadDocument)
        {
            for(const auto& peer:required)if(!loadDispatched.contains(peer))
            {
                if(assets)
                {
                    auto& scope=recoveryTokens[peer];if(scope.empty())scope="open:"+operation.toStdString()+":"+peer.toStdString();
                    recoveryOperations[peer]=operation;
                    if(!recoverAudio(*loadedLocal,scope))continue;
                }
                const auto cp=std::find_if(loadDocument->clusterCheckpoints.begin(),loadDocument->clusterCheckpoints.end(),[&](const auto& c){return c.nodeId==peer.toStdString();});
                if(cp==loadDocument->clusterCheckpoints.end()){fail("Worker-Checkpoint fehlt: "+peer,false);return;}
                auto v=frame("project-load",peer);v.getDynamicObject()->setProperty("checkpoint",checkpointJson(*cp));
                if(wire->send(peer,v))loadDispatched.insert(peer);
            }
        }
        if(worker && action=="open" && phase=="Preparing" && incomingLoad && incomingLoad->done.load(std::memory_order_acquire))
        {
            if(assets && !incomingMediaVerified && incomingLoad->error.isEmpty() && incomingLoad->project)
            {
                if(!recoverAudio(*incomingLoad->project,recoveryTokens[coordinator]))return;
                incomingMediaVerified=true;incomingLoad=verifyCheckpoint(incomingLoad->checkpoint,loadIdentity,directory/"open",true);return;
            }
            auto reason=incomingLoad->error;if(reason.isEmpty() && incomingLoad->project)reason=restoreBlocker(*incomingLoad->project);
            if(reason.isNotEmpty())
            {
                auto v=frame("rejected",coordinator);v.getDynamicObject()->setProperty("reason",reason);wire->sendProject(coordinator,v);error=reason;return;
            }
            loadedLocal=incomingLoad->project;phase="Prepared";deadline=now()+125000;if(persist())preparedReply(coordinator);
        }
    }
    Json dirtyParticipants,participantLabels;
    void message(const MasterSyncWire::ProjectMessage& packet)
    {
        const auto& v=packet.body;const auto& peer=packet.peer;const auto kind=v["kind"].toString();
        if(!v["version"].isInt() || int(v["version"])!=1 || v["origin"].toString()!=peer || !uuid(v["session"]) || !wire->projectSupported(peer))return;
        if(kind=="hello")
        {
            if(!v["token"].isString() || v["token"].toString().length()>140 || !v["phase"].isString())return;
            const auto previous=peers.find(peer);const bool first=previous==peers.end() || previous->second.session!=v["session"].toString() || previous->second.connection!=packet.connection;
            const auto a=v["actual"];peers[peer]={v["session"].toString(),v["token"].toString(),v["phase"].toString(),a["songId"].toString(),a["songGeneration"].toString(),packet.connection,now()};if(v["hostName"].isString() && model::validName(v["hostName"].toString().toStdString()))peers[peer].name=v["hostName"].toString();
            peers[peer].graphReady=v["graphReady"].isBool() && bool(v["graphReady"]);if(first)hello(peer);
            const auto recovery=v["restartCheckpoint"];if(recovery.isObject() && encode(recovery).getNumBytesAsUTF8()<=1024)peerRecovery[peer]=recovery.clone();else peerRecovery.erase(peer);
            if(!worker && phase=="Active" && peers[peer].phase=="Active" && peers[peer].graphReady && peers[peer].song==juce::String(target.songId) && peers[peer].generation==juce::String(target.songGeneration) && bool(recovery["ready"]) && recovery["session"].toString()==peers[peer].session && recovery["operation"].toString()==operation && validContentHash(recovery["sha256"].toString()) && (!extraBlocker || extraBlocker().isEmpty()))
            {
                const ResumePeer next{peers[peer].session,recovery["sha256"].toString(),operation};const auto previous=knownRecovery.find(peer);
                if(previous==knownRecovery.end() || previous->second.session!=next.session || previous->second.hash!=next.hash || previous->second.operation!=next.operation){knownRecovery[peer]=next;(void)persist();}
            }
            if(!worker && (phase=="Aborted" || phase=="RecoveryRequired" && !commitStarted) && v["operation"].toString()==operation && (v["phase"].toString()=="Preparing" || v["phase"].toString()=="Prepared" || v["phase"].toString()=="RecoveryRequired"))send(peer,"abort");
            return;
        }
        const auto found=peers.find(peer);if(found==peers.end() || found->second.session!=v["session"].toString() || found->second.connection!=packet.connection || v["recipientSession"].toString()!=session)return;
        if(kind=="project-media")
        {
            model::ProjectIdentity identity;model::ClusterCheckpoint checkpoint;
            if(!worker || locked() && phase!="RecoveryRequired" && phase!="Offline" || !uuid(v["operation"]) || v["sourceToken"].toString()!=token() || !parseIdentity(v["loadIdentity"],identity) || identity.coordinator!=peer.toStdString() || !parseCheckpoint(v["checkpoint"],checkpoint) || checkpoint.nodeId!=node.toStdString())return;
            const auto current=commands.clusterProject()->identity;if(current.type==Type::cluster && current.coordinator!=peer.toStdString())return;
            if(mediaOffers.contains(peer) && mediaOffers.at(peer).operation==v["operation"].toString())return;
            if(assets && recoveryTokens.contains(peer))assets->revoke(recoveryTokens.at(peer));
            recoveryOperations[peer]=v["operation"].toString();recoveryTokens[peer]="open:"+v["operation"].toString().toStdString()+":"+node.toStdString();
            mediaOffers[peer]={v["operation"].toString(),verifyCheckpoint(std::move(checkpoint),identity,directory/"open-media",false),now()+300000};return;
        }
        if(kind=="project-assets")
        {
            if(assets && assetActive(peer) && v["operation"].toString()==recoveryOperations.at(peer) && recoveryTokens.contains(peer))assets->receive(recoveryTokens.at(peer),v["payload"]);
            return;
        }
        if(kind=="project-media-ready")
        {
            const auto rows=v["available"];if(worker || !readTask || v["operation"].toString()!=openChoiceOperation || !openChecks.contains(peer) || !rows.isArray() || rows.size()>1024)return;
            std::set<juce::String> expected,available;for(const auto& descriptor:audioAssets(*openChecks.at(peer)->project))expected.insert(descriptor["sha256"].toString());
            for(const auto& hash:*rows.getArray()){if(!hash.isString() || !validContentHash(hash.toString()) || !expected.contains(hash.toString()))return;available.insert(hash.toString());}mediaAvailable[peer]=std::move(available);return;
        }
        if(kind=="cluster_open_request")
        {
            if(worker || !uuid(v["operation"]) || v["sourceToken"].toString()!=found->second.token)return;
            const bool allowed=(!locked() || phase=="RecoveryRequired" || phase=="Offline") && !readTask && !openPathNeeded;
            if(!allowed){auto reply=frame("request_rejected",peer);reply.getDynamicObject()->setProperty("operation",v["operation"]);reply.getDynamicObject()->setProperty("reason","Andere Projektoperation aktiv.");wire->sendProject(peer,reply);return;}
            openRequester=peer;openChoiceOperation=v["operation"].toString();openPathNeeded=true;openDeadline=now()+120000;
            auto reply=frame("file_choice",peer);reply.getDynamicObject()->setProperty("operation",openChoiceOperation);wire->sendProject(peer,reply);return;
        }
        if(kind=="file_choice" && worker && v["operation"].toString()==pendingRequest && peer==coordinator)
        {deadline=now()+125000;return;}
        if(kind=="cluster_new_song_request" || kind=="cluster_save_request" || kind=="cluster_close_request")
        {
            if(worker || !uuid(v["operation"]) || v["sourceToken"].toString()!=found->second.token)return;
            if(v["operation"].toString()==operation)return;
            if(kind=="cluster_save_request" && !locked() && pendingRequest.isEmpty())saveFile=bool(v["saveAs"])?std::filesystem::path{}:commands.snapshot().filePath;
            const auto result=begin(peer,v["operation"].toString(),kind=="cluster_save_request"?"save":kind=="cluster_close_request"?"close":"new");if(result.isNotEmpty()){auto reply=frame("request_rejected",peer);reply.getDynamicObject()->setProperty("reason",result);reply.getDynamicObject()->setProperty("operation",v["operation"]);wire->sendProject(peer,reply);}return;
        }
        if(kind=="request_rejected" && worker && peer==coordinator && pendingRequest.isNotEmpty() && v["operation"].toString()==pendingRequest)
        {pendingRequest.clear();error=v["reason"].toString();return;}
        if(kind=="prepare")
        {
            model::ProjectIdentity incoming;if(!worker || !parseIdentity(v["target"],incoming) || incoming.coordinator!=peer.toStdString() || std::find(incoming.participants.begin(),incoming.participants.end(),node.toStdString())==incoming.participants.end() || !uuid(v["operation"]))return;
            const auto op=v["operation"].toString();
            const auto requested=v["action"].toString();if(requested!="new" && requested!="save" && requested!="open" && requested!="close")return;
            if(operation==op && target==incoming && phase=="Prepared"){preparedReply(peer);return;}
            const bool recovering=requested=="open" && (phase=="RecoveryRequired" || phase=="Offline");
            if((locked() && !recovering) || v["sourceToken"].toString()!=token())return;
            model::ProjectIdentity incomingIdentity;
            if(requested=="open" && (!parseIdentity(v["loadIdentity"],incomingIdentity) || !uuid(v["loadRevision"]) || incomingIdentity.coordinator!=peer.toStdString()))return;
            previousUnresolved=recovering;if(incomingLoad)incomingLoad->stop.request_stop();incomingLoad.reset();loadedLocal.reset();incomingMediaVerified=false;recoveryTokens.clear();recoveryOperations.clear();mediaOffers.clear();
            if(requested=="open"){loadIdentity=incomingIdentity;loadRevision=v["loadRevision"].toString();}
            collecting=false;saveBeforeNew=false;checkpointSent=false;ownCheckpoint.reset();dirtyParticipants=Json{};participantLabels=Json{};operation=op;action=requested;target=std::move(incoming);coordinator=peer;requester=v["requester"].toString();pendingRequest.clear();
            required.clear();for(const auto& n:target.participants)if(n!=node.toStdString())required.push_back(juce::String(n));
            if(!freeze()){auto reply=frame("rejected",peer);reply.getDynamicObject()->setProperty("reason",error);wire->sendProject(peer,reply);phase=previousUnresolved?"RecoveryRequired":"Aborted";return;}
            phase=action=="open"?"Preparing":"Prepared";localInstalled=false;commitStarted=false;deadline=now()+125000;
            if(persist() && action!="open")preparedReply(peer);return;
        }
        if(v["operation"].toString()!=operation || !uuid(v["operation"]))return;
        model::ProjectIdentity received;if(!parseIdentity(v["target"],received) || received!=target)return;
        if(v["action"].toString()!=action)return;
        if(kind=="recovery_required" && worker && peer==coordinator)
        {phase="RecoveryRequired";error="Koordinator meldet eine ungeklaerte gemeinsame Generation.";commands.setProjectLifecycleLocked(true);persist();return;}
        if(kind=="prepared" && !worker && phase=="Preparing")
        {
            auto at=votes.find(peer);if(at==votes.end() || at->second.session!=v["session"].toString() || v["sourceToken"].toString()!=at->second.token || !v["dirty"].isBool())return;
            if(!unsignedId(v["revision"],at->second.revision))return;
            at->second.prepared=true;at->second.dirty=bool(v["dirty"]);return;
        }
        if(kind=="rejected" && !worker && phase=="Preparing")
        {votes[peer].reason=v["reason"].toString();fail("Teilnehmer lehnt Vorbereitung ab: "+peer+" - "+votes[peer].reason,false);return;}
        if(kind=="decision_needed" && worker && phase=="Prepared" && requester==node && peer==coordinator)
        {if(v["dirty"].isArray() && v["dirty"].size()<=17)dirtyParticipants=v["dirty"].clone();if(v["labels"].isArray() && v["labels"].size()<=17 && std::all_of(v["labels"].getArray()->begin(),v["labels"].getArray()->end(),[](const auto& label){return label.isString() && label.toString().length()<=180;}))participantLabels=v["labels"].clone();return;}
        if(kind=="decision" && !worker && peer==requester && phase=="Prepared" && v["choice"].isInt())
        {decide(int(v["choice"]));return;}
        if(kind=="abort" && worker && peer==coordinator && (phase=="Preparing" || phase=="Prepared" || phase=="RecoveryRequired" && !journalLoaded) && !commitStarted)
        {collecting=false;if(incomingLoad)incomingLoad->stop.request_stop();if(ownCheckpoint)ownCheckpoint->stop.request_stop();phase=previousUnresolved?"RecoveryRequired":"Aborted";error="Gemeinsamer Projektwechsel abgebrochen.";if(persist()){commands.setProjectLifecycleLocked(previousUnresolved);if(!previousUnresolved)frozen={};++boundary;}return;}
        if(kind=="project-load" && worker && peer==coordinator && action=="open" && phase=="Preparing" && !incomingLoad && v["loadRevision"].toString()==loadRevision)
        {
            model::ClusterCheckpoint checkpoint;if(!parseCheckpoint(v["checkpoint"],checkpoint) || checkpoint.nodeId!=node.toStdString())return;
            recoveryTokens[peer]="open:"+operation.toStdString()+":"+node.toStdString();
            recoveryOperations[peer]=operation;
            incomingLoad=verifyCheckpoint(std::move(checkpoint),loadIdentity,directory/"open",!assets);return;
        }
        if(kind=="snapshot_request" && worker && peer==coordinator && phase=="Prepared")
        {
            model::ProjectIdentity saved;if(!uuid(v["saveRevision"]) || !parseIdentity(v["saveIdentity"],saved))return;
            const auto current=commands.clusterProject()->identity;
            if(action=="save"?saved!=target:current.type==Type::cluster?saved!=current:saved.coordinator!=coordinator.toStdString() || saved.participants!=target.participants)return;
            if(collecting){if(saveRevision==v["saveRevision"].toString())checkpointSent=false;return;}
            saveRevision=v["saveRevision"].toString();saveIdentity=saved;collecting=true;saveBeforeNew=action!="save";checkpointSent=false;deadline=now()+120000;captureOwnCheckpoint();return;
        }
        if(kind=="project-checkpoint" && !worker && collecting && phase=="Prepared" && v["saveRevision"].toString()==saveRevision)
        {
            const auto vote=votes.find(peer);model::ClusterCheckpoint checkpoint;
            if(vote==votes.end() || packet.connection!=vote->second.connection || !parseCheckpoint(v["checkpoint"],checkpoint) || checkpoint.nodeId!=peer.toStdString() || checkpoint.localRevision!=vote->second.revision)return;
            if(!checkpoints.contains(peer) && !checkpointTasks.contains(peer))checkpointTasks[peer]=verifyCheckpoint(std::move(checkpoint),saveIdentity,directory/"validation",false);return;
        }
        if(kind=="save_rejected" && !worker && collecting)
        {collecting=false;fail(juce::String::fromUTF8("Gemeinsame Speicherung unvollständig: ")+peer+" - "+v["reason"].toString(),commitStarted);return;}
        if(kind=="save_commit" && worker && peer==coordinator && collecting && v["saveRevision"].toString()==saveRevision)
        {
            if(action=="save" && localInstalled && actualTarget()){installedReply(peer,"installed");return;}
            if(saveAcks.contains(node)){send(peer,"save_ack");return;}
            if((phase!="Prepared" && !(phase=="RecoveryRequired" && !journalLoaded)) || !ownCheckpoint || !ownCheckpoint->done.load(std::memory_order_acquire) || ownCheckpoint->error.isNotEmpty())return;
            commitStarted=true;if(!saveBeforeNew)phase="Committing";if(!persist())return;
            if(!markSavedLocal({})){fail(error,true);return;}
            if(saveBeforeNew){commitStarted=false;saveAcks.insert(node);send(peer,"save_ack");}
            else{localInstalled=true;localGeneration=commands.projectGeneration();deadline=now()+10000;persist();}
            return;
        }
        if(kind=="save_ack" && !worker && saveBeforeNew && saveWritten && v["saveRevision"].toString()==saveRevision)
        {saveAcks.insert(peer);return;}
        if(kind=="commit" && worker && peer==coordinator && action!="save")
        {
            if(actualTarget() && (phase=="Committing" || phase=="Active")){installedReply(peer,"installed");return;}
            if((phase!="Prepared" && !(phase=="RecoveryRequired" && !journalLoaded && !commitStarted && frozen.project)) || commands.snapshot().revision!=revision)return;
            phase="Committing";commitStarted=true;deadline=now()+10000;if(persist())install();return;
        }
        if((kind=="installed" || kind=="active_ack") && !worker && (phase=="Committing" || phase=="RecoveryRequired" || phase=="Offline"))
        {
            model::ProjectIdentity actual;auto at=votes.find(peer);
            if(at==votes.end() || at->second.session!=v["session"].toString() || at->second.connection!=packet.connection || !parseActual(v["actual"],actual) || actual!=expectedActual())return;
            at->second.reason.clear();at->second.installed=true;at->second.active=kind=="active_ack" || at->second.active;at->second.song=juce::String(actual.songId);at->second.generation=juce::String(actual.songGeneration);if(v["sourceToken"].isString() && v["sourceToken"].toString().length()<=140)peers[peer].token=v["sourceToken"].toString();peers[peer].song=juce::String(actual.songId);peers[peer].generation=juce::String(actual.songGeneration);peers[peer].graphReady=true;peers[peer].phase=kind=="active_ack"?"Active":"Committing";return;
        }
        if(kind=="activate" && worker && peer==coordinator && localInstalled && actualTarget() && (phase=="Committing" || phase=="Offline" || phase=="RecoveryRequired" || phase=="Active" || action=="close" && phase=="Idle"))
        {
            const auto build=commands.audioBuildStatus();if(build->building || build->revision!=commands.snapshot().revision || !build->error.empty() || !build->readiness.ready())return;
            if(journalLoaded && action!="open")return;
            peers[peer].song=juce::String(target.songId);peers[peer].generation=juce::String(target.songGeneration);peers[peer].phase="Active";
            phase="Active";error.clear();previousUnresolved=false;journalLoaded=false;if(persist()){commands.setProjectLifecycleLocked(false);frozen={};installedReply(peer,"active_ack");if(action=="close")finishClosed();}return;
        }
    }
    void pump()
    {
        if(restartRecovery)
        {
            restartRecovery->observe(commands.clusterProject()->identity,operation,session,phase=="Active" && !commands.projectLifecycleLocked());
            if(startupRestore && !startupRestored && (phase=="RecoveryRequired" || phase=="Offline") && target==startupTarget && operation==startupOperation && commands.clusterProject()==startupProject && commands.snapshot().revision==startupRevision && commands.projectGeneration()==startupGeneration)
            {
                if(const auto restored=restartRecovery->restored())
                {
                    auto project=std::make_shared<model::ProjectState>(*restored);project->nextId=std::max(project->nextId,commands.nextClusterObjectId());
                    const auto installed=commands.installCoordinatedProject(project,startupRevision);
                    if(installed.ok()){startupRestored=true;localInstalled=true;commitStarted=true;journalLoaded=false;collecting=false;localGeneration=commands.projectGeneration();error=juce::String::fromUTF8("Lokaler Checkpoint geprüft. Warte auf Identitäts- und Generationsbestätigung aller Teilnehmer.");persist();}
                    else{startupRestore=false;error=juce::String::fromUTF8("Wiederaufnahme des Worker-Checkpoints abgelehnt: ")+juce::String::fromUTF8(control::errorMessage(installed.error));}
                }
                else if(restartRecovery->error().isNotEmpty()){startupRestore=false;error=restartRecovery->error();}
            }
        }
        const auto actual=commands.clusterProject()->identity;
        if(!locked() && localGeneration!=commands.projectGeneration())
        {
            phase="Idle";operation.clear();target={};required.clear();votes.clear();localGeneration=commands.projectGeneration();
            std::error_code ec;std::filesystem::remove(directory/"transition.json",ec); // Only this coordinator's journal, never a song.
        }
        auto destinations=wire->projectPeerIds();for(const auto& p:linked)if(std::find(destinations.begin(),destinations.end(),p)==destinations.end())destinations.push_back(p);for(const auto& p:required)if(std::find(destinations.begin(),destinations.end(),p)==destinations.end())destinations.push_back(p);
        const auto time=now();
        if(openPathNeeded && time>openDeadline)
        {
            if(openRequester!=node){auto v=frame("request_rejected",openRequester);v.getDynamicObject()->setProperty("operation",openChoiceOperation);v.getDynamicObject()->setProperty("reason","Zentrale Dateiauswahl abgelaufen.");wire->sendProject(openRequester,v);}openPathNeeded=false;error="Zentrale Dateiauswahl abgelaufen.";
        }
        if(time-lastHello>250)
        {for(const auto& peer:destinations)if(wire->projectSupported(peer))hello(peer);lastHello=time;}
        for(const auto& m:wire->drainProjects())message(m);
        if(assets)for(auto it=mediaOffers.begin();it!=mediaOffers.end();)
        {
            const auto peer=it->first;auto& offer=it->second;
            if(now()>offer.expires || !wire->online(peer)){if(recoveryTokens.contains(peer))assets->revoke(recoveryTokens.at(peer));it=mediaOffers.erase(it);continue;}
            if(offer.task->done.load(std::memory_order_acquire) && offer.task->error.isEmpty() && offer.task->project)
            {
                bool checked=true;std::set<juce::String> available;for(const auto& descriptor:audioAssets(*offer.task->project))
                {if(assets->recover(descriptor,recoveryTokens.at(peer),false))available.insert(descriptor["sha256"].toString());else if(!assets->missing(descriptor,recoveryTokens.at(peer)))checked=false;}
                auto rows=array();for(const auto& hash:available)rows.append(hash);const auto signature=juce::JSON::toString(rows,true);
                if(checked && (signature!=offer.lastReady || now()-offer.sent>1000))
                {auto v=frame("project-media-ready",peer);v.getDynamicObject()->setProperty("operation",offer.operation);v.getDynamicObject()->setProperty("available",rows);if(wire->send(peer,v)){offer.lastReady=signature;offer.sent=now();}}
            }
            ++it;
        }
        if(phase=="Active")
        {
            for(const auto& peer:required)if((!worker || peer==coordinator) && !wire->online(peer))
            {if(!worker){for(auto& [node,vote]:votes)vote.active=false;for(const auto& member:required)send(member,"recovery_required");}phase="Offline";error="Projektteilnehmer offline: "+peer;
                // Keep the committed master graph playing while edits and
                // network audio wait for participants to confirm the generation.
                commands.setProjectLifecycleLocked(true,worker || collecting);break;}
            for(const auto& peer:required)if((!worker || peer==coordinator) && wire->online(peer))
            {
                const auto remote=peers.find(peer);if(worker && remote!=peers.end() && remote->second.connection==wire->connection(peer) && (remote->second.phase=="RecoveryRequired" || remote->second.phase=="Offline")){phase="RecoveryRequired";error="Koordinator wartet auf eine gemeinsame Generation.";commands.setProjectLifecycleLocked(true);persist();break;}

                const auto at=peers.find(peer);if(at!=peers.end() && at->second.connection==wire->connection(peer) && (at->second.song!=juce::String(target.songId) || at->second.generation!=juce::String(target.songGeneration)))
                {fail(juce::String::fromUTF8("Teilnehmer meldet eine andere tatsächliche Generation: ")+peer,true);break;}
                if(!worker && at!=peers.end() && at->second.connection==wire->connection(peer) && (at->second.phase=="RecoveryRequired" || at->second.phase=="Offline"))
                {
                    // An in-flight Offline hello can arrive after a worker's
                    // activation ACK. Re-confirm the current generation rather
                    // than leaving the master Active while that worker is locked.
                    for(auto& [member,vote]:votes)vote.active=false;
                    phase="Offline";error=juce::String::fromUTF8("Teilnehmer-Aktivierung nach Reconnect wird erneut bestätigt.");
                    commands.setProjectLifecycleLocked(true,collecting);
                    if(persist())for(const auto& member:required)send(member,"activate");break;
                }
            }
        }
        if(phase=="Preparing" || phase=="Prepared")
        {
            const bool lost=worker?!wire->online(coordinator):std::any_of(required.begin(),required.end(),[&](const auto& p){return !wire->online(p) || wire->connection(p)!=votes[p].connection;});
            if(lost || time>deadline){if(worker){phase="RecoveryRequired";error="Prepare abgelaufen: Masterentscheidung muss abgeglichen werden.";persist();}else fail(lost?juce::String::fromUTF8("Verbindung während Prepare unterbrochen."):"Prepare oder Benutzerentscheidung abgelaufen.",false);}
        }
        if(phase=="Committing")
        {
            const bool lost=worker?!wire->online(coordinator):std::any_of(required.begin(),required.end(),[&](const auto& p){return !wire->online(p);});
            if(lost || time>deadline)fail(lost?juce::String::fromUTF8("Verbindung während Commit verloren. Tatsächliche Generationen werden abgeglichen."):juce::String::fromUTF8("Commit-Bestätigungen fehlen. Keine vollständige Rücknahme möglich."),true);
        }
        if((phase=="Offline" || phase=="RecoveryRequired") && !journalLoaded && commitStarted && localInstalled && !worker && !collecting)
        {
            bool all=true;
            for(const auto& peer:required)
            {
                const auto at=peers.find(peer);
                if(!wire->online(peer) || at==peers.end() || at->second.connection!=wire->connection(peer)){all=false;continue;}
                const auto& p=at->second;
                const auto known=knownRecovery.find(peer);const auto checkpoint=peerRecovery.find(peer);
                const bool resumed=known!=knownRecovery.end() && checkpoint!=peerRecovery.end() && known->second.operation==operation && bool(checkpoint->second["ready"]) && checkpoint->second["session"].toString()==known->second.session && checkpoint->second["operation"].toString()==operation && checkpoint->second["sha256"].toString()==known->second.hash;
                if(p.song==juce::String(target.songId) && p.generation==juce::String(target.songGeneration) && p.graphReady && (startupRestored?resumed:p.session==votes[peer].session || resumed))
                {if(votes[peer].connection!=p.connection)votes[peer].active=false;votes[peer].session=p.session;votes[peer].connection=p.connection;votes[peer].installed=true;}
                else if(p.session==votes[peer].session && (p.phase=="Prepared" || p.phase=="RecoveryRequired"))
                {all=false;votes[peer].connection=p.connection;if(time-lastRetry>250)send(peer,"commit");}
                else{all=false;if(p.session!=votes[peer].session && p.song==juce::String(target.songId) && p.generation==juce::String(target.songGeneration) && p.graphReady && !resumed)error=juce::String::fromUTF8("Wiederaufnahme gesperrt: Worker-Checkpoint weicht vom zuletzt bestätigten Stand ab: ")+peer;}
            }
            if(all && time-lastRetry>250)for(const auto& peer:required)send(peer,"activate");
            if(time-lastRetry>250)lastRetry=time;
            if(all && std::all_of(votes.begin(),votes.end(),[](const auto& v){return v.second.active;}))
            {phase="Active";error.clear();if(persist())commands.setProjectLifecycleLocked(false);}
        }
        if((phase=="RecoveryRequired" || phase=="Offline") && collecting && saveWritten && !worker && !journalLoaded)
        {
            const bool sameSessions=std::all_of(required.begin(),required.end(),[&](const auto& peer){const auto at=peers.find(peer);return at!=peers.end() && wire->online(peer) && at->second.session==votes[peer].session && at->second.connection==wire->connection(peer);});
            if(sameSessions){for(const auto& peer:required){votes[peer].connection=wire->connection(peer);votes[peer].active=false;}phase="Committing";activationSent=false;deadline=time+10000;}
        }
        if(phase=="Committing" && !worker && time-lastRetry>250)
        {
            if(!collecting || saveWritten)for(const auto& peer:required)send(peer,activationSent?"activate":collecting?"save_commit":"commit");lastRetry=time;
        }
        if(pendingRequest.isNotEmpty() && time>deadline){pendingRequest.clear();error=juce::String::fromUTF8("Master hat die Anfrage nicht rechtzeitig bestätigt.");}
        pollOpen();pollSave();advance();
    }
    Json status() const
    {
        auto restartPeers=array();for(const auto& [peer,known]:knownRecovery)restartPeers.append(object({{"peer",peer},{"session",known.session},{"sha256",known.hash},{"operation",known.operation}}));
        auto rows=array(),dirty=array();if(localDirty())dirty.append(node);
        for(const auto& [peer,vote]:votes)
        {rows.append(object({{"node",peer},{"prepared",vote.prepared},{"installed",vote.installed},{"active",vote.active},{"reason",vote.reason},{"actualSongId",vote.song},{"actualGeneration",vote.generation}}));if(vote.dirty)dirty.append(peer);}
        if(worker && dirtyParticipants.isArray())dirty=dirtyParticipants;
        return object({{"state",phase},{"worker",worker},{"openFileChoiceRequired",!worker && openPathNeeded},{"openOperation",openChoiceOperation},{"closed",action=="close" && phase=="Idle" && actualTarget()},{"operation",operation},{"action",action},{"coordinator",coordinator},{"requester",requester},{"decisionRequired",action!="save" && !collecting && phase=="Prepared" && requester==node && (!worker || dirtyParticipants.isArray())},{"fileChoiceRequired",!worker && collecting && savePathNeeded},{"saveRevision",saveRevision},{"saveWritten",saveWritten},{"dirtyParticipants",dirty},{"participantLabels",worker && participantLabels.isArray()?participantLabels:labels()},{"participants",rows},{"actual",identity(commands.clusterProject()->identity)},{"target",identity(target)},{"locked",commands.projectLifecycleLocked()},{"synchronized",phase=="Active" && !commands.projectLifecycleLocked()},{"restartCheckpoint",restartRecovery?restartRecovery->descriptor():Json()},{"restartRestored",startupRestored},{"restartPeers",restartPeers},{"restartError",restartRecovery?restartRecovery->error():juce::String{}},{"error",error}});
    }
};
ProjectLifecycle::ProjectLifecycle(control::CommandService& c,juce::String n,bool w,std::filesystem::path p,std::shared_ptr<MasterSyncWire> io):impl_(std::make_unique<Impl>(c,std::move(n),w,std::move(p),std::move(io))){}
ProjectLifecycle::~ProjectLifecycle()=default;
void ProjectLifecycle::setAutomaticRecovery(bool enabled)
{
    auto& s=*impl_;if(s.worker)return;
    if(!enabled){s.startupRestore=false;s.restartRecovery.reset();return;}
    if(!s.restartRecovery)s.restartRecovery=std::make_unique<ProjectRecovery>(s.commands,s.node,s.directory/"restart",true);
    const auto snapshot=s.commands.snapshot();
    if(!s.startupRestore && !s.startupRestored && s.journalLoaded && s.target.type==Type::cluster && s.target.coordinator==s.node.toStdString() && s.phase=="RecoveryRequired" && snapshot.revision==0 && snapshot.trackCount==0 && !snapshot.dirty)
    {
        s.startupProject=s.commands.clusterProject();s.startupTarget=s.target;s.startupOperation=s.operation;s.startupRevision=snapshot.revision;s.startupGeneration=s.commands.projectGeneration();s.startupRestore=s.restartRecovery->beginRestore(s.target,s.operation);if(!s.startupRestore)s.error=s.restartRecovery->error();
    }
}
void ProjectLifecycle::participants(std::vector<juce::String> p,std::function<juce::String()> b)
{
    auto& s=*impl_;const auto& identity=s.commands.clusterProject()->identity;
    for(const auto& n:identity.participants)if(n!=s.node.toStdString())p.push_back(juce::String(n));
    std::sort(p.begin(),p.end());p.erase(std::unique(p.begin(),p.end()),p.end());s.linked=std::move(p);s.extraBlocker=std::move(b);
}
void ProjectLifecycle::pump(){impl_->pump();}
void ProjectLifecycle::prepareShutdown(){auto& s=*impl_;if(s.restartRecovery && (s.phase=="Active" || s.phase=="Offline") && s.commands.clusterProject()->identity==s.target)s.restartRecovery->flush(s.target,s.operation,s.session);}
juce::String ProjectLifecycle::newSong()
{
    auto& s=*impl_;if(!s.worker)return s.begin(s.node,juce::Uuid().toString());
    if(s.locked() || s.pendingRequest.isNotEmpty())return "Projektwechsel oder Wiederherstellung aktiv.";
    const auto blocker=s.blocker();if(blocker.isNotEmpty())return blocker;
    std::set<juce::String> masters;for(const auto& peer:s.wire->projectPeerIds())masters.insert(peer);
    const auto& current=s.commands.clusterProject()->identity;
    if(current.type==Type::cluster){masters.clear();masters.insert(juce::String(current.coordinator));}
    if(masters.size()!=1)return juce::String::fromUTF8("Genau ein verbundener, bestätigter Master ist erforderlich.");
    s.coordinator=*masters.begin();const auto at=s.peers.find(s.coordinator);
    if(at==s.peers.end() || at->second.connection!=s.wire->connection(s.coordinator))return "Generationsabgleich mit dem Master steht aus.";
    s.pendingRequest=juce::Uuid().toString();auto v=s.frame("cluster_new_song_request",s.coordinator);v.getDynamicObject()->setProperty("operation",s.pendingRequest);v.getDynamicObject()->setProperty("sourceToken",s.token());
    s.deadline=now()+5000;if(!s.wire->sendProject(s.coordinator,v)){s.pendingRequest.clear();return "Master ist nicht erreichbar.";}return {};
}
juce::String ProjectLifecycle::decide(const juce::String& operation,int choice)
{
    auto& s=*impl_;if(operation!=s.operation || s.phase!="Prepared" || s.requester!=s.node)return "Veraltete oder fremde Projektentscheidung.";
    if(!s.worker)return s.decide(choice);
    auto v=s.frame("decision",s.coordinator);v.getDynamicObject()->setProperty("choice",choice);
    return s.wire->sendProject(s.coordinator,v)?juce::String{}:juce::String("Master nicht erreichbar.");
}
juce::String ProjectLifecycle::saveProject(std::filesystem::path path,bool saveAs)
{
    auto& s=*impl_;
    if(!s.worker)
    {
        if(s.locked() || s.pendingRequest.isNotEmpty())return "Projektoperation oder Wiederherstellung aktiv.";
        s.saveFile=std::move(path);
        if(s.saveFile.empty() && !saveAs && s.commands.clusterProject()->identity.type==Type::cluster)s.saveFile=s.commands.snapshot().filePath;
        return s.begin(s.node,juce::Uuid().toString(),"save");
    }
    if(!path.empty())return "Ein lokaler Worker-Dateipfad darf nicht auf dem Master verwendet werden.";
    if(s.locked() || s.pendingRequest.isNotEmpty())return "Projektoperation oder Wiederherstellung aktiv.";
    const auto blocker=s.blocker();if(blocker.isNotEmpty())return blocker;
    const auto& current=s.commands.clusterProject()->identity;
    std::set<juce::String> masters;for(const auto& peer:s.wire->projectPeerIds())masters.insert(peer);
    if(current.type==Type::cluster){masters.clear();masters.insert(juce::String(current.coordinator));}
    if(masters.size()!=1)return juce::String::fromUTF8("Genau ein bestätigter Master ist erforderlich.");
    s.coordinator=*masters.begin();const auto at=s.peers.find(s.coordinator);
    if(at==s.peers.end() || at->second.connection!=s.wire->connection(s.coordinator))return "Master-Generationsabgleich steht aus.";
    s.pendingRequest=juce::Uuid().toString();auto v=s.frame("cluster_save_request",s.coordinator);v.getDynamicObject()->setProperty("operation",s.pendingRequest);v.getDynamicObject()->setProperty("sourceToken",s.token());v.getDynamicObject()->setProperty("saveAs",saveAs);
    s.deadline=now()+5000;if(!s.wire->sendProject(s.coordinator,v)){s.pendingRequest.clear();return "Master nicht erreichbar.";}return {};
}
juce::String ProjectLifecycle::savePath(const juce::String& operation,std::filesystem::path path)
{
    auto& s=*impl_;if(s.worker || operation!=s.operation || !s.savePathNeeded || !s.collecting || s.phase!="Prepared")return "Veraltete oder fremde Dateiauswahl.";
    if(path.empty()){s.fail("Gemeinsames Speichern vom Benutzer abgebrochen.",false);return {};}
    s.saveFile=std::move(path);s.savePathNeeded=false;return {};
}
void ProjectLifecycle::receivePayload(const juce::String& peer,const Json& body)
{impl_->message({peer,body,impl_->wire->connection(peer)});}
juce::String ProjectLifecycle::openProject(std::filesystem::path path)
{
    auto& s=*impl_;
    if((s.locked() && s.phase!="RecoveryRequired" && s.phase!="Offline") || s.readTask || s.openPathNeeded || s.pendingRequest.isNotEmpty())return "Andere Projektoperation aktiv.";
    if(!s.worker)
    {
        const auto op=juce::Uuid().toString();
        if(path.empty()){s.openRequester=s.node;s.openChoiceOperation=op;s.openPathNeeded=true;s.openDeadline=now()+120000;}
        else s.readOpen(std::move(path),s.node,op);
        return {};
    }
    if(!path.empty())return juce::String::fromUTF8("Lokale Worker-Dateipfade werden nicht zum Master übertragen. Zentrale Dateiauswahl auf dem Master verwenden.");
    std::set<juce::String> masters;for(const auto& peer:s.wire->projectPeerIds())masters.insert(peer);
    const auto& current=s.commands.clusterProject()->identity;if(current.type==Type::cluster){masters.clear();masters.insert(juce::String(current.coordinator));}
    if(masters.size()!=1)return "Genau ein authentifizierter Master ist erforderlich.";
    s.coordinator=*masters.begin();const auto peer=s.peers.find(s.coordinator);if(peer==s.peers.end() || peer->second.connection!=s.wire->connection(s.coordinator))return "Master-Abgleich steht aus.";
    s.pendingRequest=juce::Uuid().toString();auto v=s.frame("cluster_open_request",s.coordinator);v.getDynamicObject()->setProperty("operation",s.pendingRequest);v.getDynamicObject()->setProperty("sourceToken",s.token());
    s.deadline=now()+125000;if(!s.wire->sendProject(s.coordinator,v)){s.pendingRequest.clear();return "Master offline.";}return {};
}
juce::String ProjectLifecycle::openPath(const juce::String& operation,std::filesystem::path path)
{
    auto& s=*impl_;if(s.worker || !s.openPathNeeded || operation!=s.openChoiceOperation)return "Veraltete zentrale Dateiauswahl.";
    s.openPathNeeded=false;
    if(path.empty())
    {
        if(s.openRequester!=s.node){auto v=s.frame("request_rejected",s.openRequester);v.getDynamicObject()->setProperty("operation",operation);v.getDynamicObject()->setProperty("reason","Zentrale Dateiauswahl abgebrochen.");s.wire->sendProject(s.openRequester,v);}return {};
    }
    s.readOpen(std::move(path),s.openRequester,operation);return {};
}
juce::String ProjectLifecycle::closeProject()
{
    auto& s=*impl_;if(s.commands.clusterProject()->identity.type!=Type::cluster)return "Kein aktiver Cluster-Song.";
    if(!s.worker)return s.begin(s.node,juce::Uuid().toString(),"close");
    if(s.locked() || s.pendingRequest.isNotEmpty())return "Projektoperation oder Wiederherstellung aktiv.";
    const auto reason=s.blocker();if(reason.isNotEmpty())return reason;
    s.coordinator=juce::String(s.commands.clusterProject()->identity.coordinator);
    const auto peer=s.peers.find(s.coordinator);if(peer==s.peers.end() || peer->second.connection!=s.wire->connection(s.coordinator))return "Master-Abgleich steht aus.";
    s.pendingRequest=juce::Uuid().toString();auto v=s.frame("cluster_close_request",s.coordinator);v.getDynamicObject()->setProperty("operation",s.pendingRequest);v.getDynamicObject()->setProperty("sourceToken",s.token());
    s.deadline=now()+5000;if(!s.wire->sendProject(s.coordinator,v)){s.pendingRequest.clear();return "Master offline.";}return {};
}
Json ProjectLifecycle::status() const{return impl_->status();}
void ProjectLifecycle::setSharedAssets(SharedAssets& assets){impl_->assets=&assets;}
juce::String ProjectLifecycle::assetPeer(const std::string& token) const
{for(const auto& [peer,scope]:impl_->recoveryTokens)if(scope==token)return peer;return {};}
void ProjectLifecycle::pauseAssets(bool value)
{if(impl_->assets)for(const auto& [peer,scope]:impl_->recoveryTokens)impl_->assets->pause(scope,value);}
bool ProjectLifecycle::sendAsset(const std::string& token,const Json& body)
{
    auto& s=*impl_;
    for(const auto& [peer,scope]:s.recoveryTokens)if(scope==token && s.assetActive(peer))
    {auto v=s.frame("project-assets",peer);v.getDynamicObject()->setProperty("operation",s.recoveryOperations.at(peer));v.getDynamicObject()->setProperty("payload",body);return s.wire->send(peer,v);}
    return false;
}
}
