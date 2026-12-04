#include <opendaw/bridge/Bridge.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/engine/DjAutomix.h>
#include <algorithm>
#include <set>
#include <limits>
namespace opendaw::bridge
{
namespace
{
Json ok4(const Json& v=object({})){return object({{"ok",true},{"data",v}});}
Json text4(const std::string& s){return juce::String::fromUTF8(s.c_str());}
Json path4(const std::filesystem::path& p){const auto s=p.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(s.data()),int(s.size()));}
std::uint64_t id4(const Json& a,const char* key){std::uint64_t value{};unsignedId(a[key],value);return value;}
const char* profile4(engine::DjTransitionProfile p){constexpr const char* names[]{"simple_fade","beatmatch","outro_intro","loop","energy"};return names[unsigned(p)];}
Json candidate4(const engine::DjMixCandidate& c){return object({{"outgoing_seconds",c.outgoingSeconds},{"incoming_seconds",c.incomingSeconds},{"duration_seconds",c.durationSeconds},{"requested_profile",profile4(c.requested)},{"effective_profile",profile4(c.effective)},{"score",c.score},{"confidence",c.confidence},{"bpm_difference",c.bpmDifference},{"tempo_ratio",c.tempoRatio},{"gain_factor",c.gainFactor},{"synchronized",c.synchronized},{"fallback_reason",text4(c.reason)}});}
}
Json Bridge::dispatchDjCollections(const Request& request)
{
    using namespace engine;const auto& name=request.name;const auto& a=request.arguments;
    static const std::set<juce::String> names{"list_dj_playlists","get_dj_playlist","dj_create_playlist","dj_rename_playlist","dj_delete_playlist","dj_duplicate_playlist","dj_playlist_add_tracks","dj_playlist_remove_tracks","dj_playlist_move_track","get_dj_automix_queue","dj_edit_automix_queue","get_dj_automix_status","get_dj_automix_settings","dj_set_automix_settings","dj_start_automix","dj_pause_automix","dj_resume_automix","dj_stop_automix","dj_skip_automix_next","dj_take_over_automix","get_dj_mix_suggestions","get_dj_planned_transition","dj_undo_library_edit","dj_redo_library_edit","list_dj_filtered_tracks"};if(!names.contains(name))return Json{};
    auto& workspace=commands_.djWorkspace();auto& controller=workspace.automix();const auto& c=workspace.collections();
    const auto allow=[this](const std::filesystem::path& p){return djPathAllowed(p);};
    const auto listAllowed=[&](const std::vector<DjListEntry>& entries){for(const auto& e:entries)if(!allow(e.path))return false;return true;};
    const auto allAllowed=[&](const DjCollections& data){for(const auto& p:data.playlists)if(!listAllowed(p.tracks))return false;return listAllowed(data.preparation) && listAllowed(data.queue) && listAllowed(data.history);};
    const auto denied=[](){return failure("path_denied","Collection references lie outside the current approved folder");};
    const auto invalid=[](){return failure("invalid_dj_collection","Invalid action, IDs, bounds, controller ownership or playback state");};
    const auto offset=a.hasProperty("offset")?unsigned(int(a["offset"])):0,limit=a.hasProperty("limit")?unsigned(int(a["limit"])):64;
    const auto entriesJson=[&](const std::vector<DjListEntry>& entries)
    {
        auto items=array();const auto requestedEnd=std::min(entries.size(),std::size_t(offset+limit));auto end=std::size_t(offset);std::size_t bytes=0;
        for(auto n=std::size_t(offset);n<requestedEnd;++n){const auto& e=entries[n];const bool visible=allow(e.path);auto item=object({{"entry_id",id(e.id)},{"index",int(n)},{"path",visible?path4(e.path):Json()},{"title",visible?path4(e.path.stem()):Json()},{"source_allowed",visible},{"mix_in",e.mixIn>=0?Json(e.mixIn):Json()},{"mix_out",e.mixOut>=0?Json(e.mixOut):Json()}});const auto cost=encode(item).getNumBytesAsUTF8();if(bytes+cost>maxMessageBytes-8192)break;bytes+=cost;items.append(item);end=n+1;}
        return object({{"items",items},{"next_offset",end<entries.size()?Json(int(end)):Json()},{"count",int(entries.size())}});
    };
    if(name=="list_dj_playlists")
    {auto items=array();unsigned index=0;bool more=false;for(const auto& p:c.playlists)if(listAllowed(p.tracks)){if(index++<offset)continue;if(items.size()>=int(limit)){more=true;break;}items.append(object({{"playlist_id",id(p.id)},{"name",text4(p.name)},{"track_count",int(p.tracks.size())}}));}return ok4(object({{"items",items},{"next_offset",more?Json(int(offset+items.size())):Json()}}));}
    const auto chosen=std::find_if(c.playlists.begin(),c.playlists.end(),[&](const auto& p){return p.id==id4(a,"playlist_id");});
    if(name=="get_dj_playlist"){if(chosen==c.playlists.end() || offset>chosen->tracks.size())return invalid();if(!listAllowed(chosen->tracks))return denied();auto data=entriesJson(chosen->tracks);data.getDynamicObject()->setProperty("name",text4(chosen->name));data.getDynamicObject()->setProperty("playlist_id",id(chosen->id));const auto file=workspace.playlistFileStatus(chosen->id);data.getDynamicObject()->setProperty("file_path",allow(file.path)?path4(file.path):Json());data.getDynamicObject()->setProperty("file_dirty",file.dirty);return ok4(data);}
    if(name=="get_dj_automix_queue"){if(offset>c.queue.size())return invalid();auto data=entriesJson(c.queue);data.getDynamicObject()->setProperty("cursor",int(c.queueCursor));const auto status=controller.status();data.getDynamicObject()->setProperty("planned_transition",status.candidates.empty() || !allow(status.currentPath) || !allow(status.nextPath)?Json():candidate4(status.candidates.front()));return ok4(data);}
    if(name=="get_dj_automix_status")
    {const auto s=controller.status();return ok4(object({{"phase",int(s.phase)},{"current_deck",int(s.currentDeck)},{"cursor",int(s.cursor)},{"progress",s.progress},{"current_path",allow(s.currentPath)?path4(s.currentPath):Json()},{"next_path",allow(s.nextPath)?path4(s.nextPath):Json()},{"completed_transitions",int(s.completedTransitions)},{"skipped_files",int(s.skippedFiles)},{"reason",text4(s.reason)},{"independent_preview_available",false}}));}
    if(name=="get_dj_automix_settings"){const auto& s=c.automix;return ok4(object({{"profile",profile4(s.profile)},{"beats",int(s.beats)},{"seconds",s.seconds},{"seconds_mode",s.secondsMode},{"tempo_limit",s.tempoLimit},{"match_tempo",s.matchTempo},{"beat_sync",s.beatSync},{"match_energy",s.matchEnergy}}));}
    if(name=="get_dj_mix_suggestions" || name=="get_dj_planned_transition")
    {const auto s=controller.status();if(!s.currentPath.empty() && !allow(s.currentPath) || !s.nextPath.empty() && !allow(s.nextPath))return denied();if(name=="get_dj_planned_transition")return ok4(s.candidates.empty()?Json():candidate4(s.candidates.front()));auto items=array();const auto end=std::min(s.candidates.size(),std::size_t(offset+limit));for(std::size_t n=offset;n<end;++n)items.append(candidate4(s.candidates[n]));return ok4(object({{"items",items},{"next_offset",end<s.candidates.size()?Json(int(end)):Json()},{"musical_quality_guaranteed",false}}));}
    if(name=="list_dj_filtered_tracks")
    {
        if(a.hasProperty("min_bpm") && a.hasProperty("max_bpm") && double(a["min_bpm"])>double(a["max_bpm"]))return invalid();
        const auto snapshot=workspace.library().snapshot();auto items=array();unsigned index=0;bool more=false;
        for(const auto& row:snapshot->rows)
        {
            const auto search=a["search"].toString();if(search.isNotEmpty() && !text4(row.title+" "+row.artist+" "+row.album).toString().containsIgnoreCase(search))continue;
            if(a.hasProperty("genre") && !text4(row.genre).toString().containsIgnoreCase(a["genre"].toString()) || a.hasProperty("key") && !text4(row.key).toString().equalsIgnoreCase(a["key"].toString()) || a.hasProperty("min_bpm") && row.bpm<double(a["min_bpm"]) || a.hasProperty("max_bpm") && row.bpm>double(a["max_bpm"]) || a.hasProperty("analyzed") && (!row.uncertain)!=bool(a["analyzed"]) || !allow(row.path))continue;
            if(index++<offset)continue;if(items.size()>=int(limit)){more=true;break;}items.append(object({{"id",id(row.id)},{"path",path4(row.path)},{"title",text4(row.title)},{"artist",text4(row.artist)},{"album",text4(row.album)},{"genre",text4(row.genre)},{"year",text4(row.year)},{"rating",int(row.rating)},{"comment",text4(row.comment)},{"bpm",row.bpm},{"key",text4(row.key)},{"duration",row.duration},{"confidence",row.confidence},{"uncertain",row.uncertain}}));
        }
        return ok4(object({{"items",items},{"next_offset",more?Json(int(offset+items.size())):Json()},{"scanning",snapshot->scanning}}));
    }
    if(name=="dj_undo_library_edit")return workspace.undoCollections(allAllowed)?ok4():invalid();
    if(name=="dj_redo_library_edit")return workspace.redoCollections(allAllowed)?ok4():invalid();
    const auto externalPolicy=[this,epoch=epoch_](const std::filesystem::path& p){return policy_.enabled && policy_.allowEdit && policy_.allowExternal && epoch_==epoch && djPathAllowed(p);};
    if(name=="dj_start_automix" || name=="dj_resume_automix")
    {if(!listAllowed(c.queue))return denied();bool success=name=="dj_start_automix"?controller.start(externalPolicy):controller.resume(externalPolicy);if(success)djAutomixOwned_=controller.status().runToken;return success?ok4():invalid();}
    if(name=="dj_pause_automix")return controller.pause()?ok4():invalid();
    if(name=="dj_stop_automix"){controller.stop();djAutomixOwned_=false;return ok4();}
    if(name=="dj_take_over_automix"){controller.takeOver();return ok4();}
    if(name=="dj_skip_automix_next"){if(!listAllowed(c.queue))return denied();return controller.skipNext()?ok4():invalid();}
    if(name=="dj_set_automix_settings")
    {
        const auto state=controller.status().phase;if(state!=DjAutomixPhase::stopped && state!=DjAutomixPhase::paused && state!=DjAutomixPhase::complete && state!=DjAutomixPhase::failed)return failure("automix_busy","Pause automix before editing its settings");
        unsigned fields=0;return workspace.editCollections([&](auto& data){auto& s=data.automix;if(a.hasProperty("profile")){++fields;const auto p=a["profile"].toString();bool found=false;for(unsigned n=0;n<5;++n)if(p==profile4(DjTransitionProfile(n))){s.profile=DjTransitionProfile(n);found=true;}if(!found)return false;}if(a.hasProperty("beats")){++fields;s.beats=unsigned(int(a["beats"]));}if(a.hasProperty("seconds")){++fields;s.seconds=double(a["seconds"]);}if(a.hasProperty("tempo_limit")){++fields;s.tempoLimit=double(a["tempo_limit"]);}for(auto pair:{std::pair{"seconds_mode",&s.secondsMode},std::pair{"match_tempo",&s.matchTempo},std::pair{"beat_sync",&s.beatSync},std::pair{"match_energy",&s.matchEnergy}})if(a.hasProperty(pair.first)){++fields;*pair.second=bool(a[pair.first]);}return fields>0;})?ok4():invalid();
    }
    std::vector<std::filesystem::path> paths;
    if(a.hasProperty("track_ids"))
    {if(a["track_ids"].size()<1 || a["track_ids"].size()>64)return invalid();const auto snapshot=workspace.library().snapshot();for(const auto& item:*a["track_ids"].getArray()){std::uint64_t track{};unsignedId(item,track);auto row=std::find_if(snapshot->rows.begin(),snapshot->rows.end(),[&](const auto& x){return x.id==track;});if(row==snapshot->rows.end())return invalid();if(!allow(row->path))return denied();paths.push_back(row->path);}}
    std::uint64_t created{};
    if(a.hasProperty("playlist_id") && (chosen==c.playlists.end() || !listAllowed(chosen->tracks)))return chosen==c.playlists.end()?invalid():denied();
    if(name=="dj_edit_automix_queue")
    {
        const auto action=a["action"].toString();if(!listAllowed(c.queue))return denied();
        if((action=="remove" || action=="replace" || action=="clear") && !policy_.allowDestructive)return failure("permission_denied","Replacing/removing queue references requires Destructive permission");
        const auto phase=controller.status().phase;if(phase==DjAutomixPhase::transitioning && action!="add")return failure("automix_busy","Take over or pause the active transition before changing queue order");
        return workspace.editCollections([&](auto& data)
        {
            if(action=="add")return addDjTracks(data,data.queue,paths);
            if(action=="clear"){data.queue.clear();data.queueCursor=0;return true;}
            if(action=="replace"){if(chosen==c.playlists.end())return false;auto next=nextDjCollectionId(data);if(!next || next>std::numeric_limits<std::uint64_t>::max()-chosen->tracks.size())return false;data.queue=chosen->tracks;for(auto& entry:data.queue)entry.id=next++;data.queueCursor=0;data.activePlaylist=chosen->id;return true;}
            const auto it=std::find_if(data.queue.begin(),data.queue.end(),[&](const auto& e){return e.id==id4(a,"entry_id");});if(it==data.queue.end())return false;const auto from=unsigned(it-data.queue.begin());
            if(action=="remove"){if(from<data.queueCursor)--data.queueCursor;data.queue.erase(it);return true;}
            if(action=="move" || action=="next"){if(action=="move" && !a.hasProperty("index"))return false;return moveDjTrack(data.queue,from,action=="next"?data.queueCursor+1:unsigned(int(a["index"])));}return false;
        })?ok4():invalid();
    }
    const auto playlistId=id4(a,"playlist_id");
    const bool changed=workspace.editCollections([&](auto& data)
    {
        if(name=="dj_create_playlist"){if(data.playlists.size()>=DjCollections::maxPlaylists)return false;created=nextDjCollectionId(data);data.playlists.push_back({created,a["name"].toString().trim().toStdString(),{}});return true;}
        auto p=std::find_if(data.playlists.begin(),data.playlists.end(),[&](const auto& x){return x.id==playlistId;});if(p==data.playlists.end())return false;
        if(name=="dj_rename_playlist"){p->name=a["name"].toString().trim().toStdString();return true;}
        if(name=="dj_delete_playlist"){if(data.activePlaylist==p->id)data.activePlaylist=0;data.playlists.erase(p);return true;}
        if(name=="dj_duplicate_playlist"){if(data.playlists.size()>=DjCollections::maxPlaylists)return false;auto copy=*p;copy.id=created=nextDjCollectionId(data);copy.name=a["name"].toString().trim().toStdString();auto next=copy.id+1;for(auto& e:copy.tracks)e.id=next++;data.playlists.push_back(std::move(copy));return true;}
        if(name=="dj_playlist_add_tracks")return addDjTracks(data,p->tracks,paths);
        if(name=="dj_playlist_remove_tracks"){if(!a.hasProperty("entry_ids") || a["entry_ids"].size()<1 || a["entry_ids"].size()>64)return false;std::set<std::uint64_t> remove;for(const auto& item:*a["entry_ids"].getArray()){std::uint64_t value{};unsignedId(item,value);if(std::none_of(p->tracks.begin(),p->tracks.end(),[&](const auto& e){return e.id==value;}))return false;remove.insert(value);}std::erase_if(p->tracks,[&](const auto& e){return remove.contains(e.id);});return true;}
        if(name=="dj_playlist_move_track"){const auto it=std::find_if(p->tracks.begin(),p->tracks.end(),[&](const auto& e){return e.id==id4(a,"entry_id");});return it!=p->tracks.end() && moveDjTrack(p->tracks,unsigned(it-p->tracks.begin()),unsigned(int(a["index"])));}return false;
    });
    return changed?ok4(created?object({{"playlist_id",id(created)}}):object({})):invalid();
}
}
