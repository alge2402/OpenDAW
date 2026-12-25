#pragma once
#include <opendaw/bridge/Protocol.h>
#include <opendaw/bridge/VerifiedClient.h>
#include "McpProfiles.h"
#include <opendaw/bridge/McpIdleTimeout.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <functional>

namespace opendaw::bridge
{
// Only the message thread changes grants. Peer PID comes from the local IPC
// transport, never from the MCP envelope. Display names are untrusted labels.
class McpPermissions
{
public:
    enum Group : unsigned {tracks=1,midi=2,mixer=4,instruments=8,cluster=16,files=32,instrumentEditing=128,all=191};
    struct Session
    {
        juce::String id,client,token,label,httpTransport;std::uint64_t pid{},processStart{};bool transportReadOnly{},remote{};
        unsigned groups{};bool durable{},manualOverride{};Json identity,profile,grantedIdentity,credentialIdentity;std::chrono::steady_clock::time_point seen;
    };
    struct Approval
    {
        juce::String id,session,fingerprint,command;std::uint64_t revision{},generation{};
        bool approved{},denied{};Json arguments;juce::String request;std::chrono::steady_clock::time_point expires;
    };
    static unsigned group(juce::String name)
    {
        if(name.startsWith("host_"))name=name.substring(5);
        if(name=="scan_sample_library" || name=="cancel_sample_scan" || name=="analyze_sample")return files;
        if(name.contains("project") || name.startsWith("song_") || name.contains("export") || name.contains("import") || name.contains("style") || name.startsWith("dj_"))return files;
        if(name.contains("plugin") || name.contains("soundfont") || name.contains("instrument") || name.contains("sampler") || name.contains("preset"))return instruments;
        if(name.contains("cluster"))return cluster;
        if(name.contains("automation") || name.contains("mixer") || name.contains("volume") || name.contains("pan") || name.contains("mute") || name.contains("solo") || name.contains("effect") || name.contains("send"))return mixer;
        if(name.endsWith("track") || name.endsWith("tracks") || name.contains("submix"))return tracks;
        if(name.contains("clip") || name.contains("note") || name.contains("midi") || name.contains("event"))return midi;
        return tracks;
    }
    static unsigned requiredGroups(const Request& request)
    {
        auto name=request.name;if(name.startsWith("host_"))name=name.substring(5);
        if(request.cleanProjectSwitch && (name=="new_project" || name=="song_new" || name=="close_project"))return tracks;
        if(name.startsWith("kontakt8_"))
            return name=="kontakt8_attach" ? instruments : instruments|instrumentEditing;
        if(name=="attach_vst3_instrument")return instruments;
        if(name=="retry_plugin_slot" || name=="stop_isolated_plugin")return instruments|instrumentEditing;
        if(name=="load_vst3_program")return instruments|instrumentEditing;
        if(name=="load_vst3_preset")return instruments|instrumentEditing|files;
        if(name=="load_sampler_sample" || name=="load_sampler_samples")return instruments|instrumentEditing|files;
        if(name=="soundfont_import_samples")return instruments|instrumentEditing|files;
        if(name=="soundfont_editor_preview")return instruments|instrumentEditing;
        if(name=="assign_sampler_instrument" || name.startsWith("set_sampler_") || name.endsWith("_sampler_zone")
            || name.endsWith("_sampler_preset"))return instruments|instrumentEditing;
        if(name=="gateway_call")
        {
            Request child;child.name=request.arguments["tool_name"].toString();child.arguments=request.arguments["arguments"];
            if(child.name.startsWith("host_gateway_") || child.name=="cluster_get_gateway_status")return all;
            const auto* definition=tool(child.name);return definition?(requiredGroups(child)|((effectiveToolAccess(*definition,child.arguments)&external)?files:0)):all;
        }
        if(name=="edit_batch" || name=="delete_batch")
        {unsigned mask{};if(request.arguments["operations"].isArray())for(const auto& row:*request.arguments["operations"].getArray()){Request child;child.name=row["tool"].toString();child.arguments=row["arguments"];mask|=child.name.contains("batch")?all:requiredGroups(child);}return mask?mask:all;}
        if(name=="audio_input_route")return tracks|mixer;
        if(name=="track_route")return tracks|cluster;
        if(name=="track_create")return tracks|(request.arguments["kind"].toString()=="cluster" || request.arguments.hasProperty("binding_id")?cluster:0);
        if(name.startsWith("midi_"))return midi;
        if(name.startsWith("track_"))return tracks;
        return group(name);
    }
    static bool onlyExactApproval(const Request& request)
    { return remoteMcp(request) && request.session["httpTransport"].toString() == "loopback-http-session"; }

    void setIdleTimeoutMinutes(int minutes)
    { idleMinutes_ = std::clamp(minutes, minMcpIdleMinutes, maxMcpIdleMinutes); }
    int idleTimeoutMinutes() const { return idleMinutes_; }

    bool hasClient(const juce::String& client) const
    {
        return std::any_of(sessions_.begin(), sessions_.end(), [&](const auto& entry) { return entry.second.client == client; });
    }

    void setIdentityResolver(std::function<Json(std::uint64_t)> resolve,std::function<unsigned(const Json&)> grants)
    {identityResolver_=std::move(resolve);durableGroups_=std::move(grants);}
    void setProfileResolver(std::function<Json(const Json&)> profiles){durableProfile_=std::move(profiles);}
    void setDestinationResolver(std::function<juce::String()> resolver){saveDestination_=std::move(resolver);}
    Json profileCheck(const Json& profile,const Request& request,unsigned access,bool boundedCredential=false)
    {
        auto bounded=request;
        if (boundedCredential && (bounded.name=="host_edit_batch" || bounded.name=="host_delete_batch"))
            bounded.name=bounded.name.substring(5);
        if (bounded.name=="save_project" && saveDestination_)
        {
            bounded.arguments=request.arguments.clone();
            bounded.arguments.getDynamicObject()->setProperty("path",saveDestination_());
        }
        return McpProfile::check(profile,bounded,access);
    }
    void revoke(){for(auto& [key,s]:sessions_){s.groups=0;s.durable=false;s.manualOverride=true;s.profile=Json{};s.grantedIdentity=Json{};}approvals_.clear();}
    void policyChanged(){revoke();for(auto& [key,s]:sessions_)s.manualOverride=false;}
    void generation(std::uint64_t value)
    {if(generation_!=value){generation_=value;revoke();for(auto& [key,s]:sessions_)s.manualOverride=false;}}
    // A DSP status read does not need executable ancestry or durable grant
    // resolution. Keep an existing session alive without creating any authority.
    void touchDspReader(const Request& request)
    {
        const auto token=request.session["token"].toString();
        if(!request.peerPid || token.length()!=64 || !request.session["readOnly"].isBool())
            return;
        for(auto& [key,row]:sessions_)
        {
            if(row.pid!=request.peerPid || row.token!=token || row.remote!=remoteMcp(request) ||
                row.httpTransport!=request.session["httpTransport"].toString())
                continue;
            const auto credential=request.session[row.remote?"verifiedHttp":"verifiedStdio"];
            if(row.credentialIdentity.isObject()!=credential.isObject() ||
                (credential.isObject() && row.credentialIdentity["id"].toString()!=credential["id"].toString()))
                return;
            if(!row.transportReadOnly && bool(request.session["readOnly"]))
            {
                row.transportReadOnly=true;
                revokeSession(row.id);
            }
            const auto now=std::chrono::steady_clock::now();
            if(now-row.seen<std::chrono::minutes(idleTimeoutMinutes()))
                row.seen=now;
            return;
        }
    }

    juce::String observe(const Request& request)
    {
        expire();const auto& meta=request.session;
        if(!request.peerPid || !meta.isObject() || !meta["token"].isString() || !meta["readOnly"].isBool())return {};
        const auto token=meta["token"].toString();
        if(token.length()!=64 || !token.containsOnly("0123456789abcdef"))return {};
        const auto key=request.clientId+":"+juce::String(request.peerPid)+":"+token;
        auto at=sessions_.find(key);
        const auto httpTransport = meta["httpTransport"].toString();
        if (at != sessions_.end() && (at->second.httpTransport != httpTransport || at->second.remote != remoteMcp(request)))
            return {};
        if (at != sessions_.end() && !at->second.remote
            && at->second.credentialIdentity.isObject() != meta["verifiedStdio"].isObject())
            return {};
        if(at==sessions_.end())
        {
            if(sessions_.size()>=32)return {};
            Session row;row.id=juce::Uuid().toString();row.client=request.clientId;row.token=token;row.pid=request.peerPid;
            for (const auto character : meta["name"].toString().substring(0,96))
            {
                const bool formatControl = (character >= 0x202a && character <= 0x202e)
                    || (character >= 0x2066 && character <= 0x2069)
                    || character == 0x200e || character == 0x200f || character == 0x061c;
                row.label += juce::String::charToString(character < 32 || character == 127 || formatControl ? 32 : character);
            }
            row.transportReadOnly=bool(meta["readOnly"]);row.remote=remoteMcp(request);row.httpTransport=httpTransport;
            if (!row.remote) row.processStart = localProcessStart(row.pid);
            at=sessions_.emplace(key,std::move(row)).first;
        }
        // A session cannot remove a read-only transport restriction in place.
        auto& row = at->second;
        if (!row.transportReadOnly && bool(meta["readOnly"]))
        {
            row.transportReadOnly = true;
            revokeSession(row.id);
        }
        row.seen=std::chrono::steady_clock::now();
        if (const auto credential = meta[row.remote ? "verifiedHttp" : "verifiedStdio"]; credential.isObject())
        {
            if (row.credentialIdentity.isObject() && row.credentialIdentity["id"].toString() != credential["id"].toString())
                return {};
            row.credentialIdentity = credential;
            restoreCredential(row);
            return row.id;
        }
        if (row.credentialIdentity.isObject()) return {};
        row.identity=!row.remote && identityResolver_?identityResolver_(request.peerPid):Json{};
        if(row.manualOverride && row.profile.isObject() && encode(row.grantedIdentity)!=encode(row.identity)){row.groups=0;row.profile=McpProfile::make(McpProfile::readOnly,0,{});row.grantedIdentity=row.identity.clone();std::erase_if(approvals_,[&](const auto& p){return p.second.session==row.id;});}
        if(!row.manualOverride && !row.transportReadOnly)
        {
            const auto groups=durableGroups_?durableGroups_(row.identity):0;
            if(groups){row.groups=groups&all;row.durable=true;}
            else if(row.durable){row.groups=0;row.durable=false;}
        }
        if (!row.manualOverride)
        {
            const auto restored = durableProfile_ ? durableProfile_(row.identity) : Json{};
            const bool canRestore = restored.isObject() && (!row.transportReadOnly || int(restored["kind"]) == McpProfile::readOnly);
            if (row.profile.isObject() && !canRestore)
                revokeSession(row.id);
            else if (canRestore)
            {
                row.profile = restored;
                row.durable = true;
            }
        }
        return row.id;
    }
    void updateCredentialClient(const juce::String& id, const Json& current, bool remote)
    {
        for (auto& [key,session] : sessions_)
            if (session.remote == remote && session.credentialIdentity["id"].toString() == id && id.isNotEmpty())
            {
                revokeSession(session.id);
                session.credentialIdentity = current;
                session.manualOverride = false;
                restoreCredential(session);
            }
    }
    bool grant(const juce::String& id,unsigned groups,bool durable=false)
    {
        expire();
        for (auto& [key, session] : sessions_)
            if (session.id == id && !session.transportReadOnly && session.httpTransport != "loopback-http-session")
            {
                session.groups = groups & all;
                session.durable = durable;
                session.manualOverride = !durable;
                session.profile = Json{};
                session.grantedIdentity = Json{};
                std::erase_if(approvals_, [&](const auto& pending) { return pending.second.session == id; });
                return true;
            }
        return false;
    }
    bool grantProfile(const juce::String& id,unsigned groups,const Json& profile,bool durable=false)
    {
        if(!McpProfile::valid(profile) || (groups&~all))return false;
        for(auto& [key,s]:sessions_)if(s.id==id && s.httpTransport!="loopback-http-session" && (!s.transportReadOnly || int(profile["kind"])==McpProfile::readOnly))
        {s.groups=groups;s.profile=profile.clone();s.grantedIdentity=s.identity.clone();s.manualOverride=!durable;s.durable=durable;std::erase_if(approvals_,[&](const auto& p){return p.second.session==id;});return true;}return false;
    }
    void revokeSession(const juce::String& id)
    {for(auto& [key,s]:sessions_)if(s.id==id){s.groups=0;s.profile=McpProfile::make(McpProfile::readOnly,0,{});s.grantedIdentity=s.identity.clone();s.manualOverride=true;s.durable=false;}std::erase_if(approvals_,[&](const auto& p){return p.second.session==id;});}
    std::vector<juce::String> reapDisconnected()
    {
        std::vector<juce::String> clients;
        const auto now = std::chrono::steady_clock::now();
        if (now < nextProcessCheck_) return clients;
        nextProcessCheck_ = now + std::chrono::seconds(1);
        expire();
        std::erase_if(sessions_, [&](const auto& entry)
        {
            const auto& session = entry.second;
            if (session.remote || !session.processStart || localProcessStart(session.pid) == session.processStart)
                return false;
            clients.push_back(session.client);
            std::erase_if(approvals_, [&](const auto& pending) { return pending.second.session == session.id; });
            return true;
        });
        std::erase_if(clients,[&](const auto& client)
        {
            return std::any_of(sessions_.begin(),sessions_.end(),[&](const auto& entry) { return entry.second.client == client; });
        });
        return clients;
    }
    bool liveLocalSession(const juce::String& id) const
    {
        const auto* session = find(id);
        return session && !session->remote && session->processStart && localProcessStart(session->pid) == session->processStart;
    }
    bool closeSession(const Request& request, bool remote)
    {
        const auto key=request.clientId+":"+juce::String(request.peerPid)+":"+request.session["token"].toString();
        const auto at=sessions_.find(key);
        if(at==sessions_.end() || at->second.remote != remote)return false;
        const auto id=at->second.id;
        sessions_.erase(at);
        std::erase_if(approvals_,[&](const auto& p){return p.second.session==id;});
        return true;
    }
    std::pair<juce::String,juce::String> presetOperationOwner(const Request& request,bool writable=true)
    {
        const auto session=observe(request);
        const auto* row=find(session);
        if(!row || (writable && row->transportReadOnly))return {};
        if(row->durable && row->credentialIdentity["credentialState"].toString()=="active")
            return {session,(row->remote?"http:":"stdio:")+row->credentialIdentity["id"].toString()};
        if(row->durable)
        {
            const auto stable=verifiedClientId(row->identity);
            if(stable.isNotEmpty())return {session,"local:"+stable};
        }
        return {session,{}};
    }
    std::shared_ptr<model::DirectoryAccess> clientContentScope(const Request& request)
    {
        const auto* row = find(observe(request));
        if (!row || !row->durable || !row->credentialIdentity.isObject())
            return {};
        std::vector<std::filesystem::path> roots;
        const auto configured = row->credentialIdentity["profile"]["roots"];
        if (bool(row->credentialIdentity["external"]) && configured.isArray())
            for (const auto& entry : *configured.getArray())
                roots.push_back(std::filesystem::u8path(entry.toString().toStdString()));
        return std::make_shared<model::DirectoryAccess>(roots,true);
    }
    bool canReadKontaktContent(const Request& request, const std::filesystem::path& path)
    {
        const auto scope=clientContentScope(request);
        return !scope || scope->allows(path,true);
    }
    bool profileAutomatic(const Request& r,const Tool& tool)
    {
        const auto session=observe(r);const auto* row=find(session);if(!row || row->transportReadOnly || row->credentialIdentity.isObject() || !row->profile.isObject() || (row->groups&requiredGroups(r))!=requiredGroups(r))return false;
        return !profileCheck(row->profile,r,effectiveToolAccess(tool,r.arguments,canEditInstruments(r))).isObject();
    }
    bool decide(const juce::String& id,bool allow)
    {
        expire();const auto at=approvals_.find(id);if(at==approvals_.end())return false;
        if(!allow)at->second.denied=true;else if(!at->second.denied)at->second.approved=true;return true;
    }
    juce::String editorSession(const Request& r,int mode)
    {
        const auto session=observe(r);
        const auto* row=find(session);
        if(!row || row->transportReadOnly || mode==0) return {};
        if(row->credentialIdentity.isObject())
        {
            const auto state=row->credentialIdentity["credentialState"].toString();
            if(state!="active" && state!="pending") return {};
        }
        if(row->profile.isObject() && profileCheck(row->profile,r,edit).isObject()) return {};
        if(mode==2 && !onlyExactApproval(r) && !(row->groups&instruments)) return {};
        return session;
    }
    bool canEditInstruments(const Request& r)
    {
        const auto session=observe(r);const auto* row=find(session);
        return row && !row->transportReadOnly && (row->groups&(instruments|instrumentEditing))==(instruments|instrumentEditing);
    }
    Json authorize(const Request& r,const Tool& tool,int mode,std::uint64_t revision,std::uint64_t generation)
    {
        this->generation(generation);const auto session=observe(r);
        if(session.isEmpty())return failure("permission_denied","Verified local MCP session required; reconnect the bundled MCP server");
        const auto* row=find(session);if(!row || row->transportReadOnly)return failure("permission_denied","MCP transport is read-only; start a separate writable connection and grant it in the DAW");
        if(mode==0)return failure("permission_denied","DAW MCP mode is read-only");
        // A loopback session secret identifies one conversation without proving
        // which app owns it. Such a session can use only an exact local approval.
        const bool dspWrite=dspWriteTool(r.name);
        if (dspWrite && row->profile.isObject() && int(row->profile["kind"])==McpProfile::readOnly)
            return failure("permission_denied","The selected MCP profile is read-only");
        // Host-wide audio settings use an exact consent, even for an active
        // client that already has permission to edit the current project.
        if (onlyExactApproval(r) || dspWrite)
            mode = 1;
        // Destructive actions always require their own exact local approval,
        // in addition to the existing global destructive/external controls.
        const auto required=requiredGroups(r);
        if(mode==2 && r.name=="load_vst3_preset" && (row->groups&required)!=required)
            return failure("permission_denied","Preset files require Instruments, Instrument editing and Files");
        const auto instrumentTool=r.name=="host_gateway_call"?r.arguments["tool_name"].toString():r.name;
        if(mode==2 && soundFontAssignment(instrumentTool) && (row->groups&instruments)==0)return failure("permission_denied","Instrument permissions have not been granted or were revoked");
        const auto flags=effectiveToolAccess(tool,r.arguments,canEditInstruments(r));
        const bool durableCredential = row->durable && row->credentialIdentity.isObject();
        if (durableCredential && ((flags&destructive && !bool(row->credentialIdentity["destructive"]))
            || (flags&external && !bool(row->credentialIdentity["external"]))))
            return McpProfile::denied(flags&external && !bool(row->credentialIdentity["external"])
                ? (row->remote ? "http_client_external_file_access" : "stdio_client_external_file_access")
                : (row->remote ? "http_client_destructive_permission" : "stdio_client_destructive_permission"));
        if(!dspWrite && (mode==2 || durableCredential) && row->profile.isObject())
        {
            if((row->groups&required)!=required){auto denied=failure("permission_denied","Missing permission groups for this verified session");const auto missing=required&~row->groups;denied.getDynamicObject()->setProperty("missing_group_mask",int(missing));auto names=array();for(const auto& [bit,label]:std::initializer_list<std::pair<unsigned,const char*>>{{1,"tracks_and_transport"},{2,"midi_and_clips"},{4,"mixer_and_automation"},{8,"instruments"},{16,"cluster"},{32,"files"},{128,"instrument_editing"}})if(missing&bit)names.append(label);denied.getDynamicObject()->setProperty("missing_groups",names);return denied;}
            auto profile = row->profile;
            if (durableCredential && !bool(row->credentialIdentity["destructive"]))
            {
                profile = profile.clone();
                profile.getDynamicObject()->setProperty("features",
                    int(unsigned(int(profile["features"])) & ~McpProfile::overwriteFiles));
            }
            auto checked=profileCheck(profile,r,flags,durableCredential);
            if (durableCredential && checked.isVoid() && r.name == "host_gateway_call")
            {
                Request nested;
                nested.name = r.arguments["tool_name"].toString();
                nested.arguments = r.arguments["arguments"];
                if (const auto* definition = bridge::tool(nested.name))
                    checked = profileCheck(profile,nested,effectiveToolAccess(*definition,nested.arguments,canEditInstruments(r)),true);
            }
            if(checked.isObject() || (mode==2 && ((!row->remote && !durableCredential) || !(flags&(external|destructive)))))return checked;
        }
        if(mode==2 && row->remote && (row->groups&required)!=required)
            return failure("permission_denied","Action group is not authorized for this HTTP(S) session");
        if(mode==2 && !(flags&(destructive|external)) && (row->groups&required)==required)return {};
        if(mode==2 && !(flags&(destructive|external)))return failure("permission_denied","Action group is not authorized for this session");
        const auto fingerprint=encode(requestJson(r));
        for(auto at=approvals_.begin();at!=approvals_.end();++at)
            if(at->second.session==session && at->second.fingerprint==fingerprint && at->second.revision==revision && at->second.generation==generation)
            {
                if(at->second.denied)return failure("permission_denied","Local user rejected this operation");
                if(at->second.approved){approvals_.erase(at);return {};}
                return approvalRequired(at->first);
            }
        if(approvals_.size()>=32)return failure("approval_limit","Local approval queue is full");
        Approval approval;approval.id=juce::Uuid().toString();approval.session=session;approval.command=r.name;approval.arguments=r.arguments.clone();approval.request=r.requestId;approval.fingerprint=fingerprint;approval.revision=revision;approval.generation=generation;
        approval.expires=std::chrono::steady_clock::now()+std::chrono::seconds(60);const auto id=approval.id;approvals_.emplace(id,std::move(approval));return approvalRequired(id);
    }
    Json status()
    {
        expire();auto sessions=array(),pending=array();
        const auto now = std::chrono::steady_clock::now();
        for (const auto& [key,s] : sessions_)
            sessions.append(object({{"id",s.id},{"client",s.client},{"reportedName",s.label},{"pid",id(s.pid)},
                {"transportReadOnly",s.transportReadOnly},{"groups",int(s.groups)},{"verifiedIdentity",s.identity},
                {"durable",s.durable},{"profile",s.profile},{"httpTransport",s.httpTransport},{"httpIdentity",s.remote ? s.credentialIdentity : Json{}},
                {"stdioIdentity",s.remote ? Json{} : s.credentialIdentity},
                {"sessionExpiresIn",idleExpiryApplies(s) ? std::max(0, int(std::chrono::ceil<std::chrono::seconds>(s.seen+std::chrono::minutes(idleTimeoutMinutes())-now).count())) : 0}}));
        for (const auto& [key,p] : approvals_)
        {
            if (p.denied) continue;
            const auto* session = find(p.session);
            pending.append(object({{"id",key},{"session",p.session},{"reportedName",session ? session->label : juce::String{}},
                {"command",p.command},{"revision",id(p.revision)},{"approved",p.approved},{"arguments",p.arguments},
                {"requestId",p.request},{"expiresIn",int(std::chrono::ceil<std::chrono::seconds>(p.expires-now).count())}}));
        }
        return object({{"sessions",sessions},{"pending",pending}});
    }
    Json current(const Request& request,int mode)
    {
        const auto session=observe(request);const auto* row=find(session);
        const bool readOnly=!row || row->transportReadOnly;
        const bool exact = !readOnly && mode > 0 && (mode == 1 || onlyExactApproval(request));
        return object({{"mode",mode},{"session_required",true},{"session_id",session},{"transport_read_only",readOnly},
            {"http_transport",row?row->httpTransport:juce::String{}},
            {"http_client_id",row && row->remote?row->credentialIdentity["id"].toString():juce::String{}},
            {"http_credential_state",row && row->remote?row->credentialIdentity["credentialState"].toString():juce::String{}},
            {"stdio_client_id",row && !row->remote?row->credentialIdentity["id"].toString():juce::String{}},
            {"stdio_credential_state",row && !row->remote?row->credentialIdentity["credentialState"].toString():juce::String{}},
            {"groups",row?int(row->groups):0},{"profile",row?row->profile:Json{}},{"covered_profile_actions_require_confirmation",!(row && row->profile.isObject())},{"write_authorized",mode==2 && !readOnly && row && row->groups!=0},
            {"confirmation_required",exact},{"critical_confirmation_required",true},{"instrument_editing",mode==2 && !readOnly && row && (row->groups&(instruments|instrumentEditing))==(instruments|instrumentEditing)}});
    }
private:
    static void restoreCredential(Session& session)
    {
        const auto state = session.credentialIdentity["credentialState"].toString();
        if (session.manualOverride && (state == "pending" || state == "active"))
            return;
        session.durable = !session.transportReadOnly && state == "active";
        session.groups = session.durable ? unsigned(int(session.credentialIdentity["groups"])) : 0u;
        session.profile = session.durable ? session.credentialIdentity["profile"] : Json{};
    }
    Json approvalRequired(const juce::String& id)
    {auto value=failure("approval_required","Approve this exact operation in DAW Options > KI / MCP, then retry the identical request within 60 seconds");value.getDynamicObject()->setProperty("approval_id",id);return value;}
    const Session* find(const juce::String& id) const {for(const auto& [key,s]:sessions_)if(s.id==id)return &s;return nullptr;}
    bool idleExpiryApplies(const Session& session) const
    {
        return session.remote || !session.profile.isObject() || !identityResolver_
            || !bool(identityResolver_(session.pid)["verified"]);
    }

    void expire()
    {
        const auto now=std::chrono::steady_clock::now();
        const auto timeout = std::chrono::minutes(idleTimeoutMinutes());
        std::erase_if(sessions_,[&](const auto& entry)
        {
            const auto& session = entry.second;
            return now - session.seen >= timeout && idleExpiryApplies(session);
        });
        std::erase_if(approvals_,[&](const auto& p){return now>=p.second.expires || !find(p.second.session);});
    }
    std::atomic<int> idleMinutes_{defaultMcpIdleMinutes};
    std::chrono::steady_clock::time_point nextProcessCheck_;
    std::function<Json(std::uint64_t)> identityResolver_;std::function<unsigned(const Json&)> durableGroups_;
    std::function<Json(const Json&)> durableProfile_;
    std::function<juce::String()> saveDestination_;
    std::uint64_t generation_{};std::map<juce::String,Session> sessions_;std::map<juce::String,Approval> approvals_;
};
}
