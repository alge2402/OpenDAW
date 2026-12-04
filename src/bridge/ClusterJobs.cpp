#include <opendaw/bridge/ClusterJobs.h>
#include <opendaw/bridge/ClusterAudio.h>
#include "ClusterSecurity.h"
#include <mbedtls/sha256.h>
#include <fstream>
#include <map>
#include <set>
#include <deque>
#include <mutex>
#include <thread>
#include <cmath>

namespace opendaw::bridge::cluster
{
const char* jobEngineRevision() noexcept{return OPENDAW_C2_ENGINE_REVISION;}
namespace
{
using Clock=std::chrono::steady_clock;
std::uint64_t number(const Json& v){std::uint64_t n{};if(!unsignedId(v,n))throw std::runtime_error("Invalid unsigned protocol value");return n;}
void require(bool condition,const char* reason){if(!condition)throw std::runtime_error(reason);}
juce::String safeError(const std::exception& error)
{
    if(const auto* storage=dynamic_cast<const std::filesystem::filesystem_error*>(&error)){juce::Logger::writeToLog("Offline job filesystem failure: "+juce::String(storage->code().value())+" "+juce::String(storage->code().message()));return "Local job storage or dependency file operation failed";}
    if(dynamic_cast<const std::bad_alloc*>(&error))return "Offline job memory budget exhausted";
    return juce::String::fromUTF8(error.what()).substring(0,256);
}
Json envelope(const char* op,const juce::String& job){return object({{"type","c2"},{"version",jobVersion},{"op",op},{"jobId",job}});}
void put(Json& j,const char* key,Json value){j.getDynamicObject()->setProperty(key,std::move(value));}
std::filesystem::path inputPath(const std::filesystem::path& dir,int i){return dir/("input-"+std::to_string(i));}
void exclusivePublish(const std::filesystem::path& from,const std::filesystem::path& to)
{
    // Hard-link publication is atomic and fails if destination already exists.
    // Both paths belong to our private same-filesystem staging tree.
    std::filesystem::create_hard_link(from,to);
   #if JUCE_WINDOWS
    // A scanner may still hold the staging name without FILE_SHARE_DELETE.
    // This coordinator is an offline thread: retry only sharing/lock violations,
    // for at most 250 ms. Existing-destination and permission failures stay hard
    // failures; the exclusive publication above is never repeated or replaced.
    for(unsigned attempt=0;attempt<25;++attempt)
    {
        std::error_code error;std::filesystem::remove(from,error);if(!error)return;
        if(error.value()!=32 && error.value()!=33)throw std::filesystem::filesystem_error("Remove published staging file",from,error);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
   #endif
    std::filesystem::remove(from);
}
}
const char* jobStateName(JobState s) noexcept
{
    switch(s){case JobState::Queued:return "Queued";case JobState::Preparing:return "Preparing";case JobState::Transferring:return "Transferring";case JobState::Running:return "Running";case JobState::Completed:return "Completed";case JobState::Failed:return "Failed";case JobState::Cancelled:return "Cancelled";case JobState::WorkerLost:return "WorkerLost";}return "Failed";
}
bool terminal(JobState s) noexcept{return s==JobState::Completed||s==JobState::Failed||s==JobState::Cancelled||s==JobState::WorkerLost;}
bool canTransition(JobState from,JobState to) noexcept
{
    if(terminal(from)||from==to)return false;
    if(to==JobState::Failed||to==JobState::Cancelled||to==JobState::WorkerLost)return true;
    return (from==JobState::Queued&&to==JobState::Preparing)||(from==JobState::Preparing&&(to==JobState::Transferring||to==JobState::Running))||(from==JobState::Transferring&&(to==JobState::Running||to==JobState::Completed))||(from==JobState::Running&&(to==JobState::Transferring||to==JobState::Completed));
}
bool validContentHash(const juce::String& h) noexcept{return h.length()==64&&h.containsOnly("0123456789abcdef");}
bool validJobId(const juce::String& h) noexcept{return h.length()==32&&h.containsOnly("0123456789abcdef");}
juce::String contentHash(const std::filesystem::path& path,std::uint64_t limit,std::stop_token stop)
{
    require(std::filesystem::is_regular_file(std::filesystem::symlink_status(path)),"Regular non-symlink resource required");
    require(std::filesystem::file_size(path)<=limit,"Content size limit exceeded");
    std::ifstream in(path,std::ios::binary);require(bool(in),"Cannot read content");
    mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);
    struct Cleanup{mbedtls_sha256_context* c;~Cleanup(){mbedtls_sha256_free(c);}} cleanup{&ctx};
    require(mbedtls_sha256_starts(&ctx,0)==0,"Hash initialization failed");
    std::array<char,65536> block{};std::uint64_t total{};
    while(in){if(stop.stop_requested())throw std::runtime_error("Cancelled");in.read(block.data(),block.size());const auto count=in.gcount();total+=std::uint64_t(count);require(total<=limit,"Content grew beyond size limit");require(mbedtls_sha256_update(&ctx,reinterpret_cast<unsigned char*>(block.data()),std::size_t(count))==0,"Hash update failed");}
    require(in.eof(),"Content read failed");std::array<unsigned char,32> hash{};require(mbedtls_sha256_finish(&ctx,hash.data())==0,"Hash failed");return juce::String::toHexString(hash.data(),int(hash.size()),0);
}
Json jobLimitsJson(const JobLimits& l){return object({{"slots",int(l.slots)},{"cpuPercent",int(l.cpuPercent)},{"ramPerJob",bridge::id(l.ramPerJob)},{"totalRam",bridge::id(l.totalRam)},{"tempBytes",bridge::id(l.tempBytes)},{"transferBytes",bridge::id(l.transferBytes)},{"cacheBytes",bridge::id(l.cacheBytes)},{"maxSeconds",int(l.maxSeconds)}});}

struct Jobs::Impl
{
    struct Job
    {
        JobRequest request;Json spec,result,diagnostic,executionDiagnostic;juce::String peer,error,phase{"preparing"};JobState state{JobState::Queued};double progress{};
        std::filesystem::path dir;std::vector<std::filesystem::path> inputs;std::vector<juce::String> history{"Queued"};
        Clock::time_point created{Clock::now()};std::uint64_t createdUtc{std::uint64_t(juce::Time::getCurrentTime().toMilliseconds())};std::stop_source stop;std::jthread execution;
        std::atomic<bool> done{};std::atomic<double> executionProgress{};std::string executionError;
        bool remote{},offered{},ready{},resultReady{},notified{},cancelRequested{},cancelNoticeSent{},local{},fallbackStarted{},cleaned{},partialCleaned{};int transferIndex{};std::uint64_t offset{},resultBytes{},reserved{},tempBudget{};juce::String resultHash,fallbackId;Clock::time_point lastProgress{};double reportedProgress{-1};
    };
    struct Event{juce::String peer;Json message;};
    std::filesystem::path root;juce::String localId;bool worker;JobExecutor execute;ResultValidator validate;JobLimits limits;Json control,authorityRecord;
    // The coordinator alone owns job state. Network/UI calls share only the
    // small mailbox/snapshot mutex, never a lock held during hashing or I/O.
    mutable std::mutex mutex;std::map<juce::String,std::shared_ptr<Job>> jobs;
    std::map<juce::String,Json> peers;std::map<juce::String,std::deque<Json>> output;std::deque<Event> events;
    std::atomic<bool> stopping{};bool processing{},workActive{};std::jthread thread;std::uint64_t cacheHits{},cacheMisses{};
    Clock::time_point lastPublished{},lastResources{};
    Json snapshot;std::deque<JobRequest> submissions;std::set<juce::String> cancellations,consumed;
    std::unique_ptr<juce::InterProcessLock> storageOwner;
    std::map<juce::String,JobRequest> requests;std::map<juce::String,std::stop_source> stopHandles;
    Impl(std::filesystem::path r,juce::String id,bool w,JobExecutor e,ResultValidator v,JobLimits l,Json context):root(std::move(r)),localId(std::move(id)),worker(w),execute(std::move(e)),validate(std::move(v)),limits(l),control(std::move(context))
    {
        require(root.is_absolute()&&validJobId(localId),"Absolute storage and persistent node ID required");
        require(l.slots>=1&&l.slots<=4&&l.cpuPercent>=1&&l.cpuPercent<=75&&l.ramPerJob>0&&l.ramPerJob<=(4ull<<30)&&l.totalRam>=l.ramPerJob&&l.maxSeconds>=1&&l.maxSeconds<=1800&&l.transferBytes>0&&l.transferBytes<=(512ull<<20)&&l.tempBytes>=l.transferBytes&&l.cacheBytes<=(16ull<<30),"Invalid worker limits");
        detail::secureDirectory(root);detail::secureDirectory(root/"cache");detail::secureDirectory(root/"jobs");
        const auto native=root.u8string();storageOwner=std::make_unique<juce::InterProcessLock>("OpenDAW-C2-"+juce::String::toHexString(juce::String::fromUTF8(reinterpret_cast<const char*>(native.c_str())).hashCode64()));require(storageOwner->enter(0),"Offline job storage is already owned by another process");
        if(control.isObject())require(control["version"].isInt()&&int(control["version"])==1&&control["nodeId"].toString()==localId&&validJobId(control["epoch"].toString())&&control["master"].isBool()&&number(control["generation"])>0,"Invalid C3 control context");
        if(std::filesystem::exists(root/"authority.json"))
        {
            require(control.isObject(),"C3-owned job storage requires explicit C3 host authority");
            require(decode(juce::String(detail::readPrivate(root/"authority.json",false,8192)),authorityRecord)&&authorityRecord["version"].isInt()&&int(authorityRecord["version"])==1&&validJobId(authorityRecord["owner"].toString())&&validJobId(authorityRecord["epoch"].toString())&&authorityRecord["retiredEpochs"].isArray()&&authorityRecord["retiredEpochs"].size()<=64,"Invalid persisted C3 ownership record");
            std::set<juce::String> retired;for(const auto& epoch:*authorityRecord["retiredEpochs"].getArray())require(epoch.isString()&&validJobId(epoch.toString())&&epoch!=authorityRecord["epoch"]&&retired.insert(epoch.toString()).second,"Invalid retired C3 epoch");
            require(number(authorityRecord["localGeneration"])>0&&number(authorityRecord["localGeneration"])<=number(control["generation"]),"C3 host generation rollback refused");
            require(number(authorityRecord["generation"])>0,"Invalid persisted master generation");(void)number(authorityRecord["revision"]);
        }
        snapshot=object({{"jobs",array()},{"workers",array()},{"limits",jobLimitsJson(limits)}});thread=std::jthread([this]{run();});
    }
    ~Impl(){shutdown();}
    void shutdown(){stopping=true;if(thread.joinable())thread.join();for(auto& [id,j]:jobs){j->stop.request_stop();if(j->execution.joinable())j->execution.join();if(j->state!=JobState::Completed)discardPartial(*j);}}
    void discardPartial(Job& j) noexcept
    {
        if(j.partialCleaned||j.dir.empty()||!j.dir.is_absolute()||j.dir.parent_path()!=root/"jobs")return;j.partialCleaned=true;
        try
        {
            for(const auto* name:{"input.part","result.part","result"}){std::error_code ec;std::filesystem::remove(j.dir/name,ec);}
            if(std::filesystem::is_directory(j.dir))for(const auto& entry:std::filesystem::directory_iterator(j.dir))
                if(entry.is_regular_file()&&!entry.is_symlink()&&entry.path().filename().string().starts_with("result.export-")&&entry.path().extension()==".tmp")std::filesystem::remove(entry.path());
        }catch(...){}
    }
    void transition(Job& j,JobState to,juce::String error={})
    {
        require(canTransition(j.state,to)&&j.history.size()<64,"Invalid or excessive job transition");j.state=to;j.error=std::move(error);j.history.push_back(jobStateName(to));
        if(terminal(to)){j.stop.request_stop();if(to==JobState::Completed)j.progress=1;}
        if(to==JobState::Preparing)j.phase="preparing";
        if(to==JobState::Transferring)j.phase=j.resultReady?"result_transfer":"input_transfer";
        if(to==JobState::Running)j.phase="decoding";
        if(to==JobState::Failed&&!j.diagnostic.isObject())j.diagnostic=jobDiagnostic(j.error.containsIgnoreCase("timeout")?"timeout":"job_failed",j.phase);
        if(to==JobState::WorkerLost)j.diagnostic=jobDiagnostic("connection_lost",j.phase);
        if(to==JobState::Cancelled)j.diagnostic=jobDiagnostic("cancelled",j.phase);
        if(j.diagnostic.isObject()){j.error=jobDiagnosticText(j.diagnostic);j.phase=j.diagnostic["phase"].toString();}
    }
    void send(const juce::String& peer,Json m){std::lock_guard lock(mutex);auto& q=output[peer];require(q.size()<64,"Bounded offline send queue full");q.push_back(std::move(m));}
    Json view(const Job& j) const
    {
        auto history=array();for(const auto& s:j.history)history.append(s);
        auto diagnostic=j.diagnostic.clone();if(diagnostic.isObject()){put(diagnostic,"jobId",j.request.jobId);put(diagnostic,"jobType",j.request.type);put(diagnostic,"workerId",j.spec.hasProperty("workerId")?j.spec["workerId"]:Json(j.local?localId:j.request.worker));}
        return object({{"jobId",j.request.jobId},{"controllerId",j.spec.hasProperty("controllerId")?j.spec["controllerId"]:Json(localId)},{"workerId",j.spec.hasProperty("workerId")?j.spec["workerId"]:Json(j.local?localId:j.request.worker)},{"jobType",j.request.type},{"version",jobVersion},{"createdUtcMs",j.spec.hasProperty("createdUtcMs")?j.spec["createdUtcMs"]:bridge::id(j.createdUtc)},{"priority",j.request.priority},{"ramBytes",bridge::id(j.request.ramBytes)},{"timeoutSeconds",int(j.request.timeoutSeconds)},{"state",jobStateName(j.state)},{"progress",j.progress},{"cancelRequested",j.cancelRequested},{"local",j.local},{"error",j.error},{"phase",j.phase},{"diagnostic",diagnostic},{"result",j.result.clone()},{"history",history},{"fallbackJobId",j.fallbackId},{"artifactsCleaned",j.cleaned}});
    }
    std::uint64_t directoryBytes(const std::filesystem::path& dir)
    {
        std::uint64_t bytes{};for(const auto& e:std::filesystem::recursive_directory_iterator(dir)){require(!e.is_symlink(),"Symlink in private content store");if(e.is_regular_file()){const auto size=e.file_size();require(UINT64_MAX-bytes>=size,"Storage overflow");bytes+=size;}}return bytes;
    }
    std::uint64_t resultBound(const juce::String& type,const Json& parameters)
    {
        if(type=="analysis")return 65536;
        const auto frames=number(parameters["expectedFrames"]);require(frames>0&&frames<=(limits.transferBytes-65536)/8,"Render result exceeds transfer budget");return frames*8+65536;
    }
    void reserveSpace(std::uint64_t bytes)
    {
        std::uint64_t remaining{};for(const auto& [id,j]:jobs)if(!terminal(j->state)&&j->tempBudget&&std::filesystem::exists(j->dir)){const auto used=directoryBytes(j->dir);remaining+=j->tempBudget>used?j->tempBudget-used:0;}
        const auto used=directoryBytes(root/"jobs");require(bytes<=limits.tempBytes&&used<=limits.tempBytes-bytes&&remaining<=limits.tempBytes-bytes-used,"Temporary storage reservations exhausted");
    }
    Json asset(const Job& j,int index) const
    {
        if(index==-1)return object({{"bytes",bridge::id(j.resultBytes)},{"sha256",j.resultHash}});
        require(index>=0&&index<j.spec["assets"].size(),"Invalid asset index");return j.spec["assets"][index];
    }
    void transferProgress(Job& j,int index,std::uint64_t offset)
    {
        if(index==-1){if(j.resultBytes)j.progress=std::max(j.progress,0.8+0.19*double(offset)/double(j.resultBytes));return;}
        std::uint64_t total{},before{};for(int i=0;i<j.spec["assets"].size();++i){const auto bytes=number(j.spec["assets"][i]["bytes"]);total+=bytes;if(i<index)before+=bytes;}
        if(total)j.progress=std::max(j.progress,0.2*double(before+offset)/double(total));
    }
    void fetch(Job& j,int index,std::uint64_t offset)
    {
        auto m=envelope("fetch",j.request.jobId);put(m,"index",index);put(m,"offset",bridge::id(offset));send(j.peer,std::move(m));j.transferIndex=index;j.offset=offset;
    }
    void nextInput(Job& j)
    {
        for(int i=0;i<j.spec["assets"].size();++i)
        {
            const auto a=asset(j,i);const auto hash=a["sha256"].toString();const auto cached=root/"cache"/hash.toStdString();
            const auto destination=inputPath(j.dir,i);if(std::filesystem::exists(destination))continue;
            if(std::filesystem::exists(cached)&&contentHash(cached,limits.transferBytes)==hash)
            {require(std::filesystem::file_size(cached)==number(a["bytes"]),"Cache size mismatch");std::filesystem::create_hard_link(cached,destination);++cacheHits;transferProgress(j,i,number(a["bytes"]));continue;}
            if(std::filesystem::exists(cached))std::filesystem::remove(cached);
            ++cacheMisses;fetch(j,i,0);return;
        }
        j.ready=true;j.progress=std::max(j.progress,0.2);
    }
    void checkSpec(const Json& s,const juce::String& peer)
    {
        require(s.isObject()&&s["version"].isInt()&&int(s["version"])==jobVersion&&s["engineRevision"].toString()==jobEngineRevision(),"Incompatible job or engine version");
        require(validJobId(s["jobId"].toString())&&s["controllerId"].toString()==peer&&s["workerId"].toString()==localId,"Job identity mismatch");
        require(s["jobType"].toString()=="analysis"||s["jobType"].toString()=="render","Unknown job type");
        require(s["parameters"].isObject()&&s["assets"].isArray()&&s["assets"].size()>0&&s["assets"].size()<=16,"Invalid job manifest");
        require(s["timeoutSeconds"].isInt()&&int(s["timeoutSeconds"])>=1&&int(s["timeoutSeconds"])<=int(limits.maxSeconds),"Job timeout exceeds limit");
        require(s["priority"].isInt()&&int(s["priority"])>=-10&&int(s["priority"])<=10,"Invalid job priority");
        require(number(s["ramBytes"])>=64ull<<20&&number(s["ramBytes"])<=limits.ramPerJob,"Job RAM exceeds limit");
        require(number(s["createdUtcMs"])>0,"Missing creation time");std::uint64_t total{};
        for(const auto& a:*s["assets"].getArray()){require(validContentHash(a["sha256"].toString()),"Invalid content digest");const auto bytes=number(a["bytes"]);require(bytes>0&&bytes<=limits.transferBytes&&total<=limits.transferBytes-bytes,"Transfer budget exceeded");total+=bytes;}
        reserveSpace(total+resultBound(s["jobType"].toString(),s["parameters"]));
    }
    void receiveOffer(const juce::String& peer,const Json& s)
    {
        checkSpec(s,peer);const auto id=s["jobId"].toString();
        if(const auto it=jobs.find(id);it!=jobs.end())
        {
            require(encode(it->second->spec)==encode(s),"Duplicate job ID has conflicting content");auto m=envelope("state",id);put(m,"state",jobStateName(it->second->state));put(m,"progress",it->second->progress);send(peer,m);return;
        }
        Json grant;auto authorize=[](bool ok,const char*){if(!ok)throw JobFailure("master_authority","preparing");};
        if(control.isObject())
        {
            const auto offered=s["authority"],remote=peers.contains(peer)?peers[peer]["c3Control"]:Json();
            authorize(remote.isObject()&&remote["version"].isInt()&&int(remote["version"])==1&&remote["master"].isBool()&&bool(remote["master"])&&remote["nodeId"].toString()==peer,"Explicit authenticated C3 master required");
            authorize(offered.isObject()&&encode(offered).getNumBytesAsUTF8()<=1024,"Bounded C3 authority stamp required");
            for(const auto* field:{"version","master","nodeId","epoch","generation"})authorize(offered[field]==remote[field],"Job authority differs from authenticated session");
            const auto generation=number(offered["generation"]),revision=number(offered["projectRevision"]),localGeneration=number(control["generation"]);const auto epoch=offered["epoch"].toString();
            authorize(generation>0&&validJobId(epoch),"Invalid C3 generation or epoch");auto retired=array();
            if(authorityRecord.isObject()&&number(authorityRecord["localGeneration"])==localGeneration)
            {
                authorize(authorityRecord["owner"].toString()==peer,"Another master owns this cluster project session; explicit local release required");
                authorize(generation>=number(authorityRecord["generation"]),"Stale master generation");retired=authorityRecord["retiredEpochs"].clone();
                for(const auto& previous:*retired.getArray())authorize(previous.toString()!=epoch,"Retired master epoch");
                if(authorityRecord["epoch"].toString()==epoch)authorize(generation==number(authorityRecord["generation"])&&revision>=number(authorityRecord["revision"]),"Stale project revision or conflicting epoch generation");
                else{authorize(retired.size()<64,"C3 ownership epoch history full; explicit local regrant required");retired.append(authorityRecord["epoch"]);}
            }
            grant=object({{"version",1},{"localGeneration",bridge::id(localGeneration)},{"owner",peer},{"epoch",epoch},{"generation",bridge::id(generation)},{"revision",bridge::id(revision)},{"retiredEpochs",retired}});
        }
        require(jobs.size()<maxRetainedJobs,"Job retention full");const auto dir=root/"jobs"/id.toStdString();
        // Persistent tombstone: a retransmission after restart is rejected rather
        // than rerun. No eviction of tombstones or implicit recovery execution.
        require(std::filesystem::create_directory(dir),"Job ID already consumed before restart");
        if(grant.isObject()){detail::writePrivate(root/"authority.json",encode(grant).toStdString());authorityRecord=grant;}
        detail::writePrivate(dir/"manifest.json",encode(s).toStdString());
        auto j=std::make_shared<Job>();j->spec=s.clone();j->request.jobId=id;j->request.worker=localId;j->request.type=s["jobType"].toString();j->request.priority=int(s["priority"]);j->request.ramBytes=number(s["ramBytes"]);j->request.timeoutSeconds=unsigned(int(s["timeoutSeconds"]));j->peer=peer;j->dir=dir;j->remote=true;j->tempBudget=resultBound(j->request.type,s["parameters"]);for(const auto& a:*s["assets"].getArray())j->tempBudget+=number(a["bytes"]);
        for(int i=0;i<s["assets"].size();++i)j->inputs.push_back(inputPath(dir,i));
        jobs[id]=j;transition(*j,JobState::Preparing);
    }
    void onMessage(const Event& event)
    {
        const auto& m=event.message;const auto id=m["jobId"].toString();require(m["version"].isInt()&&int(m["version"])==jobVersion,"Invalid offline version");
        const auto op=m["op"].toString();
        if(op=="resources"){require(peers.contains(event.peer)&&m["capabilities"].isObject()&&int(m["capabilities"]["version"])==jobVersion,"Invalid capability update");require(encode(m["capabilities"]["c3Control"])==encode(peers[event.peer]["c3Control"]),"C3 authority cannot change during an authenticated session");const auto previous=peers[event.peer];const auto next=m["capabilities"];require(next["worker"].isBool() && next["worker"]==previous["worker"] && next["engineRevision"].toString()==previous["engineRevision"].toString(),"Compute identity cannot change during an authenticated session");auto merged=previous.clone();for(const auto& property:next.getDynamicObject()->getProperties())merged.getDynamicObject()->setProperty(property.name,property.value);peers[event.peer]=std::move(merged);return;}
        require(validJobId(id),"Invalid offline job ID");
        if(op=="offer")
        {
            require(worker&&m["spec"]["jobId"].toString()==id,"Worker job offer required");
            try{receiveOffer(event.peer,m["spec"]);}catch(const std::exception& error){auto out=envelope("error",id);put(out,"error","Offline job rejected");const auto* failure=dynamic_cast<const JobFailure*>(&error);put(out,"diagnostic",failure?safeJobDiagnostic(failure->diagnostic):jobDiagnostic("invalid_manifest","preparing"));send(event.peer,out);}return;
        }
        const auto found=jobs.find(id);require(found!=jobs.end()&&found->second->peer==event.peer,"Unknown job or wrong peer");auto& j=*found->second;
        if(terminal(j.state)){return;} // late results never resurrect a terminal job
        if(op=="cancel"){j.cancelRequested=true;transition(j,JobState::Cancelled);return;}
        // Untrusted peer strings are intentionally not forwarded; diagnostics use a closed vocabulary.
        if(op=="error"){j.diagnostic=safeJobDiagnostic(m["diagnostic"]);transition(j,JobState::Failed,"Offline job rejected");return;}
        if(op=="state")
        {
            require(!worker,"Controller expects status");const auto state=m["state"].toString();const auto p=double(m["progress"]);require(std::isfinite(p)&&p>=0&&p<=1,"Invalid progress");j.progress=std::max(j.progress,p);
            const auto phase=m["phase"].toString();if(phase=="decoding"||phase=="analysis"||phase=="rendering"||phase=="result_validation"||phase=="input_transfer"||phase=="result_transfer")j.phase=phase;
            if(state=="Running"&&j.state==JobState::Transferring)transition(j,JobState::Running);
            else if(state=="Cancelled")transition(j,JobState::Cancelled);
            else if(state=="Failed"||state=="WorkerLost"){j.diagnostic=safeJobDiagnostic(m["diagnostic"]);transition(j,JobState::Failed,"Offline computation failed");}return;
        }
        if(op=="fetch")
        {
            require(m["index"].isInt(),"Invalid transfer index");const int index=int(m["index"]);require((worker&&index==-1&&j.resultReady)||(!worker&&index>=0&&j.offered),"Invalid transfer direction");
            const auto a=asset(j,index);const auto size=number(a["bytes"]),offset=number(m["offset"]);require(offset<size&&offset%chunkBytes==0,"Invalid transfer offset");
            const auto path=index==-1?j.dir/"result":j.inputs.at(std::size_t(index));
            std::ifstream file(path,std::ios::binary);file.seekg(std::streamoff(offset));std::array<char,chunkBytes> bytes{};const auto count=std::size_t(std::min<std::uint64_t>(chunkBytes,size-offset));file.read(bytes.data(),std::streamsize(count));require(std::size_t(file.gcount())==count,"Resource changed during transfer");
            auto out=envelope("chunk",id);put(out,"index",index);put(out,"offset",bridge::id(offset));put(out,"data",juce::Base64::toBase64(bytes.data(),count));send(j.peer,out);transferProgress(j,index,offset+count);return;
        }
        if(op=="chunk")
        {
            const int index=int(m["index"]);require(m["index"].isInt()&&index==j.transferIndex&&number(m["offset"])==j.offset,"Unexpected chunk offset or index");
            require((worker&&index>=0)||(!worker&&index==-1),"Invalid content transfer direction");const auto a=asset(j,index);const auto size=number(a["bytes"]);const auto text=m["data"].toString();require(m["data"].isString()&&text.length()<=int(chunkBytes*4/3+4),"Chunk too large");juce::MemoryOutputStream bytes;require(juce::Base64::convertFromBase64(bytes,text),"Invalid base64");const auto count=bytes.getDataSize();require(count==std::min<std::uint64_t>(chunkBytes,size-j.offset),"Chunk length mismatch");
            const auto part=j.dir/(index==-1?"result.part":"input.part");
            require(j.offset>0||!std::filesystem::exists(part),"Unexpected existing staging file");
            std::ofstream file(part,std::ios::binary|std::ios::app);file.write(static_cast<const char*>(bytes.getData()),std::streamsize(count));file.close();require(bool(file),"Chunk write failed");j.offset+=count;transferProgress(j,index,j.offset);
            if(j.offset<size){fetch(j,index,j.offset);return;}
            require(contentHash(part,limits.transferBytes,j.stop.get_token())==a["sha256"].toString(),"Content checksum mismatch");
            if(index==-1)
            {
                // Validate before atomic publication. The result path is chosen
                // locally; no path in a worker message is ever accepted.
                j.phase="result_validation";try{j.result=validate(j.spec,part);}catch(...){throw JobFailure("invalid_result","result_validation");}exclusivePublish(part,j.dir/"result");transition(j,JobState::Completed);auto out=envelope("accepted",id);send(j.peer,out);
            }
            else
            {
                exclusivePublish(part,inputPath(j.dir,index));const auto hash=a["sha256"].toString();const auto cached=root/"cache"/hash.toStdString();
                if(size<=limits.cacheBytes&&!std::filesystem::exists(cached)&&directoryBytes(root/"cache")<=limits.cacheBytes-size)std::filesystem::create_hard_link(inputPath(j.dir,index),cached);
                transferProgress(j,index,size);nextInput(j);
            }return;
        }
        if(op=="result")
        {
            require(!worker&&validContentHash(m["sha256"].toString()),"Invalid result descriptor");j.resultBytes=number(m["bytes"]);require(j.resultBytes>0&&j.resultBytes<=resultBound(j.request.type,j.spec["parameters"])&&j.resultBytes<=limits.transferBytes&&j.resultBytes<=limits.tempBytes&&directoryBytes(root/"jobs")<=limits.tempBytes-j.resultBytes,"Result size exceeds budget");j.resultHash=m["sha256"].toString();if(j.state==JobState::Running)transition(j,JobState::Transferring);j.phase="result_transfer";fetch(j,-1,0);return;
        }
        if(op=="accepted"){require(worker&&j.resultReady,"Unsolicited result receipt");transition(j,JobState::Completed);return;}
        throw std::runtime_error("Unknown offline operation");
    }
    void prepare(Job& j)
    {
        transition(j,JobState::Preparing);
        // A preparation callback may own DirectoryAccess read pins. Keep that
        // callback alive until all immutable private copies are complete.
        auto preparation=std::move(j.request.prepare);j.request.prepare={};if(preparation)preparation(j.request);require(j.request.inputs.size()>0&&j.request.inputs.size()<=16,"Invalid resource count");
        std::uint64_t budget=resultBound(j.request.type,j.request.parameters);for(const auto& path:j.request.inputs){const auto size=std::filesystem::file_size(path);if(j.request.type=="analysis"&&size==0)throw JobFailure("audio_decode_failed","decoding");if(size>limits.transferBytes||budget>limits.tempBytes-size)throw JobFailure("input_limit","preparing");budget+=size;}reserveSpace(budget);j.tempBudget=budget;
        auto assets=array();std::uint64_t total{};j.dir=root/"jobs"/j.request.jobId.toStdString();require(std::filesystem::create_directory(j.dir),"Job ID already consumed");
        for(std::size_t i=0;i<j.request.inputs.size();++i)
        {
            if(j.request.permitted)require(j.request.permitted(),"Directory grant revoked");const auto& path=j.request.inputs[i];const auto size=std::filesystem::file_size(path);require(size>0&&size<=limits.transferBytes&&total<=limits.transferBytes-size,"Input transfer budget exceeded");total+=size;
            const auto hash=contentHash(path,limits.transferBytes,j.stop.get_token());const auto staged=inputPath(j.dir,int(i));std::filesystem::copy_file(path,staged,std::filesystem::copy_options::none);require(contentHash(staged,limits.transferBytes,j.stop.get_token())==hash,"Resource changed during preparation");j.inputs.push_back(staged);assets.append(object({{"bytes",bridge::id(size)},{"sha256",hash}}));
        }
        // Inspect immutable staged content on the background coordinator before
        // any offer/network transfer. A failed preflight is terminal and has no
        // automatic local fallback (the same engine cannot decode it locally).
        if(j.request.type=="analysis")
        {
            require(j.inputs.size()==1&&j.request.parameters["pitch"].isBool(),"Analysis requires one resource and explicit pitch option");
            try{put(j.request.parameters,"expectedAudio",validateAnalysisInput(j.inputs[0],bool(j.request.parameters["pitch"]),j.stop.get_token()));}
            catch(const JobFailure&){j.request.localFallback=false;throw;}
        }
        j.spec=object({{"version",jobVersion},{"jobId",j.request.jobId},{"controllerId",localId},{"workerId",j.local?localId:j.request.worker},{"jobType",j.request.type},{"createdUtcMs",bridge::id(j.createdUtc)},{"parameters",j.request.parameters.clone()},{"assets",assets},{"priority",j.request.priority},{"ramBytes",bridge::id(j.request.ramBytes)},{"timeoutSeconds",int(j.request.timeoutSeconds)},{"format","content-sha256-v1"}});
        if(control.isObject()){auto stamp=control.clone();put(stamp,"projectRevision",bridge::id(j.request.projectRevision));put(j.spec,"authority",stamp);}
        put(j.spec,"engineRevision",jobEngineRevision());require(encode(j.spec).getNumBytesAsUTF8()<=24576,"Job manifest exceeds bounded protocol frame budget");detail::writePrivate(j.dir/"manifest.json",encode(j.spec).toStdString());
        {std::lock_guard lock(mutex);auto frozen=j.request;frozen.inputs=j.inputs;frozen.prepare={};requests[j.request.jobId]=std::move(frozen);}
        if(j.local){j.ready=true;return;}
        require(peers.contains(j.peer),"Compatible authenticated worker unavailable");const auto capability=peers[j.peer];require(int(capability["version"])==jobVersion&&bool(capability["worker"])&&capability["engineRevision"].toString()==jobEngineRevision(),"Peer does not support the identical offline engine revision");
        require(j.request.ramBytes<=number(capability["limits"]["ramPerJob"])&&int(j.request.timeoutSeconds)<=int(capability["limits"]["maxSeconds"]),"Worker resource budget incompatible");
        transition(j,JobState::Transferring);auto out=envelope("offer",j.request.jobId);put(out,"spec",j.spec.clone());send(j.peer,out);j.offered=true;
    }
    void start(Job& j)
    {
        transition(j,JobState::Running);j.reserved=j.request.ramBytes;
        if(worker){auto out=envelope("state",j.request.jobId);put(out,"state","Running");put(out,"progress",0.2);send(j.peer,out);}
        j.execution=std::jthread([this,&j]{try{execute(j.spec,j.inputs,j.dir/"result",j.stop.get_token(),[&j](double p){j.executionProgress=std::clamp(p,0.0,1.0);});}catch(const JobFailure& e){j.executionDiagnostic=e.diagnostic.clone();j.executionError=e.what();}catch(const std::bad_alloc&){j.executionDiagnostic=jobDiagnostic("memory_limit","analysis");j.executionError="Memory limit";}catch(const std::exception&){j.executionDiagnostic=jobDiagnostic("compute_failed","process_start");j.executionError="Compute failed";}catch(...){j.executionError="Computation failed";}j.done=true;});
    }
    bool slotUsed(const Job& j)const{return (j.execution.joinable()&&!j.done)||(!terminal(j.state)&&(j.state==JobState::Running||j.resultReady));}
    void tick()
    {
        unsigned running{};std::uint64_t ram{};for(const auto& [id,j]:jobs)if(slotUsed(*j)){++running;ram+=j->reserved;}
        std::vector<std::shared_ptr<Job>> ordered;for(const auto& [id,j]:jobs)ordered.push_back(j);std::stable_sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b){return a->request.priority==b->request.priority?a->created<b->created:a->request.priority>b->request.priority;});
        for(auto& entry:ordered)
        {
            auto& j=*entry;
            if(j.execution.joinable()&&j.done){j.execution.join();j.reserved=0;}
            if(terminal(j.state))
            {
                if(!worker&&!j.local&&j.request.localFallback&&j.state!=JobState::Completed&&j.state!=JobState::Cancelled&&!j.fallbackStarted)
                {
                    j.fallbackStarted=true;std::lock_guard lock(mutex);if(consumed.size()<maxRetainedJobs){auto retry=requests.at(j.request.jobId);retry.jobId=juce::Uuid().toString();retry.worker="local";retry.localFallback=false;j.fallbackId=retry.jobId;consumed.insert(retry.jobId);requests[retry.jobId]=retry;stopHandles[retry.jobId]=std::stop_source();submissions.push_back(std::move(retry));}
                }
                if(!j.notified&&worker){auto out=envelope("state",j.request.jobId);put(out,"state",jobStateName(j.state));put(out,"progress",j.progress);put(out,"error",j.error);put(out,"diagnostic",j.diagnostic.clone());put(out,"phase",j.phase);send(j.peer,out);j.notified=true;}
                if((!j.execution.joinable()||j.done)&&j.state!=JobState::Completed)discardPartial(j);
                continue;
            }
            if(j.cancelRequested){transition(j,JobState::Cancelled);if(!worker&&j.offered&&!j.cancelNoticeSent){send(j.peer,envelope("cancel",j.request.jobId));j.cancelNoticeSent=true;}continue;}
            if(j.request.permitted&&!j.request.permitted()){transition(j,JobState::Cancelled,"Directory grant revoked");if(!worker&&j.offered)send(j.peer,envelope("cancel",j.request.jobId));continue;}
            if(Clock::now()-j.created>std::chrono::seconds(j.request.timeoutSeconds)){transition(j,JobState::Failed,"Job timeout");if(!worker&&j.offered)send(j.peer,envelope("cancel",j.request.jobId));continue;}
            try
            {
                if(j.state==JobState::Queued)prepare(j);
                if(worker&&j.remote&&j.state==JobState::Preparing)
                {
                    const auto transfers=std::count_if(jobs.begin(),jobs.end(),[](const auto& row){const auto& other=*row.second;return other.state==JobState::Transferring&&!other.ready&&!other.resultReady;});
                    if(transfers<limits.slots){transition(j,JobState::Transferring);nextInput(j);}
                }
                if(j.ready&&!j.execution.joinable()&&!j.done&&running<limits.slots&&j.request.ramBytes<=limits.totalRam-ram){require(localNode(localId).resources.availableRam>=j.request.ramBytes,"Insufficient available RAM");start(j);++running;ram+=j.reserved;}
                if(j.state==JobState::Running){const auto p=j.executionProgress.load();j.progress=std::max(j.progress,0.2+0.6*p);if(p>0)j.phase=j.request.type=="analysis"?"analysis":"rendering";}
                if(worker&&(j.state==JobState::Running||(j.state==JobState::Transferring&&(!j.ready||j.resultReady)))&&Clock::now()-j.lastProgress>std::chrono::milliseconds(250)&&(j.reportedProgress<0||j.progress-j.reportedProgress>=0.005)){auto out=envelope("state",j.request.jobId);put(out,"state",jobStateName(j.state));put(out,"progress",j.progress);put(out,"phase",j.phase);send(j.peer,out);j.lastProgress=Clock::now();j.reportedProgress=j.progress;}
                if(j.done&&!j.resultReady)
                {
                    if(!j.executionError.empty()){if(j.executionDiagnostic.isObject())throw JobFailure(j.executionDiagnostic);throw JobFailure("compute_failed","process_start");}
                    j.phase="result_validation";try{j.result=validate(j.spec,j.dir/"result");}catch(const std::bad_alloc&){throw JobFailure("memory_limit","result_validation");}catch(...){throw JobFailure("invalid_result","result_validation");}j.resultBytes=std::filesystem::file_size(j.dir/"result");j.resultHash=contentHash(j.dir/"result",limits.transferBytes);j.resultReady=true;
                    if(j.local)transition(j,JobState::Completed);
                    else{transition(j,JobState::Transferring);auto out=envelope("result",j.request.jobId);put(out,"bytes",bridge::id(j.resultBytes));put(out,"sha256",j.resultHash);send(j.peer,out);}
                }
            }catch(const JobFailure& error){if(!terminal(j.state)){j.diagnostic=error.diagnostic.clone();transition(j,j.stop.stop_requested()?JobState::Cancelled:JobState::Failed);}}catch(const std::exception& error){if(!terminal(j.state))transition(j,j.stop.stop_requested()?JobState::Cancelled:JobState::Failed,safeError(error));}
        }
    }
    void run()
    {
        while(!stopping)
        {
            std::deque<Event> incoming;std::deque<JobRequest> submitted;std::set<juce::String> cancelled;
            {
                std::lock_guard lock(mutex);
                processing=!events.empty()||!submissions.empty();incoming.swap(events);submitted.swap(submissions);cancelled.swap(cancellations);
            }
            for(auto& request:submitted){auto j=std::make_shared<Job>();j->request=std::move(request);j->local=j->request.worker=="local";j->peer=j->request.worker;{std::lock_guard lock(mutex);j->stop=stopHandles.at(j->request.jobId);}jobs[j->request.jobId]=j;}
            for(const auto& id:cancelled)if(jobs.contains(id)){auto& j=*jobs[id];j.cancelRequested=true;if(!worker&&j.offered&&!j.cancelNoticeSent)try{send(j.peer,envelope("cancel",id));j.cancelNoticeSent=true;}catch(...){}}
            for(auto& event:incoming)
            {
                if(event.message["op"].toString()=="cleanup")
                {
                    const auto id=event.message["jobId"].toString();try{const auto found=jobs.find(id);if(found!=jobs.end()&&(!terminal(found->second->state)||found->second->execution.joinable()))continue;const auto dir=root/"jobs"/id.toStdString();if(std::filesystem::is_directory(dir))for(const auto& entry:std::filesystem::directory_iterator(dir))if(entry.is_regular_file()&&!entry.is_symlink()&&entry.path().filename()!="manifest.json")std::filesystem::remove(entry.path());if(found!=jobs.end()){found->second->cleaned=true;found->second->tempBudget=0;}}catch(...){}continue;
                }
                if(event.message["op"].toString()=="eraseCache")
                {try{if(std::all_of(jobs.begin(),jobs.end(),[](const auto& p){return terminal(p.second->state);}))std::filesystem::remove(root/"cache"/event.message["sha256"].toString().toStdString());}catch(...){}continue;}
                if(event.message["op"].toString()=="connected"){peers[event.peer]=event.message["capabilities"].clone();continue;}
                if(event.message["op"].toString()=="disconnected"){peers.erase(event.peer);for(auto& [id,j]:jobs)if(j->peer==event.peer&&!j->local&&!terminal(j->state))transition(*j,JobState::WorkerLost,"Authenticated peer disconnected");continue;}
                try{onMessage(event);}catch(const JobFailure& error){const auto found=jobs.find(event.message["jobId"].toString());if(found!=jobs.end()&&found->second->peer==event.peer&&!terminal(found->second->state)){found->second->diagnostic=error.diagnostic.clone();transition(*found->second,JobState::Failed);}}catch(const std::exception& error){const auto found=jobs.find(event.message["jobId"].toString());if(found!=jobs.end()&&found->second->peer==event.peer&&!terminal(found->second->state))transition(*found->second,found->second->stop.stop_requested()?JobState::Cancelled:JobState::Failed,safeError(error));}
            }
            try{tick();}catch(...){for(auto& [id,j]:jobs)if(!terminal(j->state))transition(*j,JobState::Failed,"Offline coordinator limit or storage error");}
            if(worker&&Clock::now()-lastResources>std::chrono::seconds(1))
            {
                unsigned busy{};for(const auto& [id,j]:jobs)if(slotUsed(*j))++busy;
                const auto node=localNode(localId);auto types=array(),formats=array();types.append("analysis");types.append("render");formats.append("WAV");formats.append("FLAC");auto caps=object({{"version",jobVersion},{"worker",true},{"offlineOnly",true},{"jobTypes",types},{"audioFormats",formats},{"limits",jobLimitsJson(limits)},{"freeSlots",int(limits.slots-std::min(busy,limits.slots))},{"cpuCores",int(node.resources.cpuCores)},{"availableRam",bridge::id(node.resources.availableRam)},{"plugins",array()}});
                put(caps,"engineRevision",jobEngineRevision());if(control.isObject())put(caps,"c3Control",control.clone());for(const auto& [peer,c]:peers)try{auto m=envelope("resources",{});put(m,"capabilities",caps.clone());send(peer,m);}catch(...){}lastResources=Clock::now();
            }
            {std::lock_guard lock(mutex);workActive=false;for(const auto& [id,j]:jobs)if(!terminal(j->state)||slotUsed(*j)){workActive=true;break;}processing=false;}
            if(Clock::now()-lastPublished<std::chrono::milliseconds(100)){std::this_thread::sleep_for(std::chrono::milliseconds(5));continue;}lastPublished=Clock::now();
            auto rows=array(),workers=array();unsigned running{};for(const auto& [id,j]:jobs){rows.append(view(*j));if(slotUsed(*j))++running;}
            for(const auto& [id,c]:peers)workers.append(object({{"nodeId",id},{"capabilities",c.clone()}}));
            auto published=object({{"version",jobVersion},{"offlineOnly",true},{"jobs",rows},{"workers",workers},{"slots",int(limits.slots)},{"freeSlots",int(limits.slots-std::min(running,limits.slots))},{"limits",jobLimitsJson(limits)},{"cacheHits",bridge::id(cacheHits)},{"cacheMisses",bridge::id(cacheMisses)}});
            if(control.isObject())put(published,"hostControl",control.clone());if(authorityRecord.isObject())put(published,"authority",authorityRecord.clone());
            {std::lock_guard lock(mutex);snapshot=std::move(published);}
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
};
Jobs::Jobs(std::filesystem::path root,juce::String id,bool worker,JobExecutor executor,ResultValidator validator,JobLimits limits,Json control):impl_(std::make_unique<Impl>(std::move(root),std::move(id),worker,std::move(executor),std::move(validator),limits,std::move(control))){}
Jobs::~Jobs()=default;
Json Jobs::capabilities()const
{
    auto types=array();types.append("analysis");types.append("render");auto formats=array();formats.append("WAV");formats.append("FLAC");const auto node=localNode(impl_->localId);
    auto caps=object({{"version",jobVersion},{"engineRevision",jobEngineRevision()},{"worker",impl_->worker},{"offlineOnly",true},{"jobTypes",types},{"audioFormats",formats},{"limits",jobLimitsJson(impl_->limits)},{"cpuCores",int(node.resources.cpuCores)},{"availableRam",bridge::id(node.resources.availableRam)},{"plugins",array()}});if(impl_->control.isObject())put(caps,"c3Control",impl_->control.clone());return caps;
}
void Jobs::connected(const juce::String& peer,const Json& capability){std::lock_guard lock(impl_->mutex);impl_->events.push_back({peer,object({{"op","connected"},{"capabilities",capability.clone()}})});}
void Jobs::disconnected(const juce::String& peer){std::lock_guard lock(impl_->mutex);impl_->output.erase(peer);std::erase_if(impl_->events,[&](const auto& event){return event.peer==peer;});impl_->events.push_back({peer,object({{"op","disconnected"}})});}
bool Jobs::receive(const juce::String& peer,const Json& message){std::lock_guard lock(impl_->mutex);if(impl_->events.size()>=32||impl_->stopping)return false;impl_->events.push_back({peer,message.clone()});return true;}
std::optional<Json> Jobs::outgoing(const juce::String& peer){std::lock_guard lock(impl_->mutex);auto found=impl_->output.find(peer);if(found==impl_->output.end()||found->second.empty())return {};auto out=std::move(found->second.front());found->second.pop_front();return out;}
juce::String Jobs::submit(JobRequest request)
{
    if(request.worker!="local"&&impl_->control.isObject()&&!bool(impl_->control["master"]))return {};
    std::lock_guard lock(impl_->mutex);if(impl_->worker||impl_->stopping||impl_->consumed.size()>=maxRetainedJobs||!request.parameters.isObject()||(request.type!="analysis"&&request.type!="render")||request.timeoutSeconds<1||request.timeoutSeconds>impl_->limits.maxSeconds||request.ramBytes<(64ull<<20)||request.ramBytes>impl_->limits.ramPerJob||request.priority< -10||request.priority>10)return {};
    if(request.jobId.isEmpty())request.jobId=juce::Uuid().toString();if(!validJobId(request.jobId)||impl_->consumed.contains(request.jobId))return {};
    const bool local=request.worker=="local";
    bool online=false;const auto workers=impl_->snapshot["workers"];if(workers.isArray())for(const auto& row:*workers.getArray())if(row["nodeId"].toString()==request.worker&&bool(row["capabilities"]["worker"]))online=true;
    if(!local&&!online)
    {
        if(!request.localFallback)return {};request.worker="local";
    }
    const auto id=request.jobId;impl_->consumed.insert(id);impl_->requests[id]=request;impl_->stopHandles[id]=std::stop_source();impl_->submissions.push_back(std::move(request));return id;
}
bool Jobs::cancel(const juce::String& id){std::lock_guard lock(impl_->mutex);const auto it=impl_->stopHandles.find(id);if(it==impl_->stopHandles.end())return false;const auto rows=impl_->snapshot["jobs"];if(rows.isArray())for(const auto& row:*rows.getArray())if(row["jobId"].toString()==id){const auto state=row["state"].toString();if(state=="Completed"||state=="Failed"||state=="Cancelled"||state=="WorkerLost")return false;}impl_->cancellations.insert(id);it->second.request_stop();return true;}
juce::String Jobs::retryLocal(const juce::String& id)
{
    const auto previous=get(id);const auto state=previous["state"].toString();if(state!="Failed"&&state!="Cancelled"&&state!="WorkerLost")return {};
    JobRequest request;{std::lock_guard lock(impl_->mutex);const auto found=impl_->requests.find(id);if(found==impl_->requests.end())return {};request=found->second;}
    request.jobId.clear();request.worker="local";return submit(std::move(request));
}
Json Jobs::status()const
{
    std::lock_guard lock(impl_->mutex);return impl_->snapshot.clone();
}
bool Jobs::hasActiveJobs()const
{
    std::lock_guard lock(impl_->mutex);
    if(impl_->processing||impl_->workActive||!impl_->submissions.empty())return true;
    for(const auto& event:impl_->events)if(event.message["op"].toString()=="offer")return true;
    const auto rows=impl_->snapshot["jobs"];
    if(rows.isArray())for(const auto& row:*rows.getArray())
    {
        const auto state=row["state"].toString();
        if(state!="Completed"&&state!="Failed"&&state!="Cancelled"&&state!="WorkerLost")return true;
    }
    return false;
}
Json Jobs::get(const juce::String& id)const{const auto rows=status()["jobs"];if(rows.isArray())for(const auto& row:*rows.getArray())if(row["jobId"].toString()==id)return row.clone();return {};}
std::filesystem::path Jobs::resultFile(const juce::String& id)const{const auto row=get(id);return validJobId(id)&&row["state"].toString()=="Completed"&&!bool(row["artifactsCleaned"])?impl_->root/"jobs"/id.toStdString()/"result":std::filesystem::path{};}
bool Jobs::eraseCache(const juce::String& hash)
{
    // Cache deletion is an explicit background command, digest only.
    std::lock_guard lock(impl_->mutex);if(!validContentHash(hash)||impl_->events.size()>=32)return false;impl_->events.push_back({{},object({{"op","eraseCache"},{"sha256",hash}})});return true;
}
void Jobs::shutdown(){impl_->shutdown();}
bool Jobs::cleanup(const juce::String& id){std::lock_guard lock(impl_->mutex);if(!validJobId(id)||impl_->events.size()>=32)return false;impl_->events.push_back({{},object({{"op","cleanup"},{"jobId",id}})});return true;}
}
