#pragma once
void automationEditing(Environment& e,const std::string& mode)
{
    using namespace control;using namespace model;
    const auto track=e.create("Automation QA");const auto trackId=numberIdForTest(track);
    auto targets=e.call("list_automation_targets",object({{"track_id",track},{"target_type","track"}}));good(targets);check(targets["data"]["items"].size()==3,"Three explicit track targets");
    const auto volume=targets["data"]["items"][0]["target_id"],pan=targets["data"]["items"][1]["target_id"],mute=targets["data"]["items"][2]["target_id"];
    auto args=[&](Json target){return object({{"target_id",target}});};
    auto points=[&](Json target){auto r=e.call("list_automation_points",args(target));good(r);return r["data"]["items"];};
    auto add=[&](Json target,int tick,double value,int shape=0){auto r=e.call("add_automation_point",object({{"target_id",target},{"tick",tick},{"value",value},{"curve_type",shape}}));good(r);return r["data"]["id"];};
    if(mode=="automation_targets")
    {
        check(points(volume).size()==0,"Empty lanes readable before first point");
        check(double(targets["data"]["items"][0]["maximum"])==2 && double(targets["data"]["items"][1]["minimum"])==-1 && bool(targets["data"]["items"][2]["discrete"]),"Actual gain/pan/mute domains");
        auto master=e.call("list_automation_targets",object({{"track_id","0"},{"target_type","master"},{"limit",1}}));good(master);check(master["data"]["items"].size()==1 && int(master["data"]["next_offset"])==1,"Master pagination");
        check(!bool(e.call("list_automation_targets",object({{"track_id","999999"}}))["ok"]),"Invalid track discovery fails");
        check(!bool(e.call("list_automation_points",object({{"target_id","track:01:volume"}}))["ok"]),"Noncanonical target ID fails");return;
    }
    if(mode=="automation_midi")
    {
        const auto clip=e.commands.execute(AddMidiClip{trackId,{3,1,0},7680}).id;check(clip!=0,"MIDI target clip");
        auto cc=e.call("list_automation_targets",object({{"track_id",track},{"target_type","midi_cc"},{"offset",1},{"limit",1}}));good(cc);const auto target=cc["data"]["items"][0]["target_id"];
        check(int(cc["data"]["items"][0]["controller"])==1,"Discovered CC1 target");const auto point=add(target,8640,64);
        check(e.commands.midiEvents(clip).items[0].tick==960 && e.commands.midiEvents(clip).items[0].value==64,"MIDI global tick converted to clip-local event");
        check(!bool(e.call("add_automation_point",object({{"target_id",target},{"tick",9000},{"value",64.5}}))["ok"]),"Fractional MIDI rejected");
        check(!bool(e.call("add_automation_point",object({{"target_id",target},{"tick",0},{"value",64}}))["ok"]),"Pre-clip global tick rejected");
        good(e.call("update_automation_point",object({{"target_id",target},{"point_id",point},{"tick",9600},{"value",127}})));check(e.commands.midiEvents(clip).items[0].id==numberIdForTest(point),"MIDI event ID stable");
        auto bend=e.call("list_automation_targets",object({{"track_id",track},{"target_type","midi_pitch_bend"},{"limit",1}}));good(bend);add(bend["data"]["items"][0]["target_id"],8640,12000);
        check(e.commands.midiEvents(clip).items.size()==2,"CC and 14-bit pitch bend share real MIDI model");return;
    }
    const auto first=add(volume,0,.25,1),last=add(volume,15360,1,5);
    if(mode=="automation_points")
    {
        check(points(volume).size()==2 && int(points(volume)[0]["curve_type"])==1,"Created point and explicit shape");
        good(e.call("update_automation_point",object({{"target_id",volume},{"point_id",first},{"tick",960},{"value",.4},{"curve_type",3}})));
        auto updated=points(volume);check(updated[0]["point_id"]==first && double(updated[0]["tick"])==960 && int(updated[0]["curve_type"])==3,"Stable ID patch");
        good(e.call("remove_automation_point",object({{"target_id",volume},{"point_id",first}})));check(points(volume).size()==1,"Remove exact point");good(e.call("undo"));check(points(volume).size()==2,"Undo deletion");good(e.call("redo"));check(points(volume).size()==1,"Redo deletion");return;
    }
    if(mode=="automation_batch")
    {
        auto records=array();for(int i=1;i<=4;++i)records.append(object({{"tick",i*1920},{"value",.2+i*.1},{"curve_type",i}}));
        const auto revision=e.commands.snapshot().revision;good(e.call("set_automation_points",object({{"target_id",volume},{"strategy","insert"},{"points",records}})));
        check(e.commands.snapshot().revision==revision+1 && points(volume).size()==6,"One batch creates one revision");good(e.call("undo"));check(points(volume).size()==2,"One Undo restores whole batch");good(e.call("redo"));check(points(volume).size()==6,"Whole batch Redo");
        auto clear=array();good(e.call("set_automation_points",object({{"target_id",volume},{"strategy","replace_range"},{"start_tick",1920},{"end_tick",7680},{"points",clear}})));check(points(volume).size()==2,"Explicit inclusive range only");
        auto update=array();update.append(object({{"point_id",first},{"tick",15360},{"value",.3}}));update.append(object({{"point_id",last},{"tick",0},{"value",.9}}));good(e.call("set_automation_points",object({{"target_id",volume},{"strategy","update"},{"points",update}})));check(points(volume)[0]["point_id"]==last,"Atomic point swap validates final curve");return;
    }
    if(mode=="automation_validation")
    {
        const auto revision=e.commands.snapshot().revision;
        for(auto value:{-1.,2.1,double(NAN),double(INFINITY)})check(!bool(e.call("add_automation_point",object({{"target_id",volume},{"tick",960},{"value",value}}))["ok"]),"Invalid gain rejected");
        check(!bool(e.call("add_automation_point",object({{"target_id",volume},{"tick",0},{"value",1}}))["ok"]),"Duplicate tick rejected");
        check(!bool(e.call("add_automation_point",object({{"target_id",mute},{"tick",0},{"value",.5}}))["ok"]),"Discrete mute rejects fractional value");
        check(!bool(e.call("update_automation_point",object({{"target_id",pan},{"point_id",first},{"value",0}}))["ok"]),"Cross-target point ID rejected");
        auto bad=array();bad.append(object({{"tick",960},{"value",.5}}));bad.append(object({{"tick",1920},{"value",3}}));check(!bool(e.call("set_automation_points",object({{"target_id",volume},{"strategy","insert"},{"points",bad}}))["ok"]),"Whole invalid batch rejected");
        auto oversized=array();for(int i=0;i<129;++i)oversized.append(object({{"tick",100+i},{"value",.5}}));check(!bool(e.call("set_automation_points",object({{"target_id",volume},{"strategy","insert"},{"points",oversized}}))["ok"]),"Bounded batch count");
        auto zeroId=array();zeroId.append(object({{"point_id","0"},{"tick",960},{"value",.5}}));check(!bool(e.call("set_automation_points",object({{"target_id",volume},{"strategy","insert"},{"points",zeroId}}))["ok"]),"Explicit zero point ID is invalid");
        for(double tick:{-1.,.5,3840000001.})check(!bool(e.call("add_automation_point",object({{"target_id",volume},{"tick",tick},{"value",.5}}))["ok"]),"Invalid absolute tick rejected");
        check(e.commands.snapshot().revision==revision && points(volume).size()==2 && points(pan).size()==0,"No partial edits, allocations or other target changes");return;
    }
    if(mode=="automation_security")
    {
        auto raw=e.request("add_automation_point",object({{"target_id",volume},{"tick",960},{"value",.5}}));const auto oldRevision=e.commands.snapshot().revision;
        auto queued=e.bridge.post(raw);e.bridge.pump();good(queued->wait());queued=e.bridge.post(raw);e.bridge.pump();good(queued->wait());check(e.commands.snapshot().revision==oldRevision+1 && points(volume).size()==3,"Write retry idempotent");
        auto stale=e.request("update_automation_point",object({{"target_id",volume},{"point_id",first},{"value",.6}}));stale["arguments"].getDynamicObject()->setProperty("expected_revision","0");queued=e.bridge.post(stale);e.bridge.pump();check(queued->wait()["code"]==Json("stale_revision"),"Stale revision denied");
        auto epoch=e.request("remove_automation_point",object({{"target_id",volume},{"point_id",first}}));epoch["arguments"].getDynamicObject()->setProperty("bridge_epoch","expired");queued=e.bridge.post(epoch);e.bridge.pump();check(queued->wait()["code"]==Json("stale_epoch"),"Wrong epoch denied");
        check(e.call("add_automation_point",object({{"target_id",volume},{"tick",1920},{"value",.6}}),"another-client")["code"]==Json("writer_conflict"),"Single writer lease retained");
        auto restricted=e.bridge.policy();restricted.allowDestructive=false;e.bridge.setPolicy(restricted);auto empty=array();
        check(e.call("set_automation_points",object({{"target_id",volume},{"strategy","replace_range"},{"start_tick",0},{"end_tick",960},{"points",empty}}))["code"]==Json("permission_denied"),"Range deletion needs explicit destructive permission");
        check(e.call("remove_automation_point",object({{"target_id",volume},{"point_id",first}}))["code"]==Json("permission_denied"),"Single removal keeps existing destructive policy");
        auto policy=e.bridge.policy();policy.allowEdit=false;e.bridge.setPolicy(policy);check(e.call("add_automation_point",object({{"target_id",volume},{"tick",1920},{"value",.6}}))["code"]==Json("permission_denied"),"Edit permission mandatory");return;
    }
    if(mode=="automation_storage")
    {
        for(int i=0;i<6;++i){const auto p=add(pan,i*1920,-1+i*.35,i);(void)p;}
        const auto path=e.root/"mcp-curves.opendaw";check(e.commands.execute(SaveProject{path}).ok(),"Save MCP-created curves");
        auto old=points(pan);good(e.call("update_automation_point",object({{"target_id",pan},{"point_id",old[0]["point_id"]},{"value",0}})));check(e.commands.snapshot().dirty,"Modified marker changes");good(e.call("undo"));check(!e.commands.snapshot().dirty,"Undo restores saved marker");
        auto engine=std::make_unique<engine::AudioEngine>();CommandService fresh(*engine);check(fresh.execute(LoadProject{path}).ok(),"Independent core reopen");auto restored=fresh.automationPoints(trackId,AutomationTarget::pan);check(restored.items.size()==6,"All six shapes persisted");for(int i=0;i<6;++i)check(int(restored.items[i].curveType)==i,"Persist exact shape");return;
    }
    if(mode=="automation_audio" || mode=="automation_exports")
    {
        const auto audioTrack=e.commands.execute(AddTrack{TrackKind::audio,"Signal"}).id;const auto wave=e.root/"signal.wav";std::vector<float> samples(48000,.1f);fixtures::wave(wave,48000,1,samples);
        const auto read=engine::readWaveFile(wave);check(read.ok(),"Read QA signal");AudioClip clip;clip.name="Signal";clip.sourcePath=fixtures::utf8(wave);clip.sourceFrames=48000;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=1920;check(e.commands.execute(AttachAudioClip{audioTrack,clip}).ok(),"Attach signal");
        auto master=e.call("list_automation_targets",object({{"track_id","0"},{"target_type","master"}}));good(master);const auto target=master["data"]["items"][0]["target_id"];
        add(target,0,0,3);add(target,960,2);check(e.engine->prepare(48000) && e.engine->waitForGraph(e.commands.snapshot().revision),"Prepare MCP automation graph");e.engine->setPlaying(true);std::array<float,256> l{},r{};std::vector<float> pcm;
        for(int at=0;at<24064;at+=256){e.engine->render(l.data(),r.data(),256);pcm.insert(pcm.end(),l.begin(),l.end());}
        check(std::abs(pcm[12000]-.1)<2e-6 && pcm[6000]<.04 && pcm[18000]>.16,"Actual PCM follows MCP Smooth S master curve");
        if(mode=="automation_exports")
        {e.engine->setPlaying(false);ProjectSaveSnapshot state;check(e.commands.prepareProjectSave(state).ok(),"Export snapshot");for(auto format:{engine::AudioExportFormat::wave,engine::AudioExportFormat::flac,engine::AudioExportFormat::mp3}){engine::AudioExportOptions o;o.format=format;o.encoding=format==engine::AudioExportFormat::wave?engine::WaveEncoding::float32:engine::WaveEncoding::pcm24;o.path=e.root/("mcp-"+std::to_string(e.sequence++)+engine::exportExtension(format));if(std::filesystem::exists(o.path))std::filesystem::remove(o.path);auto result=engine::exportAudio(*state.project,o,nullptr);check(result.ok && result.peak>.18,"MCP automation reaches offline encoder");}}return;
    }
    throw std::runtime_error("Unknown automation edit case");
}
