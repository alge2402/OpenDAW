#include <opendaw/engine/DjAutomix.h>
void phase4(Fixture& f,const std::string& mode)
{
    if(mode=="phase4_schemas")
    {
        const auto frozen=juce::JSON::parse(juce::File(OPENDAW_PRE_DJ_PHASE4_SCHEMAS).loadFileAsString());check(frozen.isObject() && frozen.getDynamicObject()->getProperties().size()==203,"all 203 phase-3 schemas captured from published binary");
        for(const auto& property:frozen.getDynamicObject()->getProperties()){const auto* current=tool(property.name.toString());check(current && encode(canonical(current->schema))==encode(canonical(property.value)),"every preceding published input schema retained exactly");}check(tools().size()==419,"All preceding names and eight C2 additions");return;
    }
    if(mode=="phase4_permissions")
    {
        auto policy=f.bridge.policy();policy.allowEdit=policy.allowDestructive=policy.allowExternal=false;f.bridge.setPolicy(policy);
        for(const auto* name:{"get_dj_automix_status","get_dj_automix_settings","get_dj_automix_queue","get_dj_mix_suggestions","get_dj_planned_transition","list_dj_playlists"})good(f.call(name));
        check(!f.commands.dj().active() && !f.commands.dj().status().decks[0].playing && !f.commands.dj().status().decks[1].playing && f.commands.djWorkspace().collections()==engine::DjCollections{},"read-only discovery never plays or changes persistent collections");
        check(f.call("dj_create_playlist",object({{"name","Denied"}}))["code"]==Json("permission_denied"),"read permission cannot create playlist");check(f.call("dj_start_automix")["code"]==Json("permission_denied"),"read permission cannot start playback");return;
    }
    auto created=f.call("dj_create_playlist",object({{"name","Owned playlist"}}));good(created);const auto playlist=created["data"]["playlist_id"];
    if(mode=="phase4_revision")
    {const auto request=f.request("dj_rename_playlist",object({{"playlist_id",playlist},{"name","Stale"}}));f.commands.djWorkspace().editCollections([](auto& c){c.playlists[0].name="GUI";return true;});check(f.send(request)["code"]==Json("stale_dj_revision") && f.commands.djWorkspace().collections().playlists[0].name=="GUI","independent collection revision rejects stale MCP edits");return;}
    if(mode=="phase4_idempotency")
    {const auto request=f.request("dj_duplicate_playlist",object({{"playlist_id",playlist},{"name","One copy"}}),"dj-owner","duplicate-once");good(f.send(request));good(f.send(request));check(f.commands.djWorkspace().collections().playlists.size()==2,"replayed persistent command does not duplicate twice");return;}
    if(mode=="phase4_lease")
    {check(f.send(f.request("dj_rename_playlist",object({{"playlist_id",playlist},{"name","Other owner"}}),"other-client"))["code"]==Json("writer_conflict"),"playlist edits honor established writer lease");return;}
    if(mode=="phase4_undo")
    {good(f.call("dj_rename_playlist",object({{"playlist_id",playlist},{"name","Renamed"}})));good(f.call("dj_undo_library_edit"));check(f.commands.djWorkspace().collections().playlists[0].name=="Owned playlist","MCP undo restores GUI-visible model");good(f.call("dj_redo_library_edit"));check(f.commands.djWorkspace().collections().playlists[0].name=="Renamed","MCP redo restores persistent edit");return;}
    auto& workspace=f.commands.djWorkspace();
    if(mode=="phase4_paths" || mode=="phase4_session_paths")
    {
        const auto outside=f.root.parent_path()/"private.wav";check(workspace.editCollections([&](auto& c){return engine::addDjTracks(c,c.queue,{outside});}),"GUI-owned private reference fixture");
        auto queue=f.call("get_dj_automix_queue");good(queue);check(queue["data"]["items"][0]["path"].isVoid() && queue["data"]["items"][0]["title"].isVoid(),"private queue paths and titles redacted");check(f.call("dj_start_automix")["code"]==Json("path_denied"),"queued GUI reference cannot bypass external grant");
        if(mode=="phase4_session_paths"){engine::DjSessionData s;s.collections=workspace.collections();const auto file=f.root/"private-queue.odj";std::string error;check(engine::writeDjSession(file,s,true,error),"write bounded version-2 fixture");good(f.call("dj_open_session",object({{"path",p(file)}})));f.waitJob();check(workspace.status().phase==engine::DjJobPhase::failed,"session extension paths rechecked before commit");}
        return;
    }
    for(int n=0;n<4;++n)fixtures::wave(f.root/(std::to_string(n)+".wav"),48000,2,std::vector<float>(48000*2,.1f));
    check(workspace.library().addRoot(f.root),"approved synthetic library root");for(int n=0;n<5000 && (workspace.library().snapshot()->scanning || workspace.library().snapshot()->rows.size()<4);++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(workspace.library().snapshot()->rows.size()==4,"four synthetic sources indexed");
    auto ids=array();for(const auto& row:workspace.library().snapshot()->rows)ids.append(id(row.id));good(f.call("dj_playlist_add_tracks",object({{"playlist_id",playlist},{"track_ids",ids}})));
    if(mode=="phase4_playlist")
    {
        auto page=f.call("get_dj_playlist",object({{"playlist_id",playlist},{"limit",2}}));good(page);check(page["data"]["items"].size()==2 && int(page["data"]["next_offset"])==2,"playlist results paginate");
        const auto entry=page["data"]["items"][0]["entry_id"];good(f.call("dj_playlist_move_track",object({{"playlist_id",playlist},{"entry_id",entry},{"index",3}})));check(id(workspace.collections().playlists[0].tracks[3].id)==entry,"stable playlist entry moves independently of library order");
        auto remove=array();remove.append(entry);good(f.call("dj_playlist_remove_tracks",object({{"playlist_id",playlist},{"entry_ids",remove}})));check(workspace.collections().playlists[0].tracks.size()==3 && workspace.library().snapshot()->rows.size()==4,"playlist removal preserves library and audio");
        good(f.call("dj_duplicate_playlist",object({{"playlist_id",playlist},{"name","Copy"}})));check(workspace.collections().playlists.size()==2 && workspace.collections().playlists[0].tracks[0].id!=workspace.collections().playlists[1].tracks[0].id,"duplicate has independent stable entry identities");return;
    }
    good(f.call("dj_edit_automix_queue",object({{"action","replace"},{"playlist_id",playlist}})));
    if(mode=="phase4_queue")
    {
        check(workspace.collections().queue.size()==4 && workspace.collections().activePlaylist==workspace.collections().playlists[0].id,"queue copy retains explicit playlist association");const auto last=workspace.collections().queue[3].id;
        good(f.call("dj_edit_automix_queue",object({{"action","next"},{"entry_id",id(last)}})));check(workspace.collections().queue[1].id==last && workspace.collections().playlists[0].tracks[3].path==workspace.collections().queue[1].path,"select next reorders queue alone");
        auto policy=f.bridge.policy();policy.allowDestructive=false;f.bridge.setPolicy(policy);check(f.call("dj_edit_automix_queue",object({{"action","clear"}}))["code"]==Json("permission_denied") && workspace.collections().queue.size()==4,"queue clearing respects destructive gate");return;
    }
    if(mode=="phase4_automix")
    {
        auto settings=f.call("dj_set_automix_settings",object({{"profile","simple_fade"},{"seconds_mode",true},{"seconds",.2}}));good(settings);check(workspace.collections().automix.seconds==.2,"MCP settings use shared model");
        good(f.call("set_dj_mode",object({{"enabled",true}})));check(!bool(f.call("dj_start_automix")["ok"]),"MCP start requires actually running device");f.audio.setAudioOutputCount(2,true);good(f.call("dj_start_automix"));good(f.call("dj_pause_automix"));check(workspace.automix().status().phase==engine::DjAutomixPhase::paused,"MCP pauses actual controller");good(f.call("dj_resume_automix"));check(workspace.automix().status().phase!=engine::DjAutomixPhase::paused,"MCP resumes owned unchanged state");f.bridge.setPolicy(f.bridge.policy());check(workspace.automix().status().phase==engine::DjAutomixPhase::stopped,"Bridge epoch revokes its future automatic loads");return;
    }
    throw std::runtime_error("unknown phase-4 bridge case");
}
