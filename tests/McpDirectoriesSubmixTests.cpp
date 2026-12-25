#define OPENDAW_PHASE5E_FIXTURE_ONLY
#include "Phase5eBridgeTests.cpp"
#undef OPENDAW_PHASE5E_FIXTURE_ONLY
#include <fstream>
#include <opendaw/control/ProjectFile.h>
#ifdef _WIN32
#include <windows.h>
#include <winioctl.h>
#include <cstring>
#endif

int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"case and isolated QA root");const std::string mode=argv[1];
        const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]))/juce::Uuid().toString().toStdString();Phase5Fixture f(root);
        const auto a=root/"projects",b=root/"fonts",c=root/"exports";
        for(const auto& p:{a,b,c})std::filesystem::create_directory(p);
        auto policy=f.bridge.policy();policy.directory.clear();policy.directories={a,b,c};f.bridge.setPolicy(policy);
        if(mode=="schemas")
        {
            const auto rows=juce::JSON::parse(juce::File(OPENDAW_PRE_DIRECTORIES_SCHEMAS).loadFileAsString());check(rows.isArray() && rows.size()==238,"All 238 preceding input schemas frozen from shipped server");
            for(const auto& row:*rows.getArray()){const auto* t=tool(row["name"].toString());check(t && encode(canonical(t->schema))==encode(canonical(row["inputSchema"])),"Published schema unchanged");}
            for(const auto* name:{"list_approved_directories","get_submix_group","create_submix_group","update_submix_group"})
                check(tool(name)!=nullptr,"Required directory and submix tool is available");
            return 0;
        }
        if(mode=="discovery" || mode=="remove" || mode=="clear" || mode=="external" || mode=="restart")
        {
            auto listed=f.call("list_approved_directories");good(listed);check(listed["data"]["items"].size()==3 && int(listed["data"]["count"])==3,"Three independently selected directories discoverable");
            if(mode=="remove"){policy.directories.erase(policy.directories.begin()+1);f.bridge.setPolicy(policy);listed=f.call("list_approved_directories");good(listed);check(listed["data"]["items"].size()==2,"Individual root revoked");check(!bool(f.file("save",b/"denied.odsfproj")["ok"]),"Revoked root denied");good(f.file("save",c/"allowed.odsfproj"));f.waitSf();check(f.commands.soundFontEditor().status().lastError.ok(),"Other grant survives");}
            if(mode=="clear"){policy.directories.clear();f.bridge.setPolicy(policy);check(int(f.call("list_approved_directories")["data"]["count"])==0,"All grants revoked");check(!bool(f.file("save",a/"denied.odsfproj")["ok"]),"No write after revoke all");}
            if(mode=="external"){policy.allowExternal=false;f.bridge.setPolicy(policy);check(f.call("list_approved_directories")["code"]==Json("permission_denied"),"External needed even for path disclosure");check(!bool(f.file("save",a/"denied.odsfproj")["ok"]),"External required for writes");}
            if(mode=="restart"){f.bridge.shutdown();f.bridge.setPolicy({true,true,true,true,{}});check(int(f.call("list_approved_directories")["data"]["count"])==0,"Fresh session restores no folders");}
            return 0;
        }
        if(mode=="paths" || mode=="junction" || mode=="rename" || mode=="hardlink" || mode=="revoke" || mode=="reparse_change")
        {
            auto access=std::make_shared<model::DirectoryAccess>(std::vector<std::filesystem::path>{a,b,c});
            if(mode=="paths")
            {
                check(access->allows(a/"new.opendaw") && access->allows(b/"new.sf2") && access->allows(c/"new.wav"),"Nonexisting files under all three roots allowed");
                check(!access->allows(root/"projects-private"/"secret") && !access->allows(a/".."/"private") && !access->allows("relative.wav") && !access->allows(a/"missing"/"new.wav"),"Boundary, traversal, relative and absent parent denied");
                check(!access->allows(std::filesystem::path(L"\\\\server\\share\\x.wav")) && !access->allows(std::filesystem::path(L"\\\\?\\C:\\x.wav")) && !access->allows(a/"x.wav:secret"),"UNC, device paths and alternate streams denied");check(!access->allows(a/std::filesystem::path(L"COM\u00b9.wav")) && !access->allows(a/"NUL .txt"),"Windows extended DOS-device aliases denied");
                auto upper=a.native();std::transform(upper.begin(),upper.end(),upper.begin(),::towupper);check(access->allows(std::filesystem::path(upper)/"NEW.WAV"),"Windows case equivalence");
                return 0;
            }
            if(mode=="revoke"){model::DirectoryAccess::Scope scope(access);access->revoke();bool denied=false;try{auto commit=model::DirectoryAccess::publication(a/"no.wav");}catch(...){denied=true;}check(denied && !access->allows(a/"no.wav"),"Old job capability immediately unusable");return 0;}
#ifdef _WIN32
            if(mode=="reparse_change")
            {
                const auto target=root.native(),substitute=L"\\??\\"+target;
                std::vector<unsigned char> bytes(16+(substitute.size()+1+target.size()+1)*sizeof(wchar_t));
                const ULONG tag=IO_REPARSE_TAG_MOUNT_POINT;const USHORT dataLength=USHORT(bytes.size()-8),subLength=USHORT(substitute.size()*2),printOffset=USHORT(subLength+2),printLength=USHORT(target.size()*2);
                std::memcpy(bytes.data(),&tag,4);std::memcpy(bytes.data()+4,&dataLength,2);std::memcpy(bytes.data()+10,&subLength,2);std::memcpy(bytes.data()+12,&printOffset,2);std::memcpy(bytes.data()+14,&printLength,2);std::memcpy(bytes.data()+16,substitute.c_str(),subLength+2);std::memcpy(bytes.data()+16+printOffset,target.c_str(),printLength+2);
                const auto handle=CreateFileW(a.c_str(),FILE_WRITE_DATA|FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);check(handle!=INVALID_HANDLE_VALUE,"Attacker can request directory mutation without share conflict");DWORD returned{};
                const bool changed=DeviceIoControl(handle,FSCTL_SET_REPARSE_POINT,bytes.data(),DWORD(bytes.size()),nullptr,0,&returned,nullptr);const auto error=GetLastError();CloseHandle(handle);check(!changed && error==ERROR_DIR_NOT_EMPTY,"Locked session entry prevents converting an approved empty directory into a junction");
                check(access->allows(a/"safe.txt"),"Legitimate writes remain authorized");std::ofstream(a/"safe.txt")<<"QA";check(std::filesystem::file_size(a/"safe.txt")==2,"Legitimate writes remain possible");return 0;
            }
            if(mode=="rename"){check(access->allows(a/"new.wav"),"Parent pinned");check(!MoveFileExW(a.c_str(),(root/"renamed").c_str(),0),"Granted root cannot change identity during job");return 0;}
            if(mode=="junction")
            {
                // Junction creation does not require Developer Mode or symlink privilege.
                const auto link=a/"escape";const auto command=L"cmd.exe /d /c mklink /J \""+link.native()+L"\" \""+root.native()+L"\" >NUL";
                check(_wsystem(command.c_str())==0,"Real NTFS junction fixture created");check(!access->allows(link/"private.wav"),"Real junction cannot escape grant");return 0;
            }
            if(mode=="hardlink"){std::ofstream(root/"private.txt")<<"private";check(CreateHardLinkW((a/"alias.txt").c_str(),(root/"private.txt").c_str(),nullptr),"Hardlink fixture");check(!access->allows(a/"alias.txt"),"Hardlink alias refused");return 0;}
#endif
        }
        if(mode=="save" || mode=="soundfont" || mode=="playlist")
        {
            if(mode=="save")
            {
                for(const auto& folder:{a,b,c}){auto started=f.call("save_project_as",object({{"path",p(folder/"session.opendaw")}}));good(started);Json state;for(int i=0;i<5000;++i){state=f.call("get_operation",object({{"operation_id",started["data"]["operation_id"]}}));good(state);if(state["data"]["status"]==Json("completed"))break;std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(state["data"]["status"]==Json("completed") && bool(state["data"]["result"]["ok"]) && std::filesystem::exists(folder/"session.opendaw"),"Project snapshot committed in every root");}return 0;
            }
            if(mode=="soundfont"){fixtures::wave(b/"sample.wav",32000,1,std::vector<float>(32000,.2f));good(f.file("import",b/"sample.wav"));f.waitSf();good(f.file("save",a/"bank.odsfproj"));f.waitSf();check(f.commands.soundFontEditor().status().lastError.ok(),"Cross-root SoundFont project save");good(f.file("export",c/"bank.sf2"));f.waitSf();check(f.commands.soundFontEditor().status().lastError.ok() && std::filesystem::exists(c/"bank.sf2"),"Cross-root SF2 export");return 0;}
            auto& workspace=f.commands.djWorkspace();std::uint64_t playlist{};check(workspace.editCollections([&](auto& data){playlist=engine::nextDjCollectionId(data);data.playlists.push_back({playlist,"QA",{}});return true;}),"QA playlist");good(f.call("dj_save_playlist",object({{"playlist_id",id(playlist)},{"path",p(c/"playlist.odplaylist")}})));f.waitJob();check(workspace.status().phase==engine::DjJobPhase::complete,"Playlist saved under third grant");return 0;
        }
        if(mode=="audio" || mode=="export_revoke" || mode=="stems")
        {
            const auto wave=b/"constant.wav";fixtures::wave(wave,48000,1,std::vector<float>(48000,.1f));const auto track=f.commands.execute(control::AddTrack{model::TrackKind::audio,"QA"}).id;
            model::AudioClip clip;clip.name="QA";clip.sourcePath=fixtures::utf8(wave);clip.sourceFrames=48000;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=1920;check(f.commands.execute(control::AttachAudioClip{track,clip}).ok(),"QA audio source");
            auto started=f.call(mode=="stems"?"export_stems":"export_audio",object({{"path",p(c/(mode=="stems"?"stems":"mix.wav"))},{"realtime_pacing",mode=="export_revoke"},{"bits",32}}));good(started);
            if(mode=="export_revoke"){for(int i=0;i<5000 && !f.commands.audioExportStatus().completedFrames && f.commands.audioExportStatus().running;++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(f.commands.audioExportStatus().completedFrames>0,"Real writer rendered frames before revocation");policy.directories.erase(policy.directories.begin()+2);f.bridge.setPolicy(policy);}
            for(int i=0;i<10000 && f.commands.audioExportStatus().running;++i){f.bridge.pump();std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            const auto state=f.commands.audioExportStatus();check(state.done,"Actual export worker settles");
            if(mode=="export_revoke")check(!state.result.ok && !std::filesystem::exists(c/"mix.wav"),"Revoked active writer cannot publish destination");
            else check(state.result.ok && std::filesystem::exists(c/(mode=="stems"?"stems":"mix.wav")),"Actual audio/stem output in third grant");return 0;
        }
        const auto one=f.commands.execute(control::AddTrack{model::TrackKind::midi,"Violin"}).id,two=f.commands.execute(control::AddTrack{model::TrackKind::midi,"Viola"}).id,three=f.commands.execute(control::AddTrack{model::TrackKind::midi,"Cello"}).id;
        auto members=array();for(auto t:{one,two,three})members.append(id(t));
        const auto made=f.call("create_submix_group",object({{"name",juce::String::fromUTF8("STRINGS – Streicher 日本")},{"colour",double(0xff55aa88)},{"index",0},{"track_ids",members}}));good(made);const auto group=made["data"]["id"];
        if(mode=="create" || mode=="configure" || mode=="undo" || mode=="persist")
        {
            auto read=f.call("get_submix_group",object({{"group_id",group}}));good(read);check(read["data"]["member_ids"].size()==3,"Three actual MIDI members");
            if(mode=="undo"){good(f.call("undo"));check(f.commands.snapshot().trackCount==3,"One Undo removes bus and restores all members atomically");good(f.call("redo"));check(f.call("get_submix_group",object({{"group_id",group}}))["data"]["member_ids"].size()==3,"One Redo restores stable group and routing");return 0;}
            good(f.call("update_submix_group",object({{"group_id",group},{"name","ENSEMBLE"},{"colour",double(0xff8866aa)},{"volume",.6},{"pan",-.2},{"mute",true},{"solo",true},{"index",0}})));
            read=f.call("get_submix_group",object({{"group_id",group}}));good(read);check(read["data"]["name"]==Json("ENSEMBLE") && std::abs(double(read["data"]["volume"])-.6)<1e-6 && bool(read["data"]["mute"]) && bool(read["data"]["solo"]),"Atomic bus configuration");
            if(mode=="persist"){control::ProjectSaveSnapshot snapshot;check(f.commands.prepareProjectSave(snapshot).ok(),"Prepare QA project");check(control::writeProjectFile(a/"submix.opendaw",*snapshot.project,snapshot.nextId).ok(),"Write real conditional format 25");model::ProjectState loaded;check(control::readProjectFile(a/"submix.opendaw",loaded).ok(),"Read real project");const auto it=std::find_if(loaded.tracks.begin(),loaded.tracks.end(),[&](const auto& t){return t.id==std::stoull(group.toString().toStdString());});check(it!=loaded.tracks.end() && it->name=="ENSEMBLE" && it->colour==0xff8866aa && it->mixer.mute && it->mixer.solo,"Configuration survives reopen");}return 0;
        }
        if(mode=="processing")
        {
            std::uint64_t gid{};unsignedId(group,gid);check(f.commands.execute(control::MixerTransaction{{control::AddChannelEffect{gid,"QA FX","qa"},control::AddAutomationPoint{gid,model::AutomationTarget::volume,0,.5}}}).ok(),"Bus has FX and automation");
            auto listed=f.call("list_track_fx",object({{"track_id",group}}));good(listed);check(listed["data"]["items"].size()==1,"Existing FX reader accepts group ID");
            auto targets=f.call("list_automation_targets",object({{"track_id",group}}));good(targets);check(targets["data"]["items"].size()>=3,"Existing automation target discovery accepts group");
            check(f.call("edit_submix",object({{"action","dissolve"},{"group_id",group}}))["code"]==Json("group_processing_present"),"Dissolve protects bus processing");good(f.call("edit_submix",object({{"action","remove"},{"group_id",group}})));check(f.commands.snapshot().trackCount==3,"Explicit removal retains all three members");good(f.call("undo"));check(f.commands.channelAutomation(gid).info.effectCount==1 && f.commands.channelAutomation(gid).info.pointCount[0]==1,"Undo restores complete bus processing");return 0;
        }
        if(mode=="invalid")
        {
            const auto before=f.commands.snapshot();auto bad=array();bad.append(id(one));bad.append(id(999999));check(!bool(f.call("create_submix_group",object({{"name","Bad"},{"track_ids",bad}}))["ok"]),"Invalid initial member rejects whole command");check(f.commands.snapshot().revision==before.revision && f.commands.snapshot().trackCount==before.trackCount,"No partial group or history entry");check(!bool(f.call("update_submix_group",object({{"group_id",id(one)},{"name","bad"}}))["ok"]),"MIDI ID cannot masquerade as group");return 0;
        }
        if(mode=="membership" || mode=="dissolve")
        {
            good(f.call("edit_submix",object({{"action","assign"},{"track_id",id(two)},{"group_id",id(0)}})));check(f.call("get_submix_group",object({{"group_id",group}}))["data"]["member_ids"].size()==2,"Detach uses existing routing command");
            if(mode=="dissolve"){good(f.call("edit_submix",object({{"action","dissolve"},{"group_id",group}})));check(f.commands.snapshot().trackCount==3,"Dissolve never deletes members");good(f.call("undo"));check(f.call("get_submix_group",object({{"group_id",group}}))["data"]["member_ids"].size()==2,"Undo restores bus and exact prior membership");}return 0;
        }
        if(mode=="security")
        {
            auto stale=f.request("update_submix_group",object({{"group_id",group},{"name","Stale"}}));stale["arguments"].getDynamicObject()->setProperty("expected_revision",id(99999));check(f.send(stale)["code"]==Json("stale_revision"),"New mutations retain revision guard");policy.allowEdit=false;f.bridge.setPolicy(policy);check(f.call("create_submix_group",object({{"name","Denied"}}))["code"]==Json("permission_denied"),"New create requires Edit");return 0;
        }
        throw std::runtime_error("Unknown multiple directories/submix case");
    }
    catch(const std::exception& e){std::cerr<<"MCP DIRECTORIES/SUBMIX FAILED: "<<e.what()<<'\n';return 1;}
}
