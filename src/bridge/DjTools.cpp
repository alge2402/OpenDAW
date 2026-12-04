#include <opendaw/bridge/Bridge.h>
#include <opendaw/engine/DjWorkspace.h>
#include <algorithm>
#include <limits>
namespace opendaw::bridge
{
namespace
{
Json ok(const Json& data=object({})){return object({{"ok",true},{"data",data}});}
Json invalid(){return failure("invalid_dj_parameter","DJ value, action fields, media state or hardware capability is invalid");}
Json utf(const std::string& value){return juce::String::fromUTF8(value.c_str());}
Json pathJson(const std::filesystem::path& path){const auto value=path.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(value.data()),int(value.size()));}
std::filesystem::path path(const Json& args,const char* key){return std::filesystem::u8path(args[key].toString().toStdString());}
std::uint64_t uid(const Json& args,const char* key){std::uint64_t value{};unsignedId(args[key],value);return value;}
bool busy(engine::RecordingPhase phase){return phase!=engine::RecordingPhase::idle && phase!=engine::RecordingPhase::complete;}
}
// Share exactly the existing canonical policy guard, including UNC/ADS checks.
// Its definition lives beside contained() so old callers retain default rules.
Json Bridge::dispatchDj(const Request& request)
{
    if(auto result=dispatchDjCollections(request);!result.isVoid())return result;
    using namespace engine;const auto& name=request.name;const auto& a=request.arguments;auto& engine=commands_.dj();const auto state=engine.status();
    const auto permitted=[this](const std::filesystem::path& file){return !file.empty() && djPathAllowed(file);};
    const auto visiblePath=[&](const std::filesystem::path& file){return permitted(file)?pathJson(file):Json();};
    const auto deckJson=[&](unsigned n)
    {
        const auto& d=state.decks[n];const bool visible=permitted(d.sourcePath);auto cues=array();for(const auto& cue:d.hotCues)cues.append(object({{"set",cue.set},{"seconds",cue.seconds},{"name",visible?utf(cue.name):Json()},{"colour",double(cue.colour)}}));auto eq=array();for(auto gain:d.eq)eq.append(gain);
        auto analysis=d.analysis && visible?object({{"bpm",d.analysis->bpm},{"confidence",d.analysis->confidence},{"uncertain",d.analysis->uncertain},{"half_double_ambiguous",d.analysis->halfDoubleAmbiguous}}):Json();
        const auto& m=d.meters;auto peaks=array(),rms=array(),hold=array(),clips=array();for(unsigned channel=0;channel<2;++channel){peaks.append(m.peak[channel]);rms.append(m.rms[channel]);hold.append(m.hold[channel]);clips.append(m.clipped[channel]);}
        auto meter=object({{"kind","sample_peak_rms"},{"position","post_fx_pre_fader"},{"unit","linear_full_scale"},{"peak",peaks},{"rms",rms},{"hold",hold},{"clipped",clips},{"sample_frames",id(m.sampleFrames)},{"rms_time_seconds",.3},{"hold_seconds",1.5}});
        return object({{"deck",int(n)},{"phase",int(d.phase)},{"playing",d.playing},{"ended",d.ended},{"position_seconds",d.positionSeconds},{"speed",d.speed},{"actual_speed",d.actualSpeed},{"mode",d.tempoMode==DjTempoMode::preservePitch?"preserve_pitch":"varispeed"},{"sync_master",d.syncMaster},{"sync_acquiring",d.syncAcquiring},{"source_allowed",visible},{"path",visiblePath(d.sourcePath)},{"title",visible && d.track?utf(d.track->title):Json()},{"artist",visible && d.track?utf(d.track->artist):Json()},{"album",visible && d.track?utf(d.track->album):Json()},{"duration",visible && d.track?Json(d.track->duration):Json()},{"bpm",visible?Json(d.bpm):Json()},{"manual_bpm",d.manualBpm},{"first_beat_seconds",visible?Json(d.firstBeatSeconds):Json()},{"quantize",d.quantize},{"hot_cues",cues},{"loop",object({{"enabled",d.loop.enabled},{"in_seconds",d.loop.inSeconds},{"out_seconds",d.loop.outSeconds}})},{"gain",d.gain},{"volume",d.volume},{"eq",eq},{"peak_left",d.peakLeft},{"peak_right",d.peakRight},{"buffered_frames",id(d.bufferedFrames)},{"underruns",id(d.underruns)},{"preparing",d.preparing},{"analysis",analysis},{"load_failed",d.phase==DjDeckPhase::failed},{"meters",meter}});
    };
    const auto recording=[&]{const auto& r=state.recording;return object({{"phase",int(r.phase)},{"error",int(r.error)},{"captured_frames",id(r.capturedFrames)},{"written_frames",id(r.writtenFrames)},{"sample_rate",r.sampleRate},{"path",visiblePath(state.recordingPath)}});};
    if(name=="get_dj_deck")return ok(deckJson(unsigned(int(a["deck"]))));
    if(name=="dj_get_recording_status")return ok(recording());
    if(name=="get_dj_status")
    {
        auto decks=array();decks.append(deckJson(0));decks.append(deckJson(1));const auto fx=engine.effects().status();const auto midi=engine.midiCrossfader();
        return ok(object({{"active",state.active},{"decks",decks},{"crossfader",state.crossfader},{"automix_headroom",state.fade.headroom},{"curve",state.curve==DjCurve::linear?"linear":"equal_power"},{"master_volume",state.masterVolume},{"tempo_master",int(state.tempoMaster)},{"peak_left",state.peakLeft},{"peak_right",state.peakRight},{"device_ready",state.routing.deviceReady},{"output_channels",int(state.routing.outputChannels)},{"master_pair",int(state.routing.masterPair)},{"actual_master_pair",int(state.routing.actualMasterPair)},{"cue_pair",int(state.routing.cuePair)},{"cue_available",state.routing.cueAvailable},{"master_fallback",state.routing.masterFallback},{"headphone_cue_a",state.headphoneCue[0]},{"headphone_cue_b",state.headphoneCue[1]},{"headphone_volume",state.headphoneVolume},{"recording",recording()},{"fx_ready",engine.effects().ready()},{"fx_fault",fx.fault || !fx.error.empty()},{"fx_latency",fx.latency},{"midi_channel",midi[0]},{"midi_controller",midi[1]},{"midi_reversed",bool(midi[2])},{"data_revision",id(engine.dataRevision())}}));
    }
    if(name=="set_dj_mode")return commands_.setDjMode(bool(a["enabled"]))?ok():failure("recording_busy","Finish DAW recording before changing mode");
    const unsigned deck=a.hasProperty("deck")?unsigned(int(a["deck"])):0;
    if(a.hasProperty("deck") && tool(name)->access && name!="load_dj_deck" && name!="dj_relink_deck" && name!="dj_pause" && !state.decks[deck].sourcePath.empty() && !permitted(state.decks[deck].sourcePath))return failure("path_denied","Loaded deck lies outside the current approved folder");
    bool result=false;
    if(name=="load_dj_deck" || name=="dj_relink_deck")
    {const auto file=path(a,"path");if(!djPathAllowed(file))return failure("path_denied","Media path is outside the approved folder");return (name=="load_dj_deck"?engine.load(deck,file,true):engine.relink(deck,file))?ok():invalid();}
    if(name=="dj_play" || name=="dj_trigger_hot_cue")
    {if(!state.routing.deviceReady)return failure("audio_device_required","Start a real shared audio device before playback");if(!engine.effects().ready())return failure("dj_fx_not_ready","Wait for a valid prepared DJ effect graph before playback");result=name=="dj_play"?engine.play(deck,true):engine.triggerHotCue(deck,unsigned(int(a["slot"])));}
    else if(name=="dj_pause")result=engine.play(deck,false);
    else if(name=="dj_reset_deck_meters")result=engine.resetDeckMeters(deck);
    else if(name=="dj_cue")result=engine.cue(deck);
    else if(name=="dj_seek")result=engine.seek(deck,double(a["seconds"]));
    else if(name=="dj_set_tempo")
    {
        const auto mode=a.hasProperty("mode")?a["mode"].toString():state.decks[deck].tempoMode==DjTempoMode::preservePitch?juce::String("preserve_pitch"):juce::String("varispeed");const double speed=double(a["speed"]);
        if(mode!="varispeed" && mode!="preserve_pitch")return invalid();const auto kind=mode=="preserve_pitch"?DjTempoMode::preservePitch:DjTempoMode::varispeed;if(kind==DjTempoMode::preservePitch && (speed<.75 || speed>1.5))return invalid();
        result=kind==DjTempoMode::varispeed?(engine.setTempoMode(deck,kind) && engine.setSpeed(deck,speed)):(engine.setSpeed(deck,speed) && engine.setTempoMode(deck,kind));
    }
    else if(name=="dj_set_bpm")result=engine.setBpm(deck,double(a["bpm"]));
    else if(name=="dj_set_grid")result=engine.setFirstBeat(deck,double(a["first_beat_seconds"]));
    else if(name=="dj_set_quantize")result=engine.setQuantize(deck,bool(a["enabled"]));
    else if(name=="dj_set_crossfader")
    {if(a.hasProperty("curve")){const auto curve=a["curve"].toString();if(curve!="linear" && curve!="equal_power")return invalid();engine.setCurve(curve=="linear"?DjCurve::linear:DjCurve::equalPower);}result=engine.setCrossfader(double(a["value"]));}
    else if(name=="dj_set_master")result=engine.setMasterVolume(double(a["value"]));
    else if(name=="dj_set_channel_gain")result=engine.setGain(deck,double(a["value"]));
    else if(name=="dj_set_channel_volume")result=engine.setVolume(deck,double(a["value"]));
    else if(name=="dj_set_eq")result=engine.setEq(deck,unsigned(int(a["band"])),double(a["value"]));
    else if(name=="dj_set_hot_cue")result=engine.setHotCue(deck,unsigned(int(a["slot"])),double(a["seconds"]),a["name"].toString().toStdString(),a.hasProperty("colour")?std::uint32_t(double(a["colour"])):0xff4ed6bf);
    else if(name=="dj_edit_hot_cue")
    {const auto slot=unsigned(int(a["slot"]));if(!state.decks[deck].hotCues[slot].set || (!a.hasProperty("name") && !a.hasProperty("colour")))return invalid();if(a.hasProperty("name")){const auto value=a["name"].toString().toStdString();if(value.size()>256)return invalid();engine.renameHotCue(deck,slot,value);}if(a.hasProperty("colour"))engine.colourHotCue(deck,slot,std::uint32_t(double(a["colour"])));result=true;}
    else if(name=="dj_delete_hot_cue")result=engine.clearHotCue(deck,unsigned(int(a["slot"])));
    else if(name=="dj_set_loop")
    {
        const auto action=a["action"].toString();if(action=="set" && a.hasProperty("in_seconds") && a.hasProperty("out_seconds"))result=engine.setLoop(deck,double(a["in_seconds"]),double(a["out_seconds"]),!a.hasProperty("enabled") || bool(a["enabled"]));
        else if(action=="in" && a.hasProperty("in_seconds"))result=engine.setLoopIn(deck,double(a["in_seconds"]));else if(action=="out" && a.hasProperty("out_seconds"))result=engine.setLoopOut(deck,double(a["out_seconds"]));else if(action=="beats" && a.hasProperty("beats"))result=engine.setLoopBeats(deck,double(a["beats"]));else if(action=="scale" && a.hasProperty("factor"))result=engine.scaleLoop(deck,double(a["factor"]));else if(action=="enabled" && a.hasProperty("enabled"))result=engine.setLoopEnabled(deck,bool(a["enabled"]));else if(action=="exit")result=engine.setLoopEnabled(deck,false);
    }
    else if(name=="dj_set_sync")
    {if(bool(a["enabled"]))for(unsigned n=0;n<2;++n)if(!permitted(state.decks[n].sourcePath))return failure("path_denied","Both sync sources must lie inside the approved folder");result=engine.setSync(unsigned(int(a["slave"])),unsigned(int(a["master"])),bool(a["enabled"]));}
    else if(name=="dj_analyze_bpm")result=engine.analyzeBpm(deck);
    else if(name=="dj_set_routing")result=engine.setOutputRouting(unsigned(int(a["master_pair"])),unsigned(int(a["cue_pair"])));
    else if(name=="dj_set_headphone_cue")result=engine.setHeadphoneCue(deck,bool(a["enabled"]));
    else if(name=="dj_set_headphone_volume")result=engine.setHeadphoneVolume(double(a["value"]));
    else if(name=="dj_start_recording")
    {const auto file=path(a,"path");if(!djPathAllowed(file))return failure("path_denied","Recording destination is outside the approved folder");for(const auto& d:state.decks)if(!d.sourcePath.empty() && !permitted(d.sourcePath))return failure("path_denied","All recorded deck sources must lie inside the approved folder");const auto epoch=epoch_;result=engine.startRecording(file,[this,epoch](const std::filesystem::path& source){try{return policy_.enabled && policy_.allowEdit && policy_.allowExternal && epoch_==epoch && djPathAllowed(source);}catch(...){return false;}});if(result)djRecordingPath_=file;}
    else if(name=="dj_stop_recording"){engine.stopRecording();djRecordingPath_.clear();result=true;}
    else if(name=="dj_set_midi_crossfader")result=engine.setMidiCrossfader(unsigned(int(a["channel"])),int(a["controller"]),bool(a["reversed"]));
    else if(name=="dj_configure_outputs")
    {const auto device=commands_.deviceState();if(!device)return failure("audio_device_required","No shared device controller is connected");auto config=device->config;config.outputStart=int(a["output_start"]);config.outputChannels=int(a["output_channels"]);return execute(control::ConfigureAudioDevice{config},request);}
    else if(name=="list_dj_fx" || name=="get_dj_fx_parameters" || name=="dj_add_fx" || name=="dj_remove_fx" || name=="dj_set_fx_parameter" || name=="dj_set_fx_bypass")
    {
        const auto fx=engine.effects().status();const auto& slots=fx.decks[deck];const auto selected=std::find_if(slots.begin(),slots.end(),[&](const auto& slot){return slot.slot.id==uid(a,"slot_id");});
        if(name=="list_dj_fx")
        {auto items=array();for(const auto& slot:slots)items.append(object({{"slot_id",id(slot.slot.id)},{"kind",int(slot.slot.kind)},{"bypass",slot.slot.bypassed},{"available",slot.available},{"latency_samples",slot.latency},{"name",utf(slot.slot.plugin.description.name)},{"plugin_class_id",utf(slot.slot.plugin.classId)}}));return ok(object({{"items",items},{"preparing",fx.preparing},{"fault",fx.fault || !fx.error.empty()},{"latency_samples",fx.latency}}));}
        if(name=="dj_add_fx")
        {
            std::vector<DjEffectSlot> next;std::uint64_t nextId=1;for(const auto& slot:slots){if(slot.slot.id==std::numeric_limits<std::uint64_t>::max())return invalid();nextId=std::max(nextId,slot.slot.id+1);next.push_back(slot.slot);}DjEffectSlot slot;slot.id=nextId;const auto kind=a["kind"].toString();
            if(kind=="filter")slot.kind=DjEffectKind::filter;else if(kind=="delay")slot.kind=DjEffectKind::delay;else if(kind=="reverb")slot.kind=DjEffectKind::reverb;else if(kind=="vst3")
            {
                if(!a.hasProperty("plugin_class_id"))return invalid();bool found=false;for(std::size_t offset=0;;){const auto page=commands_.pluginCatalog(offset,128);if(!page.result.ok())return invalid();for(const auto& entry:page.items)if(entry.classId==a["plugin_class_id"].toString().toStdString() && entry.metadataValidated && entry.processValidated && !entry.skipAutomatic && !entry.description.instrument){slot.kind=DjEffectKind::vst3;slot.plugin.description=entry.description;slot.plugin.classId=entry.classId;found=true;break;}if(found || !page.nextOffset)break;offset=*page.nextOffset;}if(!found)return failure("plugin_unavailable","Choose an effect from the locally validated catalog");
            }
            else return invalid();next.push_back(std::move(slot));return engine.setEffects(deck,std::move(next))?ok(object({{"slot_id",id(nextId)},{"queued",true}})):invalid();
        }
        if(selected==slots.end())return failure("dj_fx_not_found","DJ effect slot does not exist");
        if(name=="get_dj_fx_parameters")
        {const auto at=a.hasProperty("offset")?unsigned(int(a["offset"])):0,limit=a.hasProperty("limit")?unsigned(int(a["limit"])):64;if(at>selected->parameters.size())return invalid();auto rows=array();const auto end=std::min(selected->parameters.size(),std::size_t(at+limit));for(std::size_t n=at;n<end;++n){const auto& p=selected->parameters[n];rows.append(object({{"id",utf(p.id)},{"name",utf(p.name)},{"value",p.value},{"default",p.defaultValue?Json(*p.defaultValue):Json()},{"discrete",p.discrete},{"steps",p.steps}}));}return ok(object({{"items",rows},{"next_offset",end<selected->parameters.size()?Json(int(end)):Json()}}));}
        if(name=="dj_remove_fx"){std::vector<DjEffectSlot> next;for(const auto& slot:slots)if(slot.slot.id!=selected->slot.id)next.push_back(slot.slot);result=engine.setEffects(deck,std::move(next));}
        else if(name=="dj_set_fx_bypass")result=engine.setEffectBypassed(deck,selected->slot.id,bool(a["bypass"]));else result=engine.setEffectParameter(deck,selected->slot.id,a["parameter"].toString().toStdString(),double(a["value"]));
    }
    else
    {
        auto& workspace=commands_.djWorkspace();auto& library=workspace.library();const auto allRootsAllowed=[&]{for(const auto& root:library.roots())if(!djPathAllowed(root,true))return false;return true;};
        const auto rememberJob=[&]{const auto job=workspace.status();djJob_=job.job;djJobClient_=request.clientId;djJobEpoch_=epoch_;return ok(object({{"job_id",id(job.job)},{"queued",true}}));};
        if(name=="dj_get_workspace_status")
        {const auto job=workspace.status();return ok(object({{"job_id",id(job.job)},{"kind",int(job.kind)},{"phase",int(job.phase)},{"progress",job.progress},{"dirty",job.dirty},{"failed",!job.error.empty()},{"session_path",visiblePath(job.sessionPath)},{"job_path",visiblePath(job.jobPath)},{"playlist_id",id(job.playlistId)}}));}
        if(name=="list_dj_library_roots"){auto rows=array();unsigned n=0;for(const auto& root:library.roots()){if(djPathAllowed(root,true))rows.append(object({{"index",int(n)},{"path",pathJson(root)}}));++n;}return ok(object({{"items",rows}}));}
        if(name=="list_dj_library")
        {
            const auto snapshot=library.snapshot();const auto search=a["search"].toString().toLowerCase();const auto at=a.hasProperty("offset")?unsigned(int(a["offset"])):0,limit=a.hasProperty("limit")?unsigned(int(a["limit"])):64;unsigned index=0,next=0;auto rows=array();std::size_t bytes=0;
            for(const auto& row:snapshot->rows)if(permitted(row.path) && (search.isEmpty() || juce::String(utf(row.title+" "+row.artist+" "+row.album).toString()).toLowerCase().contains(search)))
            {
                if(index++<at)continue;if(rows.size()>=int(limit)){next=index-1;break;}auto value=object({{"id",id(row.id)},{"path",pathJson(row.path)},{"title",utf(row.title)},{"artist",utf(row.artist)},{"album",utf(row.album)},{"duration",row.duration},{"bpm",row.bpm},{"tagged_bpm",row.taggedBpm},{"uncertain",row.uncertain},{"key",utf(row.key)},{"tagged_key",row.taggedKey},{"format",utf(row.format)}});const auto size=encode(value).getNumBytesAsUTF8();if(bytes+size>maxMessageBytes-4096){next=index-1;break;}bytes+=size;rows.append(value);
            }
            if(at>index)return invalid();return ok(object({{"items",rows},{"next_offset",next?Json(int(next)):Json()},{"scanning",snapshot->scanning},{"limited",snapshot->limited},{"unreadable",int(snapshot->unreadable)}}));
        }
        if(name=="dj_add_library_folder" || name=="dj_rescan_library" || name=="dj_remove_library_folder")
        {
            if(!allRootsAllowed())return failure("path_denied","Every configured library root must be inside the current grant before rescanning");
            if(name=="dj_add_library_folder"){const auto root=path(a,"path");if(!djPathAllowed(root,true))return failure("path_denied","Library root is outside the approved folder");result=library.addRoot(root);}else if(name=="dj_remove_library_folder")result=library.removeRoot(unsigned(int(a["index"])));else {library.rescan();result=true;}if(result)djLibraryRevision_=library.snapshot()->revision;
        }
        else if(name=="dj_cancel_job")
        {if(workspace.status().job!=djJob_ || djJobClient_!=request.clientId || djJobEpoch_!=epoch_)return failure("dj_job_not_owned","No pending DJ job belongs to this client and permission epoch");workspace.cancel();result=true;}
        else if(name=="dj_export_mix")
        {
            const auto source=path(a,"source"),destination=path(a,"path");if(!djPathAllowed(source) || !djPathAllowed(destination))return failure("path_denied","Both export paths must be inside the approved folder");if(busy(state.recording.phase) && source==state.recordingPath)return failure("recording_busy","Finalize the master WAV before conversion");AudioExportOptions options;options.path=destination;options.directoryAccess=directoryAccess_;const auto format=a["format"].toString();if(format!="wav" && format!="flac" && format!="mp3")return invalid();options.format=format=="wav"?AudioExportFormat::wave:format=="flac"?AudioExportFormat::flac:AudioExportFormat::mp3;return workspace.exportMix(source,options)?rememberJob():invalid();
        }
        else if(name=="dj_save_playlist" || name=="dj_open_playlist")
        {
            const auto file=path(a,"path");if(!djPathAllowed(file))return failure("path_denied","Playlist file is outside the approved folder");
            if(name=="dj_save_playlist")
            {
                if(bool(a["overwrite"]) && !policy_.allowDestructive)return failure("permission_denied","Playlist overwrite requires Destructive permission");
                const auto& playlists=workspace.collections().playlists;const auto selected=std::find_if(playlists.begin(),playlists.end(),[&](const auto& p){return p.id==uid(a,"playlist_id");});if(selected==playlists.end())return invalid();
                for(const auto& entry:selected->tracks)if(!permitted(entry.path))return failure("path_denied","Every saved playlist reference requires the current folder grant");
                return workspace.savePlaylist(selected->id,file,bool(a["overwrite"]))?rememberJob():invalid();
            }
            const auto epoch=epoch_;const auto expected=engine.dataRevision();
            return workspace.openPlaylist(file,[this,epoch,expected,file](const DjPlaylist& playlist,std::string& error)
            {
                if(!policy_.enabled || !policy_.allowEdit || !policy_.allowExternal || epoch_!=epoch || commands_.dj().dataRevision()!=expected || !djPathAllowed(file)){error="permissions_or_revision_changed";return false;}
                for(const auto& entry:playlist.tracks)if(!djPathAllowed(entry.path)){error="path_denied";return false;}return true;
            })?rememberJob():invalid();
        }
        else if(name=="dj_save_session" || name=="dj_open_session")
        {
            const auto file=path(a,"path");if(!djPathAllowed(file))return failure("path_denied","DJ session file is outside the approved folder");if(state.decks[0].playing || state.decks[1].playing || busy(state.recording.phase))return failure("dj_pause_required","Pause both decks and finish recording before session operations");
            if(name=="dj_save_session")
            {
                if(bool(a["overwrite"]) && !policy_.allowDestructive)return failure("permission_denied","Session overwrite requires local destructive permission");for(const auto& d:state.decks)if(!d.sourcePath.empty() && !permitted(d.sourcePath))return failure("path_denied","Every saved media reference must lie inside the approved folder");if(!allRootsAllowed())return failure("path_denied","Every saved library reference must lie inside the approved folder");const auto& collections=workspace.collections();const auto entriesAllowed=[&](const auto& entries){for(const auto& e:entries)if(!permitted(e.path))return false;return true;};for(const auto& p:collections.playlists)if(!entriesAllowed(p.tracks))return failure("path_denied","Private playlist reference");if(!entriesAllowed(collections.queue) || !entriesAllowed(collections.preparation) || !entriesAllowed(collections.history))return failure("path_denied","Private queue/history reference");return workspace.save(file,bool(a["overwrite"]))?rememberJob():invalid();
            }
            if(workspace.status().dirty && !policy_.allowDestructive)return failure("permission_denied","Replacing unsaved DJ settings requires local destructive permission");
            const auto expected=state.revision;const auto epoch=epoch_;return workspace.open(file,[this,expected,epoch](const DjSessionData& session,std::string& error)
            {
                if(!policy_.enabled || !policy_.allowEdit || !policy_.allowExternal || epoch_!=epoch || commands_.dj().status().revision!=expected){error="permissions_or_revision_changed";return false;}
                for(const auto& d:session.decks)if(!d.path.empty() && !djPathAllowed(d.path)){error="path_denied";return false;}for(const auto& root:session.libraryRoots)if(!djPathAllowed(root,true)){error="path_denied";return false;}const auto entriesAllowed=[&](const auto& entries){for(const auto& e:entries)if(!djPathAllowed(e.path))return false;return true;};for(const auto& p:session.collections.playlists)if(!entriesAllowed(p.tracks)){error="path_denied";return false;}if(!entriesAllowed(session.collections.queue) || !entriesAllowed(session.collections.preparation) || !entriesAllowed(session.collections.history)){error="path_denied";return false;}return true;
            })?rememberJob():invalid();
        }
        else return failure("unsupported_dj_tool","Unknown DJ operation");
    }
    return result?ok():invalid();
}
}
