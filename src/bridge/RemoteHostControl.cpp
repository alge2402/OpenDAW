#include "RemoteHostControl.h"
#include "ClusterSharedAssets.h"
#include "ClusterSecurity.h"
#include "C310OwnerEdits.h"
#include "McpPermissions.h"
#include "RemoteUiCommands.h"
#include <mbedtls/sha256.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/model/Diagnostics.h>
#include <condition_variable>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>

namespace opendaw::bridge::cluster
{
namespace
{
constexpr std::size_t limit=8*1024*1024;
juce::String snapshotHash(const std::string& data)
{unsigned char hash[32]{};if(mbedtls_sha256(reinterpret_cast<const unsigned char*>(data.data()),data.size(),hash,0))return {};return juce::String::toHexString(hash,32,0);}
struct CodecJob
{
    std::atomic<bool> done{};std::shared_ptr<const model::ProjectState> source;
    std::shared_ptr<const model::ProjectState> authority;
    std::shared_ptr<model::ProjectState> decoded;std::string data,draft;juce::String error;
    std::uint64_t revision{};juce::String request,ack;Json ownerContext,commandResult,metadata;
};
class Codec final
{
public:
    explicit Codec(std::filesystem::path root):root_(std::move(root)),thread_([this](std::stop_token stop){run(stop);}){}
    ~Codec(){thread_.request_stop();wake_.notify_one();if(thread_.joinable())thread_.join();}
    std::shared_ptr<CodecJob> enqueue(std::shared_ptr<const model::ProjectState> source,std::string data={},std::string draft={})
    {
        auto job=std::make_shared<CodecJob>();job->source=std::move(source);job->data=std::move(data);job->draft=std::move(draft);
        std::lock_guard lock(mutex_);if(queue_.size()>=16){job->error="codecBusy";job->done=true;}else{queue_.push_back(job);wake_.notify_one();}return job;
    }
private:
    std::filesystem::path root_;std::mutex mutex_;std::condition_variable wake_;
    std::deque<std::shared_ptr<CodecJob>> queue_;std::jthread thread_;
    void run(std::stop_token stop)
    {
        while(true)
        {
            std::shared_ptr<CodecJob> job;
            {std::unique_lock lock(mutex_);wake_.wait_for(lock,std::chrono::milliseconds(100),[&]{return stop.stop_requested() || !queue_.empty();});if(stop.stop_requested() && queue_.empty())break;if(queue_.empty())continue;job=std::move(queue_.front());queue_.pop_front();}
            if(stop.stop_requested() && job->draft.empty()){job->error="cancelled";job->done=true;continue;}
            const auto file=root_/(job->draft.empty()?juce::Uuid().toString().toStdString()+".opendaw":"pending-"+job->draft+".opendaw");
            try
            {
                detail::secureDirectory(root_);
                if(!job->source && job->data.empty() && !job->draft.empty())
                {std::error_code ignored;std::filesystem::remove(file,ignored);job->done.store(true,std::memory_order_release);continue;}
                if(job->source)
                {
                    if(!job->draft.empty())
                    {
                        std::size_t count{};for(const auto& entry:std::filesystem::directory_iterator(root_))if(entry.path().filename().string().starts_with("pending-"))++count;
                        if(count>=32 && !std::filesystem::exists(file))throw std::runtime_error("draftStorageFull");
                    }
                    if(!control::writeProjectFile(file,*job->source,job->source->nextId).ok() || std::filesystem::file_size(file)>limit)throw std::runtime_error("snapshotLimit");
                    std::ifstream input(file,std::ios::binary);job->data.assign(std::istreambuf_iterator<char>(input),{});
                    if(input.bad())throw std::runtime_error("snapshotRead");
                }
                else
                {
                    if(job->data.empty() || job->data.size()>limit)throw std::runtime_error("snapshotLimit");
                    detail::writePrivate(file,job->data);job->decoded=std::make_shared<model::ProjectState>();
                    std::string detail;const auto result=control::readProjectFile(file,*job->decoded,&detail);
                    if(!result.ok())throw std::runtime_error("snapshotInvalid: code="+std::to_string(int(result.error))+" "+detail);
                }
            }
            catch(const std::exception& e){job->error=e.what();}
            catch(...){job->error="snapshotFailure";}
            if(job->draft.empty()){std::error_code ignored;std::filesystem::remove(file,ignored);}
            job->done.store(true,std::memory_order_release);
        }
    }
};
Json descriptor(const model::AudioClip& c)
{return object({{"sha256",juce::String(c.mediaHash)},{"bytes",id(c.mediaBytes)},{"frames",id(c.sourceFrames)},{"rate",id(c.sourceSampleRate)},{"channels",id(c.sourceChannels)}});}
std::set<model::ObjectId> objectIds(const model::ProjectState& p)
{
    std::set<model::ObjectId> ids;
    const auto add=[&](const auto& rows){for(const auto& row:rows)ids.insert(row.id);};
    add(p.tracks);add(p.plugins);add(p.patterns);add(p.groups);add(p.scenes);add(p.markers);
    for(const auto& track:p.tracks)
    {
        add(track.clips);add(track.audioClips);add(track.effects);
        for(const auto& curve:track.automation)add(curve.points);
        for(const auto& clip:track.clips){add(clip.notes);add(clip.events);}
    }
    for(const auto& plugin:p.plugins)for(const auto& parameter:plugin.parameters)add(parameter.automation.points);
    return ids;
}
bool removesObjects(const model::ProjectState& before,const model::ProjectState& after)
{const auto old=objectIds(before),next=objectIds(after);return !std::includes(next.begin(),next.end(),old.begin(),old.end());}
}
struct RemoteHostControl::Impl
{
    control::CommandService& commands;SharedAssets& assets;Sender send;Authorizer authorized;Codec codec;juce::String owner;
    struct Server
    {
        juce::String view,ack;std::uint64_t connection{},sentRevision{UINT64_MAX};
        unsigned rights{~0u},uiRights{~0u};bool uiCritical{};
        bool critical{};
        double mediaCheck{},meterTime{};std::string mediaSignature;std::uint64_t meterSequence{};
        std::shared_ptr<CodecJob> encoding,edit;std::deque<juce::String> seen;
        Json commandResult;std::map<juce::String,std::pair<juce::String,Json>> commandCache;
        Json mediaCommand;double mediaStarted{};juce::String fileRequest;std::uint64_t sentGeneration{};
    };
    std::map<juce::String,Server> servers;
    juce::String peer,view,error,request,interruptedRequest;std::uint64_t connection{},revision{},serial{},ownSerial{},transportSequence{};double transportReceived{};Json transport;
    std::shared_ptr<const model::ProjectState> displayed,proposal;Json ownerContext,commandPending,commandResult;
    std::function<bool(const juce::String&,unsigned)> commandAllowed;
    std::function<bool(const juce::String&,unsigned)> uiAllowed;
    std::function<bool(const juce::String&)> viewAllowed;
    bool allowUi(const juce::String& peer,unsigned groups)const{return uiAllowed?uiAllowed(peer,groups):!commandAllowed || commandAllowed(peer,groups);}
    RemoteFileHandler fileHandler;std::shared_ptr<int> lifetime=std::make_shared<int>(0);
    GatewayHandler gateway;
    struct ChannelSample {engine::MixerChannelState value;double time{};std::uint64_t sequence{};};
    std::map<model::ObjectId,ChannelSample> channels;
    std::shared_ptr<CodecJob> incoming,outgoing,draft;bool waiting{},opened{},lost{};double lastOpen{},lastSubmit{};
    unsigned recoveryAttempts{};juce::String snapshotDetail,lastSnapshotFailure;
    std::uint64_t rejectedSnapshots{},recoveredSnapshots{};
    bool recovery{},refreshAfterDecode{};
    Impl(control::CommandService& c,SharedAssets& a,std::filesystem::path p,Sender s,Authorizer auth,juce::String n):commands(c),assets(a),send(std::move(s)),authorized(std::move(auth)),codec(std::move(p)),owner(std::move(n)){}
    std::string scope(const juce::String& v) const{return "remote:"+v.toStdString();}
    bool ready() const{return peer.isNotEmpty() && authorized(peer)==connection && connection && displayed && error.isEmpty() && !waiting && !proposal && !outgoing && !incoming;}
    Json message(const char* kind,const juce::String& v) const{return object({{"kind",kind},{"view",v}});}
    void snapshotFailure(const juce::String& reason,const juce::String& detail={})
    {
        error=reason;snapshotDetail=detail;lastSnapshotFailure=reason;++rejectedSnapshots;recovery=true;
        diagnostics::record("cluster_remote","SNAPSHOT_REJECTED",("peer="+peer+" view="+view+" revision="+id(revision).toString()+" reason="+reason+" "+detail).toStdString());
    }
    std::shared_ptr<const model::ProjectState> prepare(std::shared_ptr<const model::ProjectState> source,const std::string& token,bool metadataOnly=false)
    {
        std::map<model::ObjectId,Json> descriptors;bool ready=true;
        for(const auto& t:source->tracks)for(const auto& c:t.audioClips)
        {
            if(c.sourcePath.starts_with("remote-media-unavailable:")){if(validContentHash(juce::String(c.mediaHash))){const auto d=descriptor(c);const auto path=assets.resolve(d,token);if(!path.empty())descriptors.emplace(c.id,d);}continue;}
            const auto expected=c.mediaHash.empty()?Json():descriptor(c);const auto d=assets.prepare(c.sourcePath,token,expected);
            if(!d.isObject() || assets.resolve(d,token).empty()){ready=false;continue;}descriptors.emplace(c.id,d);
        }
        if(!ready && !metadataOnly)return {};
        auto result=std::make_shared<model::ProjectState>(*source);
        for(auto& t:result->tracks)for(auto& c:t.audioClips)
        {
            const auto at=descriptors.find(c.id);
            if(at==descriptors.end()){c.sourcePath="remote-media-unavailable:"+std::to_string(c.id);continue;}
            const auto& d=at->second;c.sourcePath=assets.resolve(d,token);c.mediaHash=d["sha256"].toString().toStdString();if(!unsignedId(d["bytes"],c.mediaBytes))return {};
        }
        return result;
    }
    bool resolve(model::ProjectState& p,const std::string& token,bool metadataOnly=false)
    {
        bool ready=true;for(auto& t:p.tracks)for(auto& c:t.audioClips)
        {
            const auto path=validContentHash(juce::String(c.mediaHash))?assets.resolve(descriptor(c),token):std::string{};
            if(path.empty()){ready=false;if(metadataOnly)c.sourcePath="remote-media-unavailable:"+std::to_string(c.id);}
            else c.sourcePath=path;
        }
        return ready;
    }
    void preserveOwnerMedia(model::ProjectState& p)
    {
        const auto current=commands.clusterProject();
        for(auto& t:p.tracks)for(auto& c:t.audioClips)
            for(const auto& oldTrack:current->tracks)for(const auto& old:oldTrack.audioClips)
                if(c.id==old.id && c.mediaHash==old.mediaHash && c.mediaBytes==old.mediaBytes && c.sourceFrames==old.sourceFrames && c.sourceSampleRate==old.sourceSampleRate && c.sourceChannels==old.sourceChannels)c.sourcePath=old.sourcePath;
    }
    void reject(const juce::String& destination,const Server& server,const juce::String& request,const char* reason)
    {auto v=message("remote-error",server.view);v.getDynamicObject()->setProperty("request",request);v.getDynamicObject()->setProperty("error",reason);send(destination,v);diagnostics::record("cluster_remote","EDIT_REJECTED",{},reason);}
    void pump()
    {
        const auto now=juce::Time::getMillisecondCounterHiRes();
        for(auto it=servers.begin();it!=servers.end();)
        {
            auto& [destination,s]=*it;
            if(authorized(destination)!=s.connection || !s.connection || viewAllowed && !viewAllowed(destination))
            {
                auto lost=message("remote-error",s.view);lost.getDynamicObject()->setProperty("error","owner_authorization_lost");lost.getDynamicObject()->setProperty("request","");(void)send(destination,lost);
                assets.revoke(scope(s.view));it=servers.erase(it);continue;
            }
            unsigned rights{};for(unsigned group=1;group<=128;group<<=1)if(group!=64 && (!commandAllowed || commandAllowed(destination,group)))rights|=group;
            const bool critical=!commandAllowed || commandAllowed(destination,64);
            unsigned uiRights{};for(unsigned group=1;group<=128;group<<=1)if(group!=64 && allowUi(destination,group))uiRights|=group;
            const bool uiCritical=allowUi(destination,64);
            if(s.rights!=rights || s.critical!=critical || s.uiRights!=uiRights || s.uiCritical!=uiCritical){s.rights=rights;s.critical=critical;s.uiRights=uiRights;s.uiCritical=uiCritical;s.sentRevision=UINT64_MAX;}
            if(s.sentGeneration!=commands.projectGeneration()){s.sentRevision=UINT64_MAX;s.sentGeneration=commands.projectGeneration();}
            if(s.mediaCommand.isObject())
            {const auto packet=s.mediaCommand;if(now-s.mediaStarted>30000){reject(destination,s,packet["request"].toString(),"ownerMediaUnavailable");s.mediaCommand=Json{};}else receiveMedia(destination,s.connection,packet);}
            if(s.edit && s.edit->done.load(std::memory_order_acquire))
            {
                auto job=s.edit;
                if(commandAllowed && !commandAllowed(destination,31)){reject(destination,s,job->request,"worker_permission_denied");s.edit.reset();}
                else if(job->error.isNotEmpty() || !job->decoded){reject(destination,s,job->request,"invalidSnapshot");s.edit.reset();}
                else if(job->revision!=commands.snapshot().revision){reject(destination,s,job->request,"staleRevision");s.edit.reset();}
                else if(commandAllowed && !commandAllowed(destination,64) && removesObjects(*commands.clusterProject(),*job->decoded)){reject(destination,s,job->request,"worker_permission_denied");s.edit.reset();}
                else
                {
                    preserveOwnerMedia(*job->decoded);
                    bool mediaReady=true;
                    for(auto& t:job->decoded->tracks)for(auto& clip:t.audioClips)
                    {
                        bool existing=false;for(const auto& ot:commands.clusterProject()->tracks)for(const auto& oc:ot.audioClips)if(oc.id==clip.id && oc.sourcePath==clip.sourcePath && oc.mediaHash==clip.mediaHash)existing=true;
                        if(!existing){const auto path=assets.resolve(descriptor(clip),scope(s.view));if(path.empty())mediaReady=false;else clip.sourcePath=path;}
                    }
                    if(!mediaReady){++it;continue;}
                    const auto result=commands.acceptRemoteProject(job->decoded,job->revision);
                    if(!result.ok())reject(destination,s,job->request,result.error==control::Error::busy?"busy":"forbiddenEdit");
                    else{s.ack=job->request;s.seen.push_back(job->request);if(s.seen.size()>32)s.seen.pop_front();s.sentRevision=UINT64_MAX;}
                    s.edit.reset();
                }
            }
            if(s.encoding && s.encoding->done.load(std::memory_order_acquire))
            {
                auto job=s.encoding;
                if(job->error.isNotEmpty()){diagnostics::record("cluster_remote","SNAPSHOT_ENCODE_FAILED",job->error.toStdString());reject(destination,s,{},"snapshotUnavailable");s.encoding.reset();}
                else if(job->revision!=commands.snapshot().revision || job->authority!=commands.clusterProject())s.encoding.reset();
                else
                {
                    const auto snapshot=commands.snapshot();
                    auto v=message("remote-snapshot",s.view);v.getDynamicObject()->setProperty("revision",id(job->revision));v.getDynamicObject()->setProperty("ack",s.ack);v.getDynamicObject()->setProperty("data",juce::String::fromUTF8(job->data.data(),int(job->data.size())));
                    v.getDynamicObject()->setProperty("snapshotMeta",object({{"version",1},{"bytes",id(job->data.size())},{"sha256",snapshotHash(job->data)},{"song",juce::String(job->source->identity.songId)},{"songGeneration",juce::String(job->source->identity.songGeneration)},{"projectGeneration",id(commands.projectGeneration())}}));
                    v.getDynamicObject()->setProperty("ownerContext",object({{"ui_groups",int(s.uiRights)},{"ui_critical_allowed",s.uiCritical},{"owner_commands",1},{"ui_commands",1},{"gateway_version",gateway?2:0},{"worker_groups",int(s.rights)},{"critical_allowed",!commandAllowed || commandAllowed(destination,64)},{"project_generation",id(commands.projectGeneration())},{"can_undo",snapshot.canUndo},{"can_redo",snapshot.canRedo},{"middle_c_octave",commands.middleCOctave()}}));v.getDynamicObject()->setProperty("commandResult",s.commandResult);
                    const auto midi=commands.midiRecordingStatus();const auto audio=commands.audioRecordingStatus();auto* context=v["ownerContext"].getDynamicObject();
                    context->setProperty("midi_armed_track",id(midi.armedTrack));context->setProperty("midi_record_source",int(midi.source));context->setProperty("midi_record_ready",midi.ready);context->setProperty("audio_armed_track",id(audio.armedTrack));context->setProperty("audio_record_ready",audio.ready);
                    if(send(destination,v)){s.sentRevision=job->revision;s.encoding.reset();}
                }
            }
            if(!s.edit && !s.encoding && (s.sentRevision!=commands.snapshot().revision || now-s.mediaCheck>500))
            {
                s.mediaCheck=now;auto source=prepare(commands.clusterProject(),scope(s.view),true);std::string signature;
                for(const auto& t:source->tracks)for(const auto& c:t.audioClips)signature+=std::to_string(c.id)+":"+c.mediaHash+":"+c.sourcePath+";";
                if(s.sentRevision!=commands.snapshot().revision || s.mediaSignature!=signature)
                {s.mediaSignature=std::move(signature);s.encoding=codec.enqueue(source);s.encoding->revision=commands.snapshot().revision;s.encoding->authority=commands.clusterProject();}
            }
            if(now-s.meterTime>=40 && !s.edit)
            {
                s.meterTime=now;++s.meterSequence;
                const auto e=commands.engineTelemetry();const auto midi=commands.midiRecordingStatus();const auto audio=commands.audioRecordingStatus();
                auto t=message("remote-transport",s.view);auto* o=t.getDynamicObject();
                o->setProperty("sequence",id(s.meterSequence));o->setProperty("generation",id(commands.projectGeneration()));
                o->setProperty("discontinuity",id(commands.transportDiscontinuity()));
                o->setProperty("positionTicks",e.positionTicks);o->setProperty("playing",e.playing);o->setProperty("recording",midi.recording || audio.busy);
                o->setProperty("metronome",commands.metronomeEnabled());o->setProperty("metronomeLocalOutput",commands.metronomeLocalOutput());
                (void)send(destination,t);
                for(std::size_t at=0;;)
                {
                    const auto page=commands.mixerChannels(at,32);if(!page.result.ok())break;
                    juce::Array<Json> rows;
                    for(const auto& c:page.items)rows.add(juce::Array<Json>{id(c.id),c.volume,c.pan,c.mute,int(c.mode),c.meter.peak[0],c.meter.peak[1],c.meter.rms[0],c.meter.rms[1],c.meter.hold[0],c.meter.hold[1],c.meter.clipping[0],c.meter.clipping[1]});
                    auto v=message("remote-meters",s.view);auto* o=v.getDynamicObject();o->setProperty("revision",id(commands.snapshot().revision));o->setProperty("sequence",id(s.meterSequence));o->setProperty("rows",rows);o->setProperty("part",int(at/32));
                    if(!send(destination,v) || !page.nextOffset)break;at=*page.nextOffset;
                }
            }
            ++it;
        }
        if(peer.isEmpty())return;
        if(displayed && !waiting && !proposal && !outgoing && !incoming && authorized(peer)==connection)
        {
            auto hydrated=std::make_shared<model::ProjectState>(*displayed);(void)resolve(*hydrated,scope(view),true);
            if(*hydrated!=*displayed){displayed=std::move(hydrated);++serial;++ownSerial;}
        }
        if(authorized(peer)!=connection || !connection || lost)
        {
            if(!lost){assets.revoke(scope(view));lost=true;}
            const auto next=authorized(peer);
            // A fresh authenticated view may resume reads. Never resend an
            // unacknowledged mutation on another TLS connection or drop a draft.
            if(!next || proposal || outgoing || draft)return;
            if(waiting){interruptedRequest=request;++ownSerial;}
            transport=Json{};transportSequence=0;transportReceived=0;connection=next;view=juce::Uuid().toString();displayed.reset();incoming.reset();channels.clear();ownerContext=Json{};commandPending=Json{};commandResult=Json{};waiting=false;request.clear();error.clear();revision=0;opened=false;lastOpen=0;lost=false;++serial;
        }
        if(draft && draft->done.load(std::memory_order_acquire) && draft->error.isNotEmpty()){error=draft->error;proposal.reset();outgoing.reset();draft.reset();return;}
        if((!opened || !displayed || recovery) && !incoming && now-lastOpen>std::min(8000.0,1000.0*(1u<<std::min(recoveryAttempts,3u))))
        {if(send(peer,message("remote-open",view))){opened=true;if(recovery)++recoveryAttempts;}lastOpen=now;}
        if(proposal && !outgoing)
            if(auto prepared=prepare(proposal,scope(view),true);prepared && std::none_of(proposal->tracks.begin(),proposal->tracks.end(),[&](const auto& t){return std::any_of(t.audioClips.begin(),t.audioClips.end(),[&](const auto& c){if(c.sourcePath.starts_with("remote-media-unavailable:"))return false;for(const auto& pt:prepared->tracks)for(const auto& pc:pt.audioClips)if(pc.id==c.id)return pc.sourcePath.starts_with("remote-media-unavailable:");return true;});})){outgoing=codec.enqueue(prepared,{},view.toStdString());outgoing->revision=revision;outgoing->request=request;proposal.reset();}
        if(commandPending.isObject() && now-lastSubmit>500)
        {if(send(peer,commandPending))lastSubmit=now;}
        if(outgoing && outgoing->done.load(std::memory_order_acquire))
        {
            if(outgoing->error.isNotEmpty()){error=outgoing->error;outgoing.reset();waiting=false;}
            else if(now-lastSubmit>1000)
            {
                auto v=message("remote-edit",view);v.getDynamicObject()->setProperty("revision",id(outgoing->revision));v.getDynamicObject()->setProperty("request",outgoing->request);v.getDynamicObject()->setProperty("data",juce::String::fromUTF8(outgoing->data.data(),int(outgoing->data.size())));
                if(send(peer,v)){waiting=true;lastSubmit=now;}
            }
        }
        if(incoming && incoming->done.load(std::memory_order_acquire))
        {
            auto job=incoming;
            if(job->error.isNotEmpty() || !job->decoded){snapshotFailure("invalidSnapshot",job->error);incoming.reset();return;}
            std::uint64_t generation{},previousGeneration{};
            if(!unsignedId(job->ownerContext["project_generation"],generation))
            {snapshotFailure("snapshotContextInvalid","Missing owner generation");incoming.reset();return;}
            if(displayed && (job->revision<revision || (unsignedId(ownerContext["project_generation"],previousGeneration) && generation<previousGeneration)))
            {snapshotFailure("staleSnapshot","Owner revision or generation regressed during decode");incoming.reset();return;}
            if(displayed && unsignedId(ownerContext["project_generation"],previousGeneration) && generation==previousGeneration && job->decoded->identity!=displayed->identity)
            {snapshotFailure("snapshotIdentityMismatch","Song identity changed without a new owner generation");incoming.reset();return;}
            if(job->metadata.isObject() && (job->metadata["song"].toString()!=juce::String(job->decoded->identity.songId) || job->metadata["songGeneration"].toString()!=juce::String(job->decoded->identity.songGeneration) || job->metadata["projectGeneration"]!=job->ownerContext["project_generation"]))
            {snapshotFailure("snapshotIdentityMismatch","Decoded identity does not match the authenticated envelope");incoming.reset();return;}
            (void)resolve(*job->decoded,scope(view),true);
            const bool own=waiting && job->ack==request;
            if(waiting && !own)return; // Never overwrite an unconfirmed draft with an unrelated snapshot.
            if(recovery){++recoveredSnapshots;diagnostics::record("cluster_remote","SNAPSHOT_RECOVERED",("peer="+peer+" revision="+id(job->revision).toString()).toStdString());}
            recovery=refreshAfterDecode;refreshAfterDecode=false;recoveryAttempts=0;snapshotDetail.clear();error.clear();
            if(!unsignedId(ownerContext["project_generation"],previousGeneration) || previousGeneration!=generation){transport=Json{};transportSequence=0;transportReceived=0;}
            displayed=job->decoded;revision=job->revision;ownerContext=job->ownerContext;++serial;if(own){++ownSerial;commandResult=job->commandResult;commandPending=Json{};outgoing.reset();waiting=false;request.clear();draft.reset();(void)codec.enqueue({}, {},view.toStdString());}incoming.reset();
        }
    }
    std::function<void(const juce::String&,std::uint64_t,const Json&)> receiveMedia;
};
RemoteHostControl::RemoteHostControl(control::CommandService& c,SharedAssets& a,std::filesystem::path p,Sender s,Authorizer auth,juce::String owner):impl_(std::make_unique<Impl>(c,a,std::move(p),std::move(s),std::move(auth),std::move(owner)))
{impl_->receiveMedia=[this](const auto& peer,auto connection,const auto& packet){receive(peer,connection,packet);};}
RemoteHostControl::~RemoteHostControl()=default;
juce::String RemoteHostControl::select(const juce::String& peer)
{
    auto& s=*impl_;const auto connection=s.authorized(peer);if(!connection)return juce::String::fromUTF8("Host offline, nicht bestätigt oder Remote-Kontext nicht unterstützt.");
    home();s.peer=peer;s.connection=connection;s.view=juce::Uuid().toString();s.lastOpen=0;s.opened=false;s.pump();return {};
}
void RemoteHostControl::home()
{
    auto& s=*impl_;if(s.peer.isNotEmpty()){s.send(s.peer,s.message("remote-close",s.view));s.assets.revoke(s.scope(s.view));}
    s.transport=Json{};s.transportSequence=0;s.transportReceived=0;s.channels.clear();s.peer.clear();s.view.clear();s.displayed.reset();s.proposal.reset();s.incoming.reset();s.outgoing.reset();s.draft.reset();s.commandPending=Json{};s.commandResult=Json{};s.ownerContext=Json{};s.waiting=false;s.error.clear();s.request.clear();s.opened=false;s.lost=false;s.revision=0;s.recovery=false;s.recoveryAttempts=0;s.snapshotDetail.clear();++s.serial;
}
void RemoteHostControl::pump(){impl_->pump();}
void RemoteHostControl::receive(const juce::String& peer,std::uint64_t connection,const Json& v)
{
    auto& s=*impl_;if(!connection || s.authorized(peer)!=connection || !model::projectUuid(v["view"].toString().toStdString()))return;
    const auto kind=v["kind"].toString(),view=v["view"].toString();
    if(kind=="remote-open")
    {
        if(s.viewAllowed && !s.viewAllowed(peer))
        {auto denied=s.message("remote-error",view);denied.getDynamicObject()->setProperty("error","remote_view_denied");s.send(peer,denied);return;}
        auto at=s.servers.find(peer);if(at!=s.servers.end() && at->second.view==view && at->second.connection==connection){at->second.sentRevision=UINT64_MAX;return;}
        if(s.servers.size()>=16 && at==s.servers.end())return;
        if(at!=s.servers.end())s.assets.revoke(s.scope(at->second.view));
        auto& server=s.servers[peer];server={};server.view=view;server.connection=connection;return;
    }
    const auto server=s.servers.find(peer);
    if(kind=="remote-close")
    {if(server!=s.servers.end() && server->second.view==view){s.assets.revoke(s.scope(view));s.servers.erase(server);}return;}
    const bool client=s.peer==peer && s.connection==connection && s.view==view;
    const bool owner=server!=s.servers.end() && server->second.connection==connection && server->second.view==view;
    if(kind=="remote-asset"){if(client || owner)s.assets.receive(s.scope(view),v["payload"]);return;}
    if(kind=="remote-transport" && client)
    {
        std::uint64_t sequence{},generation{},discontinuity{},expected{};
        const auto tick=double(v["positionTicks"]);
        if(!unsignedId(v["sequence"],sequence) || sequence<=s.transportSequence || !unsignedId(v["generation"],generation)
            || !unsignedId(v["discontinuity"],discontinuity) || !unsignedId(s.ownerContext["project_generation"],expected) || generation!=expected
            || !(v["positionTicks"].isDouble() || v["positionTicks"].isInt() || v["positionTicks"].isInt64()) || !std::isfinite(tick) || tick<0 || tick>model::maxTimelineTicks
            || !v["playing"].isBool() || !v["recording"].isBool() || !v["metronome"].isBool() || !v["metronomeLocalOutput"].isBool())return;
        s.transport=v.clone();s.transportSequence=sequence;s.transportReceived=juce::Time::getMillisecondCounterHiRes();return;
    }
    if(kind=="remote-meters" && client)
    {
        std::uint64_t revision{},sequence{};
        if(!unsignedId(v["revision"],revision) || revision!=s.revision || !unsignedId(v["sequence"],sequence) || !v["rows"].isArray() || v["rows"].size()>32 || !s.displayed)return;
        std::vector<std::pair<model::ObjectId,engine::MixerChannelState>> parsed;std::set<model::ObjectId> unique;
        const auto finite=[](const Json& v,double lo,double hi){return (v.isInt() || v.isInt64() || v.isDouble()) && std::isfinite(double(v)) && double(v)>=lo && double(v)<=hi;};
        for(const auto& row:*v["rows"].getArray())
        {
            model::ObjectId key{};if(!row.isArray() || row.size()!=13 || !unsignedId(row[0],key) || !unique.insert(key).second || key && std::none_of(s.displayed->tracks.begin(),s.displayed->tracks.end(),[&](const auto& t){return t.id==key;}))return;
            if(!finite(row[1],0,4) || !finite(row[2],-1,1) || !row[3].isBool() || !row[4].isInt() || int(row[4])<0 || int(row[4])>2 || !row[11].isBool() || !row[12].isBool())return;
            for(int i=5;i<11;++i)if(!finite(row[i],0,64))return;
            engine::MixerChannelState c;c.id=key;c.revision=revision;c.volume=double(row[1]);c.pan=double(row[2]);c.mute=bool(row[3]);c.mode=static_cast<model::AutomationMode>(int(row[4]));
            c.meter.peak={float(row[5]),float(row[6])};c.meter.rms={float(row[7]),float(row[8])};c.meter.hold={float(row[9]),float(row[10])};c.meter.clipping={bool(row[11]),bool(row[12])};parsed.emplace_back(key,c);
        }
        const auto now=juce::Time::getMillisecondCounterHiRes();
        for(auto& [key,c]:parsed){auto& current=s.channels[key];if(sequence>current.sequence)current={c,now,sequence};}return;
    }
    if(kind=="remote-error" && client)
    {
        const bool authorizationLost=v["error"].toString()=="owner_authorization_lost";
        if(authorizationLost || !s.waiting || v["request"].toString()==s.request)
        {
            s.error=v["error"].toString().substring(0,128);
            if(s.error=="snapshotUnavailable")s.snapshotFailure(s.error,"Owner could not encode the current snapshot");
            if(authorizationLost){s.lost=true;if(s.waiting)s.interruptedRequest=s.request;}
            else if(s.waiting && s.commandPending.isObject())
            {s.commandResult=object({{"request",s.request},{"reply",failure(s.error,"Authenticated owner rejected the request before command execution")}});++s.serial;++s.ownSerial;s.error.clear();s.request.clear();}
            s.waiting=false;s.commandPending=Json{};s.outgoing.reset();s.incoming.reset();
        }
        return;
    }
    if(kind=="remote-file-command" && owner)
    {
        auto& state=server->second;const auto request=v["request"].toString();std::uint64_t revision{},generation{};
        if(v.getDynamicObject()->getProperties().size()!=8 || encode(v).getNumBytesAsUTF8()>4096 || !model::projectUuid(request.toStdString()) || !unsignedId(v["revision"],revision) || !unsignedId(v["projectGeneration"],generation) || !v["open"].isBool())return;
        const auto fingerprint=encode(v);const auto cached=state.commandCache.find(request);
        if(cached!=state.commandCache.end())
        {if(cached->second.first!=fingerprint){s.reject(peer,state,request,"requestIdConflict");return;}state.commandResult=cached->second.second;state.ack=request;state.sentRevision=UINT64_MAX;return;}
        if(state.fileRequest.isNotEmpty()){if(state.fileRequest!=request)s.reject(peer,state,request,"busy");return;}
        const bool open=bool(v["open"]);const unsigned required=open?96u:32u;
        const auto current=s.commands.clusterProject();
        if(!s.allowUi(peer,required)){s.reject(peer,state,request,"remote_file_permission_denied");return;}
        if(revision!=s.commands.snapshot().revision || generation!=s.commands.projectGeneration() || v["song"].toString()!=juce::String(current->identity.songId) || v["songGeneration"].toString()!=juce::String(current->identity.songGeneration))
        {s.reject(peer,state,request,"staleGeneration");return;}
        if(!s.fileHandler || state.edit || state.mediaCommand.isObject()){s.reject(peer,state,request,"remote_file_unavailable");return;}
        state.fileRequest=request;const auto weak=std::weak_ptr<int>(s.lifetime);auto* impl=&s;
        const auto guard=[weak,impl,peer,connection,view,generation,revision,required,request]
        {
            if(weak.expired())return false;const auto at=impl->servers.find(peer);
            return at!=impl->servers.end() && at->second.view==view && at->second.connection==connection && at->second.fileRequest==request
                && impl->authorized(peer)==connection && (!impl->viewAllowed || impl->viewAllowed(peer)) && impl->allowUi(peer,required)
                && impl->commands.projectGeneration()==generation && impl->commands.snapshot().revision==revision;
        };
        s.fileHandler(open,guard,[weak,impl,peer,connection,view,request,fingerprint](control::Result result)
        {
            if(weak.expired())return;const auto at=impl->servers.find(peer);if(at==impl->servers.end() || at->second.view!=view || at->second.connection!=connection || at->second.fileRequest!=request)return;
            auto& state=at->second;const auto reply=result.ok()?object({{"ok",true},{"data",object({{"owner_confirmed",true},{"owner_revision",id(impl->commands.snapshot().revision)},{"project_generation",id(impl->commands.projectGeneration())}})}}):failure("owner_file_failed",juce::String::fromUTF8(control::errorMessage(result.error)));
            state.commandResult=object({{"request",request},{"reply",reply}});if(state.commandCache.size()>=32)state.commandCache.erase(state.commandCache.begin());state.commandCache[request]={fingerprint,state.commandResult};state.fileRequest.clear();state.ack=request;state.sentRevision=UINT64_MAX;
        });return;
    }
    if((kind=="remote-command" || kind=="remote-gateway" || kind=="remote-ui-command") && owner)
    {
        auto& state=server->second;const auto request=v["request"].toString();std::uint64_t revision{},generation{};
        const bool ui=kind=="remote-ui-command";
        if(!model::projectUuid(request.toStdString()) || !unsignedId(v["revision"],revision) || !unsignedId(v["projectGeneration"],generation) || !v["destructive"].isBool() || (!ui && !v["operations"].isArray()) || encode(v).getNumBytesAsUTF8()>maxMessageBytes-1024)return;
        auto uiCommand=ui?decodeRemoteUiCommand(v["command"]):std::optional<control::Command>{};
        if(ui && !uiCommand){s.reject(peer,server->second,request,"unsupportedUiCommand");return;}
        const bool gateway=kind=="remote-gateway";
        if(gateway && (v["operations"].size()!=1 || !v["gatewayClient"].isString() || v["gatewayClient"].toString().isEmpty() || v["gatewayClient"].toString().length()>96 || !v["criticalApproved"].isBool() || !v["songGeneration"].isString()))return;
        const auto fingerprint=encode(object({{"kind",kind},{"view",view},{"revision",v["revision"]},{"generation",v["projectGeneration"]},{"song",v["song"]},{"songGeneration",v["songGeneration"]},{"destructive",v["destructive"]},{"operations",v["operations"]},{"command",v["command"]},{"client",v["gatewayClient"]},{"criticalApproved",v["criticalApproved"]}}));const auto cached=state.commandCache.find(request);
        if(cached!=state.commandCache.end())
        {if(cached->second.first!=fingerprint){s.reject(peer,state,request,"requestIdConflict");return;}state.commandResult=cached->second.second;state.ack=request;state.sentRevision=UINT64_MAX;return;}
        if(state.edit || state.fileRequest.isNotEmpty()){s.reject(peer,state,request,"busy");return;}
        if(state.mediaCommand.isObject() && state.mediaCommand["request"].toString()!=request){s.reject(peer,state,request,"busy");return;}
        if(generation!=s.commands.projectGeneration() || v["song"].toString()!=juce::String(s.commands.clusterProject()->identity.songId) || (gateway || ui) && v["songGeneration"].toString()!=juce::String(s.commands.clusterProject()->identity.songGeneration)){s.reject(peer,state,request,"staleGeneration");return;}
        unsigned required=ui?remoteUiCommandGroups(*uiCommand):0;
        if(!ui)for(const auto& row:*v["operations"].getArray()){Request child;child.name=row["tool"].toString();child.arguments=row["arguments"];const auto* definition=tool(child.name);const bool instrumentEdit=gateway && s.commandAllowed && s.commandAllowed(peer,McpPermissions::instruments|McpPermissions::instrumentEditing);if(!gateway || !definition || definition->access)required|=McpPermissions::requiredGroups(child);if(definition && (effectiveToolAccess(*definition,child.arguments,instrumentEdit)&destructive))required|=64;if(soundFontAssignment(child.name) && instrumentEdit)required|=McpPermissions::instrumentEditing;}
        Json reply;
        if(ui?!s.allowUi(peer,required):s.commandAllowed && !s.commandAllowed(peer,required))reply=failure("worker_permission_denied","This authenticated master lacks locally saved worker command rights");
        else if((gateway || ui) && revision!=s.commands.snapshot().revision)reply=failure("stale_host_revision","Owner revision changed before dispatch");
        else if(ui)
        {
            if(auto* attach=std::get_if<control::AttachAudioClip>(&*uiCommand))
            {const auto path=s.assets.resolve(descriptor(attach->clip),s.scope(view));if(path.empty()){if(!state.mediaCommand.isObject())state.mediaStarted=juce::Time::getMillisecondCounterHiRes();state.mediaCommand=v.clone();return;}attach->clip.sourcePath=path;attach->clip.id=0;}
            const auto result=s.commands.execute(*uiCommand,revision);
            reply=result.ok()?object({{"ok",true},{"data",object({{"id",id(result.id)},{"owner_revision",id(s.commands.snapshot().revision)},{"owner_confirmed",true}})}}):failure("owner_command_failed",juce::String::fromUTF8(control::errorMessage(result.error)));
        }
        else if(gateway)reply=s.gateway?s.gateway(peer,v):failure("gateway_unsupported","Matching Hotfix 2 worker gateway is required");
        else reply=executeOwnerBatch(s.commands,s.owner,v["operations"],revision,bool(v["destructive"]));
        state.mediaCommand=Json{};state.commandResult=object({{"request",request},{"reply",reply}});if(state.commandCache.size()>=32)state.commandCache.erase(state.commandCache.begin());state.commandCache[request]={fingerprint,state.commandResult};state.ack=request;state.sentRevision=UINT64_MAX;return;
    }
    if(kind=="remote-edit" && owner)
    {
        auto& state=server->second;const auto request=v["request"].toString();std::uint64_t revision{};
        if(s.commandAllowed && !s.commandAllowed(peer,31)){s.reject(peer,state,request,"worker_permission_denied");return;}
        if(!model::projectUuid(request.toStdString()) || !unsignedId(v["revision"],revision))return;
        if(std::find(state.seen.begin(),state.seen.end(),request)!=state.seen.end()){state.sentRevision=UINT64_MAX;return;}
        if(state.fileRequest.isNotEmpty()){s.reject(peer,state,request,"busy");return;}
        if(state.edit){if(state.edit->request!=request)s.reject(peer,state,request,"busy");return;}
        if(!v["data"].isString() || v["data"].toString().getNumBytesAsUTF8()>limit){s.reject(peer,state,request,"snapshotLimit");return;}
        state.edit=s.codec.enqueue({},v["data"].toString().toStdString());state.edit->request=request;state.edit->revision=revision;return;
    }
    if(kind=="remote-snapshot" && client)
    {
        std::uint64_t revision{};if(!unsignedId(v["revision"],revision) || !v["data"].isString() || v["data"].toString().getNumBytesAsUTF8()>limit){s.snapshotFailure("snapshotEnvelopeInvalid");return;}
        if(revision<s.revision){s.snapshotFailure("staleSnapshot","Envelope revision is older than the displayed owner revision");return;}
        const auto metadata=v["snapshotMeta"];const auto bytes=v["data"].toString().toStdString();
        if(!metadata.isVoid())
        {
            std::uint64_t size{};if(!metadata.isObject() || !metadata["version"].isInt() || int(metadata["version"])!=1 || !unsignedId(metadata["bytes"],size) || size!=bytes.size() || metadata["sha256"].toString()!=snapshotHash(bytes))
            {s.snapshotFailure("snapshotIntegrityMismatch","Unsupported metadata version, byte count or SHA-256");return;}
        }
        if(s.incoming){s.refreshAfterDecode=true;return;}
        if((s.waiting || s.proposal || s.outgoing) && v["ack"].toString()!=s.request)return;
        s.incoming=s.codec.enqueue({},bytes);s.incoming->metadata=metadata;s.incoming->revision=revision;s.incoming->ack=v["ack"].toString();s.incoming->ownerContext=v["ownerContext"];s.incoming->commandResult=v["commandResult"];return;
    }
}
bool RemoteHostControl::sendAsset(const std::string& token,const Json& body)
{
    auto& s=*impl_;juce::String peer,view;
    if(s.peer.isNotEmpty() && s.scope(s.view)==token){peer=s.peer;view=s.view;}
    else for(const auto& [p,server]:s.servers)if(s.scope(server.view)==token){peer=p;view=server.view;break;}
    if(peer.isEmpty())return false;auto v=s.message("remote-asset",view);v.getDynamicObject()->setProperty("payload",body);return s.send(peer,v);
}
bool RemoteHostControl::submit(std::shared_ptr<const model::ProjectState> project,std::uint64_t expected)
{auto& s=*impl_;if(!s.ready() || !project || expected!=s.revision)return false;s.request=juce::Uuid().toString();s.draft=s.codec.enqueue(project,{},s.view.toStdString());s.proposal=std::move(project);s.lastSubmit=0;return true;}
juce::String RemoteHostControl::submitUiCommand(const control::Command& command,std::uint64_t expected)
{
    auto& s=*impl_;std::uint64_t generation{};
    if(!s.ready() || expected!=s.revision || int(s.ownerContext["ui_commands"])!=1 || !unsignedId(s.ownerContext["project_generation"],generation))return {};
    auto ownerCommand=command;
    if(auto* attach=std::get_if<control::AttachAudioClip>(&ownerCommand))
    {
        const auto descriptor=s.assets.prepare(attach->clip.sourcePath,s.scope(s.view));
        if(!descriptor.isObject())return {};
        attach->clip.sourcePath="remote-media-unavailable:pending";attach->clip.mediaHash=descriptor["sha256"].toString().toStdString();
        if(!unsignedId(descriptor["bytes"],attach->clip.mediaBytes))return {};
    }
    const auto packet=encodeRemoteUiCommand(ownerCommand);if(!packet.isObject())return {};
    const auto required=remoteUiCommandGroups(ownerCommand);
    if((unsigned(int(s.ownerContext["ui_groups"]))&(required&191u))!=(required&191u) || (required&64u) && !bool(s.ownerContext["ui_critical_allowed"]))return {};
    s.request=juce::Uuid().toString();s.commandPending=s.message("remote-ui-command",s.view);auto* o=s.commandPending.getDynamicObject();
    o->setProperty("request",s.request);o->setProperty("revision",id(expected));o->setProperty("projectGeneration",id(generation));o->setProperty("song",juce::String(s.displayed->identity.songId));o->setProperty("songGeneration",juce::String(s.displayed->identity.songGeneration));o->setProperty("destructive",bool(required&64));o->setProperty("command",packet);
    s.commandResult=Json{};s.waiting=true;s.lastSubmit=0;return s.request;
}
juce::String RemoteHostControl::submitCommands(Json operations,std::uint64_t expected,std::uint64_t generation,const juce::String& song,bool destructive)
{
    auto& s=*impl_;std::uint64_t actual{};
    if(!s.ready() || expected!=s.revision || int(s.ownerContext["owner_commands"])!=1 || !unsignedId(s.ownerContext["project_generation"],actual) || actual!=generation || !s.displayed || juce::String(s.displayed->identity.songId)!=song)return {};
    s.request=juce::Uuid().toString();s.commandPending=s.message("remote-command",s.view);auto* o=s.commandPending.getDynamicObject();o->setProperty("request",s.request);o->setProperty("revision",id(expected));o->setProperty("projectGeneration",id(generation));o->setProperty("song",song);o->setProperty("destructive",destructive);o->setProperty("operations",operations.clone());s.commandResult=Json{};s.waiting=true;s.lastSubmit=0;return s.request;
}
std::shared_ptr<const model::ProjectState> RemoteHostControl::project() const{return impl_->displayed;}
std::optional<engine::MixerChannelState> RemoteHostControl::channel(model::ObjectId id) const
{
    const auto& s=*impl_;const auto at=s.channels.find(id);
    if(s.peer.isEmpty() || s.authorized(s.peer)!=s.connection || at==s.channels.end() || at->second.value.revision!=s.revision || juce::Time::getMillisecondCounterHiRes()-at->second.time>250)return {};
    return at->second.value;
}
Json RemoteHostControl::status() const
{
    const auto& s=*impl_;const bool connected=s.peer.isNotEmpty() && s.authorized(s.peer)==s.connection && s.connection;
    return object({{"peer",s.peer},{"view",s.view},{"revision",id(s.revision)},{"serial",id(s.serial)},{"ownSerial",id(s.ownSerial)},
        {"ready",s.ready()},{"busy",s.waiting || bool(s.proposal) || bool(s.outgoing) || bool(s.incoming)},
        {"state",s.peer.isEmpty()?"home":!connected?"offline":s.error.isNotEmpty()?"error":s.ready()?"ready":"loading"},{"error",s.error},{"snapshot_detail",s.snapshotDetail},{"snapshot_recovery",s.recovery},{"snapshot_retry_count",int(s.recoveryAttempts)},{"snapshots_rejected",id(s.rejectedSnapshots)},{"snapshots_recovered",id(s.recoveredSnapshots)},{"last_snapshot_failure",s.lastSnapshotFailure},{"interrupted_request",s.interruptedRequest},{"transport",s.transport},{"transportAgeMs",s.transportReceived?juce::Time::getMillisecondCounterHiRes()-s.transportReceived:1e9},{"ownerContext",s.ownerContext},{"commandResult",s.commandResult}});
}
juce::String RemoteHostControl::assetPeer(const std::string& token) const
{const auto& s=*impl_;if(s.peer.isNotEmpty() && s.scope(s.view)==token)return s.peer;for(const auto& [peer,server]:s.servers)if(s.scope(server.view)==token)return peer;return {};}
void RemoteHostControl::pauseAssets(bool value)
{auto& s=*impl_;if(s.peer.isNotEmpty())s.assets.pause(s.scope(s.view),value);for(const auto& [peer,server]:s.servers)s.assets.pause(s.scope(server.view),value);}
void RemoteHostControl::setCommandAuthorization(std::function<bool(const juce::String&,unsigned)> check){impl_->commandAllowed=std::move(check);}

void RemoteHostControl::setRemoteFileHandler(RemoteFileHandler handler){impl_->fileHandler=std::move(handler);}
juce::String RemoteHostControl::submitRemoteFile(bool open)
{
    auto& s=*impl_;
    if(!s.ready() || (unsigned(int(s.ownerContext["ui_groups"]))&32u)==0 || open && !bool(s.ownerContext["ui_critical_allowed"]))return {};
    s.request=juce::Uuid().toString();s.commandPending=s.message("remote-file-command",s.view);auto* o=s.commandPending.getDynamicObject();
    o->setProperty("request",s.request);o->setProperty("revision",id(s.revision));o->setProperty("projectGeneration",s.ownerContext["project_generation"]);o->setProperty("song",juce::String(s.displayed->identity.songId));o->setProperty("songGeneration",juce::String(s.displayed->identity.songGeneration));o->setProperty("open",open);
    s.commandResult=Json{};s.waiting=true;s.lastSubmit=0;return s.request;
}
void RemoteHostControl::setRemoteAuthorization(std::function<bool(const juce::String&,unsigned)> edit,std::function<bool(const juce::String&)> view)
{impl_->uiAllowed=std::move(edit);impl_->viewAllowed=std::move(view);}
void RemoteHostControl::setGatewayHandler(GatewayHandler handler){impl_->gateway=std::move(handler);for(auto& [peer,state]:impl_->servers)state.sentRevision=UINT64_MAX;}
juce::String RemoteHostControl::submitGateway(const juce::String& toolName,Json arguments,const juce::String& client,std::uint64_t expected,std::uint64_t generation,const juce::String& song,bool criticalApproved)
{
    auto& s=*impl_;if(!s.ready() || int(s.ownerContext["gateway_version"])!=2 || client.isEmpty() || client.length()>96 || s.revision!=expected)return {};
    auto operations=array();operations.append(object({{"tool",toolName},{"arguments",arguments.clone()}}));
    if(!s.displayed || juce::String(s.displayed->identity.songId)!=song)return {};
    s.request=juce::Uuid().toString();s.commandPending=s.message("remote-gateway",s.view);auto* o=s.commandPending.getDynamicObject();o->setProperty("request",s.request);o->setProperty("revision",id(expected));o->setProperty("projectGeneration",id(generation));o->setProperty("song",song);o->setProperty("songGeneration",juce::String(s.displayed->identity.songGeneration));o->setProperty("destructive",false);o->setProperty("operations",operations);o->setProperty("gatewayClient",client);o->setProperty("criticalApproved",criticalApproved);s.commandResult=Json{};s.waiting=true;s.lastSubmit=0;return s.request;
}

}
