#include <opendaw/bridge/Bridge.h>
#include "C310OwnerEdits.h"
#include "McpPermissions.h"
#include <opendaw/bridge/HostResources.h>
#include <opendaw/control/PluginProgress.h>
#include <algorithm>
namespace opendaw::bridge
{
namespace
{
Json ok310(Json data){return object({{"ok",true},{"data",data}});}
Json editorInputRejected(control::Error error,bool active,std::uint64_t sequence=0)
{
    auto response=failure("window_input_rejected",juce::String::fromUTF8(control::errorMessage(error)));
    auto* out=response.getDynamicObject();
    out->setProperty("status","rejected");
    out->setProperty("reason",control::editorInputReason(error));
    out->setProperty("window_active",active);
    out->setProperty("input_authorized",error!=control::Error::editorWindowNotAuthorized);
    if(sequence) out->setProperty("input_sequence",id(sequence));
    return response;
}
std::uint64_t number310(const Json& a,const char* field){std::uint64_t n{};unsignedId(a[field],n);return n;}
bool local310(const juce::String& name){return ownerRuntimeTool(name) || name.startsWith("track_") || name.startsWith("midi_") || name=="set_time_signature" || name=="audio_set_clip" || name=="automation_set_lane" || name=="automation_put_points" || name=="automation_delete_range" || name=="automation_update_points" || name=="automation_remove_points" || name=="clip_duplicate" || name=="clip_resize" || name=="marker_put" || name=="marker_delete" || name=="effect_reorder";}
const char* group310(unsigned mask){return mask==McpPermissions::midi?"midi":mask==McpPermissions::mixer?"mixer":mask==McpPermissions::instruments?"instruments":mask==McpPermissions::cluster?"cluster":mask==McpPermissions::files?"files":"tracks";}
Json published310(const Tool& tool)
{return object({{"name",tool.name},{"description",tool.description},{"inputSchema",tool.schema},{"group",group310(McpPermissions::group(tool.name))},{"read_only",tool.access==read},{"destructive",bool(tool.access&destructive)},{"external",bool(tool.access&external)},{"owner_batch_supported",ownerBatchTool(tool.name)}});}
}
Json Bridge::dispatchC310(const Request& r)
{
    const auto& n=r.name;const auto& a=r.arguments;
    if(n=="cluster_assign_host")
    {
        const auto key=number310(a,"track_id");const auto t=commands_.clusterMasterTrack(key);const auto worker=a["worker_id"].toString();
        if(!t || t->kind!=model::TrackKind::clusterHost || !t->clusterMaster.id.empty())return failure("binding_protected","Select an unbound local cluster-host track; live bindings cannot be reassigned implicitly");
        bool available=false;const auto nodes=clusterStatus()["nodes"];if(nodes.isArray())for(const auto& peer:*nodes.getArray())if(peer["nodeId"].toString()==worker && bool(peer["online"]) && bool(peer["trusted"]))available=true;
        if(!available || worker==nodeId_)return failure("host_unavailable","An explicit paired online worker is required");
        model::ClusterAssignment assignment;assignment.mode=model::ClusterExecution::worker;assignment.nodeId=worker.toStdString();const auto applied=commands_.execute(control::ConfigureClusterTrack{key,assignment,{}},r.revision);
        if(!applied.ok())return failure("assignment_rejected",juce::String::fromUTF8(control::errorMessage(applied.error)));
        const auto issue=clusterMasterSync().offer(key);
        return ok310(object({{"status",issue.isEmpty()?"binding_pending":"assignment_saved"},{"track_id",id(key)},{"worker_id",worker},{"binding_confirmed",false},{"offer_error",issue}}));
    }
    if(n=="cluster_set_playback")
    {
        const auto mode=a["mode"].toString();const auto issue=clusterMasterSync().setPlayback(number310(a,"track_id"),mode=="live"?model::ClusterPlaybackMode::live:mode=="render"?model::ClusterPlaybackMode::render:model::ClusterPlaybackMode::disabled);
        return issue.isEmpty()?ok310(object({{"status",mode=="render"?"render_requested":"mode_set"},{"render_completed",false}})):failure("playback_rejected",issue);
    }
    if(n=="plugin_remote_window_frame_info" || n=="plugin_remote_window_input" || n==getEditorFrameTool)
    {
        const auto found=hostOperations_.find(a["operation_id"].toString());
        if(found==hostOperations_.end() || found->second.client!=r.clientId || found->second.epoch!=epoch_ || !found->second.window)
            return failure("not_found","A plugin-window operation for this client and current permission epoch is required");
        auto& op=found->second;
        auto& window=*op.window;
        if(editorSession(r)!=window.session) return failure("permission_denied","The original authorized MCP session is required");
        if(!editorTargetCurrent(op)) closeEditorOperation(op);
        if(window.closed) return failure("window_closed","Plugin-window authorization has ended");
        const auto now=double(control::pluginProgressClock());
        const bool local=op.kind=="local_editor";
        auto& resources=clusterMasterSync().hostResources();
        if(!local && op.editor.isEmpty()) return failure("not_ready","Poll plugin_get_remote_window_status to establish the approved window");
        const auto request=op.request.toStdString();
        const auto native=local?commands_.remoteEditorStatus(request):control::EditorStatus{};
        const auto remote=local?Json{}:resources.editorStatus(op.editor);
        const auto state=local?juce::String(native.state):remote["state"].toString();
        const auto error=local?juce::String(native.error):remote["error"].toString();
        auto frame=state!="active"?nullptr:local?commands_.remoteEditorFrame(request):resources.editorFrame(op.editor);
        constexpr double maxFrameAgeMs=1500;
        if(frame && (frame->receivedMs<=0 || now-frame->receivedMs>maxFrameAgeMs)) frame.reset();
        const auto delivered=std::max(local?native.inputSequence:number310(remote,"inputSequence"),frame?frame->inputSequence:0);
        const auto rejected=local?(window.rejection!=control::Error::none?op.serial:0):number310(remote,"rejectedInputSequence");
        const bool inFlight=op.serial && delivered!=op.serial && rejected!=op.serial;
        const bool expired=inFlight && now-window.submittedMs>3000;
        const auto inputStatus=op.serial==0?"idle":rejected==op.serial?"rejected":delivered==op.serial?"delivered":expired?"unconfirmed":"pending";
        auto metadata=object({{"state",state},{"error",error},{"frame_id",id(frame?frame->sequence:0)},
            {"input_sequence",id(frame?frame->inputSequence:0)},{"width",frame?frame->logicalWidth:0},{"height",frame?frame->logicalHeight:0},
            {"image_width",frame?frame->width:0},{"image_height",frame?frame->height:0},
            {"input_status",inputStatus},{"submitted_input_sequence",id(op.serial)},{"delivered_input_sequence",id(delivered)}});
        if(rejected && rejected==op.serial)
        {
            const auto code=local?juce::String(control::editorInputReason(window.rejection)):remote["inputReason"].toString();
            auto* fields=metadata.getDynamicObject();
            fields->setProperty("input_reason",code.isEmpty()?"native_input_rejected":code);
            fields->setProperty("input_error",local?Json(juce::String::fromUTF8(control::errorMessage(window.rejection))):remote["inputError"]);
        }
        if(n=="plugin_remote_window_frame_info") return ok310(metadata);
        if(state!="active") return failure(state=="pending"?"approval_required":"window_unavailable","The approved plugin surface is not active");
        if(!frame) return failure("frame_unavailable","The editor has no fresh frame");
        if(n==getEditorFrameTool)
        {
            if(frame->sequence<=number310(a,"after_frame_id")) return failure("frame_unchanged","No newer frame is available yet");
            if(frame->jpeg.size()>maxEditorJpegBytes || !control::editorJpegSize(frame->jpeg,frame->width,frame->height))
                return failure("invalid_frame","JPEG exceeds the frame budget or has invalid dimensions");
            window.issuedFrame=frame;
            metadata.getDynamicObject()->setProperty("status","active");
            metadata.getDynamicObject()->setProperty("content_type","image/jpeg");
            auto response=ok310(metadata);
            response.getDynamicObject()->setProperty("_editor_jpeg",juce::Base64::toBase64(frame->jpeg.data(),frame->jpeg.size()));
            return response;
        }
        if(expired)
        {
            closeEditorOperation(op);
            return failure("input_unconfirmed","The worker did not confirm delivery. Reopen the editor before sending more input");
        }
        if(inFlight || (op.serial && now-window.submittedMs<25))
            return failure("input_pending","Poll frame_info for the previous input outcome before sending another event");
        const auto frameId=number310(a,"frame_id");
        if(frame->sequence!=frameId)
        {
            const auto& issued=window.issuedFrame;
            if(!issued || issued->sequence!=frameId || now-issued->receivedMs>maxFrameAgeMs
                || issued->logicalWidth!=frame->logicalWidth || issued->logicalHeight!=frame->logicalHeight)
                return failure("stale_frame","Read a fresh approved plugin frame before sending input");
            frame=issued;
        }
        control::EditorInput input;
        input.frame=frame->sequence;input.width=frame->logicalWidth;input.height=frame->logicalHeight;
        input.sequence=std::max(op.serial,delivered)+1;
        const auto action=a["action"].toString();
        input.kind=action=="move"?control::EditorInputKind::move:action=="down"?control::EditorInputKind::down:action=="up"?control::EditorInputKind::up:action=="wheel"?control::EditorInputKind::wheel:action=="key_down"?control::EditorInputKind::keyDown:action=="key_up"?control::EditorInputKind::keyUp:control::EditorInputKind::release;
        if((action=="move" || action=="down" || action=="up" || action=="wheel") && (!a.hasProperty("x") || !a.hasProperty("y")))
            return failure("invalid_arguments","Pointer actions require logical surface x and y");
        input.x=double(a["x"]);input.y=double(a["y"]);input.button=int(a["button"]);input.key=int(a["key"]);
        input.modifiers=int(a["modifiers"]);input.wheelX=double(a["wheel_x"]);input.wheelY=double(a["wheel_y"]);
        input.text=a["text"].toString().toStdString();
        if(input.x>=input.width || input.y>=input.height || input.text.size()>128
            || ((action=="down" || action=="up") && input.button==0)
            || ((action=="key_down" || action=="key_up") && (input.key<1 || input.key>255)))
            return failure("invalid_arguments","Coordinates, button, key or text exceed the approved editor input range");
        if(local)
        {
            // Native dispatch may run a nested message loop. Don't keep an operation
            // reference across it, and don't publish the result into a replaced grant.
            const auto operation=a["operation_id"].toString();
            const auto session=window.session;
            op.serial=input.sequence;
            window.submittedMs=now;
            window.rejection=control::Error::none;
            const auto result=commands_.remoteEditorInput(request,native.token,input);
            const auto current=hostOperations_.find(operation);
            if(current==hostOperations_.end() || current->second.window->closed || !editorTargetCurrent(current->second) || editorSession(r)!=session)
                return failure("window_closed","Editor authorization ended during native input");
            if(!result.ok())
            {
                current->second.window->rejection=result.error;
                return editorInputRejected(result.error,result.error!=control::Error::editorWindowClosed,input.sequence);
            }
        }
        else
        {
            const auto result=resources.submitEditorInput(op.editor,input);
            if(!result.ok()) return editorInputRejected(result.error,result.error==control::Error::editorInputQueueFull);
            op.serial=input.sequence;
            window.submittedMs=now;
        }
        return ok310(object({{"status","queued"},{"input_sequence",id(input.sequence)},{"acknowledged",false}}));
    }
    if(n=="mcp_describe_tool"){const auto* found=tool(a["name"].toString());return found?ok310(published310(*found)):failure("not_found","No such published tool");}
    if(n=="mcp_search_tools")
    {
        const auto query=a["query"].toString(),group=a["group"].toString();const auto offset=std::size_t(int(a["offset"])),limit=a.hasProperty("limit")?std::size_t(int(a["limit"])):16;auto rows=array();std::size_t total{};
        for(const auto& t:tools())if((group.isEmpty() || group==group310(McpPermissions::group(t.name))) && (query.isEmpty() || t.name.containsIgnoreCase(query) || t.description.containsIgnoreCase(query)))
        {if(total>=offset && rows.size()<int(limit)){auto row=published310(t);row.getDynamicObject()->removeProperty("inputSchema");rows.append(row);}++total;}
        return ok310(object({{"items",rows},{"count",int(total)},{"published_tool_count",int(tools().size())},{"next_offset",offset+std::size_t(rows.size())<total?Json(int(offset+rows.size())):Json()}}));
    }
    if(n=="cluster_get_operation")
    {
        const auto it=hostOperations_.find(a["operation_id"].toString());if(it==hostOperations_.end() || it->second.kind!="c310")return {};
        const auto& op=it->second;if(op.client!=r.clientId || op.epoch!=epoch_)return failure("not_found","Operation belongs to another client or permission epoch");
        if(op.ownerResult.isObject())return ok310(object({{"operation_id",a["operation_id"]},{"status",bool(op.ownerResult["ok"])?"completed":"failed"},{"owner_confirmed",true},{"result",op.ownerResult}}));
        const auto state=clusterMasterSync().remoteStatus();
        if(op.generation!=commands_.projectGeneration() || state["peer"].toString()!=op.peer || state["view"].toString()!=op.view)return failure("stale_generation","Project, host selection or remote session changed; do not replay this mutation");
        const auto result=state["commandResult"];
        if(result["request"].toString()==op.request && bool(state["ready"]))
        {const auto reply=result["reply"];return ok310(object({{"operation_id",a["operation_id"]},{"status",bool(reply["ok"])?"completed":"failed"},{"owner_confirmed",true},{"result",reply}}));}
        if(state["state"].toString()=="offline" || state["error"].toString().isNotEmpty())return ok310(object({{"operation_id",a["operation_id"]},{"status","failed"},{"owner_confirmed",false},{"error",state["error"].toString().isNotEmpty()?state["error"]:Json("host_offline")}}));
        return ok310(object({{"operation_id",a["operation_id"]},{"status","pending"},{"owner_confirmed",false}}));
    }
    if(local310(n))
    {
        if(n=="midi_list_events")return readOwnerEvents(commands_,a);
        auto args=a.clone();for(const auto* field:{"request_id","expected_revision","bridge_epoch"})args.getDynamicObject()->removeProperty(field);
        auto ops=array();ops.append(object({{"tool",n},{"arguments",args}}));return executeOwnerBatch(commands_,nodeId_,ops,commands_.snapshot().revision,bool(tool(n)->access&destructive));
    }
    const bool mirrored=n.startsWith("host_") && local310(n.substring(5));
    if(!mirrored && n!="host_get_context" && n!="host_edit_batch" && n!="host_delete_batch" && n!="host_undo" && n!="host_redo")return {};
    const auto host=a["host_id"].toString();const bool local=host==nodeId_;
    std::shared_ptr<const model::ProjectState> project;Json state,context;std::uint64_t revision{},generation{};
    if(local)
    {project=commands_.clusterProject();revision=commands_.snapshot().revision;generation=commands_.projectGeneration();context=object({{"owner_commands",1},{"can_undo",commands_.snapshot().canUndo},{"can_redo",commands_.snapshot().canRedo},{"middle_c_octave",commands_.middleCOctave()}});}
    else
    {
        state=clusterMasterSync().remoteStatus();project=clusterMasterSync().remoteProject();
        if(!project || state["peer"].toString()!=host || !bool(state["ready"]))return failure("target_not_ready","Select this exact authenticated host with cluster_select_host, then wait for its owner view; no local fallback");
        context=state["ownerContext"];revision=number310(state,"revision");generation=number310(context,"project_generation");
        if(int(context["owner_commands"])!=1)return failure("owner_commands_unsupported","This worker does not advertise C3.10 owner commands; install matching builds");
    }
    if(n=="host_get_context")
    {
        auto bindings=array();for(const auto& t:project->tracks)if(!t.clusterMaster.id.empty())bindings.append(object({{"track_id",id(t.id)},{"binding_id",juce::String(t.clusterMaster.id)},{"worker_bus",t.clusterMaster.worker},{"worker_node",juce::String(t.clusterMaster.workerNode)},{"master_node",juce::String(t.clusterMaster.masterNode)}}));
        return ok310(object({{"host_id",host},{"host_revision",id(revision)},{"host_generation",id(generation)},{"song_id",juce::String(project->identity.songId)},{"song_generation",juce::String(project->identity.songGeneration)},{"actual_execution_host",host},{"local",local},{"ready",true},{"bindings",bindings},{"can_undo",context["can_undo"]},{"can_redo",context["can_redo"]},{"middle_c_octave",context["middle_c_octave"]},{"ticks_per_quarter",double(model::ticksPerQuarter)},{"root_parent_id","0"},{"root_is_bound_cluster_bus",false},{"call_guards",object({{"host_id",host},{"host_revision",id(revision)},{"host_generation",id(generation)},{"song_id",juce::String(project->identity.songId)},{"expected_revision",id(commands_.snapshot().revision)},{"bridge_epoch",epoch_},{"request_id",juce::Uuid().toString()}})},{"gateway_guards",object({{"host_id",host},{"host_revision",id(revision)},{"host_generation",id(generation)},{"song_id",juce::String(project->identity.songId)},{"song_generation",juce::String(project->identity.songGeneration)},{"expected_revision",id(commands_.snapshot().revision)},{"bridge_epoch",epoch_},{"request_id",juce::Uuid().toString()}})}}));
    }
    if(number310(a,"host_revision")!=revision || number310(a,"host_generation")!=generation || a["song_id"].toString()!=juce::String(project->identity.songId))return failure("stale_host_revision","Owner revision, project generation or song changed; read host_get_context again");
    if(mirrored && n=="host_midi_list_events")
    {
        if(local)return readOwnerEvents(commands_,a);
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService view(*audio);view.enableRemoteView();if(!view.installRemoteView(project).ok())return failure("owner_view_unavailable","Cannot install owner view");return readOwnerEvents(view,a,revision);
    }
    auto operations=array();
    if(n=="host_edit_batch" || n=="host_delete_batch")operations=a["operations"].clone();
    else
    {
        auto args=a.clone();for(const auto* key:{"request_id","expected_revision","bridge_epoch","host_id","host_revision","host_generation","song_id"})args.getDynamicObject()->removeProperty(key);
        operations.append(object({{"tool",n.substring(5)},{"arguments",args}}));
    }
    const bool destructive=bool(tool(n)->access&opendaw::bridge::destructive);
    // Fail before sending a pure-edit batch containing a critical or unsupported action.
    for(const auto& row:*operations.getArray())
    {const auto command=row["tool"].toString();if(command!="undo" && command!="redo" && !(ownerRuntimeTool(command) && operations.size()==1 && n!="host_edit_batch" && n!="host_delete_batch") && !ownerBatchTool(command))return failure("unsupported_batch_tool","Not an owner model operation: "+command);if(!destructive && ownerDestructiveTool(command))return failure("destructive_batch_required","Use host_delete_batch and confirm the full scope in the DAW");}
    if(local)return executeOwnerBatch(commands_,nodeId_,operations,revision,destructive);
    if(hostOperations_.size()>=256)return failure("operation_limit","Owner-operation table full; reset Bridge permissions");
    const auto request=clusterMasterSync().submitRemoteCommands(operations,revision,generation,a["song_id"].toString(),destructive);if(request.isEmpty())return failure("target_not_ready","Owner changed before dispatch");
    const auto id=juce::Uuid().toString();HostOperation op;op.kind="c310";op.client=r.clientId;op.epoch=epoch_;op.peer=host;op.request=request;op.view=state["view"].toString();op.generation=commands_.projectGeneration();hostOperations_.emplace(id,std::move(op));
    return ok310(object({{"operation_id",id},{"status","pending"},{"owner_confirmed",false},{"actual_execution_host",host}}));
}
}
