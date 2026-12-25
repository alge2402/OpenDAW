#include <opendaw/bridge/Bridge.h>
#include "McpPermissions.h"
#include "PersistentMcp.h"
#include <mbedtls/sha256.h>
#include <array>
namespace opendaw::bridge
{
namespace
{
Json okH2(Json value){return object({{"ok",true},{"data",value}});}
std::uint64_t numberH2(const Json& value){std::uint64_t n{};unsignedId(value,n);return n;}
bool gatewayName(const juce::String& name){return name.startsWith("host_gateway_") || name=="cluster_get_gateway_status";}
juce::String scopeH2(const juce::String& peer,const juce::String& client)
{
    const auto input="opendaw-gateway-client-v1:"+peer+":"+client;std::array<unsigned char,32> hash{};
    if(mbedtls_sha256(reinterpret_cast<const unsigned char*>(input.toRawUTF8()),input.getNumBytesAsUTF8(),hash.data(),0))return {};
    return juce::String::toHexString(hash.data(),hash.size(),0);
}
std::pair<juce::String,juce::String> nestedH2(const juce::String& toolName,const Json& result)
{
    if(!bool(result["ok"]))return {};
    const auto data=result["data"];
    if(data["operation_id"].isString() || data["operation_id"].isInt() || data["operation_id"].isInt64())
    {
        const auto poll=toolName=="export_audio" || toolName=="export_stems"?"get_export_status":toolName.startsWith("song_") || toolName.startsWith("plugin_") || toolName.startsWith("soundfont_") || toolName.startsWith("host_") || toolName.startsWith("cluster_")?"cluster_get_operation":"get_operation";
        return {data["operation_id"].toString(),poll};
    }
    if(data["job_id"].isString() && toolName.startsWith("submit_cluster_"))return {data["job_id"].toString(),"get_cluster_job"};
    return {};
}
bool terminalFailureH2(const Json& reply)
{
    const auto data=reply["data"],result=data["result"];
    const auto state=(data["status"].isString()?data["status"]:data["state"]).toString().toLowerCase();
    return !bool(reply["ok"]) || state=="failed" || state=="cancelled" || (result.hasProperty("ok") && !bool(result["ok"]));
}
}
Json Bridge::dispatchGatewayOwner(const juce::String& peer,const Json& packet)
{
    if(clusterHostSettings_.role!=cluster::HostRole::worker || gatewayPeerFingerprint(peer,true).isEmpty())return failure("worker_permission_denied","An authenticated pinned master is required");
    const auto row=packet["operations"][0];auto name=row["tool"].toString();const auto* definition=tool(name);
    if(!definition || gatewayName(name) || dspWriteTool(name))return failure("gateway_tool_rejected","Unknown or recursive gateway tool");
    const auto source=row["arguments"];if(!source.isObject())return failure("invalid_arguments","Owner arguments must be an object");
    for(const auto* field:{"request_id","expected_revision","bridge_epoch","host_revision","host_generation","song_id","song_generation"})if(source.hasProperty(field))return failure("reserved_gateway_guard","Omit inner guards; only the authenticated gateway supplies owner guards");
    for(const auto* field:{"host_id","worker_id"})if(source.hasProperty(field) && source[field].toString()!=nodeId_)return failure("gateway_wrong_owner","A gateway cannot execute a third-host hop");
    if(name.startsWith("submit_cluster_") && source["execution"].toString()!="local")return failure("gateway_wrong_owner","Distributed jobs must be initiated by the central coordinator");
    // A bound worker uses the existing coordinated project lifecycle, including
    // the original rejection of worker-local central file paths.
    const bool bound=commands_.clusterProject()->identity.type==model::ProjectType::cluster || clusterMasterSync().status()["channels"].size()>0;
    if(bound)
    {
        const std::map<juce::String,juce::String> aliases{{"new_project","song_new"},{"open_project","song_open"},{"save_project","song_save"},{"save_project_as","song_save_as"}};
        if(const auto at=aliases.find(name);at!=aliases.end()){name=at->second;definition=tool(name);}
    }
    Request r;r.name=name;r.arguments=source.clone();r.requestId=packet["request"].toString();r.clientId=scopeH2(peer,packet["gatewayClient"].toString());r.epoch=epoch_;r.revision=numberH2(packet["revision"]);
    if(r.clientId.isEmpty() || *r.revision!=commands_.snapshot().revision || numberH2(packet["projectGeneration"])!=commands_.projectGeneration() || packet["song"].toString()!=juce::String(commands_.clusterProject()->identity.songId) || packet["songGeneration"].toString()!=juce::String(commands_.clusterProject()->identity.songGeneration))return failure("stale_host_revision","Owner changed before dispatch");
    const auto properties=definition->schema["properties"];
    const auto set=[&](const char* field,Json value){if(properties.hasProperty(field))r.arguments.getDynamicObject()->setProperty(field,value);};
    set("request_id",r.requestId);set("expected_revision",id(*r.revision));set("bridge_epoch",epoch_);set("host_id",nodeId_);set("host_revision",id(*r.revision));set("host_generation",id(commands_.projectGeneration()));set("song_id",juce::String(commands_.clusterProject()->identity.songId));
    const auto invalid=validate(*definition,r.arguments);if(invalid.isNotEmpty())return failure("invalid_arguments",invalid);
    r.instrumentEditing=gatewayPeerAllowed(peer,McpPermissions::instruments|McpPermissions::instrumentEditing);
    const auto accessFlags=effectiveToolAccess(*definition,r.arguments,r.instrumentEditing);
    const unsigned required=accessFlags?(McpPermissions::requiredGroups(r)|((accessFlags&external)?McpPermissions::files:0)|((accessFlags&destructive)?64:0)|((soundFontAssignment(name)&&r.instrumentEditing)?McpPermissions::instrumentEditing:0)):0;
    if(!gatewayPeerAllowed(peer,required))return failure("worker_permission_denied","The worker has not granted these action groups to this master");
    if((accessFlags&(destructive|external)) && !bool(packet["criticalApproved"]))return failure("critical_approval_required","Critical operations require an independently approved central request");
    if((accessFlags&external) && !policy_.allowExternal)return failure("worker_file_permission_denied","Actual worker file access is disabled");
    if((accessFlags&destructive) && !policy_.allowDestructive)return failure("worker_permission_denied","Destructive worker actions require explicit local enablement");
    try
    {
        model::DirectoryAccess::Scope access(policy_.allowExternal?directoryAccess_:nullptr);
        auto reply=dispatch(r);
        if(encode(reply).getNumBytesAsUTF8()>maxMessageBytes-2048)return failure("response_limit","Owner dispatched the command; use bounded pages and retain the request ID");
        return reply;
    }
    catch(const std::bad_alloc&){return failure("allocation_failure","Owner allocation failed safely");}
    catch(...){return failure("owner_error","Owner command failed safely");}
}
Json Bridge::dispatchHotfix2(const Request& r)
{
    const auto& n=r.name;const auto& a=r.arguments;
    if(n=="cluster_get_gateway_status")
    {
        auto peers=array();const auto nodes=clusterStatus()["nodes"];const auto remote=clusterMasterSync().remoteStatus();
        if(nodes.isArray())for(const auto& node:*nodes.getArray())
        {
            const auto peer=node["nodeId"].toString();const bool selected=remote["peer"].toString()==peer && bool(remote["ready"]);
            const auto pin=gatewayPeerFingerprint(peer,false);const auto localGroups=pin.isEmpty()?0u:persistentMcp_->peerGroups(peer,pin);
            const auto workerGroups=selected?unsigned(int(remote["ownerContext"]["worker_groups"])):0u;
            const auto session=mcpPermissions_->current(r,policy_.writeMode);const auto shared=localGroups&workerGroups&unsigned(int(session["groups"]));
            peers.append(object({{"host_id",peer},{"name",node["name"]},{"connected",node["online"]},{"authenticated",gatewayPeerFingerprint(peer,true).isNotEmpty()},{"worker_groups",selected?remote["ownerContext"]["worker_groups"]:Json()},{"gateway_version",selected?remote["ownerContext"]["gateway_version"]:Json()},{"authorization_known",selected},{"local_permission_saved",localGroups!=0},{"local_groups",int(localGroups)},{"tls_fingerprint",pin},{"write_authorized",bool(session["write_authorized"]) && shared!=0 && gatewayPeerAllowed(peer,shared)},{"instrument_editing_authorized",r.instrumentEditing && (workerGroups&136u)==136u && gatewayPeerAllowed(peer,136u)},{"control_transport","authenticated-cluster-tls"}}));
        }
        const auto saved=savedMcpStatus();return okH2(object({{"local_node",nodeId_},{"role",cluster::hostRoleName(clusterHostSettings_.role)},{"central_entry",true},{"automatic",saved["automatic"]},{"saved_clients",saved["clients"].size()},{"saved_peers",saved["peers"].size()},{"hosts",peers},{"worker_local_mcp_client_required",false}}));
    }
    if(n=="cluster_get_operation")
    {
        const auto at=hostOperations_.find(a["operation_id"].toString());if(at==hostOperations_.end() || at->second.kind!="gateway")return {};
        auto& op=at->second;if(op.client!=r.clientId || op.epoch!=epoch_)return failure("not_found","Gateway operation belongs to another verified client or epoch");
        if(op.generation!=commands_.projectGeneration())return failure("stale_generation","Controller project changed; do not replay the mutation");
        if(op.ownerResult.isVoid())
        {
            const auto current=clusterMasterSync().remoteStatus();
            const bool lost=current["peer"].toString()!=op.peer || current["view"].toString()!=op.view || current["state"].toString()=="offline" || current["state"].toString()=="error";
            return okH2(object({{"operation_id",a["operation_id"]},{"status",lost?"outcome_unknown":"pending"},{"owner_confirmed",false},{"safe_to_replay",false}}));
        }
        if(op.gatewayRead && !op.gatewayObserved)
        {
            op.gatewayObserved=true;const auto data=op.ownerResult["data"];const auto state=(data["status"].isString()?data["status"]:data["state"]).toString().toLowerCase();
            if(state=="completed" || state=="failed" || state=="cancelled")
                for(auto& [key,parent]:hostOperations_)if(parent.kind=="gateway" && !parent.gatewayRead && parent.client==op.client && parent.epoch==op.epoch && parent.peer==op.peer)
                {
                    const auto nested=nestedH2(parent.gatewayTool,parent.ownerResult);const auto query=op.gatewayArguments.hasProperty("operation_id")?op.gatewayArguments["operation_id"].toString():op.gatewayArguments["job_id"].toString();
                    if(nested.first.isNotEmpty() && nested.first==query && nested.second==op.gatewayTool)parent.nestedResult=op.ownerResult.clone();
                }
        }
        const auto nested=op.gatewayRead?std::pair<juce::String,juce::String>{}:nestedH2(op.gatewayTool,op.ownerResult);
        if(nested.first.isNotEmpty() && op.nestedResult.isVoid())
        {
            const auto args=nested.second=="get_cluster_job"?object({{"job_id",nested.first}}):object({{"operation_id",nested.first}});
            return okH2(object({{"operation_id",a["operation_id"]},{"status","pending"},{"owner_confirmed",true},{"owner_dispatch_confirmed",true},{"owner_job_completed",false},{"owner_reply",op.ownerResult},{"poll",object({{"gateway","host_gateway_read"},{"host_id",op.peer},{"tool_name",nested.second},{"arguments",args}})}}));
        }
        const auto reply=op.nestedResult.isVoid()?op.ownerResult:op.nestedResult;
        return okH2(object({{"operation_id",a["operation_id"]},{"status",terminalFailureH2(reply)?"failed":"completed"},{"owner_confirmed",true},{"result",reply}}));
    }
    if(n!="host_gateway_read" && n!="host_gateway_call")return {};
    const bool read=n=="host_gateway_read";const auto name=a["tool_name"].toString();const auto* child=tool(name);
    if(!child || gatewayName(name) || dspWriteTool(name) || (read?child->access!=0:child->access==0))return failure("gateway_tool_rejected","Select an existing tool with matching read/write access, without recursive routing");
    const auto host=a["host_id"].toString();const auto state=clusterMasterSync().remoteStatus();const auto project=host==nodeId_?commands_.clusterProject():clusterMasterSync().remoteProject();
    if(!project || host!=nodeId_ && (state["peer"].toString()!=host || !bool(state["ready"]) || int(state["ownerContext"]["gateway_version"])!=2))return failure("target_not_ready","Select the exact authenticated Hotfix 2 owner and wait for its context; no local fallback");
    const auto revision=host==nodeId_?commands_.snapshot().revision:numberH2(state["revision"]);const auto generation=host==nodeId_?commands_.projectGeneration():numberH2(state["ownerContext"]["project_generation"]);
    if(numberH2(a["host_revision"])!=revision || numberH2(a["host_generation"])!=generation || a["song_id"].toString()!=juce::String(project->identity.songId) || a["song_generation"].toString()!=juce::String(project->identity.songGeneration))return failure("stale_host_revision","Read the current actual owner context and song generation again");
    if(host==nodeId_)return failure("local_tool_required","Use the existing local tool directly; a worker gateway never substitutes the local project");
    if(!read && soundFontAssignment(name) && r.instrumentEditing && !gatewayPeerAllowed(host,McpPermissions::instruments|McpPermissions::instrumentEditing))return failure("permission_denied","Instrument editing is not saved for this exact target host");
    if(!a["arguments"].isObject() || encode(a["arguments"]).getNumBytesAsUTF8()>60000)return failure("invalid_arguments","Bounded owner arguments required");
    if(hostOperations_.size()>=256)
    {
        const auto disposable=std::find_if(hostOperations_.begin(),hostOperations_.end(),[](const auto& row){const auto& op=row.second;return op.kind=="gateway" && op.gatewayRead && op.gatewayObserved && !op.ownerResult.isVoid();});
        if(disposable!=hostOperations_.end())hostOperations_.erase(disposable);
        else return failure("operation_limit","Gateway operation retention full; finish pending work before resetting the permission epoch");
    }
    const auto request=clusterMasterSync().submitRemoteGateway(name,a["arguments"],r.clientId,revision,generation,a["song_id"].toString(),bool(effectiveToolAccess(*child,a["arguments"])&(destructive|external)));
    if(request.isEmpty())return failure("target_not_ready","Actual owner view changed before dispatch");
    const auto key=juce::Uuid().toString();HostOperation op;op.kind="gateway";op.client=r.clientId;op.epoch=epoch_;op.peer=host;op.view=state["view"].toString();op.request=request;op.generation=commands_.projectGeneration();op.gatewayRead=read;op.gatewayTool=name;op.gatewayArguments=a["arguments"].clone();hostOperations_.emplace(key,std::move(op));
    return okH2(object({{"operation_id",key},{"status","pending"},{"owner_confirmed",false},{"actual_execution_host",host}}));
}
}
