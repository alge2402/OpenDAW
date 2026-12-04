#define main previousDjBridgeMain
#include "DjBridgeTests.cpp"
#undef main
#include <opendaw/control/SoundFontEditor.h>
#include <opendaw/control/SoundFontProjectFile.h>
#include <opendaw/engine/DjPlaylistFile.h>
#include <fstream>

namespace
{
struct Phase5Fixture:Fixture
{
    using Fixture::Fixture;
    Json sf(const char* scope,const char* action,Json values=object({}))
    {values.getDynamicObject()->setProperty("scope",scope);values.getDynamicObject()->setProperty("action",action);values.getDynamicObject()->setProperty("expected_editor_revision",id(commands.soundFontEditor().status().revision));return call("edit_soundfont_editor",values);}
    Json file(const char* action,const std::filesystem::path& path={},Json values=object({}))
    {values.getDynamicObject()->setProperty("action",action);if(!path.empty())values.getDynamicObject()->setProperty("path",p(path));values.getDynamicObject()->setProperty("expected_editor_revision",id(commands.soundFontEditor().status().revision));return call("soundfont_file",values);}
    void waitSf()
    {for(unsigned n=0;n<10000 && commands.soundFontEditor().status().busy;++n){commands.soundFontEditor().poll();std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(!commands.soundFontEditor().status().busy,"shared SoundFont worker settles");}
    void import()
    {fixtures::wave(root/"sample.wav",32000,2,std::vector<float>(32000,.2f));good(file("import",root/"sample.wav"));waitSf();check(commands.soundFontEditor().status().lastError.ok(),"real sample imported");}
    void style()
    {good(call("load_arranger_style",object({{"style_id","demo-pop"},{"new_parts",true}})));}
};
}
#ifndef OPENDAW_PHASE5E_FIXTURE_ONLY
namespace
{
void serveHttpsQa(Phase5Fixture& fixture,const std::filesystem::path& directory)
{
    const auto allowed=directory/"approved";
    std::filesystem::create_directory(allowed);
    auto policy=fixture.bridge.policy();
    policy.allowEdit=policy.allowExternal=policy.sessionGate=true;
    policy.writeMode=2;
    policy.directory.clear();
    policy.directories={allowed};
    fixture.bridge.setPolicy(policy);
    check(fixture.bridge.startMcpAccessPingListener(), "QA idle-policy and access-ping endpoint starts");
    std::ofstream(directory/"ready.txt")<<"ready\n";
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(90);
    const auto control=directory/"control.txt";
    while(std::chrono::steady_clock::now()<deadline)
    {
        fixture.bridge.pump();
        if(std::filesystem::exists(control))
        {
            std::string action,value;
            {
                std::ifstream request(control);
                request>>action>>value;
            }
            std::filesystem::remove(control);
            if(action=="stop")
            {
                fixture.bridge.revokeMcpSessions();
                fixture.bridge.shutdown();
                return;
            }
            bool ok=false;
            const auto arg=juce::String(value);
            if(action=="grant")ok=fixture.bridge.grantMcpSession(arg,33);
            if(action=="grant_music")ok=fixture.bridge.grantMcpSession(arg,3);
            if(action=="idle_minutes")
            {
                fixture.bridge.setMcpSessionTimeoutMinutes(arg.getIntValue());
                ok=fixture.bridge.mcpSessionTimeoutMinutes()==arg.getIntValue();
            }
            if(action=="reject_group_grant")ok=!fixture.bridge.grantMcpSession(arg,3);
            if(action=="approval")ok=fixture.bridge.decideMcpOperation(arg,true);
            if(action=="reject")ok=fixture.bridge.decideMcpOperation(arg,false);
            if(action=="revoke_session")ok=fixture.bridge.revokeMcpSession(arg);
            if(action=="revoke")ok=fixture.bridge.revokeMcpClient(arg);
            {std::ofstream reply(directory/"control.tmp");reply<<(ok?"ok":"denied");}
            std::filesystem::rename(directory/"control.tmp",directory/"control-result.txt");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    throw std::runtime_error("MCP HTTPS QA host deadline");
}

// A protocol fixture only. The native integration test exercises actual
// pixels, scoped native delivery and host-to-host capture.
class FixtureEditor final : public control::PluginController
{
public:
    control::EditorStatus status;
    std::shared_ptr<control::EditorFrame> frame;
    bool blockInput{};
    std::filesystem::path jpeg;
    std::vector<std::uint8_t> bytes{1,2,3};
    std::vector<control::PluginEntry> catalog() const override{return {};}
    std::uint64_t generation() const noexcept override{return 1;}
    std::string scanStatus() const override{return {};}
    control::Result action(const control::PluginAction&,std::uint64_t) override{return {};}
    std::vector<control::PluginStatus> statuses() const override{return {};}
    std::size_t parameterCount(model::ObjectId) const override{return 0;}
    std::vector<control::PluginParameterInfo> parameters(model::ObjectId,std::size_t,std::size_t) const override{return {};}
    std::optional<control::PluginParameterInfo> parameterInfo(model::ObjectId,const std::string&) const override{return {};}
    control::Result capture(model::ObjectId,std::vector<std::uint8_t>& out) override{out=bytes;return {};}
    std::vector<control::PluginWriteResult> pollWrites() override{return {};}

    control::Result requestRemoteEditor(model::ObjectId slot,const std::string& request,const std::string&) override
    {
        status={};status.request=request;status.slot=slot;status.state="pending";
        status.name="Protocol fixture";status.width=8;status.height=8;
        frame.reset();
        return {};
    }
    control::EditorStatus remoteEditorStatus(const std::string& request) const override
    {return request==status.request?status:control::EditorStatus{};}
    std::shared_ptr<const control::EditorFrame> remoteEditorFrame(const std::string& request) const override
    {
        if(request!=status.request || !frame) return {};
        // This deterministic source simulates an active capture clock. The
        // explicit expiry command freezes it for the stale-frame assertion.
        if(frame->receivedMs!=1) frame->receivedMs=double(control::pluginProgressClock());
        return frame;
    }
    control::Result remoteEditorInput(const std::string& request,const std::string& token,const control::EditorInput& input) override
    {
        if(request!=status.request || token!=status.token || status.state!="active")
            return {control::Error::pluginUnavailable};
        if(blockInput) return {control::Error::editorModalDialogBlocking};
        status.inputSequence=input.sequence;
        ++status.inputs;
        bytes.push_back(std::uint8_t(input.kind));
        publish();
        return {};
    }
    void closeRemoteEditor(const std::string& request) override
    {if(request==status.request){frame.reset();status.state="closed";status.token.clear();}}
    void publish()
    {
        if(status.state=="pending"){status.state="active";status.token=juce::Uuid().toString().toStdString();}
        if(status.state!="active")return;
        auto next=std::make_shared<control::EditorFrame>();
        next->sequence=frame?frame->sequence+1:1;
        next->inputSequence=status.inputSequence;
        next->width=next->height=next->logicalWidth=next->logicalHeight=8;
        next->receivedMs=double(control::pluginProgressClock());
        std::ifstream stream(jpeg,std::ios::binary);
        next->jpeg.assign(std::istreambuf_iterator<char>(stream),std::istreambuf_iterator<char>());
        frame=std::move(next);
    }
};
void serveDurableHttpQa(const std::filesystem::path& directory)
{
    const auto allowed = directory / "approved";
    std::filesystem::create_directories(allowed);
    auto engine = std::make_unique<opendaw::engine::AudioEngine>();
    opendaw::control::CommandService commands(*engine);
    FixtureEditor editor;
    editor.jpeg=directory/"editor-fixture.jpg";
    const bool editorFixture=std::filesystem::is_regular_file(editor.jpeg);
    if(editorFixture)
    {
        commands.setPluginController(&editor);
        const auto track=commands.execute(control::AddTrack{model::TrackKind::midi,"MCP editor fixture"});
        const model::PluginDescription description{"vst3:c311:fixture","C311 editor fixture","OpenDAW","c311-fixture.vst3","Synth",101,true,0,2};
        const auto slot=commands.execute(control::PluginTransaction{{control::LoadPlugin{track.id,0,true,description,"11111111111111111111111111111111"}}});
        check(track.ok() && slot.ok(),"Fixture plugin on local MIDI track");
    }
    Bridge bridge(commands,directory/"node-id");
    juce::String reference = juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_HTTP_REFERENCE",{});
    const auto proof = bridge.configureHttpMcp([&] { return Bridge::HttpMcpContext{reference,48160,true}; });
    bridge.setPolicy({true,true,true,true,{}, {allowed},true,2});
    check(bridge.policy().enabled && proof.isNotEmpty(),"HTTP test bridge and worker proof");
    std::cout << "READY " << proof << std::endl;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(90);
    const auto control = directory/"control.txt";
    while (std::chrono::steady_clock::now() < deadline)
    {
        bridge.pump();
        if (std::filesystem::exists(control))
        {
            std::string action, value;
            {
                std::ifstream request(control);
                request >> action >> value;
            }
            std::filesystem::remove(control);
            if (action == "stop") { bridge.shutdown(); return; }
            const auto arg = juce::String(value);
            if (action == "issue" || action == "issue_stdio")
            {
                const auto key = action == "issue_stdio" ? bridge.issueStdioMcpKey() : bridge.issueHttpMcpKey();
                check(key.isNotEmpty(),"Issue individual MCP client key");
                std::cout << "KEY " << key << std::endl;
                continue;
            }
            bool ok = false;
            if (action == "reference") { reference = arg; ok = true; }
            if (action == "approval") ok = bridge.decideMcpOperation(arg,true);
            if (action == "grant_kontakt_attach") ok = bridge.grantMcpSession(arg,8u);
            if (action == "grant_kontakt_edit") ok = bridge.grantMcpSession(arg,8u|128u);
            if (editorFixture && action=="publish_editor"){editor.publish();ok=true;}
            if (editorFixture && action=="block_editor_input"){editor.blockInput=arg=="on";ok=true;}
            if (editorFixture && action=="expire_editor"){if(editor.frame)editor.frame->receivedMs=1;ok=true;}
            if (editorFixture && action=="revoke_editor_client")ok=bridge.revokeMcpSession(arg);
            if (action == "revoke") ok = bridge.revokeHttpMcpGrant(arg);
            if (action == "revoke_stdio") ok = bridge.revokeStdioMcpGrant(arg);
            if (action == "forged")
            {
                Request forged;
                forged.clientId = "forged";
                forged.requestId = "forged";
                forged.name = "create_midi_track";
                forged.arguments = object({{"name","Denied"},{"request_id","forged"},
                    {"bridge_epoch",bridge.epoch()},{"expected_revision",id(commands.snapshot().revision)}});
                forged.session = object({{"name","OpenCode"},{"token",juce::String::repeatedString("1",64)},
                    {"readOnly",false},{"remote",true},{"httpTransport","loopback-http-token"},
                    {"httpAuthorization",object({{"reference",reference},{"verifier",arg},
                         {"proof",juce::String::repeatedString("2",64)}})}});
                const auto request = bridge.post(requestJson(forged),std::chrono::seconds(1),42);
                bridge.pump();
                ok = request->wait()["code"].toString() == "permission_denied";
            }
            if (action == "save_stdio" || action == "edit_stdio" || action == "scope_stdio")
            {
                const auto status = bridge.mcpPermissionStatus()["sessions"];
                for (const auto& session : *status.getArray())
                    if (session["id"].toString() == arg)
                    {
                        const auto client = session["stdioIdentity"]["id"].toString();
                        const bool fileScope = action == "scope_stdio";
                        ok = bridge.saveStdioMcpGrant(client,arg,
                            fileScope ? 33u : action == "edit_stdio" ? 2u : 1u,
                            fileScope ? 28u : 0u,fileScope,fileScope);
                        break;
                    }
            }
            if (action == "save" || action == "edit" || action == "mixer_scope" || action == "file_scope")
            {
                const auto status = bridge.mcpPermissionStatus()["sessions"];
                for (const auto& session : *status.getArray())
                    if (session["id"].toString() == arg)
                    {
                        const auto client = session["httpIdentity"]["id"].toString();
                        const bool fileScope = action == "file_scope";
                        ok = bridge.saveHttpMcpGrant(client,arg,
                            fileScope ? 35u : action == "mixer_scope" ? 4u : action == "edit" ? 2u : 3u,
                            fileScope ? 28u : 0u,false,fileScope);
                        break;
                    }
            }
            {std::ofstream reply(directory/"control.tmp");reply<<(ok?"ok":"denied");}
            std::filesystem::rename(directory/"control.tmp",directory/"control-result.txt");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    throw std::runtime_error("Durable HTTP MCP QA host deadline");
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"phase5e case and own root");const std::string mode=argv[1];
        const auto directory=std::filesystem::absolute(std::filesystem::u8path(argv[2]));
        if(mode=="serve_http_durable_qa"){serveDurableHttpQa(directory);return 0;}
        const auto root=directory/juce::Uuid().toString().toStdString();Phase5Fixture f(root);auto& editor=f.commands.soundFontEditor();const auto originalDaw=f.commands.snapshot();
        if(mode=="serve_https_qa"){serveHttpsQa(f,std::filesystem::absolute(std::filesystem::u8path(argv[2])));return 0;}
        if(mode=="submix_schemas")
        {
            const auto rows=juce::JSON::parse(juce::File(OPENDAW_PRE_SUBMIX_SCHEMAS).loadFileAsString());check(rows.isArray() && rows.size()==237,"All 237 published schemas frozen from previous release");
            for(const auto& row:*rows.getArray()){const auto* t=tool(row["name"].toString());check(t && encode(canonical(t->schema))==encode(canonical(row["inputSchema"])),"Every published input schema exactly unchanged");}check(tools().size()==419 && tool("edit_submix"),"One necessary additive group command");return 0;
        }
        if(mode=="cluster_readiness")
        {
            const auto result=f.call("get_application_info");good(result);const auto readiness=result["data"]["cluster_readiness"];check(readiness["status"]==Json("offline_c2_available") && !bool(readiness["network_audio"]) && !bool(readiness["automatic_services"]) && int(readiness["project_format"])==33,"MCP reads disabled Foundation readiness");check(int(readiness["local_node"]["protocolMajor"])==1 && !bool(readiness["local_node"]["connected"]),"Existing protocol and disconnected status retained");return 0;
        }
        if(mode=="submix_permissions")
        {
            auto policy=f.bridge.policy();policy.allowEdit=false;f.bridge.setPolicy(policy);check(f.call("edit_submix",object({{"action","create"},{"name","Denied"}}))["code"]==Json("permission_denied"),"Create requires Edit");policy.allowEdit=true;policy.allowDestructive=false;f.bridge.setPolicy(policy);const auto created=f.call("edit_submix",object({{"action","create"},{"name","STRINGS"}}));good(created);check(f.call("edit_submix",object({{"action","dissolve"},{"group_id",created["data"]["id"]}}))["code"]==Json("permission_denied"),"Dissolve requires Destructive");return 0;
        }
        if(mode=="submix_common")
        {
            const auto args=object({{"action","create"},{"name","STRINGS"}});auto stale=f.request("edit_submix",args);stale["arguments"].getDynamicObject()->setProperty("expected_revision",id(999));check(f.send(stale)["code"]==Json("stale_revision"),"Group edit checks project revision");auto epoch=f.request("edit_submix",args);epoch["arguments"].getDynamicObject()->setProperty("bridge_epoch","expired");check(f.send(epoch)["code"]==Json("stale_epoch"),"Group edit checks bridge epoch");auto req=f.request("edit_submix",args);const auto first=f.send(req);good(first);const auto revision=f.commands.snapshot().revision;good(f.send(req));check(f.commands.snapshot().revision==revision,"Request replay is idempotent");const auto other=f.send(f.request("edit_submix",args,"second-writer"));check(other["code"]==Json("writer_conflict"),"Group edit respects Writer Lease");return 0;
        }
        if(mode=="submix_edits")
        {
            const auto created=f.call("edit_submix",object({{"action","create"},{"name","STRINGS"}}));good(created);const auto group=created["data"]["id"];const auto track=f.commands.execute(control::AddTrack{model::TrackKind::midi,"Cello"}).id;good(f.call("edit_submix",object({{"action","assign"},{"track_id",id(track)},{"group_id",group}})));const auto row=f.call("get_track",object({{"track_id",id(track)}}));good(row);check(row["data"]["submix_id"]==group,"Existing reader exposes group membership");good(f.call("edit_submix",object({{"action","collapse"},{"group_id",group},{"collapsed",true}})));good(f.call("edit_submix",object({{"action","assign"},{"track_id",id(track)},{"group_id",id(0)}})));good(f.call("edit_submix",object({{"action","dissolve"},{"group_id",group}})));check(f.commands.snapshot().trackCount==1,"Dissolve retains member");return 0;
        }
        if(mode=="import_font" || mode=="import_revocation")
        {
            f.import();good(f.file("export",root/"source.sf2"));f.waitSf();check(editor.status().lastError.ok(),"Own SF2 source");good(f.sf("project","new",object({{"discard",true}})));good(f.file("import_font",root/"source.sf2"));
            if(mode=="import_revocation"){auto policy=f.bridge.policy();policy.allowExternal=false;f.bridge.setPolicy(policy);f.waitSf();check(!editor.project().archive && !editor.status().lastError.ok(),"Revocation prevents prepared font commit");return 0;}
            f.waitSf();check(editor.status().lastError.ok() && editor.project().archive && editor.status().dirty,"Existing file tool creates independent editing copy");const auto status=f.call("get_soundfont_editor");good(status);check(int(status["data"]["progress"])==100 && status["data"]["warnings"].isArray(),"Import job progress and preservation warnings exposed");good(f.file("save",root/"copy.odsfproj"));f.waitSf();check(editor.status().lastError.ok(),"Imported editor project saved through grant");return 0;
        }
        if(mode=="schemas")
        {
            const auto frozen=juce::JSON::parse(juce::File(OPENDAW_PRE_PHASE5_SCHEMAS).loadFileAsString());check(frozen.isObject() && frozen.getDynamicObject()->getProperties().size()==228,"all 228 baseline schemas captured before additions");
            for(const auto& item:frozen.getDynamicObject()->getProperties()){const auto* t=tool(item.name.toString());check(t && encode(canonical(t->schema))==encode(canonical(item.value)),"every existing input schema remains exact");}
            check(tools().size()==419,"exactly nine missing capabilities added");unsigned retired{};for(const auto& t:tools())if(retiredLightGuideTool(t.name))++retired;check(retired==4 && tools().size()-retired==415,"four inert entries retained");return 0;
        }
        if(mode=="permissions")
        {
            auto policy=f.bridge.policy();policy.allowEdit=false;f.bridge.setPolicy(policy);
            check(f.sf("project","metadata",object({{"name","denied"}}))["code"]==Json("permission_denied"),"SF edit denied without Edit");
            check(f.call("edit_arranger_part",object({{"action","add"},{"name","denied"}}))["code"]==Json("permission_denied"),"dynamic edit denied without Edit");check(f.file("save",root/"denied.odsfproj")["code"]==Json("permission_denied"),"file write denied without Edit");check(editor.status().revision==0 && !std::filesystem::exists(root/"denied.odsfproj"),"denials leave data/files unchanged");return 0;
        }
        if(mode=="sf_common")
        {
            const auto args=object({{"scope","project"},{"action","metadata"},{"name","Denied"},{"expected_editor_revision",id(0)}});
            auto stale=f.request("edit_soundfont_editor",args);stale["arguments"].getDynamicObject()->setProperty("expected_revision",id(999));check(f.send(stale)["code"]==Json("stale_revision"),"new SF mutations keep common DAW revision protection");
            auto epoch=f.request("edit_soundfont_editor",args);epoch["arguments"].getDynamicObject()->setProperty("bridge_epoch","expired");check(!bool(f.send(epoch)["ok"]),"new SF mutations keep epoch protection");
            auto mismatch=f.request("edit_soundfont_editor",args);mismatch["arguments"].getDynamicObject()->setProperty("request_id","different");check(!bool(f.send(mismatch)["ok"]),"new SF mutations require matching request identity");check(editor.status().revision==0,"common security failures have no editor side effects");return 0;
        }
        if(mode=="sf_gui_owner")
        {
            fixtures::wave(root/"gui.wav",48000,1,std::vector<float>(48000,.1f));check(editor.importSample(root/"gui.wav").ok(),"GUI starts shared worker");check(f.file("cancel")["code"]==Json("soundfont_job_not_owned"),"MCP cannot cancel GUI worker");f.bridge.setPolicy(f.bridge.policy());f.waitSf();check(editor.status().lastError.ok() && editor.project().samples.size()==1,"MCP policy changes retain GUI job");return 0;
        }
        if(mode=="sf_history_paths")
        {
            f.import();const auto instrument=editor.project().instruments.front().id,zone=editor.project().instruments.front().zones.front().id,sample=editor.project().samples.front().id;good(f.sf("zone","delete",object({{"instrument_id",id(instrument)},{"id",id(zone)}})));good(f.sf("sample","delete",object({{"id",id(sample)}})));auto policy=f.bridge.policy();std::filesystem::create_directory(root/"allowed");policy.directory=root/"allowed";f.bridge.setPolicy(policy);const auto before=editor.status().revision;check(!bool(f.sf("project","undo")["ok"]),"SF undo cannot restore private sample origins through narrower grant");check(editor.status().revision==before && editor.project().samples.empty(),"denied SF undo leaves shared data/history untouched");return 0;
        }
        if(mode=="sf_revision")
        {
            auto a=object({{"scope","project"},{"action","metadata"},{"name","stale"},{"expected_editor_revision",id(0)}});const auto request=f.request("edit_soundfont_editor",a);check(editor.edit(control::SfSetMetadata{"GUI","",""}).ok(),"GUI changes shared editor");check(f.send(request)["code"]==Json("stale_editor_revision") && editor.project().name=="GUI","editor revision protects independent state");return 0;
        }
        if(mode=="sf_identity")
        {
            auto args=object({{"scope","instrument"},{"action","put"},{"name","One"},{"expected_editor_revision",id(0)}});const auto request=f.request("edit_soundfont_editor",args,"dj-owner","sf-stable");good(f.send(request));good(f.send(request));check(editor.project().instruments.size()==1 && editor.status().revision==1,"request replay cannot duplicate SF object");auto other=f.request("edit_soundfont_editor",object({{"scope","project"},{"action","metadata"},{"name","Other"},{"expected_editor_revision",id(1)}}),"foreign");check(f.send(other)["code"]==Json("writer_conflict"),"SF shares single writer lease");return 0;
        }
        if(mode=="sf_metadata" || mode=="sf_history")
        {
            good(f.sf("project","metadata",object({{"name","Owned bank"},{"author","QA"},{"description","Embedded source"}})));good(f.sf("instrument","put",object({{"name","Keys"}})));check(editor.project().instruments.size()==1,"same editor receives MCP instrument");
            if(mode=="sf_history"){good(f.sf("project","undo"));check(editor.project().instruments.empty(),"independent SF undo");good(f.sf("project","redo"));check(editor.project().instruments.size()==1,"independent SF redo");}
            auto read=f.call("get_soundfont_editor",object({{"section","project"}}));good(read);check(read["data"]["name"]==Json("Owned bank") && f.commands.snapshot().revision==originalDaw.revision && !f.commands.snapshot().dirty,"SF history does not dirty DAW");return 0;
        }
        if(mode=="sf_objects" || mode=="sf_zones" || mode=="sf_invalid" || mode=="sf_paging")
        {
            f.import();const auto instrument=editor.project().instruments.front().id,zone=editor.project().instruments.front().zones.front().id,preset=editor.project().presets.front().id;
            if(mode=="sf_objects")
            {good(f.sf("instrument","duplicate",object({{"id",id(instrument)},{"name","Copy"}})));auto refs=array();refs.append(id(editor.project().instruments.back().id));good(f.sf("preset","put",object({{"id",id(preset)},{"instrument_ids",refs},{"program",7},{"bank",1},{"name","Assigned"}})));check(editor.project().presets.front().program==7 && editor.project().presets.front().instruments.front()==editor.project().instruments.back().id,"preset assignment and bank/program share GUI data");good(f.sf("preset","duplicate",object({{"id",id(preset)},{"name","Second"},{"program",8},{"bank",1}})));check(editor.project().presets.size()==2,"independent preset copy");}
            if(mode=="sf_zones")
            {auto generators=array();generators.append(object({{"kind",8},{"amount",12000}}));good(f.sf("zone","put",object({{"instrument_id",id(instrument)},{"id",id(zone)},{"key_low",36},{"key_high",84},{"velocity_low",20},{"root_key",60},{"loop_start",100},{"loop_end",1000},{"loop_mode",1},{"pan",120},{"attack",-6000},{"generators",generators}})));good(f.sf("zone","duplicate",object({{"instrument_id",id(instrument)},{"id",id(zone)}})));const auto copy=editor.project().instruments.front().zones.back().id;good(f.sf("zone","move",object({{"instrument_id",id(instrument)},{"id",id(copy)},{"index",0}})));const auto& z=editor.project().instruments.front().zones.front();check(z.id==copy && z.loopEnd==1000 && z.keyLow==36 && z.envelope.attack==-6000 && z.generators.size()==1,"zone ranges, loops, envelope, generators and order retained");}
            if(mode=="sf_invalid")
            {const auto before=editor.status().revision;check(!bool(f.sf("zone","put",object({{"instrument_id",id(instrument)},{"id",id(zone)},{"key_low",100},{"key_high",20}}))["ok"]),"invalid keyrange rejected");check(editor.status().revision==before,"invalid zone creates no history");check(!bool(f.sf("preset","duplicate",object({{"id",id(preset)},{"program",0},{"bank",0}}))["ok"]),"preset collision rejected");}
            if(mode=="sf_paging")
            {for(unsigned n=0;n<70;++n)good(f.sf("zone","duplicate",object({{"instrument_id",id(instrument)},{"id",id(zone)}})));auto first=f.call("get_soundfont_editor",object({{"section","zones"},{"instrument_id",id(instrument)},{"limit",64}}));good(first);check(first["data"]["items"].size()>0 && !first["data"]["next_offset"].isVoid() && encode(first).getNumBytesAsUTF8()<maxMessageBytes,"byte-bounded SF page");const auto revision=editor.status().revision;good(f.sf("project","metadata",object({{"author","changed"}})));check(f.call("get_soundfont_editor",object({{"section","zones"},{"instrument_id",id(instrument)},{"editor_revision",id(revision)}}))["code"]==Json("stale_editor_revision"),"SF paging refuses mixed revisions");}
            return 0;
        }
        if(mode=="sf_destructive" || mode=="sf_paths" || mode=="sf_external")
        {
            f.import();auto policy=f.bridge.policy();if(mode=="sf_destructive")policy.allowDestructive=false;else if(mode=="sf_external")policy.allowExternal=false;else{std::filesystem::create_directory(root/"allowed");policy.directory=root/"allowed";}f.bridge.setPolicy(policy);
            if(mode=="sf_destructive"){const auto instrument=editor.project().instruments.front().id;check(f.sf("instrument","delete",object({{"id",id(instrument)},{"remove_references",true}}))["code"]==Json("permission_denied"),"object deletion needs Destructive");check(f.sf("project","new",object({{"discard",true}}))["code"]==Json("permission_denied"),"dirty discard needs Destructive");check(f.file("save",root/"existing.odsfproj",object({{"overwrite",true}}))["code"]==Json("permission_denied"),"overwrite capability requires Destructive before worker");}
            else if(mode=="sf_external")check(f.file("save",root/"denied.odsfproj")["code"]==Json("permission_denied"),"external folder permission separate from Edit");
            else{check(f.call("get_soundfont_editor",object({{"section","samples"}}))["code"]==Json("path_denied"),"narrow grant protects GUI sample metadata");check(f.file("export",root/"allowed/leak.sf2")["code"]==Json("path_denied"),"private GUI sample cannot be exported into allowed folder");check(!std::filesystem::exists(root/"allowed/leak.sf2"),"no private export side effects");}
            return 0;
        }
        if(mode=="sf_files" || mode=="sf_overwrite" || mode=="sf_epoch" || mode=="sf_commit_revision" || mode=="sf_cancel_owner" || mode=="sf_open_origins" || mode=="sf_inspection")
        {
            f.import();good(f.file("save",root/"bank.odsfproj"));f.waitSf();check(editor.status().lastError.ok() && !editor.status().dirty,"real embedded editing file saved");
            if(mode=="sf_overwrite"){good(f.file("save",root/"bank.odsfproj"));f.waitSf();check(!editor.status().lastError.ok(),"default refuses existing editing file");good(f.file("save",root/"bank.odsfproj",object({{"overwrite",true}})));f.waitSf();check(editor.status().lastError.ok(),"explicit permitted guarded overwrite");return 0;}
            if(mode=="sf_open_origins")
            {auto policy=f.bridge.policy();const auto allowed=root/"allowed";std::filesystem::create_directory(allowed);std::filesystem::copy_file(root/"bank.odsfproj",allowed/"bank.odsfproj");policy.directory=allowed;f.bridge.setPolicy(policy);good(f.file("open",allowed/"bank.odsfproj"));f.waitSf();check(!editor.status().lastError.ok() && editor.status().file==root/"bank.odsfproj","embedded private origin rejected before replacing shared editor");return 0;}
            if(mode=="sf_epoch" || mode=="sf_commit_revision" || mode=="sf_cancel_owner")
            {good(f.file("open",root/"bank.odsfproj"));const auto before=editor.status().revision;
             if(mode=="sf_epoch")f.bridge.setPolicy(f.bridge.policy());
             else if(mode=="sf_commit_revision")check(f.commands.execute(control::SetTempo{123}).ok(),"GUI DAW edit races pending SF open");
             else{auto request=f.request("soundfont_file",object({{"action","cancel"},{"expected_editor_revision",id(before)}}),"foreign");check(f.send(request)["code"]==Json("writer_conflict"),"foreign client cannot cancel SF job");good(f.file("cancel"));}
             f.waitSf();check(!editor.status().lastError.ok() && editor.status().revision==before,"revoked/stale/canceled result cannot commit");return 0;}
            good(f.file("export",root/"bank.sf2"));f.waitSf();check(editor.status().lastError.ok(),"real SF2 exported");
            if(mode=="sf_inspection"){good(f.file("inspect",root/"bank.sf2"));f.waitSf();auto inspect=f.call("get_soundfont_editor",object({{"section","inspection_zones"}}));good(inspect);check(editor.status().readOnly && inspect["data"]["items"].size()==2,"stereo writer inspects as two linked sample zones");check(!bool(f.sf("project","metadata",object({{"name","lossy"}}))["ok"]),"foreign SF2 remains read-only");good(f.sf("project","return"));check(!editor.status().readOnly,"explicit return retains editing project");}
            else{good(f.sf("project","new",object({{"name","Blank"}})));good(f.file("open",root/"bank.odsfproj"));f.waitSf();check(editor.project().samples.size()==1 && editor.project().presets.size()==1,"saved embedded project reopens independently");const auto independent=instruments::inspectSf2(root/"bank.sf2");check(independent.status.ok() && independent.samples.size()==2,"real RIFF SF2 export independent inspection");}
            return 0;
        }
        if(mode=="dynamic_parts" || mode=="dynamic_pattern" || mode=="dynamic_permissions")
        {
            // The default five-part style is loaded from the same catalog used by GUI.
            const auto styles=f.commands.arrangerStyles();check(!styles.empty(),"validated style catalog");good(f.call("load_arranger_style",object({{"style_id",juce::String::fromUTF8(styles.front().id.c_str())},{"new_parts",true}})));
            good(f.call("edit_arranger_part",object({{"action","add"},{"name","Brass"},{"role",5},{"channel",6}})));check(f.commands.arrangerSettings().style.parts.size()==6,"MCP adds sixth real part");
            if(mode=="dynamic_parts"){good(f.call("edit_arranger_part",object({{"action","update"},{"part",5},{"name","Choir"},{"volume",.6},{"pan",.2}})));good(f.call("edit_arranger_part",object({{"action","duplicate"},{"part",5},{"name","Strings"}})));good(f.call("edit_arranger_part",object({{"action","move"},{"part",6},{"index",0}})));check(f.commands.arrangerSettings().style.parts.front().name=="Strings","shared reorder reflects GUI immediately");good(f.call("undo"));check(f.commands.arrangerSettings().style.parts.back().name=="Strings","common DAW undo restores part order");}
            if(mode=="dynamic_pattern"){good(f.call("edit_dynamic_style_pattern",object({{"action","add"},{"part",5},{"section",7},{"tick",0},{"length",240},{"degree",0},{"octave",0},{"velocity",90},{"chromatic",0}})));auto notes=f.call("get_dynamic_style_pattern",object({{"part",5},{"section",7}}));good(notes);check(notes["data"]["notes"].size()==1,"new part pattern reader returns real event");good(f.call("edit_arranger_part",object({{"action","route"},{"part",5},{"section",7},{"target",0},{"velocity_percent",75}})));check(f.commands.arrangerSettings().style.sections[7].parts[5].target==0,"all section routes address dynamic part");}
            if(mode=="dynamic_permissions"){auto policy=f.bridge.policy();policy.allowDestructive=false;f.bridge.setPolicy(policy);const auto revision=f.commands.snapshot().revision;check(f.call("edit_arranger_part",object({{"action","remove"},{"part",5}}))["code"]==Json("permission_denied"),"part removal needs Destructive");check(f.commands.snapshot().revision==revision,"denied removal keeps history");}
            return 0;
        }
        if(mode.starts_with("playlist_") || mode=="meters")
        {
            const auto source=root/"track.wav";fixtures::wave(source,48000,2,std::vector<float>(48000,.1f));auto& workspace=f.commands.djWorkspace();std::uint64_t playlist{};check(workspace.editCollections([&](auto& c){playlist=engine::nextDjCollectionId(c);c.playlists.push_back({playlist,"Owned",{{playlist+1,source,.1,.8}}});return true;}),"own playlist with mix points");
            if(mode=="meters"){good(f.call("set_dj_mode",object({{"enabled",true}})));good(f.call("load_dj_deck",object({{"deck",0},{"path",p(source)}})));check(f.commands.dj().waitForBuffered(0,512),"real source ready");f.audio.setAudioOutputCount(2,true);good(f.call("dj_play",object({{"deck",0}})));std::array<float,512> l{},r{};f.audio.render(l.data(),r.data(),512);const auto status=f.call("get_dj_deck",object({{"deck",0}}));good(status);check(double(status["data"]["meters"]["peak"][0])>.05,"MCP exposes actual stereo sample meter");const auto revision=f.commands.dj().dataRevision();good(f.call("dj_reset_deck_meters",object({{"deck",0}})));check(f.commands.dj().dataRevision()==revision,"meter reset does not dirty DJ data");return 0;}
            if(mode=="playlist_paths")
            {const auto allowed=root/"allowed";std::filesystem::create_directory(allowed);std::string error;check(engine::writeDjPlaylistFile(allowed/"private.odplaylist",workspace.collections().playlists.front(),false,error),"allowed playlist refers to private media");auto policy=f.bridge.policy();policy.directory=allowed;f.bridge.setPolicy(policy);check(f.call("dj_save_playlist",object({{"playlist_id",id(playlist)},{"path",p(allowed/"leak.odplaylist")}}))["code"]==Json("path_denied"),"cannot export private GUI media references");good(f.call("dj_open_playlist",object({{"path",p(allowed/"private.odplaylist")}})));f.waitJob();check(workspace.status().phase!=engine::DjJobPhase::complete && workspace.collections().playlists.size()==1,"playlist reference policy rechecked before owner commit");return 0;}
            if(mode=="playlist_permissions"){auto policy=f.bridge.policy();policy.allowExternal=false;f.bridge.setPolicy(policy);check(f.call("dj_save_playlist",object({{"playlist_id",id(playlist)},{"path",p(root/"no.odplaylist")}}))["code"]==Json("permission_denied"),"playlist files need External");policy.allowExternal=true;policy.allowDestructive=false;f.bridge.setPolicy(policy);check(f.call("dj_save_playlist",object({{"playlist_id",id(playlist)},{"path",p(root/"no.odplaylist")},{"overwrite",true}}))["code"]==Json("permission_denied"),"playlist overwrite needs Destructive");return 0;}
            good(f.call("dj_save_playlist",object({{"playlist_id",id(playlist)},{"path",p(root/"own.odplaylist")}})));f.waitJob();check(workspace.status().phase==engine::DjJobPhase::complete,"same GUI playlist worker writes file");
            if(mode=="playlist_queue"){good(f.call("dj_edit_automix_queue",object({{"action","replace"},{"playlist_id",id(playlist)}})));check(workspace.collections().queue.size()==1 && workspace.collections().queue.front().mixIn==.1 && workspace.collections().queue.front().mixOut==.8,"existing queue tool preserves playlist mix points");return 0;}
            good(f.call("dj_open_playlist",object({{"path",p(root/"own.odplaylist")}})));if(mode=="playlist_epoch")f.bridge.setPolicy(f.bridge.policy());if(mode=="playlist_revision")f.commands.dj().setCrossfader(.7);f.waitJob();
            if(mode=="playlist_epoch" || mode=="playlist_revision")check(workspace.status().phase!=engine::DjJobPhase::complete && workspace.collections().playlists.size()==1,"stale/revoked playlist read cannot commit");
            else{check(workspace.collections().playlists.size()==2 && workspace.collections().queue.empty(),"independent open creates new playlist without implicit playback");const auto read=f.call("dj_get_workspace_status");good(read);check(read["data"]["playlist_id"]==id(workspace.collections().playlists.back().id),"MCP returns newly opened identity");}
            return 0;
        }
        throw std::runtime_error("unknown phase5e case");
    }
    catch(const std::exception& e){std::cerr<<"PHASE5E FAILED: "<<e.what()<<'\n';return 1;}
}

#endif
