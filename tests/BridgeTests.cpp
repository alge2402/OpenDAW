#include <opendaw/bridge/Bridge.h>
#include <opendaw/bridge/Cluster.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/control/SoundFontEditor.h>
#include <opendaw/model/Diagnostics.h>
#include "SoundFontFixtures.h"
#include "WaveFixtures.h"
#include <opendaw/engine/WaveFile.h>
#include "SoundFontAllocationAudit.h"
#include <future>
#include <fstream>
#include <iostream>
#include <thread>
#if JUCE_WINDOWS
#include <opendaw/bridge/HostResources.h>
#include <opendaw/plugins/Vst3Host.h>
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#endif
using namespace opendaw;using namespace bridge;
namespace
{
void check(bool ok,const std::string& why){if(!ok)throw std::runtime_error(why);}
void good(const Json& j){check(bool(j["ok"]),encode(j).toStdString());}
std::uint64_t numberIdForTest(const Json& v){std::uint64_t n{};check(unsignedId(v,n),"Valid returned ID");return n;}
juce::String pathText(const std::filesystem::path& p){const auto s=p.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(s.c_str()));}
struct Environment
{
    std::unique_ptr<engine::AudioEngine> engine=std::make_unique<engine::AudioEngine>();control::CommandService commands{*engine};Bridge bridge;std::filesystem::path root;int sequence{};
    explicit Environment(std::filesystem::path p,std::filesystem::path identity={}):commands(*engine,p/"instruments",p/"samplers"),bridge(commands,std::move(identity)),root(std::move(p)){std::filesystem::create_directories(root);bridge.setPolicy({true,true,true,true,root});check(bridge.policy().enabled,"Test pipe starts");}
    Json request(const char* name,Json args=object({}),juce::String client="fixture",juce::String requestId={})
    {
        const auto* t=tool(name);check(t!=nullptr,"Known test command");if(requestId.isEmpty())requestId="r-"+juce::String(++sequence);
        if(t->access){args.getDynamicObject()->setProperty("request_id",requestId);args.getDynamicObject()->setProperty("expected_revision",id(commands.snapshot().revision));args.getDynamicObject()->setProperty("bridge_epoch",bridge.epoch());}
        return object({{"apiVersion",apiVersion},{"clientId",client},{"requestId",requestId},{"command",name},{"arguments",args}});
    }
    Json call(const char* name,Json args=object({}),juce::String client="fixture"){auto p=bridge.post(request(name,args,client));bridge.pump(8);return p->wait(std::chrono::milliseconds(1));}
    Json terminal(const Json& pending)
    {
        good(pending);const auto op=pending["data"]["operation_id"];
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        do{bridge.pump();auto status=call("get_operation",object({{"operation_id",op}}));good(status);if(status["data"]["status"].toString()=="completed")return status["data"]["result"];std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(std::chrono::steady_clock::now()<end);throw std::runtime_error("Operation timeout");
    }
    Json create(const char* name="Piano"){auto r=call("create_midi_track",object({{"name",name}}));good(r);return r["data"]["id"];}
};
}
#include "Hotfix1McpCases.h"
#include "C310McpCases.h"
#include "C310Hotfix3Cases.h"
namespace
{
void arranger(Environment& e)
{
    check(e.engine->prepare(48000),"Arranger bridge audio");std::array<float,256> l{},rr{};
    auto render=[&](int count=1){for(int i=0;i<count;++i)e.engine->render(l.data(),rr.data(),256);};
    auto ready=[&]{check(e.engine->waitForGraph(e.commands.snapshot().revision),"Arranger bridge graph");render();check(e.engine->telemetry().activeRevision==e.commands.snapshot().revision,"Arranger graph is actually active after an audio callback");};
    good(e.call("list_arranger_styles"));good(e.call("load_arranger_style",object({{"style_id","pop"}})));check(e.commands.execute(control::SetTempo{400}).ok(),"Bridge tempo fixture");ready();
    good(e.call("set_arranger_mode",object({{"enabled",true}})));good(e.call("set_arranger_chord_control_region",object({{"low",0},{"high",59},{"hold_last",true}})));good(e.call("set_arranger_variation",object({{"variation",1}})));good(e.call("set_arranger_part_volume",object({{"part",1},{"volume",.7}})));good(e.call("set_arranger_volume",object({{"volume",.8}})));ready();
    auto file=e.root/"arranger.sf2";sfFixtures::write(file,sfFixtures::font(false,{}));auto font=e.commands.execute(control::SessionTransaction{{control::LoadSoundFont{file,"Arranger font"}}});check(font.ok(),"Arranger font fixture");ready();
    good(e.call("set_arranger_part_instrument",object({{"part",1},{"soundfont_id",id(font.id)},{"bank",0},{"program",0}})));ready();
    check(e.call("set_arranger_part_instrument",object({{"part",1},{"soundfont_id",id(font.id)},{"bank",999},{"program",127}}))["code"].toString()=="not_ready","Arranger shares prepared-preset validation");
    auto stale=e.request("set_arranger_variation",object({{"variation",2}}));good(e.call("set_arranger_variation",object({{"variation",0}})));auto staleTicket=e.bridge.post(stale);e.bridge.pump();check(staleTicket->wait()["code"].toString()=="stale_revision","Arranger edits reject stale revisions");ready();
    good(e.call("get_arranger_status"));good(e.call("get_arranger_chord"));
    good(e.call("arranger_sync_start"));render();for(int pitch:{48,52,55})check(e.commands.sendLiveMidi(0,0x90,pitch,100,1),"Bridge chord input");render(3);check(e.commands.arrangerStatus().running,"MCP sync starts on chord");
    good(e.call("arranger_stop"));render(3);good(e.call("arranger_start"));render(3);
    for(const auto* name:{"arranger_trigger_intro","arranger_trigger_fill","arranger_trigger_break"}){good(e.call(name));render(140);}
    good(e.call("arranger_trigger_ending"));render(260);check(!e.commands.arrangerStatus().running,"MCP ending stops");
    good(e.call("arranger_record_start"));render(300);good(e.call("arranger_record_stop"));render(3);auto committed=e.call("commit_arranger_to_midi");good(committed);check(int(committed["data"]["generated_notes"])>0,"MCP returns actual committed note counts");render(3);good(e.call("discard_arranger_take"));render();
    check(!bool(e.call("load_arranger_style",object({{"style_id","../escape"}}))["ok"]),"No style path traversal");
    auto policy=e.bridge.policy();policy.allowEdit=false;e.bridge.setPolicy(policy);check(!bool(e.call("arranger_start")["ok"]),"Arranger edit permission enforced");
    good(e.call("get_arranger_status"));
}
void keyboard(Environment& e)
{
    auto zone=e.call("create_keyboard_zone",object({{"name","Piano"}}));good(zone);auto first=zone["data"]["id"];
    good(e.call("create_keyboard_zone",object({{"name","Strings"}})));
    good(e.call("set_keyboard_mode",object({{"enabled",true}})));
    good(e.call("update_keyboard_zone",object({{"zone_id",first},{"transpose",12},{"volume",.75},{"velocity_curve",1}})));
    good(e.call("set_keyboard_split",object({{"note",60}})));
    auto list=e.call("list_keyboard_zones");good(list);check(list["data"]["items"].size()==2,"Two zones listed");
    good(e.call("get_keyboard_performance_status"));
    auto replay=e.request("update_keyboard_zone",object({{"zone_id",first},{"pan",.25}}));auto initial=e.bridge.post(replay);e.bridge.pump();good(initial->wait());const auto revision=e.commands.snapshot().revision;auto duplicate=e.bridge.post(replay);e.bridge.pump();good(duplicate->wait());check(e.commands.snapshot().revision==revision,"Performance request ID is idempotent");
    // Use unique library names; no arbitrary external file path is accepted.
    auto name="Keyboard QA "+juce::Uuid().toString();
    good(e.call("save_performance_preset",object({{"name",name}})));
    good(e.call("list_performance_presets"));
    good(e.call("duplicate_performance_preset",object({{"name",name},{"new_name",name+" copy"}})));
    good(e.call("rename_performance_preset",object({{"name",name+" copy"},{"new_name",name+" renamed"}})));
    good(e.call("load_performance_preset",object({{"name",name}})));
    auto invalid=e.call("save_performance_preset",object({{"name","../escape"}}));check(!bool(invalid["ok"]),"Preset traversal denied");
    good(e.call("delete_keyboard_zone",object({{"zone_id",first}})));check(e.commands.tracks().items.size()==2,"Zone removal preserves DAW tracks");
    auto stale=e.request("set_keyboard_mode",object({{"enabled",false}}));good(e.call("set_keyboard_mode",object({{"enabled",false}})));auto pending=e.bridge.post(stale);e.bridge.pump();check(!bool(pending->wait()["ok"]),"Performance stale revision rejected");
    auto externalPolicy=e.bridge.policy();externalPolicy.allowExternal=false;e.bridge.setPolicy(externalPolicy);check(!bool(e.call("save_performance_preset",object({{"name","Denied external"}}))["ok"]),"Performance library external permission enforced");
    auto wrongEpoch=e.request("set_keyboard_mode",object({{"enabled",true}}));wrongEpoch["arguments"].getDynamicObject()->setProperty("bridge_epoch","expired");auto staleEpoch=e.bridge.post(wrongEpoch);e.bridge.pump();check(!bool(staleEpoch->wait()["ok"]),"Performance bridge epoch enforced");
    auto policy=e.bridge.policy();policy.allowEdit=false;e.bridge.setPolicy(policy);check(!bool(e.call("create_keyboard_zone",object({{"name","Denied"}}))["ok"]),"Performance edit policy enforced");
}
#include "StyleBridgeCases.h"
#include "AutomationEditingBridgeCases.h"
void schema()
{
    {std::ifstream file(OPENDAW_PRE_AUTOMATION_SCHEMAS);std::string bytes((std::istreambuf_iterator<char>(file)),{});Json frozen;check(juce::JSON::parse(bytes,frozen).wasOk() && frozen.getDynamicObject()->getProperties().size()==112,"112 automation baseline schemas");for(const auto& item:frozen.getDynamicObject()->getProperties()){const auto* current=tool(item.name.toString());check(current && encode(current->schema)==encode(item.value),"All prior automation tool schemas preserved");}}
    check(tools().size()>=322,"All 322 C3.9 tools retained; full definitions frozen by c310_schema");
    {std::ifstream baseline(OPENDAW_PRE_REMOVAL_SCHEMAS);std::string bytes((std::istreambuf_iterator<char>(baseline)),{});Json frozen;check(juce::JSON::parse(juce::String::fromUTF8(bytes.c_str()),frozen).wasOk(),"Read all 108 pre-removal schemas");check(frozen.getDynamicObject()->getProperties().size()==108,"All published tool names captured");int retired=0;for(const auto& property:frozen.getDynamicObject()->getProperties()){const auto* current=tool(property.name.toString());check(current&&encode(current->schema)==encode(property.value),"Published MCP schema preserved: "+property.name.toString().toStdString());if(retiredLightGuideTool(current->name)){++retired;check(current->description.startsWith("NOT SUPPORTED:"),"Retired descriptors explicitly marked");}}check(retired==4 && tools().size()-retired>=318,"Exactly four disabled LED tools; all previous musical/DAW tools retained");}
    {std::ifstream baseline(OPENDAW_SCHEMA_BASELINE);std::string bytes((std::istreambuf_iterator<char>(baseline)),{});Json frozen;check(juce::JSON::parse(juce::String::fromUTF8(bytes.c_str()),frozen).wasOk(),"Read installed-release schema baseline");check(frozen.getDynamicObject()->getProperties().size()==89,"89 frozen schemas");for(const auto& property:frozen.getDynamicObject()->getProperties()){const auto* original=tool(property.name.toString());check(original&&encode(original->schema)==encode(property.value),"Original MCP parameter schema preserved: "+property.name.toString().toStdString());}}
    check(tools().size()>=45&&encode(toolList()).getNumBytesAsUTF8()<maxMessageBytes,"Real bounded tool schemas");std::set<juce::String> names;
    for(const auto& t:tools()){check(names.insert(t.name).second,"Unique tool names");check(!bool(t.schema["additionalProperties"]),"Strict schemas");}
    auto* create=tool("create_midi_track");check(validate(*create,object({{"name","Piano"}})).isNotEmpty(),"Writes require revision, epoch and request ID");
    check(validate(*tool("get_transport"),object({{"approved",true}})).isNotEmpty(),"Client cannot assert consent");
    check(validate(*tool("get_midi_clip_notes"),object({{"clip_id",1}})).isNotEmpty(),"IDs cannot be imprecise JSON numbers");
    std::uint64_t n{};check(unsignedId(Json("18446744073709551615"),n)&&n==UINT64_MAX&&id(n).toString()=="18446744073709551615","Full uint64 decimal IDs");check(!unsignedId(Json("18446744073709551616"),n)&&!unsignedId(Json("-1"),n)&&!unsignedId(Json("01"),n),"No overflow or noncanonical IDs");
    Json parsed;check(!decode(juce::String::repeatedString("{\"x\":",40)+"0"+juce::String::repeatedString("}",40),parsed),"Bound nesting");check(!decode(juce::String::repeatedString(" ",int(maxMessageBytes+1)),parsed),"Bound message size");
}
void exportMetadata(Environment& e)
{
    const auto track=e.create("Piano");
    e.bridge.setPolicy({true,false,false,false,e.root});
    check(e.call("set_song_metadata",object({{"title","Denied"}}))["code"]==Json("permission_denied"),"Metadata requires Edit grant");
    good(e.call("get_song_metadata"));good(e.call("get_export_formats"));
    e.bridge.setPolicy({true,true,false,true,e.root});
    const auto title=juce::String::fromUTF8("Gr\xc3\xbc\xc3\x9f" "e \xe5\xa4\x9c");
    good(e.call("set_song_metadata",object({{"title",title},{"artist","QA"},{"comment",juce::String::repeatedString("x",16000)}})));
    auto metadata=e.call("get_song_metadata");good(metadata);check(metadata["data"]["title"]==Json(title) && metadata["data"]["truncated_fields"].size()==1,"UTF8 and explicit bounded truncation");
    auto page=e.call("get_song_metadata",object({{"field","comment"},{"offset",12000},{"limit",4000}}));good(page);check(page["data"]["value"].toString().length()==4000 && page["data"]["next_offset"].isVoid(),"Long field can be read completely");
    good(e.call("undo"));check(e.commands.songMetadata().title.empty(),"Metadata undo through bridge");good(e.call("redo"));check(!e.commands.songMetadata().title.empty(),"Metadata redo through bridge");
    auto formats=e.call("get_export_formats");good(formats);check(formats["data"]["formats"].size()==3 && bool(formats["data"]["formats"][2]["available"]),"Actual encoder availability");
    auto tracks=e.call("list_exportable_tracks",object({{"limit",1}}));good(tracks);check(tracks["data"]["items"].size()==1,"Bounded stem track list");
    good(e.call("set_loop_region",object({{"in_tick",0},{"out_tick",1920}})));
    const auto destination=e.root/("stems-"+juce::Uuid().toString().toStdString());
    auto args=object({{"path",pathText(destination)},{"format","flac"},{"region",true},{"track_ids",array()},{"processing","track"}});args["track_ids"].getArray()->add(track);
    auto outside=juce::JSON::parse(encode(args));outside.getDynamicObject()->setProperty("path",pathText(e.root.parent_path()/"outside-stems"));check(e.call("export_stems",outside)["code"]==Json("path_denied"),"Stem directory confined to approved root");
    const auto started=e.call("export_stems",args);good(started);const auto operation=started["data"]["operation_id"];
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);Json status;
    do{e.bridge.pump();status=e.call("get_export_status",object({{"operation_id",operation}}));good(status);if(status["data"]["status"]!=Json("running"))break;std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(std::chrono::steady_clock::now()<deadline);
    check(status["data"]["status"]==Json("completed") && status["data"]["files"].size()==1 && std::filesystem::is_directory(destination),"Actual atomic FLAC stem job terminal state");
    check(encode(status).contains(pathText(e.root))==false,"Status does not expose private root");e.commands.shutdownAudioExport();
}
void tracks(Environment& e)
{
    const auto piano=e.create();auto audio=e.call("create_audio_track",object({{"name","Audio"}}));good(audio);check(audio["data"]["id"].toString()!=piano.toString(),"Stable distinct IDs");
    good(e.call("rename_track",object({{"track_id",piano},{"name",juce::String::fromUTF8("Klavier \xC3\x84 \xE2\x99\xAA")}})));
    for(auto item:{std::pair{"set_track_mute",Json(true)},{"set_track_solo",Json(true)},{"set_track_volume",Json(.75)},{"set_track_pan",Json(-.5)}})good(e.call(item.first,object({{"track_id",piano},{"value",item.second}})));
    auto t=e.call("get_track",object({{"track_id",piano}}));good(t);check(bool(t["data"]["mute"])&&bool(t["data"]["solo"])&&double(t["data"]["volume"])==.75&&double(t["data"]["pan"])==-.5,"Mixer values match model");
    auto list=e.call("list_tracks",object({{"limit",1}}));good(list);check(list["data"]["items"].size()==1&&int(list["data"]["next_offset"])==1,"Bounded track page");
    good(e.call("undo"));check(e.commands.tracks().items[0].mixer.pan==0,"Actual history undo");good(e.call("redo"));check(e.commands.tracks().items[0].mixer.pan==-.5,"Actual history redo");
}
void editMidi(Environment& e)
{
    auto track=e.create();auto clip=e.call("create_midi_clip",object({{"track_id",track},{"name","Verse"},{"bar",1},{"length_ticks",3840}}));good(clip);auto clipId=clip["data"]["id"];
    good(e.call("add_midi_note",object({{"clip_id",clipId},{"pitch",60},{"start_tick",0},{"length_ticks",960},{"velocity",100},{"channel",3}})));
    auto notes=e.call("get_midi_clip_notes",object({{"clip_id",clipId}}));good(notes);check(notes["data"]["items"].size()==1,"Note created");auto note=notes["data"]["items"][0];check(int(note["channel"])==3,"MIDI channel preserved");
    good(e.call("set_midi_note_velocity",object({{"clip_id",clipId},{"note_id",note["id"]},{"velocity",80}})));check(e.commands.notes(numberIdForTest(clipId)).items[0].velocity==80,"Velocity changes model");
    good(e.call("remove_midi_note",object({{"clip_id",clipId},{"note_id",note["id"]}})));check(e.commands.snapshot().noteCount==0,"Note deleted");good(e.call("undo"));check(e.commands.snapshot().noteCount==1,"Delete undo");
    auto missing=e.call("set_midi_note_velocity",object({{"clip_id",clipId},{"note_id","999999"},{"velocity",80}}));check(missing["code"].toString()=="not_found","Missing note bounded error");
}
void markers(Environment& e)
{
    auto m=e.call("add_marker",object({{"name","Refrain"},{"bar",17}}));good(m);auto mid=m["data"]["id"];check(e.commands.markers().items[0].tick==61440,"Bar 17 mapped to exact tick");
    good(e.call("rename_marker",object({{"marker_id",mid},{"name","Chorus"}})));good(e.call("move_marker",object({{"marker_id",mid},{"tick",7680}})));good(e.call("jump_to_marker",object({{"marker_id",mid}})));
    auto list=e.call("list_markers");good(list);check(list["data"]["items"][0]["timecode"].toString()==juce::String(e.commands.timecode(7680)),"Marker timecode uses active map");
    good(e.call("delete_marker",object({{"marker_id",mid}})));check(e.commands.markers().items.empty(),"Marker removed");good(e.call("undo"));check(e.commands.markers().items[0].name=="Chorus","Marker restored");
}
void permissions(Environment& e)
{
    e.bridge.setPolicy({true,false,false,false,{}});auto denied=e.call("create_midi_track",object({{"name","Denied"}}));check(denied["code"].toString()=="permission_denied"&&e.commands.snapshot().trackCount==0,"Read-only by policy");good(e.call("get_project_info"));
    e.bridge.setPolicy({true,true,false,false,{}});e.create();check(e.call("new_project")["code"].toString()=="permission_denied","Discard needs destructive grant");
    check(e.call("save_project_as",object({{"path","C:\\private.opendaw"}}))["code"].toString()=="permission_denied","Filesystem needs external grant");
    auto forged=e.request("play");forged["arguments"].getDynamicObject()->setProperty("approved",true);auto ticket=e.bridge.post(forged);check(ticket->ready()&&ticket->wait()["code"].toString()=="invalid_request","Untrusted claimed consent rejected");
    auto queued=e.bridge.post(e.request("play"));e.bridge.setPolicy({});check(queued->wait()["code"].toString()=="permissions_changed","Disable cancels queued commands");check(e.bridge.post(e.request("get_transport"))->wait()["code"].toString()=="bridge_disabled","Disable closes endpoint");
}
void automationCurves(Environment& e)
{
    auto types=e.call("get_automation_curve_types");good(types);check(types["data"]["items"].size()==6,"Six curve descriptors");
    const auto track=e.commands.execute(control::AddTrack{model::TrackKind::midi,"Curves"}).id;
    const auto first=e.commands.execute(control::MixerTransaction{{control::AddAutomationPoint{track,model::AutomationTarget::volume,0,0}}}).id;
    const auto last=e.commands.execute(control::MixerTransaction{{control::AddAutomationPoint{track,model::AutomationTarget::volume,960,1}}}).id;
    auto args=object({{"channel_id",id(track)},{"target",0},{"first_point_id",id(first)},{"last_point_id",id(last)},{"curve_type",4}});
    auto policy=e.bridge.policy();policy.allowEdit=false;e.bridge.setPolicy(policy);check(!bool(e.call("set_automation_segment_curve",args)["ok"]),"Curve edit permission enforced");
    policy.allowEdit=true;e.bridge.setPolicy(policy);auto request=e.request("set_automation_segment_curve",args,"fixture","curve-once");auto pending=e.bridge.post(request);e.bridge.pump();good(pending->wait());const auto revision=e.commands.snapshot().revision;
    pending=e.bridge.post(request);e.bridge.pump();good(pending->wait());check(e.commands.snapshot().revision==revision,"Curve request retry idempotent");
    auto segment=e.call("get_automation_segment",object({{"channel_id",id(track)},{"target",0},{"first_point_id",id(first)}}));good(segment);check(int(segment["data"]["curve_type"])==4&&segment["data"]["last_point_id"].toString()==id(last).toString(),"Stable segment readback");
    auto list=e.call("list_automation_segments",object({{"channel_id",id(track)},{"target",0},{"limit",1},{"revision",id(revision)}}));good(list);check(list["data"]["items"].size()==1,"Bounded segment list");
    good(e.call("undo"));check(e.commands.automationPoints(track,model::AutomationTarget::volume).items.front().curveType==model::AutomationCurveType::linear,"MCP curve undo");good(e.call("redo"));check(e.commands.snapshot().dirty,"MCP curve modified status");
    auto stale=e.request("set_automation_segment_curve",args);check(e.commands.execute(control::SetTempo{137}).ok(),"Concurrent edit");pending=e.bridge.post(stale);e.bridge.pump();check(pending->wait()["code"].toString()=="stale_revision","Curve revision conflict");
    auto old=e.request("set_automation_segment_curve",args);e.bridge.setPolicy(e.bridge.policy());pending=e.bridge.post(old);e.bridge.pump();check(pending->wait()["code"].toString()=="stale_epoch","Curve bridge epoch");
    auto info=e.call("get_application_info");good(info);check(int(info["data"]["project_format"])==int(control::projectFormatVersion) && info["data"]["compatible_formats"]==Json("1-"+juce::String(control::projectFormatVersion)),"Actual current project format and supported readers reported");
}
void conflicts(Environment& e)
{
    auto first=e.request("create_midi_track",object({{"name","First"}}),"one");auto stale=e.request("create_midi_track",object({{"name","Stale"}}),"one");auto a=e.bridge.post(first);auto b=e.bridge.post(stale);e.bridge.pump();good(a->wait());check(b->wait()["code"].toString()=="stale_revision","Same revision edits serialized without lost update");
    check(e.call("create_midi_track",object({{"name","Other"}}),"two")["code"].toString()=="writer_conflict","Single writer enforced");good(e.call("get_project_info",object({}),"two"));
    auto oldEpoch=e.request("play",object({}),"one");auto policy=e.bridge.policy();e.bridge.setPolicy(policy);auto ticket=e.bridge.post(oldEpoch);e.bridge.pump();check(ticket->wait()["code"].toString()=="stale_epoch","Permission reset invalidates old intents");
}
void idempotency(Environment& e)
{
    auto request=e.request("create_midi_track",object({{"name","Once"}}),"fixture","unique-once");auto p=e.bridge.post(request);e.bridge.pump();good(p->wait());
    p=e.bridge.post(request);e.bridge.pump();good(p->wait());check(e.commands.snapshot().trackCount==1,"Interrupted write retry returns cached result without reapplying");
    request["arguments"].getDynamicObject()->setProperty("name","Forged");p=e.bridge.post(request);e.bridge.pump();check(p->wait()["code"].toString()=="request_id_conflict","Different payload cannot reuse ID");
    for(int i=0;i<130;++i)good(e.call("set_tempo",object({{"bpm",100+i%2}})));
    request["arguments"].getDynamicObject()->setProperty("name","Once");p=e.bridge.post(request);e.bridge.pump();check(p->wait()["code"].toString()=="request_expired"&&e.commands.snapshot().trackCount==1,"Evicted results retain replay tombstone");
}
void queue(Environment& e)
{
    std::vector<std::shared_ptr<Pending>> pending;for(std::size_t i=0;i<maxQueueSize;++i)pending.push_back(e.bridge.post(e.request("get_transport")));
    auto overflow=e.bridge.post(e.request("get_transport"));check(overflow->wait()["code"].toString()=="queue_full","Exact bounded overflow");pending[0]->cancel();e.bridge.pump(8);check(pending[0]->wait()["code"].toString()=="cancelled","Queued cancellation");while(!pending.back()->ready())e.bridge.pump(8);good(pending.back()->wait());
    auto expired=e.bridge.post(e.request("create_midi_track",object({{"name","Expired"}})),std::chrono::milliseconds(1));std::this_thread::sleep_for(std::chrono::milliseconds(3));e.bridge.pump();check(expired->wait()["code"].toString()=="cancelled"&&e.commands.snapshot().trackCount==0,"Deadline prevents delayed mutation");
}
void files(Environment& e)
{
    e.create();auto target=e.root/std::filesystem::u8path("Song-\xC3\x84.opendaw");std::filesystem::remove(target);auto path=pathText(target);
    good(e.terminal(e.call("save_project_as",object({{"path",path}}))));check(std::filesystem::is_regular_file(target)&&!e.commands.snapshot().dirty,"Async save + clean marker");
    auto read=e.call("get_project_info");check(!encode(read).contains("Users")&&!encode(read).contains("Downloads"),"State omits private paths");
    auto policy=e.bridge.policy();policy.allowDestructive=false;e.bridge.setPolicy(policy);auto denied=e.terminal(e.call("save_project_as",object({{"path",path}})));check(denied["code"].toString()=="overwrite_denied","Existing file not overwritten");
    auto outside=e.terminal(e.call("save_project_as",object({{"path",juce::String((e.root.parent_path()/"outside.opendaw").string())}})));check(outside["code"].toString()=="path_denied","Traversal outside allow root denied");
    good(e.call("rename_track",object({{"track_id",id(e.commands.tracks().items[0].id)},{"name","Changed"}})));auto blocked=e.call("open_project",object({{"path",path}}));check(blocked["code"].toString()=="permission_denied","Dirty open cannot silently discard");
    policy.allowDestructive=true;e.bridge.setPolicy(policy);good(e.terminal(e.call("open_project",object({{"path",path}}))));check(e.commands.tracks().items[0].name=="Piano"&&!e.commands.snapshot().dirty,"Actual project reopened with saved ID/name");
    auto pending=e.call("open_project",object({{"path",path}}));good(pending);e.create("Concurrent");auto stale=e.terminal(pending);check(stale["code"].toString()=="stale_revision"&&e.commands.snapshot().trackCount==2,"Late load cannot replace intervening edit");
    // Starting capture changes dirty state without committing a new revision.
    // A load prepared while clean must recheck discard permission at commit.
    const auto capturePath=e.root/"capture-boundary.opendaw";std::filesystem::remove(capturePath);
    good(e.terminal(e.call("save_project_as",object({{"path",pathText(capturePath)}}))));
    policy.allowDestructive=false;e.bridge.setPolicy(policy);
    check(e.engine->prepare(48000)&&e.engine->waitForGraph(e.commands.snapshot().revision),"Prepare capture-race graph");
    // The graph worker publishes a pending graph. Only a real audio callback
    // adopts it and updates telemetry; render(...,0) does not enter a segment.
    std::array<float,64> left{},right{};e.engine->render(left.data(),right.data(),64);
    const auto recordingTrack=e.commands.tracks().items[0].id;e.commands.setMidiInputRoute(recordingTrack,true);check(e.commands.execute(control::SetRecordArm{recordingTrack,1}).ok(),"Arm existing track");
    check(e.commands.midiRecordingStatus().ready,"Capture fixture has an adopted graph and a ready input route");
    const auto beforeCapture=e.commands.snapshot().revision;auto loading=e.call("open_project",object({{"path",pathText(capturePath)}}));good(loading);
    check(e.commands.execute(control::Record{}).ok()&&e.commands.snapshot().dirty&&e.commands.snapshot().revision==beforeCapture,"Capture starts without a project revision change");
    auto refused=e.terminal(loading);check(refused["code"].toString()=="permission_denied"&&e.commands.midiRecordingStatus().recording,"Late project load must preserve capture and recheck destructive permission");
    check(e.commands.execute(control::Stop{}).ok(),"Stop retained capture normally");
}
void germanUtf8(Environment& e)
{
    const juce::String glyphs(u8"äöü ÄÖÜ ß");
    auto transmit=[&](const char* command,Json arguments)
    {
        const auto request=e.request(command,arguments);const auto wire=encode(request);
        Json decoded;check(decode(wire,decoded),"German MCP request decodes");
        check(encode(decoded)==wire,"German MCP JSON roundtrip is byte-exact");
        auto pending=e.bridge.post(decoded);e.bridge.pump(8);return pending->wait(std::chrono::milliseconds(1));
    };
    auto policy=e.bridge.policy();policy.allowEdit=false;e.bridge.setPolicy(policy);
    check(transmit("create_midi_track",object({{"name",juce::String(u8"Flöte")}}))["code"]==Json("permission_denied"),"German input cannot bypass read-only policy");
    check(e.commands.snapshot().trackCount==0,"denied Unicode request has no side effects");
    policy.allowEdit=true;e.bridge.setPolicy(policy);
    for(const auto* name:{u8"Flöte",u8"Hörner",u8"Klaviergröße"})
        good(transmit("create_midi_track",object({{"name",juce::String(name)}})));
    good(transmit("set_song_metadata",object({{"title",juce::String(u8"Frühling-Cluster ")+glyphs}})));
    const auto target=e.root/std::filesystem::path(u8"Frühling-Cluster.opendaw");
    std::filesystem::remove(target);
    good(e.terminal(transmit("save_project_as",object({{"path",pathText(target)}}))));
    good(transmit("rename_track",object({{"track_id",id(e.commands.tracks().items[0].id)},{"name","Changed"}})));
    good(e.terminal(transmit("open_project",object({{"path",pathText(target)}}))));
    const auto tracks=e.commands.tracks().items;
    check(tracks.size()==3 && tracks[0].name==juce::String(u8"Flöte").toStdString()
        && tracks[1].name==juce::String(u8"Hörner").toStdString()
        && tracks[2].name==juce::String(u8"Klaviergröße").toStdString(),"MCP save/open retains all German track names");
    check(e.commands.songMetadata().title==(juce::String(u8"Frühling-Cluster ")+glyphs).toStdString(),"MCP save/open retains all seven characters in song title");
    policy.allowEdit=false;e.bridge.setPolicy(policy);
    check(transmit("rename_track",object({{"track_id",id(tracks[0].id)},{"name",glyphs}}))["code"]==Json("permission_denied"),"revocation still blocks German MCP input");
}
void soundfont(Environment& e)
{
    const auto font=e.root/"fixture.sf2";sfFixtures::write(font,sfFixtures::font(false,{}));check(e.commands.configureDefaultSoundFont({},font),"Prepare fixture default");
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(e.commands.defaultSoundFont().phase==control::DefaultFontPhase::loading&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(e.commands.defaultSoundFont().bank!=nullptr,"Default ready");
    auto t=e.create();good(e.call("assign_soundfont_instrument",object({{"track_id",t},{"font_id","0"},{"bank",0},{"program",0}})));check(e.commands.tracks().items[0].instrument.kind==model::InstrumentKind::soundFont&&e.commands.soundFonts().items.size()==1,"Default creates concrete project reference atomically");
    good(e.call("undo"));check(e.commands.soundFonts().items.empty(),"Reference and assignment undo together");good(e.call("redo"));
    good(e.call("list_soundfont_presets",object({{"limit",1}})));auto status=e.call("get_default_soundfont_status");good(status);check(!encode(status).contains(e.root.string()),"SoundFont status does not expose full directory");
}
void transport(Environment& e)
{
    good(e.call("set_tempo",object({{"bpm",120.0}})));good(e.call("play"));check(e.commands.snapshot().playing,"Existing transport plays");good(e.call("stop"));check(!e.commands.snapshot().playing,"Existing transport stops");good(e.call("set_song_position",object({{"tick",3840}})));good(e.call("get_transport"));good(e.call("get_tempo_map"));good(e.call("get_time_signature_map"));
    auto bad=e.request("set_tempo",object({{"bpm",10}}));check(e.bridge.post(bad)->wait()["code"].toString()=="invalid_request","Tempo range validation before control");
    auto state=e.call("get_transport")["data"];
    check(bool(state["auto_stop_at_out"]) && !bool(state["out_marker_set"]) && !bool(state["recording"])
        && state["last_stop_reason"]==Json("requested"),"Transport exposes stop reason and default preference");
    good(e.call("set_auto_stop_at_out",object({{"enabled",false}})));
    good(e.call("set_loop_region",object({{"in_tick",0},{"out_tick",7680}})));
    state=e.call("get_transport")["data"];
    check(!bool(state["auto_stop_at_out"]) && bool(state["out_marker_set"]) && double(state["out_tick"])==7680,
        "MCP sets auto stop and observes configured bounds");
    const auto track=numberIdForTest(e.create("Transport stop PCM"));
    const auto clip=e.commands.execute(control::AddMidiClip{track,{1,1,0},3840});
    check(clip.ok() && e.commands.execute(control::CreateNotes{clip.id,{{60,0,3200,110,1}}}).ok(),"MCP stop MIDI fixture");
    check(e.engine->prepare(48000) && e.engine->waitForGraph(e.commands.snapshot().revision),"MCP stop engine ready");
    good(e.call("set_song_position",object({{"tick",0}})));good(e.call("play"));
    std::array<float,256> left{},right{};
    for(int n=0;n<4;++n)e.engine->render(left.data(),right.data(),int(left.size()));
    check(e.engine->telemetry().peakLeft>.01f,"MCP play produces real PCM");
    good(e.call("stop"));
    check(e.call("get_transport")["data"]["stop"]["status"]==Json("pending"),"MCP reports a pending audio boundary");
    e.engine->render(left.data(),right.data(),int(left.size()));
    const auto stop=e.call("get_transport")["data"]["stop"];
    check(stop["status"]==Json("applied") && int(stop["active_notes_at_stop"])==1
          && double(stop["active_notes"])==0 && double(stop["output_peak"])==0,
          "MCP reports cleared notes and actual output after the audio boundary");
    check(std::all_of(left.begin(),left.end(),[](float sample){return sample==0;}) &&
          std::all_of(right.begin(),right.end(),[](float sample){return sample==0;}),"MCP Stop silences both PCM channels");

    good(e.call("set_auto_stop_at_out",object({{"enabled",true}})));
    good(e.call("set_loop_region",object({{"in_tick",0},{"out_tick",1506}})));
    check(e.engine->waitForGraph(e.commands.snapshot().revision),"MCP OUT graph ready");
    good(e.call("set_song_position",object({{"tick",1500}})));
    good(e.call("play"));
    e.engine->render(left.data(),right.data(),int(left.size()));
    state=e.call("get_transport")["data"];
    check(!bool(state["playing"]) && double(state["tick"])==1506
          && state["last_stop_reason"]==Json("out_marker") && state["stop"]["status"]==Json("applied"),
          "MCP Play stops exactly at OUT through the central audio stop");
    check(int(state["stop"]["active_notes_at_stop"])==1 && double(state["stop"]["active_notes"])==0
          && left.back()==0 && right.back()==0,"MCP auto-stop clears a note held across OUT");
}
void projectSwitch(Environment& e)
{
    auto policy=e.bridge.policy();policy.allowDestructive=false;policy.sessionGate=true;policy.writeMode=2;e.bridge.setPolicy(policy);
    auto send=[&](const char* name)
    {
        auto raw=e.request(name);
        raw.getDynamicObject()->setProperty("session",object({{"token",juce::String::repeatedString("a",64)},
            {"name","Project switch QA"},{"readOnly",false}}));
        auto pending=e.bridge.post(raw,std::chrono::seconds(3),42);e.bridge.pump();return pending->wait();
    };
    auto grantMusic=[&]
    {
        good(send("get_project_info"));
        const auto session=e.bridge.mcpPermissionStatus()["sessions"][0]["id"].toString();
        check(e.bridge.grantMcpProfile(session,McpProfile::music,0,0,false,false),"User authorizes music profile");
    };
    check(send("new_project")["code"]==Json("permission_denied"),"No edit without a music grant");
    grantMusic();good(send("new_project"));
    check(e.commands.snapshot().trackCount==0 && !e.commands.snapshot().dirty,"Empty project replaced by normal edit permission");
    grantMusic();
    e.commands.setProjectFileBusy(true);
    check(send("new_project")["code"]==Json("busy") && e.commands.snapshot().trackCount==0,
        "Project switch is refused while the GUI owns a file job");
    e.commands.setProjectFileBusy(false);
    const auto track=e.commands.execute(control::AddTrack{model::TrackKind::midi,"Protected material"});check(track.ok(),"Create unsaved edits");
    grantMusic();check(send("song_new")["code"]==Json("permission_denied"),"Alias preserves dirty project");
    check(e.commands.snapshot().trackCount==1 && e.commands.snapshot().dirty,"Unsaved project survives denied switch");
    const auto path=e.root/("saved-"+juce::Uuid().toString().toStdString()+".opendaw");
    check(e.commands.execute(control::SaveProject{path}).ok(),"Save without exercising additional MCP file permissions");
    good(send("song_new"));check(e.commands.snapshot().trackCount==0 && std::filesystem::is_regular_file(path),
        "Clean saved project switches without altering the file");
    grantMusic();good(send("close_project"));
}
void sampleWorkflow(Environment& e)
{
    const auto nested=e.root/"nested";
    std::filesystem::create_directories(nested);
    const auto kick=nested/"Kick QA.wav",hat=nested/"HiHat QA.wav";
    fixtures::wave(kick,48000,1,std::vector<float>(8192,.125f));
    fixtures::wave(hat,48000,2,std::vector<float>(16384,.0625f));
    const auto sources=juce::Array<Json>{pathText(kick),pathText(hat)};
    const auto libraries=e.call("list_sample_libraries");good(libraries);
    const auto lib=libraries["data"]["items"][0]["library_id"];
    auto awaitIndex=[&]
    {
        for(int i=0;i<500;++i)
        {
            const auto response=e.call("get_sample_index_status");good(response);
            const auto status=response["data"]["status"].toString();
            if(status=="completed")return;
            check(status=="running",encode(response).toStdString());
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        throw std::runtime_error("Sample index operation timed out");
    };
    good(e.call("scan_sample_library",object({{"library_id",lib}})));awaitIndex();
    auto page=e.call("search_samples",object({{"library_id",lib},{"limit",1}}));good(page);
    check(page["data"]["items"].size()==1 && int(page["data"]["next_offset"])==1,"Sample pagination reports a continuation");
    page=e.call("search_samples",object({{"library_id",lib},{"category","kick"}}));good(page);
    check(page["data"]["items"].size()==1 && bool(page["data"]["items"][0]["category_estimated"]),"Nested WAV is indexed with estimated category");
    const auto sample=page["data"]["items"][0]["sample_id"];
    good(e.call("analyze_sample",object({{"library_id",lib},{"sample_id",sample}})));awaitIndex();
    const auto info=e.call("get_sample_info",object({{"library_id",lib},{"sample_id",sample}}));good(info);
    check(int(info["data"]["sample_rate"])==48000 && std::abs(double(info["data"]["rms"])-.125)<.001,
        "Indexed audio measurements reflect decoded PCM");

    check(e.engine->prepare(48000),"Prepare native sampler and SoundFont preview");
    const auto track=e.create("Native sampler QA");
    good(e.call("assign_sampler_instrument",object({{"track_id",track}})));
    good(e.call("set_sampler_settings",object({{"track_id",track},{"drumkit",true},{"voices",8}})));
    good(e.terminal(e.call("load_sampler_samples",object({{"track_id",track},{"paths",sources},{"first_note",36},{"one_shot",true}}))));
    const auto zones=e.call("list_sampler_zones",object({{"track_id",track}}));good(zones);
    check(zones["data"]["items"].size()==2 && int(zones["data"]["items"][1]["key_low"])==37,"Atomic native drum-mapping import");
    for(const auto& zone:*zones["data"]["items"].getArray())
        good(e.call("update_sampler_zone",object({{"track_id",track},{"zone_id",zone["zone_id"]},{"choke_group",1}})));
    const auto projectFile=e.root/("Sampler-"+juce::Uuid().toString().toStdString()+".opendaw");
    good(e.terminal(e.call("save_project_copy",object({{"path",pathText(projectFile)}}))));
    model::ProjectState restored;
    check(e.commands.snapshot().dirty && e.commands.snapshot().filePath.empty()
        && control::readProjectFile(projectFile,restored).ok() && restored.tracks[0].instrument.sampler.zones[1].chokeGroup==1,
        "Project copy retains the undisturbed working document and persists choke group");
    const auto clip=e.call("create_midi_clip",object({{"track_id",track},{"name","Drums"},{"bar",1},{"length_ticks",960}}));good(clip);
    good(e.call("add_midi_note",object({{"clip_id",clip["data"]["id"]},{"pitch",36},{"start_tick",0},{"length_ticks",1},{"velocity",127}})));
    check(e.engine->waitForGraph(e.commands.snapshot().revision),"Sampler graph prepared");
    std::array<float,256> left{},right{};
    good(e.call("play"));
    for(int i=0;i<8;++i)e.engine->render(left.data(),right.data(),256);
    check(std::any_of(left.begin(),left.end(),[](float x){return std::abs(x)>.01;}),"Native one-shot remains audible after MIDI note-off");
    good(e.call("stop"));e.engine->render(left.data(),right.data(),256);

    auto editorStatus=[&]{auto result=e.call("get_soundfont_editor");good(result);return result["data"];};
    auto awaitEditor=[&]
    {
        for(int i=0;i<500;++i)
        {
            const auto status=editorStatus();
            if(!bool(status["busy"]))
            {
                check(status["job_state"]==Json("completed"),encode(status).toStdString());return status;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        throw std::runtime_error("SoundFont editor operation timed out");
    };
    good(e.call("soundfont_import_samples",object({{"paths",sources},{"first_note",42},
        {"expected_editor_revision",editorStatus()["editor_revision"]}})));
    const auto sf=awaitEditor();
    check(int(sf["samples"])==2 && int(sf["instruments"])==1 && int(sf["presets"])==1,"Shared editor imported a drumkit atomically");
    const auto presets=e.call("get_soundfont_editor",object({{"section","presets"}}));good(presets);
    const auto preset=presets["data"]["items"][0]["id"];
    good(e.call("soundfont_editor_preview",object({{"action","prepare"},{"preset_id",preset},{"expected_editor_revision",sf["editor_revision"]}})));
    awaitEditor();e.engine->render(left.data(),right.data(),256);
    good(e.call("soundfont_editor_preview",object({{"action","note_on"},{"note",42},{"velocity",120},{"expected_editor_revision",sf["editor_revision"]}})));
    for(int i=0;i<3;++i)e.engine->render(left.data(),right.data(),256);
    check(std::any_of(left.begin(),left.end(),[](float x){return std::abs(x)>.001;}),"SoundFont preview emits audio through the existing engine");
    good(e.call("soundfont_editor_preview",object({{"action","stop"},{"expected_editor_revision",sf["editor_revision"]}})));
    const auto font=e.root/("Drums-"+juce::Uuid().toString().toStdString()+".sf2");
    good(e.call("soundfont_file",object({{"action","export"},{"path",pathText(font)},{"expected_editor_revision",sf["editor_revision"]}})));
    awaitEditor();
    const auto inspected=instruments::inspectSf2(font);
    check(inspected.status.ok() && inspected.presets.size()==1 && inspected.samples.size()==3,"Real SF2 round trip with mono and linked stereo samples");
}
void importSong(Environment& e)
{
    model::ProjectState source;model::Track track;track.id=source.nextId++;track.name="Two channels";model::MidiClip clip;clip.id=source.nextId++;clip.lengthTicks=7680;
    for(int channel:{3,4}){model::MidiNote note;note.id=source.nextId++;note.pitch=60+channel;note.channel=channel;note.lengthTicks=960;clip.notes.push_back(note);}track.clips.push_back(clip);source.tracks.push_back(track);source.tempoMap={{0,500000},{3840,750000}};
    const auto path=e.root/"fixture.mid";check(opendaw::midi::writeSmf(path,source,0,960).ok(),"Write real SMF fixture");e.create("Existing");
    good(e.terminal(e.call("import_midi_song",object({{"path",pathText(path)},{"import_maps",true}}))));check(e.commands.snapshot().trackCount==3&&e.commands.snapshot().noteCount==2&&e.commands.tempoMap().items.size()==2,"Async full SMF import splits channels, preserves existing track and maps");
    good(e.call("undo"));check(e.commands.snapshot().trackCount==1&&e.commands.snapshot().noteCount==0,"Entire import is one Undo step");good(e.call("redo"));check(e.commands.snapshot().trackCount==3,"Redo restores imported channels");
}
void cancelJobs(Environment& e)
{
    model::ProjectState source;const auto path=e.root/"cancel.opendaw";check(control::writeProjectFile(path,source,1).ok(),"Cancellation file fixture");e.create();
    const auto pending=e.call("open_project",object({{"path",pathText(path)}}));good(pending);
    good(e.call("cancel_operation",object({{"operation_id",pending["data"]["operation_id"]}})));
    const auto cancelled=e.terminal(pending);check(cancelled["code"].toString()=="cancelled"&&e.commands.snapshot().trackCount==1,"Prepared load cancelled without replacing project");
    auto other=e.call("get_operation",object({{"operation_id",pending["data"]["operation_id"]}}),"other-client");check(other["code"].toString()=="not_found","Operation handles are scoped to their controller");
}
void lifecycle(Environment& e)
{
    const auto file=e.root/"node-id";juce::String node;
    {Bridge first(e.commands,file);node=first.localNodeId();check(!juce::Uuid(node).isNull(),"Unique node UUID");}
    {Bridge second(e.commands,file);check(second.localNodeId()==node,"Persistent node identity without enabling network");}
    auto ticket=e.bridge.post(e.request("create_midi_track",object({{"name","Shutdown"}})));e.bridge.shutdown();check(ticket->ready()&&ticket->wait()["code"].toString()=="permissions_changed"&&e.commands.snapshot().trackCount==0,"Shutdown cancels queued writes before engine lifetime ends");
}
void ipc(Environment& e)
{
    auto raw=e.request("get_project_info");auto f=std::async(std::launch::async,[raw]{return localExchange(raw);});
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(f.wait_for(std::chrono::milliseconds(1))!=std::future_status::ready&&std::chrono::steady_clock::now()<end)e.bridge.pump();check(f.wait_for(std::chrono::milliseconds(1))==std::future_status::ready,"IPC completes while owner pumps");good(f.get());
    for(int i=0;i<8;++i){auto next=std::async(std::launch::async,[raw]{return localExchange(raw);});while(next.wait_for(std::chrono::milliseconds(1))!=std::future_status::ready)e.bridge.pump();good(next.get());}
   #if JUCE_WINDOWS
    auto pipe=CreateFileW(localEndpoint().toWideCharPointer(),READ_CONTROL,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);check(pipe!=INVALID_HANDLE_VALUE,"Inspect local pipe security");PACL dacl{};PSECURITY_DESCRIPTOR descriptor{};check(GetSecurityInfo(pipe,SE_KERNEL_OBJECT,DACL_SECURITY_INFORMATION,nullptr,nullptr,&dacl,nullptr,&descriptor)==ERROR_SUCCESS&&dacl&&dacl->AceCount==1,"Exactly one current-user ACL entry");LocalFree(descriptor);CloseHandle(pipe);
   #endif
    check(e.bridge.startMcpAccessPingListener(), "Restricted local access endpoint starts");
    e.bridge.setPolicy({});
    auto missing=localExchange(raw,100);
    check(missing["code"].toString()=="daw_unavailable","Clean error after DAW disconnect");
    e.bridge.setMcpSessionTimeoutMinutes(60);
    const auto idle = localExchange(object({{"command", "mcp_idle_policy"}}), 1000, LocalChannel::accessPing);
    good(idle);
    check(int(idle["data"]["minutes"]) == 60, "HTTP worker can read the live idle timeout with the normal bridge disabled");
    const auto rejected = localExchange(raw, 1000, LocalChannel::accessPing);
    check(rejected["code"].toString() == "invalid_request", "Access endpoint cannot dispatch other MCP commands");
    check(!e.bridge.takeMcpAccessPing().has_value(), "Rejected message does not request the dialog");
    const auto ping = localExchange(object({{"command", mcpAccessPingTool}}), 1000, LocalChannel::accessPing);
    good(ping);
    check(bool(ping["data"]["dialog_requested"]) && !bool(ping["data"]["session_registered"]),
        "Disabled bridge still requests the dialog without registering a session");
    const auto display = e.bridge.takeMcpAccessPing();
    check(display.has_value() && display->isEmpty() && !e.bridge.policy().enabled && !e.bridge.policy().allowEdit,
        "Taking the display request leaves bridge and write policy disabled");
    e.bridge.setPolicy({true,false,false,false,{}});
    auto again=std::async(std::launch::async,[raw]{return localExchange(raw);});while(again.wait_for(std::chrono::milliseconds(1))!=std::future_status::ready)e.bridge.pump();good(again.get());
}
void loopExport(Environment& e)
{
    const auto track=e.create();auto clip=e.call("create_midi_clip",object({{"track_id",track},{"name","Export"},{"bar",1},{"length_ticks",3840}}));good(clip);
    good(e.call("add_midi_note",object({{"clip_id",clip["data"]["id"]},{"pitch",60},{"start_tick",0},{"length_ticks",1920},{"velocity",100}})));
    good(e.call("set_loop_region",object({{"in_tick",0},{"out_tick",1920}})));good(e.call("set_loop_enabled",object({{"enabled",true}})));
    auto region=e.call("get_loop_region");good(region);check(double(region["data"]["out_tick"])==1920 && bool(region["data"]["loop_enabled"]),"Loop region commands");
    check(!bool(e.call("set_loop_region",object({{"in_tick",3000},{"out_tick",1000}}))["ok"]),"Invalid region not committed");
    const auto target=e.root/"bridge-export.wav";std::filesystem::remove(target);
    // This case checks the exact loop length, independently of the remembered
    // (now five-second by default) effect tail. Tail rendering has separate tests.
    auto arguments=object({{"path",pathText(target)},{"region",true},{"bits",24},{"sample_rate",48000},{"tail_seconds",0}});
    e.bridge.setPolicy({true,true,false,false,e.root});check(e.call("export_audio",arguments)["code"]==Json("permission_denied"),"External grant mandatory");
    e.bridge.setPolicy({true,true,false,true,e.root});auto outside=arguments;outside=juce::JSON::parse(encode(arguments));outside.getDynamicObject()->setProperty("path",pathText(e.root.parent_path()/"outside.wav"));check(e.call("export_audio",outside)["code"]==Json("path_denied"),"Outside root denied before export");
    auto started=e.call("export_audio",arguments);good(started);const auto operation=started["data"]["operation_id"];
    check(e.call("get_export_status",object({{"operation_id",operation}}),"foreign")["code"]==Json("not_found"),"Export handles scoped to creator");
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);Json status;
    do{e.bridge.pump();status=e.call("get_export_status",object({{"operation_id",operation}}));good(status);if(status["data"]["status"]!=Json("running"))break;std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(std::chrono::steady_clock::now()<end);
    if(status["data"]["status"]!=Json("completed") || status["data"]["frames"]!=id(48000))std::cerr<<"LOOP_EXPORT_ACTUAL "<<encode(status)<<std::endl;
    check(status["data"]["status"]==Json("completed") && status["data"]["frames"]==id(48000) && std::filesystem::exists(target),"Actual export completes with exact master mix length");
    started=e.call("export_audio",arguments);good(started);while(e.commands.audioExportStatus().running)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(!e.commands.audioExportStatus().result.ok && std::filesystem::exists(target),"No overwrite even without destructive grant");
    arguments.getDynamicObject()->setProperty("path",pathText(e.root/"cancelled-export.wav"));arguments.getDynamicObject()->setProperty("realtime_pacing",true);std::filesystem::remove(e.root/"cancelled-export.wav");
    started=e.call("export_audio",arguments);good(started);e.bridge.setPolicy({true,true,false,true,e.root});
    while(e.commands.audioExportStatus().running)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(e.commands.audioExportStatus().result.cancelled && !std::filesystem::exists(e.root/"cancelled-export.wav"),"Permission reconfiguration cancels staged export");
    check(e.call("get_export_status",object({{"operation_id",started["data"]["operation_id"]}}))["code"]==Json("not_found"),"Revoked handles expire");e.commands.shutdownAudioExport();
}
void realtime(Environment& e)
{
    check(e.engine->prepare(48000),"Prepare audio");e.create();check(e.engine->waitForGraph(e.commands.snapshot().revision),"Prepared graph");std::atomic<bool> stop{};auto producer=std::async(std::launch::async,[&]{while(!stop){auto p=e.bridge.post(e.request("get_transport"));(void)p->wait(std::chrono::milliseconds(5));}});
    std::array<float,256> l{},r{};auto before=diagnostics::realtimeViolations();double maximum{};
    for(int i=0;i<128;++i){e.bridge.pump();const auto start=std::chrono::steady_clock::now();fontRealtime=true;{diagnostics::RealtimeScope scope;e.engine->render(l.data(),r.data(),256);}fontRealtime=false;maximum=std::max(maximum,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());}
    stop=true;producer.get();check(fontAllocations==0&&fontFrees==0&&diagnostics::realtimeViolations()==before,"No RT heap or diagnostics/file I/O");check(maximum<1000.0*256/48000,"Audio callback stays within its 256-frame deadline while bridge requests are queued");std::cout<<"bridge_max_callback_ms="<<maximum<<'\n';
}
void clusterModel()
{
    auto n=cluster::localNode(juce::Uuid().toString());check(n.resources.cpuCores>0&&n.resources.totalRam>0&&n.resources.availableRam<=n.resources.totalRam,"Actual local system facts");check(n.plugins.empty()&&n.services.empty()&&!n.connected,"No invented installed plugins or remote services");auto json=cluster::serialize(n);cluster::Node copy;check(cluster::deserialize(json,copy)&&copy.id==n.id&&cluster::compatible(copy),"Node roundtrip and identity");json.getDynamicObject()->setProperty("protocolMajor",2);check(cluster::deserialize(json,copy)&&!cluster::compatible(copy),"Protocol conflict represented");json.getDynamicObject()->setProperty("totalRam","18446744073709551616");check(!cluster::deserialize(json,copy),"RAM overflow rejected");
    check(cluster::heartbeatStatus(true,1000,500)==cluster::NodeStatus::ready&&cluster::heartbeatStatus(true,3001,500)==cluster::NodeStatus::stale&&cluster::heartbeatStatus(true,6001,500)==cluster::NodeStatus::offline&&cluster::heartbeatStatus(true,1,100)==cluster::NodeStatus::offline,"Heartbeat transitions, drift and loss");
    cluster::Plugin p;p.id="fixture";p.platform=n.os;p.architecture=n.architecture;p.format="VST3";p.loadable=true;check(cluster::pluginMatches(p,n),"Matching plugin fixture");p.platform="other OS";check(!cluster::pluginMatches(p,n),"Cross-platform binaries not interchangeable");check(!cluster::Configuration{}.enabled,"Cluster remains disabled");
}
}
#if JUCE_WINDOWS
#include "LocalSampleQaCases.h"
#include "McpVst3StressHost.h"
#endif
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"Mode and test directory");const std::string mode=argv[1];
#if JUCE_WINDOWS
        if(mode=="mcp_vst3_stress"){mcpVst3StressHost(std::filesystem::absolute(std::filesystem::u8path(argv[2])));return 0;}
        if(mode=="local_qa_native" || mode=="local_qa_soundfont")
        {
            juce::ScopedJuceInitialiser_GUI gui;
            const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]));
            Environment e(root,root/"profile"/"cluster-node-id");
            localSampleQaCase(e,mode=="local_qa_soundfont");
            std::cout<<"PASS bridge."<<mode<<'\n';return 0;
        }
#endif
        if(mode.starts_with("h3_"))hotfix3Case(mode,std::filesystem::absolute(std::filesystem::u8path(argv[2])));else if(mode.starts_with("h2_"))hotfix2Case(mode,std::filesystem::absolute(std::filesystem::u8path(argv[2])));else if(mode.starts_with("c310_")){Environment e(std::filesystem::absolute(std::filesystem::u8path(argv[2])));c310Case(e,mode);}else if(mode=="worker_stop")hotfix1WorkerStop(std::filesystem::absolute(argv[2]));else if(mode=="session_permissions")hotfix1McpPermissions();else if(mode=="schema")schema();else if(mode=="cluster")clusterModel();else
        {Environment e(std::filesystem::absolute(std::filesystem::u8path(argv[2])));if(mode.starts_with("automation_") && mode!="automation_curves")automationEditing(e,mode);else if(mode=="style_tools"||mode=="style_paths"||mode=="lightguide_retired"||mode=="style_schema")styleTools(e,mode);else if(mode=="arranger")arranger(e);else if(mode=="keyboard")keyboard(e);else if(mode=="export_metadata")exportMetadata(e);else if(mode=="loop_export")loopExport(e);else if(mode=="tracks")tracks(e);else if(mode=="midi")editMidi(e);else if(mode=="markers")markers(e);else if(mode=="permissions")permissions(e);else if(mode=="project_switch")projectSwitch(e);else if(mode=="sample_workflow")sampleWorkflow(e);else if(mode=="automation_curves")automationCurves(e);else if(mode=="conflicts")conflicts(e);else if(mode=="idempotency")idempotency(e);else if(mode=="queue")queue(e);else if(mode=="files")files(e);else if(mode=="german_utf8")germanUtf8(e);else if(mode=="soundfont")soundfont(e);else if(mode=="transport")transport(e);else if(mode=="ipc")ipc(e);else if(mode=="realtime")realtime(e);else if(mode=="midi_import")importSong(e);else if(mode=="cancel_jobs")cancelJobs(e);else if(mode=="lifecycle")lifecycle(e);else throw std::runtime_error("Unknown mode");}
        std::cout<<"PASS bridge."<<mode<<'\n';return 0;
    }catch(const std::exception& e){fontRealtime=false;std::cerr<<"FAIL bridge: "<<e.what()<<'\n';return 1;}
}
