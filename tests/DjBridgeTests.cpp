#include <opendaw/bridge/Bridge.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/model/Diagnostics.h>
#include "WaveFixtures.h"
#include <iostream>
#include <set>
#include <thread>
#include <map>
using namespace opendaw;using namespace bridge;
namespace
{
void check(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
void good(const Json& value){if(!bool(value["ok"]))throw std::runtime_error(encode(value).toStdString());}
Json p(const std::filesystem::path& path){return juce::String::fromUTF8(fixtures::utf8(path).c_str());}
Json canonical(const Json& value)
{
    if(value.getDynamicObject()){std::map<juce::String,Json> sorted;for(const auto& p:value.getDynamicObject()->getProperties())sorted.emplace(p.name.toString(),canonical(p.value));auto result=object({});for(const auto& [key,v]:sorted)result.getDynamicObject()->setProperty(key,v);return result;}
    if(value.isArray()){auto result=array();for(const auto& v:*value.getArray())result.append(canonical(v));return result;}return value;
}
struct Fixture
{
    engine::AudioEngine audio;control::CommandService commands;Bridge bridge;std::filesystem::path root;unsigned serial{};
    explicit Fixture(const std::filesystem::path& directory):commands(audio,directory/"instruments",directory/"samplers"),bridge(commands),root(directory)
    {std::filesystem::create_directories(root);bridge.setPolicy({true,true,true,true,root});check(bridge.policy().enabled,"isolated local bridge starts");check(audio.prepare(48000),"prepare shared test engine");}
    Json request(const char* name,Json args=object({}),const char* client="dj-owner",const char* requestId=nullptr)
    {
        const juce::String rid=requestId?juce::String(requestId):"dj-"+juce::String(++serial);const auto* t=tool(name);check(t!=nullptr,"published DJ tool");if(t->access){args.getDynamicObject()->setProperty("request_id",rid);args.getDynamicObject()->setProperty("expected_revision",id(commands.snapshot().revision));args.getDynamicObject()->setProperty("bridge_epoch",bridge.epoch());if(djTool(name))args.getDynamicObject()->setProperty("expected_dj_revision",id(commands.djIfCreated()?commands.djIfCreated()->status().revision:0));}return object({{"apiVersion",apiVersion},{"clientId",client},{"requestId",rid},{"command",name},{"arguments",args}});
    }
    Json send(const Json& request){const auto pending=bridge.post(request);bridge.pump();return pending->wait();}
    Json call(const char* name,Json args=object({})){return send(request(name,args));}
    void load()
    {fixtures::wave(root/"a.wav",48000,2,std::vector<float>(48000*2,.1f));good(call("set_dj_mode",object({{"enabled",true}})));good(call("load_dj_deck",object({{"deck",0},{"path",p(root/"a.wav")}})));check(commands.dj().waitForBuffered(0,1024),"actual asynchronous source decode");for(unsigned n=0;n<5000 && !commands.dj().status().decks[0].analysis;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(bool(commands.dj().status().decks[0].analysis),"fixture analysis settles before protocol race tests");}
    void waitJob()
    {for(unsigned n=0;n<5000 && commands.djWorkspace().status().phase==engine::DjJobPhase::running;++n){bridge.pump();std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(commands.djWorkspace().status().phase!=engine::DjJobPhase::running,"DJ worker finishes");}
};
}
#include "DjPhase4BridgeCases.h"
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"DJ bridge case and owned fixture directory");const std::string mode=argv[1];const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]));Fixture f(root);
        if(mode.starts_with("phase4_")){phase4(f,mode);return 0;}
        if(mode=="schemas")
        {
            const auto frozen=juce::JSON::parse(juce::File(OPENDAW_PRE_DJ_SCHEMAS).loadFileAsString());check(frozen.isObject() && frozen.getDynamicObject()->getProperties().size()==154,"all 154 original schemas captured");for(const auto& item:frozen.getDynamicObject()->getProperties()){const auto* current=tool(item.name.toString());if(!current || encode(canonical(current->schema))!=encode(canonical(item.value)))throw std::runtime_error("Original input schema changed: "+item.name.toString().toStdString());}
            check(tools().size()==419,"228 preceding tools plus nine phase-5 additions");unsigned dj=0,retired=0;std::set<juce::String> names;for(const auto& t:tools()){check(names.insert(t.name).second,"unique registry");check(validate(t,array()).isNotEmpty(),"arrays are rejected as arguments without dereferencing null dynamic objects");if(retiredLightGuideTool(t.name))++retired;if(djTool(t.name)){++dj;if(t.access){check(t.schema["properties"].hasProperty("expected_dj_revision"),"every DJ write has independent revision protection");check(validate(t,object({})).isNotEmpty(),"DJ writes cannot bypass common request fields");}}}check(dj==77 && retired==4,"all new tools and original inert entries retained");return 0;
        }
        if(mode=="permissions")
        {
            auto policy=f.bridge.policy();policy.allowEdit=false;f.bridge.setPolicy(policy);const auto before=f.commands.snapshot();const auto response=f.call("set_dj_mode",object({{"enabled",true}}));check(response["code"]==Json("permission_denied") && !f.commands.djIfCreated(),"no edit grant means no DJ mutation or creation");check(f.commands.snapshot().revision==before.revision,"DJ denial leaves DAW untouched");return 0;
        }
        f.load();const auto baseline=f.commands.snapshot();
        if(mode=="revision")
        {
            auto request=f.request("dj_set_crossfader",object({{"value",.25}}));f.commands.dj().setCrossfader(.9);const auto response=f.send(request);check(response["code"]==Json("stale_dj_revision") && f.commands.dj().status().crossfader==.9,"GUI/MIDI DJ changes reject stale writes independently of unchanged DAW revision");return 0;
        }
        if(mode=="idempotency")
        {const auto request=f.request("dj_set_crossfader",object({{"value",.25}}),"dj-owner","stable");good(f.send(request));const auto revision=f.commands.dj().status().revision;good(f.send(request));check(f.commands.dj().status().revision==revision,"cached DJ replay precedes stale revision check");auto conflict=request;conflict=juce::JSON::parse(encode(request));conflict["arguments"].getDynamicObject()->setProperty("value",.7);check(f.send(conflict)["code"]==Json("request_id_conflict"),"DJ request IDs cannot be reused for another payload");return 0;}
        if(mode=="lease")
        {good(f.call("dj_set_crossfader",object({{"value",.3}})));const auto other=f.request("dj_set_crossfader",object({{"value",.8}}),"second-client");check(f.send(other)["code"]==Json("writer_conflict"),"existing writer lease covers DJ writes");return 0;}
        if(mode=="paths")
        {
            const auto outside=root.parent_path()/"outside.wav";check(f.call("load_dj_deck",object({{"deck",1},{"path",p(outside)}}))["code"]==Json("path_denied"),"deck load cannot escape folder grant");check(f.call("dj_start_recording",object({{"path",p(outside)}}))["code"]==Json("path_denied"),"recording cannot escape folder grant");check(f.call("dj_add_library_folder",object({{"path",p(root.parent_path())}}))["code"]==Json("path_denied"),"library cannot scan unapproved folder");good(f.call("dj_add_library_folder",object({{"path",p(root)}})));check(f.commands.djWorkspace().library().roots().size()==1,"approved root itself is a valid library directory");return 0;
        }
        if(mode=="hardware")
        {check(f.call("dj_play",object({{"deck",0}}))["code"]==Json("audio_device_required"),"MCP never claims playback on absent hardware");check(!bool(f.call("dj_set_headphone_cue",object({{"deck",0},{"enabled",true}}))["ok"]),"no fake independent headphone bus");check(!bool(f.call("dj_start_recording",object({{"path",p(root/"no-hardware.wav")}}))["ok"]),"no fake master recording without hardware");return 0;}
        if(mode=="record_scope")
        {
            f.audio.setAudioOutputCount(4,true);const auto allowed=root/"approved";std::filesystem::create_directories(allowed);auto policy=f.bridge.policy();policy.directory=allowed;f.bridge.setPolicy(policy);
            const auto recording=allowed/std::filesystem::u8path(juce::Uuid().toString().toStdString()+".wav");check(f.call("dj_start_recording",object({{"path",p(recording)}}))["code"]==Json("path_denied") && !std::filesystem::exists(recording),"MCP cannot record private GUI sources into an approved destination");
            const auto source=allowed/"permitted.wav";fixtures::wave(source,48000,2,std::vector<float>(96000,.1f));check(f.commands.dj().load(0,source) && f.commands.dj().waitForBuffered(0,1024),"GUI selects an approved source");for(unsigned n=0;n<5000 && !f.commands.dj().status().decks[0].analysis;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));good(f.call("dj_start_recording",object({{"path",p(recording)}})));
            for(unsigned n=0;n<5000 && f.commands.dj().recordingStatus().phase==engine::RecordingPhase::opening;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));std::array<float,512> left{},right{};f.audio.render(left.data(),right.data(),512);
            check(f.commands.dj().load(1,root/"a.wav"),"GUI remains allowed to select its private media");f.commands.dj().waitForRecording();check(f.commands.dj().recordingStatus().error==engine::RecordingError::inputLost && f.commands.dj().recordingStatus().writtenFrames<=512,"private replacement stops the MCP recorder before any new-source sample can be captured");return 0;
        }
        if(mode=="revocation")
        {
            f.audio.setAudioOutputCount(4,true);const auto file=root/std::filesystem::u8path("record-"+juce::Uuid().toString().toStdString()+".wav");good(f.call("dj_start_recording",object({{"path",p(file)}})));for(unsigned n=0;n<5000 && f.commands.dj().recordingStatus().phase==engine::RecordingPhase::opening;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));std::array<float,512> left{},right{};f.audio.render(left.data(),right.data(),512);f.bridge.setPolicy(f.bridge.policy());f.commands.dj().waitForRecording();check(f.commands.dj().recordingStatus().phase==engine::RecordingPhase::complete,"permission-epoch change finalizes only the MCP-started master writer");
            const auto guiFile=root/std::filesystem::u8path("gui-"+juce::Uuid().toString().toStdString()+".wav");check(f.commands.dj().startRecording(guiFile),"independent GUI recorder fixture");f.bridge.setPolicy(f.bridge.policy());check(f.commands.dj().recordingStatus().phase!=engine::RecordingPhase::complete && f.commands.dj().recordingStatus().phase!=engine::RecordingPhase::finishing,"MCP permission changes leave GUI-started recording alone");f.commands.dj().stopRecording();f.commands.dj().waitForRecording();return 0;
        }
        if(mode=="transport")
        {
            f.audio.setAudioOutputCount(4,true);good(f.call("dj_play",object({{"deck",0}})));good(f.call("dj_pause",object({{"deck",0}})));good(f.call("dj_seek",object({{"deck",0},{"seconds",.3}})));good(f.call("dj_set_bpm",object({{"deck",0},{"bpm",120}})));good(f.call("dj_set_grid",object({{"deck",0},{"first_beat_seconds",0}})));good(f.call("dj_set_quantize",object({{"deck",0},{"enabled",false}})));good(f.call("dj_set_hot_cue",object({{"deck",0},{"slot",3},{"seconds",.333},{"name","named"}})));const auto cue=f.commands.dj().status().decks[0].hotCues[3].seconds;good(f.call("dj_edit_hot_cue",object({{"deck",0},{"slot",3},{"name","renamed"}})));check(f.commands.dj().status().decks[0].hotCues[3].seconds==cue,"cue rename never requantizes position");good(f.call("dj_set_loop",object({{"deck",0},{"action","set"},{"in_seconds",.1},{"out_seconds",.5}})));good(f.call("dj_set_loop",object({{"deck",0},{"action","exit"}})));good(f.call("dj_set_routing",object({{"master_pair",1},{"cue_pair",0}})));good(f.call("dj_set_headphone_cue",object({{"deck",0},{"enabled",true}})));good(f.call("dj_set_tempo",object({{"deck",0},{"speed",1.1},{"mode","preserve_pitch"}})));check(f.commands.snapshot().revision==baseline.revision && f.commands.snapshot().dirty==baseline.dirty,"DJ tools preserve DAW state and dirty flag");return 0;
        }
        if(mode=="session_paths" || mode=="session_epoch" || mode=="session_edit")
        {
            engine::DjSessionData session;session.decks[0].path=mode=="session_paths"?root.parent_path()/"unapproved.wav":root/"a.wav";std::string error;check(engine::writeDjSession(root/"test.odj",session,true,error),"owned session fixture");good(f.call("dj_open_session",object({{"path",p(root/"test.odj")}})));const auto before=f.commands.dj().status().revision;if(mode=="session_epoch")f.bridge.setPolicy(f.bridge.policy());if(mode=="session_edit")f.commands.dj().setCrossfader(.8);f.waitJob();check(f.commands.djWorkspace().status().phase!=engine::DjJobPhase::complete,"unsafe pending session cannot commit");check(f.commands.dj().status().decks[0].sourcePath==root/"a.wav" && (mode=="session_edit" || f.commands.dj().status().revision==before),"unapproved session references never reach decoder");return 0;
        }
        if(mode=="redaction")
        {auto policy=f.bridge.policy();const auto permitted=root/"narrow";std::filesystem::create_directories(permitted);policy.directory=permitted;f.bridge.setPolicy(policy);const auto response=f.call("get_dj_deck",object({{"deck",0}}));good(response);check(response["data"]["path"].isVoid() && response["data"]["title"].isVoid() && !bool(response["data"]["source_allowed"]),"narrowed grant redacts private source paths and tags");check(f.call("dj_analyze_bpm",object({{"deck",0}}))["code"]==Json("path_denied"),"already-loaded GUI file cannot bypass a narrower grant");return 0;}
        throw std::runtime_error("unknown DJ bridge test");
    }catch(const std::exception& e){std::cerr<<"DJ BRIDGE FAILED: "<<e.what()<<'\n';return 1;}
}
