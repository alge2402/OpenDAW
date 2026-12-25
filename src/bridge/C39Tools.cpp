#include <opendaw/bridge/Bridge.h>
#include <opendaw/bridge/HostResources.h>
#include "HostCatalogTarget.h"
#include "McpPermissions.h"
#include <algorithm>
namespace opendaw::bridge
{
struct Bridge::HostDraft
{
    engine::AudioEngine engine;control::CommandService commands{engine};bool submitted{};std::uint64_t job{};
    HostDraft(){commands.enableRemoteView();}
};
namespace
{
Json success39(Json data){return object({{"ok",true},{"data",data}});}
std::uint64_t number39(const Json& a,const char* field){std::uint64_t n{};unsignedId(a[field],n);return n;}
Json safeWindow(const Json& state)
{
    auto out=object({});for(const auto* key:{"state","error","name","width","height","captured","encoded","dropped","inputs","captureCostMs","encodeCostMs"})if(state.hasProperty(key))out.getDynamicObject()->setProperty(key,state[key]);
    if(state["state"].toString()=="pending")out.getDynamicObject()->setProperty("state","approval_required");return out;
}
}
Json Bridge::dispatchC39(const Request& r)
{
    const auto& a=r.arguments;const auto& n=r.name;
    auto& sync=clusterMasterSync();auto& resources=sync.hostResources();
    const auto host=a["host_id"].toString();const bool local=host==nodeId_;
    const auto rememberHost=[&](juce::String kind,juce::String request,juce::String peer)->Json
    {
        if(request.isEmpty())return failure("not_ready","Host catalog or target revision is not current; refresh before retrying with a new request ID");
        if(hostOperations_.size()>=256)return failure("operation_limit","C3.9 operation table full; reset Bridge permissions");
        const auto operation=juce::Uuid().toString();HostOperation entry;entry.client=r.clientId;entry.epoch=epoch_;entry.kind=kind;entry.request=request;entry.peer=peer;hostOperations_.emplace(operation,std::move(entry));
        return success39(object({{"operation_id",operation},{"status","pending"}}));
    };
    if(n=="cluster_get_operation" || n=="plugin_get_remote_window_status" || n=="plugin_close_remote_window")
    {
        const auto key=a["operation_id"].toString();const auto at=hostOperations_.find(key);
        if(at==hostOperations_.end() || at->second.client!=r.clientId || at->second.epoch!=epoch_)return failure("not_found","Operation is not owned by this client and permission epoch");
        auto& op=at->second;
        if(op.window)
        {
            if(editorSession(r)!=op.window->session) return failure("not_found","Editor operation belongs to another authorized MCP session");
            if(!editorTargetCurrent(op)) closeEditorOperation(op);
            if(op.window->closed)
                return success39(object({{"operation_id",key},{"status","closed"},{"plugin_retained",true}}));
            if(n=="plugin_close_remote_window")
            {
                closeEditorOperation(op,true);
                return success39(object({{"status","closed"},{"plugin_retained",true}}));
            }
            if(op.kind=="local_editor")
            {
                const auto status=commands_.remoteEditorStatus(op.request.toStdString());
                const auto window=safeWindow(object({{"state",juce::String(status.state)},{"name",juce::String(status.name)},{"error",juce::String(status.error)},{"width",status.width},{"height",status.height}}));
                return success39(object({{"operation_id",key},{"status",window["state"]},{"window",window}}));
            }
        }
        else if(n!="cluster_get_operation") return failure("invalid_operation","A plugin-window operation is required");
        if(op.kind=="import_done")return success39(object({{"operation_id",key},{"status","completed"}}));
        if(op.kind=="import" && op.draft && !op.draft->submitted)
        {
            const bool home=op.peer==nodeId_;const auto state=sync.remoteStatus();
            if(commands_.projectGeneration()!=op.generation || (home?commands_.snapshot().revision!=op.revision:state["peer"].toString()!=op.peer || state["view"].toString()!=op.view || number39(state,"revision")!=op.revision))return failure("stale_generation","Target changed during audio preparation; prepared media is not committed");
            model::DirectoryAccess::Scope access(directoryAccess_);op.draft->commands.pollImports();
            const auto progress=op.draft->commands.importStatus(op.draft->job);
            if(progress)
            {
                const auto& item=*progress;
                if(item.phase==control::ImportPhase::failed)return failure("audio_import_failed",juce::String(item.message));
                if(item.phase==control::ImportPhase::complete)
                {
                    if(home){auto project=std::make_shared<model::ProjectState>(*op.draft->commands.clusterProject());const auto committed=commands_.acceptRemoteProject(project,op.revision);if(!committed.ok())return failure("owner_rejected",juce::String::fromUTF8(control::errorMessage(committed.error)));op.kind="import_done";op.draft.reset();return success39(object({{"operation_id",key},{"status","completed"}}));}
                    if(!sync.submitRemoteProject(op.draft->commands.clusterProject(),op.revision))return failure("owner_rejected","Remote owner view changed before media proposal");op.draft->submitted=true;op.kind="replica";
                }
            }
            if(!op.draft->submitted)return success39(object({{"operation_id",key},{"status","pending"}}));
        }
        if(op.kind=="replica" && op.draft && op.draft->submitted)op.draft.reset();
        if(op.kind=="song")
        {
            const auto state=sync.status()["projectLifecycle"];
            if(op.request.isEmpty())
            {if(state["operation"].toString()!=op.view && state["operation"].toString().isNotEmpty())op.request=state["operation"].toString();else return success39(object({{"operation_id",key},{"status",state["error"].toString().isNotEmpty()?"failed":"pending"},{"lifecycle",state}}));}
            if(state["operation"].toString()!=op.request && !op.request.isEmpty())return failure("stale_operation","Another coordinated lifecycle operation replaced this request");
            const bool done=bool(state["synchronized"]) && (!op.song.contains("save") || bool(state["saveWritten"]));
            return success39(object({{"operation_id",key},{"status",done?"completed":bool(state["decisionRequired"])?"approval_required":state["error"].toString().isNotEmpty()?"failed":"pending"},{"lifecycle",state}}));
        }
        if(op.kind=="replica")
        {
            const auto state=sync.remoteStatus();
            if(state["peer"].toString()!=op.peer || state["view"].toString()!=op.view || commands_.projectGeneration()!=op.generation)return failure("stale_generation","Host selection, connection or project generation changed; no queued edit will be replayed");
            const bool done=number39(state,"ownSerial")>op.serial && !bool(state["busy"]);
            return success39(object({{"operation_id",key},{"status",done?"completed":state["error"].toString().isNotEmpty()?"failed":"pending"},{"host",op.peer},{"target",state}}));
        }
        if(op.kind=="editor" && op.editor.isNotEmpty())
        {
            const auto window=safeWindow(resources.editorStatus(op.editor));
            return success39(object({{"operation_id",key},{"status",window["state"]},{"window",window}}));
        }
        const auto result=resources.operation(op.request);
        if(result["state"].toString()=="failed")return success39(object({{"operation_id",key},{"status","failed"},{"error",result["error"]}}));
        if(op.kind=="editor" && result["state"].toString()=="assigned")
        {
            if(op.editor.isEmpty())
            {
                const auto editor=result["editor"].toString();
                if(editor.isEmpty())return success39(object({{"operation_id",key},{"status","local_window"},{"plugin_retained",true}}));
                if(!resources.watchEditor(op.peer,editor,result["editorSession"].toString()))return failure("window_unavailable","Cannot watch the exact owner window session");op.editor=editor;
            }
            return success39(object({{"operation_id",key},{"status",safeWindow(resources.editorStatus(op.editor))["state"]},{"window",safeWindow(resources.editorStatus(op.editor))}}));
        }
        return success39(object({{"operation_id",key},{"status",result["state"].toString()=="assigned"?"completed":"pending"},{"result",result}}));
    }
    if(n=="cluster_list_hosts" || n=="soundfont_list_hosts" || n=="plugin_list_hosts" || n=="cluster_get_host_status" || n=="cluster_get_connections")
    {
        auto rows=array();rows.append(object({{"nodeId",nodeId_},{"name",juce::SystemStats::getComputerName()},{"online",true},{"local",true}}));
        const auto nodes=clusterStatus()["nodes"];if(nodes.isArray())for(const auto& node:*nodes.getArray())
        {
            auto row=object({});for(const auto* field:{"nodeId","name","online","trusted","registered","state","authorizedRole","authenticatedNodeId","rttMs","masterSyncState"})row.getDynamicObject()->setProperty(field,node[field]);rows.append(row);
        }
        if(n=="cluster_get_host_status"){for(const auto& row:*rows.getArray())if(row["nodeId"].toString()==host)return success39(row);return failure("unknown_host","Exact local or paired node ID required");}
        return success39(object({{"hosts",rows},{"local_node",nodeId_}}));
    }
    if(n=="cluster_get_sync_status" || n=="cluster_list_bindings" || n=="cluster_get_audio_status" || n=="cluster_get_transfer_progress")
    {
        const auto status=sync.status();if(n=="cluster_list_bindings")return success39(status["channels"]);if(n=="cluster_get_transfer_progress")return success39(sync.assetProgress());
        auto safe=object({});for(const auto* field:{"projectLifecycle","remoteContext","channels","offers","submixes","transport","processing","latencyFrames","underruns","meterTelemetry","networkAudio","liveAudio"})safe.getDynamicObject()->setProperty(field,status[field]);return success39(safe);
    }
    if(n=="cluster_select_host")
    {
        if(local){sync.home();return success39(object({{"status","home"},{"host",nodeId_}}));}
        const auto error=sync.selectRemoteHost(host);return error.isEmpty()?success39(sync.remoteStatus()):failure("host_unavailable",error);
    }
    if(n=="cluster_request_binding")
    {
        if(a.hasProperty("offer_id") && !bindingOfferPreauthorized(a["offer_id"].toString()))return failure("independent_approval_required","A first binding authorization requires the worker's local Cluster settings; MCP may only accept an already authorized offer");
        const auto error=a.hasProperty("offer_id")?sync.accept(a["offer_id"].toString(),number39(a,"track_id"),a["offer_generation"].toString()):sync.offer(number39(a,"track_id"));
        return error.isEmpty()?success39(object({{"status","pending"}})):failure("binding_rejected",error);
    }
    if(n.startsWith("song_") || n=="close_project")
    {
        Request alias=r;const std::map<juce::String,juce::String> names{{"song_get_info","get_project_info"},{"song_list_tracks","list_tracks"},{"song_get_dirty_state","get_project_modified_state"},{"song_new","new_project"},{"song_open","open_project"},{"song_save","save_project"},{"song_save_as","save_project_as"},{"close_project","close_project"}};
        const auto found=names.find(n);if(found==names.end())return failure("unknown_tool","Unknown song tool");alias.name=found->second;
        const bool coordinated=coordinatedProject();
        if(!coordinated || tool(n)->access==read)return dispatch(alias);
        const auto path=n=="song_save"?commands_.snapshot().filePath:std::filesystem::u8path(a["path"].toString().toStdString());
        if(n!="song_new" && n!="close_project" && (path.empty() || !djPathAllowed(path)))return failure("path_denied","An approved coordinator-local project path is required");
        if(n.contains("save") && std::filesystem::exists(path) && !policy_.allowDestructive)return failure("overwrite_denied","Existing song requires GUI destructive/overwrite permission");
        const auto previous=sync.status()["projectLifecycle"]["operation"].toString();
        const auto error=n=="song_new"?sync.newSong():n=="close_project"?sync.closeClusterProject():n=="song_open"?sync.openClusterProject(path):sync.saveClusterProject(path,n=="song_save_as");
        if(error.isNotEmpty())return failure("cluster_song_rejected",error);
        auto reply=rememberHost("song",juce::Uuid().toString(),nodeId_);
        if(bool(reply["ok"]))
        {auto& op=hostOperations_.at(reply["data"]["operation_id"].toString());op.song=n;op.view=previous;const auto current=sync.status()["projectLifecycle"]["operation"].toString();op.request=current==previous?juce::String{}:current;}
        return reply;
    }
    // No host-targeted operation may fall back to the local project.
    if(!prepareHostCatalogTarget(resources,host,n=="cluster_list_tracks" && bool(a["refresh"])))return failure("host_unavailable","Exact online authenticated target host required");
    const auto scope=resources.catalog(host,"tracks");
    if((tool(n)->access!=read || n.startsWith("host_")) && (number39(a,"host_revision")!=number39(scope,"revision") || number39(a,"host_generation")!=number39(scope,"projectGeneration") || a["song_id"].toString()!=scope["song"].toString()))return failure("stale_host_revision","Target revision, project generation or song changed; read cluster_list_tracks again");
    if(n=="host_import_audio")
    {
        std::size_t active{};for(const auto& [key,operation]:hostOperations_)if(operation.draft)++active;if(active>=4 || hostOperations_.size()>=256)return failure("busy","Bounded audio preparation limit reached");
        const auto path=std::filesystem::u8path(a["path"].toString().toStdString());
        const auto sourceAccess=sampleLibraryAccess();
        const auto clientAccess=mcpPermissions_->clientContentScope(r);
        if(!policy_.allowExternal || !sourceAccess || !sourceAccess->allows(path) || (clientAccess && !clientAccess->allows(path)))
            return failure("path_denied","Audio source must be inside a GUI-approved coordinator directory");
        const auto state=sync.remoteStatus();const auto project=local?commands_.clusterProject():sync.remoteProject();
        if(!project || !local && (state["peer"].toString()!=host || !bool(state["ready"]) || bool(state["busy"])))return failure("target_not_ready","Select the exact ready host before importing audio");
        auto draft=std::make_shared<HostDraft>();if(!draft->commands.installRemoteView(project).ok())return failure("replica_unavailable","Cannot prepare audio model");
        model::DirectoryAccess::Scope access(sourceAccess);const auto imported=draft->commands.execute(control::ImportWav{number39(a,"track_id"),path,draft->commands.musicalPosition(model::Tick(double(a["start_tick"])))});
        if(!imported.ok())return failure("audio_import_rejected",juce::String::fromUTF8(control::errorMessage(imported.error)));draft->job=imported.id;
        auto reply=rememberHost("import",juce::Uuid().toString(),host);if(bool(reply["ok"]))
        {auto& op=hostOperations_.at(reply["data"]["operation_id"].toString());op.draft=draft;op.revision=number39(a,"host_revision");op.generation=commands_.projectGeneration();op.view=state["view"].toString();op.serial=number39(state,"ownSerial");}return reply;
    }
    if(n.startsWith("host_"))
    {
        Request alias=r;alias.name=n.substring(5);alias.arguments=a.clone();for(const auto* field:{"host_id","host_revision","host_generation","song_id"})alias.arguments.getDynamicObject()->removeProperty(field);
        if(local)return dispatch(alias);
        const auto status=sync.remoteStatus();const auto project=sync.remoteProject();
        if(!project || status["peer"].toString()!=host || !bool(status["ready"]) || bool(status["busy"]) || number39(status,"revision")!=number39(a,"host_revision") || juce::String(project->identity.songId)!=a["song_id"].toString())return failure("target_not_ready","Select this host and await the current GUI replica; never reroutes to another host");
        // AudioEngine contains bounded realtime buffers. Keep replica engines
        // on the heap: this dispatcher can nest through ordinary Bridge tools
        // on Windows' small message-thread stack, including the local route.
        auto model=std::make_unique<HostDraft>();auto& replica=model->commands;const auto installed=replica.installRemoteView(project);
        if(!installed.ok())return failure("replica_unavailable",juce::String::fromUTF8(control::errorMessage(installed.error)));
        if(status["ownerContext"]["middle_c_octave"].isInt())(void)replica.setMiddleCOctave(int(status["ownerContext"]["middle_c_octave"]));
        Bridge adapter(replica);adapter.policy_=policy_;adapter.directoryAccess_=std::make_shared<model::DirectoryAccess>(policy_.directories);alias.revision=replica.snapshot().revision;
        if(alias.arguments.hasProperty("revision")){if(number39(alias.arguments,"revision")!=number39(a,"host_revision"))return failure("stale_host_revision","Page revision does not match target");alias.arguments.getDynamicObject()->setProperty("revision",id(replica.snapshot().revision));}
        auto reply=adapter.dispatch(alias);if(!bool(reply["ok"]) || tool(n)->access==read){if(bool(reply["ok"]) && reply["data"].isObject() && reply["data"].hasProperty("revision"))reply["data"].getDynamicObject()->setProperty("revision",a["host_revision"]);return reply;}
        if(!sync.submitRemoteProject(replica.clusterProject(),number39(status,"revision")))return failure("stale_host_revision","Owner rejected the revision-checked proposal");
        auto result=rememberHost("replica",juce::Uuid().toString(),host);if(bool(result["ok"]))
        {auto& op=hostOperations_.at(result["data"]["operation_id"].toString());op.view=status["view"].toString();op.serial=number39(status,"ownSerial");op.generation=commands_.projectGeneration();result["data"].getDynamicObject()->setProperty("proposal_result",reply["data"]);}
        return result;
    }
    const bool plugin=n.startsWith("plugin_");
    if(n=="cluster_list_tracks" || tool(n)->access==read)
    {
        juce::String type=n=="cluster_list_tracks" || n=="soundfont_get_track_assignment"?"tracks":plugin?n=="plugin_list_available"?"plugins":n=="plugin_list_presets"?"plugin-presets":n=="plugin_list_automation"?"automation:"+a["slot_id"].toString()+":"+a["search"].toString():n=="plugin_get_parameters"?"parameters:"+a["slot_id"].toString():"slots":"soundfonts";
        auto catalog=resources.catalog(host,type);const bool available=catalog["generation"].isString();
        const auto error=!available || bool(a["refresh"])?resources.refresh(host,type):juce::String{};if(error.isNotEmpty())return failure("catalog_unavailable",error);
        if(!available && !local)return success39(object({{"status","pending"},{"host",host},{"catalog",type}}));
        auto rows=array();const auto all=catalog["rows"];const auto search=a["search"].toString();const int offset=int(a["offset"]),limit=a.hasProperty("limit")?int(a["limit"]):64;int count{};
        if(all.isArray())for(const auto& row:*all.getArray())
        {
            if(search.isNotEmpty() && !encode(row).containsIgnoreCase(search))continue;
            if(a.hasProperty("sha256") && row["sha256"].toString()!=a["sha256"].toString())continue;
            if(a.hasProperty("track_id") && row["id"].toString()!=a["track_id"].toString())continue;
            if(a.hasProperty("slot_id") && type=="slots" && row["id"].toString()!=a["slot_id"].toString())continue;
            if(a.hasProperty("bank") && int(row["bank"])!=int(a["bank"]))continue;if(a.hasProperty("program") && int(row["program"])!=int(a["program"]))continue;
            if(count++>=offset && rows.size()<limit)rows.append(row);
        }
        catalog=catalog.clone();catalog.getDynamicObject()->setProperty("rows",rows);catalog.getDynamicObject()->setProperty("total",count);catalog.getDynamicObject()->setProperty("next_offset",offset+rows.size()<count?Json(offset+rows.size()):Json());return success39(catalog);
    }
    if(n=="soundfont_scan_library")
    {
        if(!local)return rememberHost("resource",resources.command(host,object({{"op","scanSoundFonts"}})),host);
        const auto error=resources.scanSoundFonts();return error.isEmpty()?success39(object({{"status","scanning"}})):failure("scan_rejected",error);
    }
    const bool openingEditor=n=="plugin_request_remote_window";
    const auto session=openingEditor?editorSession(r):juce::String{};
    const auto generation=commands_.projectGeneration();
    const auto selection=openingEditor && !local?sync.remoteStatus():Json{};
    if(openingEditor)
    {
        if(session.isEmpty()) return failure("permission_denied","An authorized MCP session is required for editor access");
        if(hostOperations_.size()>=256) return failure("operation_limit","Reset Bridge permissions before opening another window");
        if(!number39(a,"slot_id")) return failure("invalid_arguments","Select the exact plugin slot");
        if(!local && selection["peer"].toString().isNotEmpty() && selection["peer"].toString()!=host)
            return failure("host_unavailable","The selected cluster host differs from the requested host");
    }
    const auto bindEditor=[&](Json response)
    {
        if(bool(response["ok"]))
        {
            auto& op=hostOperations_.at(response["data"]["operation_id"].toString());
            op.generation=generation;
            op.window = EditorOperation{.session = session, .selectedView = selection["view"].toString()};
        }
        return response;
    };
    if(openingEditor && local)
    {
        const auto slot=number39(a,"slot_id");
        const auto project=commands_.clusterProject();
        const auto found=std::find_if(project->plugins.begin(),project->plugins.end(),[&](const auto& plugin){return plugin.id==slot;});
        if(found==project->plugins.end() || (a.hasProperty("track_id") && found->channel!=number39(a,"track_id")))
            return failure("plugin_not_found","Slot is not installed on the selected local track");
        const auto editor=juce::Uuid().toString();
        const auto epoch=epoch_;
        const auto requested=commands_.requestRemoteEditorAuthorized(slot,editor.toStdString(),session.toStdString(),{},session.toStdString());
        if(!requested.ok()) return failure("editor_unavailable",juce::String::fromUTF8(control::errorMessage(requested.error)));
        if(epoch!=epoch_ || generation!=commands_.projectGeneration() || session!=editorSession(r))
        {
            commands_.closeRemoteEditor(editor.toStdString());
            return failure("permission_denied","Project or authorization changed while opening the plugin");
        }
        return bindEditor(rememberHost("local_editor",editor,host));
    }
    auto action=object({});auto* o=action.getDynamicObject();
    const std::map<juce::String,juce::String> actions{{"soundfont_assign_to_track","assignSoundFont"},{"plugin_scan_host","pluginScan"},{"plugin_add_to_track","pluginAdd"},{"plugin_remove_from_track","pluginRemove"},{"plugin_set_parameter","pluginParameter"},{"plugin_set_preset","pluginPresetLoad"},{"plugin_request_remote_window","pluginEditorOpen"},{"plugin_put_automation_point","pluginAutomationPut"},{"plugin_delete_automation_point","pluginAutomationDelete"},{"plugin_save_preset","pluginPresetSave"},{"plugin_capture_state","pluginCapture"}};
    const auto found=actions.find(n);if(found==actions.end())return failure("unsupported_tool","No host command mapping");o->setProperty("op",found->second);
    if(n=="soundfont_assign_to_track" && r.instrumentEditing && !local && !gatewayPeerAllowed(host,136u))return failure("permission_denied","Instrument editing is not saved for this exact target host");
    for(const auto& mapping:std::initializer_list<std::pair<const char*,const char*>>{{"track_id","track"},{"slot_id","slot"},{"sha256","sha256"},{"bank","bank"},{"program","program"},{"plugin_key","key"},{"class_id","classId"},{"parameter","parameter"},{"value","value"},{"preset_id","preset"}})if(a.hasProperty(mapping.first))o->setProperty(mapping.second,a[mapping.first]);
    if(n=="plugin_add_to_track")o->setProperty("channel",a["track_id"]);
    for(const auto* key:{"tick","name"})if(a.hasProperty(key))o->setProperty(key,a[key]);if(a.hasProperty("point_id"))o->setProperty("point",a["point_id"]);
    auto response=rememberHost(openingEditor?"editor":"resource",resources.command(host,action),host);
    return openingEditor?bindEditor(std::move(response)):response;
}
}
