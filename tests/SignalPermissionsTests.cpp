#include <opendaw/analyzer/Analyzer.h>
#include <opendaw/engine/SignalDiagnosis.h>
#include <opendaw/engine/AudioExport.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/bridge/Bridge.h>
#include <opendaw/midi/MidiFile.h>
#include "../src/bridge/PersistentMcp.h"
#include "../src/bridge/McpPermissions.h"
#include "SoundFontFixtures.h"
#include <iostream>
#include <fstream>
using namespace opendaw;using namespace model;using namespace bridge;
namespace
{
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
juce::String utf(const std::filesystem::path& p){const auto s=p.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(s.c_str()));}
Json identity(){return object({{"verified",true},{"server_path","/qa/OpenDAW-MCP-Server"},{"server_sha256",juce::String::repeatedString("a",64)},{"application_path","/qa/opencode"},{"application_sha256",juce::String::repeatedString("b",64)}});}
ProjectState song(const std::filesystem::path& root)
{
    const auto font=root/"fixture.sf2";sfFixtures::write(font,sfFixtures::font(false,{}));ProjectState p;p.nextId=1000;p.soundFonts.push_back({1,"QA",utf(font).toStdString()});
    for(int i=0;i<10;++i){Track t;t.id=100+i;t.name="MIDI "+std::to_string(i+1);t.kind=TrackKind::midi;t.instrument={InstrumentKind::soundFont,1,0,0};t.mixer.volume=.1f;MidiClip c;c.id=200+i;c.lengthTicks=3840;MidiNote n;n.id=300+i;n.pitch=60+i;n.channel=i<9?i+1:11;n.startTick=0;n.lengthTicks=1800;n.velocity=90;c.notes.push_back(n);t.clips.push_back(c);p.tracks.push_back(t);}return p;
}
Request request(const char* name="remove_midi_note",std::uint64_t pid=42)
{Request r;r.name=name;r.peerPid=pid;r.clientId="opendaw-local";r.arguments=object({{"note_id","50"}});r.session=object({{"token",juce::String::repeatedString("1",64)},{"readOnly",false},{"name","opendaw-local"}});return r;}
void run(const std::string& mode,const std::filesystem::path& root,const char* optional)
{
    if(mode=="worker_peer")
    {
        const auto node=juce::Uuid().toString(),peer=juce::Uuid().toString(),other=juce::Uuid().toString();const auto pin=juce::String::repeatedString("a",64),changed=juce::String::repeatedString("b",64);const auto path=root/(node.toStdString()+".json");
        PersistentMcp store;store.initialise(path,node);check(store.peerGroups(peer,pin)==0,"No implicit target grant");
        check(store.savePeer(peer,pin,136,true),"Persist instrument-only target without track bit");PersistentMcp restored;restored.initialise(path,node);
        check(restored.peerGroups(peer,pin)==136 && restored.automatic(),"Exact target groups survive restart");check(!restored.peerGroups(peer,changed) && !restored.peerGroups(other,pin),"Changed TLS pin or node cannot inherit rights");
        check(restored.savePeer(other,pin,31,true) && restored.revokePeer(peer),"Revoke only selected target");PersistentMcp revoked;revoked.initialise(path,node);check(!revoked.peerGroups(peer,pin) && revoked.peerGroups(other,pin)==31,"Selected revoke persists without revoking another host");
        const auto bad=root/("blocked-"+node.toStdString());std::filesystem::create_directory(bad);PersistentMcp failing;failing.initialise(bad,node);check(!failing.savePeer(peer,pin,136,true) && failing.lastError().isNotEmpty() && !failing.peerGroups(peer,pin),"Atomic write failure reports reason and rolls back proposed rights");
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio);Bridge bridge(commands,root/"isolated"/"node-id.txt");check(!bridge.saveMcpPeer(peer,136,true,false) && bridge.mcpPeerError().contains("authenticated"),"Offline/unverified target cannot acquire a new GUI grant");
        return;
    }
    if(mode=="schema401")
    {
        const auto frozen=juce::JSON::parse(juce::File(OPENDAW_WORKER_BASELINE).loadFileAsString());auto current=array();for(size_t i=0;;){size_t next{};const auto page=toolList(i,&next);for(const auto& row:*page.getArray())current.append(row);if(!next)break;i=next;}
        check(frozen.isArray() && frozen.size()==401 && current.size()==419,"401 original tools and seven Kontakt tools");for(int i=0;i<401;++i)check(encode(frozen[i])==encode(current[i]),"Every full r4 schema, annotation and position remains exact");return;
    }
    if(mode=="schema")
    {const auto frozen=juce::JSON::parse(juce::File(OPENDAW_SIGNAL_BASELINE).loadFileAsString())["tools"];check(frozen.isArray() && frozen.size()==399,"399 full frozen definitions");auto all=array();for(size_t i=0;;){size_t next{};const auto page=toolList(i,&next);for(const auto& row:*page.getArray())all.append(row);if(!next)break;i=next;}check(all.size()==419,"Two signal tools and seven Kontakt tools appended");for(int i=0;i<399;++i)check(encode(all[i])==encode(frozen[i]),"All 399 definitions and order stay exact");return;}
    if(mode=="tail")
    {auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio,root/"presets",root/"samplers");const auto path=root/"export-settings.json";commands.setExportPreferenceFile(path);check(commands.exportTailSeconds()==5,"Fresh proposal is 5 seconds");engine::AudioExportOptions old;check(old.tailSeconds==0,"Existing explicit export options unchanged");for(double value:{0.,5.,10.}){check(commands.rememberExportTail(value),"Persist explicit tail");auto second=std::make_unique<engine::AudioEngine>();control::CommandService restored(*second,root/"p2",root/"s2");restored.setExportPreferenceFile(path);check(restored.exportTailSeconds()==value,"Tail survives service reconstruction including zero");}check(!commands.rememberExportTail(-1) && !commands.rememberExportTail(61),"Bounded tail");std::ofstream(path)<<"{bad";commands.setExportPreferenceFile(path);check(commands.exportTailSeconds()==5,"Corruption has safe proposal");return;}
    if(mode=="profiles" || mode=="files" || mode=="persistence")
    {
        auto proof=identity();PersistentMcp store;const auto node="qa-node";store.initialise(root/"trust.json",node);McpPermissions rights;rights.generation(1);rights.setIdentityResolver([&](std::uint64_t pid){return pid==42?proof:Json{};},[&](const Json& p){return store.clientGroups(p);});rights.setProfileResolver([&](const Json& p){return store.clientProfile(p);});
        auto r=request();auto session=rights.observe(r);const auto profile=McpProfile::make(McpProfile::music,0,{});
        check(rights.grantProfile(session,143,profile),"Grant music once");for(int i=0;i<3;++i){r.requestId=juce::String(i);check(rights.authorize(r,*tool(r.name),2,i,1).isVoid(),"Repeated authorized MIDI deletions do not create one-shot approvals");}check(rights.status()["pending"].size()==0,"No 60-second music queue");
        {auto pluginAutomation=r;pluginAutomation.name="set_automation_points";pluginAutomation.arguments=object({{"target_id","vst3:1:gain"},{"strategy","replace_range"}});check(rights.authorize(pluginAutomation,*tool(pluginAutomation.name),2,0,1)["missing_group"]==Json("effects_and_plugin_parameters"),"Music does not gain plugin parameter rights through generic automation");}
        {auto deletion=r;deletion.name="track_delete";deletion.arguments=object({{"track_id","1"}});check(rights.authorize(deletion,*tool(deletion.name),2,0,1).isVoid(),"Canonical track deletion is covered by the explicitly granted music profile");}
        if(mode=="profiles")
        {auto foreign=r;foreign.peerPid=43;check(!rights.authorize(foreign,*tool(r.name),2,0,1).isVoid(),"Same claimed name/token cannot borrow another process grant");rights.revokeSession(session);check(rights.authorize(r,*tool(r.name),2,0,1)["code"]==Json("permission_denied"),"Immediate revocation");check(rights.grantProfile(session,143,profile),"Regrant");proof.getDynamicObject()->setProperty("application_sha256",juce::String::repeatedString("c",64));check(rights.authorize(r,*tool(r.name),2,0,1)["code"]==Json("permission_denied"),"Identity change invalidates session rights");return;}
        const auto folder=root/("approved-"+juce::Uuid().toString().toStdString());std::filesystem::create_directories(folder);const auto prod=McpProfile::make(McpProfile::production,15,{folder});
        if(mode=="persistence")
        {check(store.saveClientProfile(proof,175,prod,true,object({{"destructive",false},{"external",true},{"directories",array()}})),"Persist verified production");PersistentMcp restored;restored.initialise(root/"trust.json",node);check(restored.clientGroups(proof)==175 && encode(restored.clientProfile(proof))==encode(prod),"Production profile/scopes survive reconstruction");McpPermissions reconnect;reconnect.setIdentityResolver([&](std::uint64_t pid){return pid==42?proof:Json{};},[&](const Json& p){return restored.clientGroups(p);});reconnect.setProfileResolver([&](const Json& p){return restored.clientProfile(p);});r.session.getDynamicObject()->setProperty("token",juce::String::repeatedString("2",64));check(reconnect.authorize(r,*tool(r.name),2,0,1).isVoid(),"Verified reconnect restores ordinary edit without confirmation");auto read=r;read.clientId="readonly-transport";read.session=read.session.clone();read.session.getDynamicObject()->setProperty("readOnly",true);check(reconnect.authorize(read,*tool(read.name),2,0,1)["code"]==Json("permission_denied"),"Permanent grant cannot elevate read-only transport");const auto readState=reconnect.current(read,2);
            check(!bool(readState["write_authorized"]) && int(readState["groups"])==0 && !readState["profile"].isObject(),
                  "Restoration does not advertise stored write rights on read-only transport");
            reconnect.revokeSession(reconnect.observe(r));
            check(restored.hasClient(proof) && reconnect.authorize(r,*tool(r.name),2,0,1)["code"]==Json("permission_denied"),
                  "Revoking one session leaves the durable record");
            auto fresh = request();
            fresh.session.getDynamicObject()->setProperty("token",juce::String::repeatedString("3",64));
            check(reconnect.authorize(fresh,*tool(fresh.name),2,0,1).isVoid(),"A new session can use the saved grant");
            check(restored.revokeClient(proof),"Revoke durable row");
            check(reconnect.authorize(fresh,*tool(fresh.name),2,0,1)["code"]==Json("permission_denied"),"Store revoke prevents next automatic grant");
            PersistentMcp revoked;revoked.initialise(root/"trust.json",node);
            check(!revoked.hasClient(proof),"Client revoke survives another load");
            const auto custom = McpProfile::make(McpProfile::custom,31,{folder});
            const auto options = object({{"destructive",true},{"external",true},{"directories",custom["roots"]}});
            check(revoked.saveClientProfile(proof,191,custom,false,options),"Save all group and feature bits");
            PersistentMcp all;all.initialise(root/"trust.json",node);
            check(all.clientGroups(proof)==191 && encode(all.clientProfile(proof))==encode(custom),"Restore all group and feature bits exactly");
            check(all.saveClientProfile(proof,0,custom,false,options),"Save an explicit custom profile with no groups");
            PersistentMcp zero;zero.initialise(root/"trust.json",node);
            check(zero.hasClient(proof) && zero.clientGroups(proof)==0 && encode(zero.clientProfile(proof))==encode(custom),
                  "Explicit empty group mask survives reload without granting write groups");
            return;}
        check(rights.grantProfile(session,175,prod),"Production with explicit create-files");r.name="export_audio";r.arguments=object({{"path",utf(folder/"new.wav")}});check(rights.authorize(r,*tool(r.name),2,0,1).isVoid(),"Approved new WAV needs no one-shot");std::ofstream(folder/"new.wav")<<"KEEP";check(rights.authorize(r,*tool(r.name),2,0,1)["missing_group"]==Json("overwrite_existing_files"),"Overwrite separately denied");r.arguments.getDynamicObject()->setProperty("path",utf(root/"outside.wav"));check(rights.authorize(r,*tool(r.name),2,0,1)["missing_group"]==Json("destination_inside_this_clients_approved_folders"),"Outside folder denied");rights.grantProfile(session,175,McpProfile::make(3,7,{folder}));r.arguments.getDynamicObject()->setProperty("path",utf(folder/"second.wav"));check(rights.authorize(r,*tool(r.name),2,0,1)["missing_group"]==Json("create_new_files_in_approved_folders"),"Production alone does not imply file creation");rights.grantProfile(session,2,McpProfile::make(4,0,{}));check(rights.authorize(r,*tool(r.name),2,0,1)["code"]==Json("permission_denied"),"Custom MIDI-only denies file group");
        r.name="host_import_audio";r.requestId="reimport";
        r.arguments=object({{"host_id",node},{"track_id","1"},{"path",utf(folder/"new.wav")}});
        const auto authorizeImport=[&]{return rights.authorize(r,*tool(r.name),2,0,1);};
        check(authorizeImport()["missing_group_mask"]==Json(32),"Import identifies a missing files group");
        check(rights.grantProfile(session,175,prod),"Grant production profile for import check");
        check(authorizeImport()["missing_group"]==Json("explicit_file_operation"),"Automatic output grant does not permit a source import");
        check(rights.grant(session,32),"Isolated QA grants the files group for exact approval");
        const auto approval=authorizeImport();
        check(approval["code"]==Json("approval_required") && rights.decide(approval["approval_id"].toString(),true),
            "Local user approves the exact import");
        check(authorizeImport().isVoid(),"Exact approved import is authorized once");
        rights.revokeSession(session);
        check(authorizeImport()["code"]==Json("permission_denied"),"Reimport loses authorization after revocation");
        return;
    }
    if(mode=="measure"){check(optional,"Input WAV required");const auto metrics=analyzer::analyzeAudioFile(std::filesystem::u8path(optional),false);std::ofstream(root/"wav-metrics.json")<<juce::JSON::toString(analyzer::metricsJson(metrics)).toStdString();return;}
    auto p=song(root);
    if(mode=="roland")
    {check(optional,"Roland manifest required");const auto fonts=juce::JSON::parse(juce::File(juce::String::fromUTF8(optional)).loadFileAsString());check(fonts.isArray() && fonts.size()>=10,"Ten licensed local Roland fonts");p.soundFonts.clear();for(int i=0;i<10;++i){p.soundFonts.push_back({ObjectId(i+1),"Roland QA "+std::to_string(i+1),fonts[i]["path"].toString().toStdString()});p.tracks[i].instrument={InstrumentKind::soundFont,ObjectId(i+1),int(fonts[i]["bank"]),int(fonts[i]["program"])};p.tracks[i].clips[0].notes[0].pitch=60;}}
    const auto input=root/"ten-tracks.mid";check(midi::writeSmf(input,p).ok(),"Write real multi-track SMF fixture");auto imported=midi::readSmf(input,midi::TrackLayout::song);check(imported.report.ok() && imported.project.tracks.size()==10,"Import ten MIDI tracks");auto original=p;p=imported.project;p.soundFonts=original.soundFonts;for(auto& f:p.soundFonts)f.id+=1000;for(size_t i=0;i<p.tracks.size();++i){p.tracks[i].instrument=original.tracks[i].instrument;p.tracks[i].instrument.soundFontId+=1000;p.tracks[i].mixer.volume=.1f;}p.nextId=10000;
    if(mode=="silent_pc"){auto& c=p.tracks[0].clips[0];MidiEvent event;event.id=900;event.kind=MidiEventKind::cc;event.channel=1;event.number=0;event.value=9;c.events.push_back(event);event.id=901;event.kind=MidiEventKind::programChange;event.value=0;c.events.push_back(event);}
    if(mode=="route")p.tracks[0].mixer.mute=true;
    const auto before=p;const auto report=engine::diagnoseSignal(p,7,0,2,nullptr);check(p==before,"Diagnosis never rewrites assignments/MIDI");if(!report.complete)std::cerr<<"Diagnosis error: "<<report.error<<"\n";check(report.complete && report.tracks.size()==10 && report.frames==96000,"Completed bounded snapshot");check(report.probe.master.mixer.peak[0]>.00001 && report.probe.master.mixer.peak[1]>.00001,"Actual stereo master signal");
    for(size_t i=0;i<10;++i){const auto& s=report.probe.tracks[i];check(report.tracks[i].instrumentLoaded && report.tracks[i].presetValid && s.notes>0,"Valid assigned font and delivered notes");if(mode=="silent_pc" && i==0){check(!s.instrument.audible() && s.acceptedNotes==0,"Imported missing bank/PC can silence a valid assignment");check(std::any_of(report.tracks[i].issues.begin(),report.tracks[i].issues.end(),[](const auto& s){return s.starts_with("midi_program_preset_missing");}),"Concrete imported PC cause is identified");}else{check(s.instrument.audible(),"Every valid instrument measured before inserts");check(s.mixer.audible()!=(mode=="route" && i==0),"Mute is measured after instrument, not blamed on font");}}
    std::ofstream(root/"signal-report.json")<<juce::JSON::toString(analyzer::signalReportJson(report,0,16)).toStdString();
    if(mode=="signal" || mode=="roland"){engine::AudioExportOptions options;options.path=root/("ten-tracks-"+juce::Uuid().toString().toStdString()+".wav");options.tailSeconds=5;const auto rendered=engine::exportAudio(p,options,nullptr);check(rendered.ok && rendered.peak>.00001,"Actual WAV writer produces audio");const auto measured=analyzer::analyzeAudioFile(options.path,false);check(measured.frames==rendered.frames && measured.channels==2 && measured.samplePeakDb>-90,"Read back written stereo WAV");std::ofstream(root/"wav-metrics.json")<<juce::JSON::toString(analyzer::metricsJson(measured)).toStdString();}
}
}
int main(int argc,char** argv){try{check(argc>=3,"case and isolated root required");auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]));std::filesystem::create_directories(root);run(argv[1],root,argc>3?argv[3]:nullptr);std::cout<<"PASS midi_audio_permissions "<<argv[1]<<'\n';return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
