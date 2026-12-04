#include <opendaw/bridge/Bridge.h>
#include <opendaw/bridge/ClusterAudio.h>
#include <opendaw/bridge/HostResources.h>
namespace opendaw::bridge
{
cluster::MasterSync& Bridge::clusterMasterSync()
{
    if(!clusterSync_)
    {
        if(clusterStorage_.empty())throw std::runtime_error("Persistent local settings required");
        clusterJobs();const bool worker=clusterHostSettings_.role==cluster::HostRole::worker;
        clusterSyncWire_=std::make_shared<cluster::MasterSyncWire>(worker,clusterJobs_);
        clusterSync_=std::make_unique<cluster::MasterSync>(commands_,nodeId_,worker,clusterStorage_/"c34-conflicts",clusterSyncWire_,true);
        clusterSync_->setCouplingStrategy(clusterHostSettings_.couplingStrategy);
        clusterSync_->setAutomaticRecovery(mcpRecoverClusterProject_);
        clusterSync_->setBindingAuthorization([this](const auto& peer,const auto& link,bool fresh){return bindingAuthorized(peer,link,fresh);},[this](const auto& peer,const auto& link){rememberBinding(peer,link);});
        clusterSync_->setCommandAuthorization([this](const juce::String& peer,unsigned groups){return gatewayPeerAllowed(peer,groups);});
        clusterSync_->setRemoteAuthorization([this](const juce::String& peer,unsigned groups){return remotePeerAllowed(peer,groups);},[this](const juce::String& peer){return remoteViewAllowed(peer);});
        clusterSync_->hostResources().setCommandAuthorization([this](const juce::String& peer,unsigned groups){return gatewayPeerAllowed(peer,groups) || remotePeerAllowed(peer,groups);});
        if(worker)clusterSync_->setGatewayHandler([this](const juce::String& peer,const Json& packet){return dispatchGatewayOwner(peer,packet);});
    }
    return *clusterSync_;
}
cluster::Jobs& Bridge::clusterJobs()
{
    if(!clusterJobs_)
    {
        if(clusterJobStorage_.empty())throw std::runtime_error("Persistent local settings required");
        const auto executable=std::filesystem::u8path(juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory().getFullPathName().toStdString())/
           #if JUCE_WINDOWS
            "OpenDAW-Cluster-Compute.exe";
           #else
            "OpenDAW-Cluster-Compute";
           #endif
        const auto limits=clusterHostSettings_.limits;
        const auto authority=object({{"version",1},{"nodeId",nodeId_},{"master",clusterHostSettings_.role==cluster::HostRole::master},{"generation",id(clusterHostSettings_.generation)},{"epoch",clusterControlEpoch_}});
        clusterJobs_=std::make_shared<cluster::Jobs>(clusterJobStorage_,nodeId_,clusterHostSettings_.role==cluster::HostRole::worker,cluster::audioJobExecutor(executable,limits),cluster::validateAudioJobResult,limits,authority);
    }return *clusterJobs_;
}
Json Bridge::clusterJobsStatus()const{return clusterJobs_?clusterJobs_->status():object({{"version",cluster::jobVersion},{"jobs",array()},{"workers",array()},{"offlineOnly",true}});}
Json Bridge::dispatchCluster(const Request& r)
{
    const auto& a=r.arguments;const auto& name=r.name;auto success=[](Json j){return object({{"ok",true},{"data",j}});};
    if(name=="get_cluster_worker_capabilities")return success(clusterJobsStatus()["workers"]);
    if(name=="list_cluster_jobs")
    {
        auto rows=array();const auto all=clusterJobsStatus()["jobs"];const int offset=a.hasProperty("offset")?int(a["offset"]):0,limit=a.hasProperty("limit")?int(a["limit"]):8;int count{};
        if(all.isArray())for(const auto& row:*all.getArray()){if(count>=offset&&rows.size()<limit){auto compact=row.clone();compact.getDynamicObject()->removeProperty("result");rows.append(compact);}++count;}
        return success(object({{"items",rows},{"total",count},{"next_offset",offset+rows.size()<count?Json(offset+rows.size()):Json()}}));
    }
    if(name=="submit_cluster_analysis"||name=="submit_cluster_render")
    {
        const auto path=std::filesystem::u8path(a["path"].toString().toStdString());if(!djPathAllowed(path))return failure("permission_denied","Approved external local file required");
        auto& jobs=clusterJobs();const auto mode=a["execution"].toString();if(mode!="local"&&mode!="auto"&&mode!="worker")return failure("invalid_arguments","execution must be local, auto or worker");juce::String worker="local";
        if(mode!="local")
        {
            clusterService();const auto peers=jobs.status()["workers"];if(peers.isArray())for(const auto& peer:*peers.getArray())if(bool(peer["capabilities"]["worker"])&&peer["capabilities"]["engineRevision"].toString()==cluster::jobEngineRevision()&&(mode=="auto"||peer["nodeId"].toString()==a["worker_id"].toString())){worker=peer["nodeId"].toString();break;}
            if(mode=="worker"&&worker=="local")return failure("worker_unavailable","Requested paired compatible worker is offline");
        }
        cluster::JobRequest request;request.projectRevision=commands_.snapshot().revision;request.worker=worker;request.type=name=="submit_cluster_analysis"?"analysis":"render";request.inputs={path};request.localFallback=mode=="auto";const auto access=directoryAccess_;request.permitted=[access,path]{return access&&access->allows(path);};
        if(request.type=="analysis")
        {
            request.parameters=object({{"pitch",a.hasProperty("pitch")?bool(a["pitch"]):false}});
            request.prepare=[access,path,pins=std::vector<std::shared_ptr<void>>{}](cluster::JobRequest&)mutable{model::DirectoryAccess::Scope scope(access);pins.push_back(model::DirectoryAccess::pinRead(path));};
        }
        else
        {
            request.parameters=object({{"format",a["format"]},{"encoding",a["encoding"]},{"sampleRate",a["sample_rate"]},{"channels",a["channels"]},{"region",a["region"]},{"tailSeconds",a["tail_seconds"]}});
            request.prepare=[path,worker,params=request.parameters.clone(),access,pins=std::vector<std::shared_ptr<void>>{}](cluster::JobRequest& target)mutable
            {
                model::DirectoryAccess::Scope scope(access);pins.push_back(model::DirectoryAccess::pinRead(path));
                auto expanded=cluster::renderJobRequest(path,worker,params.clone(),[access,path]{return access&&access->allows(path);});for(std::size_t i=1;i<expanded.inputs.size();++i)pins.push_back(model::DirectoryAccess::pinRead(expanded.inputs[i]));
                target.inputs=expanded.inputs;target.parameters=expanded.parameters;target.permitted=[access,inputs=target.inputs]{return access&&std::all_of(inputs.begin(),inputs.end(),[&](const auto& p){return access->allows(p);});};
            };
        }
        if(a.hasProperty("timeout_seconds"))request.timeoutSeconds=unsigned(int(a["timeout_seconds"]));if(a.hasProperty("priority"))request.priority=int(a["priority"]);
        const auto id=jobs.submit(std::move(request));if(id.isEmpty())return failure("job_rejected","Offline job queue, worker or resource limit");clusterJobOwners_[id]={r.clientId,epoch_};return success(object({{"job_id",id},{"execution",worker},{"project_changes",false},{"result_destination","private controller staging; no user file overwrite"}}));
    }
    const auto id=a["job_id"].toString();auto owner=clusterJobOwners_.find(id);
    if(owner==clusterJobOwners_.end()&&clusterJobs_)
    {
        const auto rows=clusterJobsStatus()["jobs"];if(rows.isArray())for(const auto& row:*rows.getArray())if(row["fallbackJobId"].toString()==id){const auto parent=clusterJobOwners_.find(row["jobId"].toString());if(parent!=clusterJobOwners_.end()&&parent->second.first==r.clientId&&parent->second.second==epoch_){clusterJobOwners_[id]=parent->second;owner=clusterJobOwners_.find(id);}break;}
    }
    if(owner==clusterJobOwners_.end()||owner->second.first!=r.clientId||owner->second.second!=epoch_)return failure("not_found","Job unavailable for this client and permission epoch");
    const auto row=clusterJobs_->get(id);if(!row.isObject())return failure("not_found","Job not published yet; retry status");
    if(name=="cancel_cluster_job")return success(object({{"cancel_requested",clusterJobs_->cancel(id)}}));
    if(name=="retry_cluster_job_locally"){const auto retry=clusterJobs_->retryLocal(id);if(retry.isEmpty())return failure("job_rejected","Failed, cancelled or lost job required");clusterJobOwners_[retry]={r.clientId,epoch_};return success(object({{"job_id",retry},{"project_changes",false}}));}
    if(name=="get_cluster_job_result"){if(row["state"].toString()!="Completed"){auto reply=failure("result_unavailable","Validated job result is not completed");if(row["diagnostic"].isObject())reply.getDynamicObject()->setProperty("diagnostic",row["diagnostic"].clone());return reply;}return success(row["result"]);}
    return success(row);
}
}
