#pragma once
#include "../src/bridge/PersistentMcp.h"
#include "../src/bridge/McpPermissions.h"
namespace
{
Json h2Identity()
{return object({{"verified",true},{"server_path","/qa/OpenDAW-MCP-Server"},{"server_sha256",juce::String::repeatedString("a",64)},{"application_path","/qa/opencode"},{"application_sha256",juce::String::repeatedString("b",64)}});}
void hotfix2Case(const std::string& mode,const std::filesystem::path& root)
{
    std::filesystem::create_directories(root);const auto node=juce::Uuid().toString(),peer=juce::Uuid().toString();const auto pin=juce::String::repeatedString("c",64);const auto path=root/("trust-"+node.toStdString()+".json");
    if(mode=="h2_schema")
    {
        const auto frozen=juce::JSON::parse(juce::File(OPENDAW_C310_H2_BASELINE).loadFileAsString());check(frozen.isArray() && frozen.size()==393,"Frozen full 393-tool baseline");
        std::map<juce::String,Json> current;for(std::size_t at=0;;){std::size_t next{};const auto page=toolList(at,&next);for(const auto& row:*page.getArray())current[row["name"].toString()]=row;if(!next)break;at=next;}
        for(const auto& row:*frozen.getArray())check(encode(current.at(row["name"].toString()))==encode(row),"Every complete C3.10 definition remains exact");return;
    }
    if(mode=="h2_gateway_safety")
    {
        Environment e(root/"commands");auto args=object({{"host_id","remote"},{"host_revision","0"},{"host_generation","0"},{"song_id",""},{"song_generation",""},{"tool_name","export_audio"},{"arguments",object({{"path","/unapproved/output.wav"}})}});
        Request request;request.name="host_gateway_call";request.arguments=args;check((McpPermissions::requiredGroups(request)&McpPermissions::files)!=0,"Gateway cannot omit nested file permission group");
        e.bridge.setPolicy({true,true,false,false,root});check(e.call("host_gateway_call",args.clone())["code"]==Json("permission_denied"),"Edit-only wrapper cannot tunnel external access");
        args.getDynamicObject()->setProperty("tool_name","new_project");args.getDynamicObject()->setProperty("arguments",object({}));check(e.call("host_gateway_call",args.clone())["code"]==Json("permission_denied"),"Edit-only wrapper cannot tunnel destructive access");
        check(e.call("host_gateway_read",args)["code"]==Json("gateway_tool_rejected"),"Read wrapper cannot call mutations");
        args.getDynamicObject()->setProperty("tool_name","host_gateway_read");check(e.call("host_gateway_read",args)["code"]==Json("gateway_tool_rejected"),"Recursive gateway is rejected before routing");return;
    }
    PersistentMcp store;store.initialise(path,node);check(!store.configured(),"Default has no durable authorization");
    const auto identity=h2Identity();check(store.clientGroups(identity)==0,"Unknown executable has no rights");
    if(mode=="h2_persistence")
    {
        auto roots=array();roots.append(juce::String::fromUTF8("/qa/Frühling"));const auto options=object({{"destructive",false},{"external",true},{"directories",roots}});
        check(store.saveClient(identity,31,true,options),"Save independently verified fixture identity");check(store.savePeer(peer,pin,15,true),"Save TLS-pinned peer");
        PersistentMcp loaded;loaded.initialise(path,node);check(loaded.clientGroups(identity)==31 && loaded.peerGroups(peer,pin)==15 && loaded.automatic(),"Rights and topology survive store reconstruction");
        check(encode(loaded.options())==encode(options),"Explicit file scopes and flags survive without extending worker musical rights");
        check(loaded.peerGroups(peer,juce::String::repeatedString("d",64))==0,"Changed TLS pin rejected");auto changed=identity.clone();changed.getDynamicObject()->setProperty("application_sha256",juce::String::repeatedString("e",64));check(loaded.clientGroups(changed)==0,"Changed application executable rejected");
        changed=identity.clone();changed.getDynamicObject()->setProperty("server_path","/untrusted/OpenDAW-MCP-Server");check(loaded.clientGroups(changed)==0,"Same executable filename is not an identity");
        PersistentMcp foreign;foreign.initialise(path,juce::Uuid().toString());check(!foreign.configured(),"Copied profile cannot authorize another node");return;
    }
    if(mode=="h2_revoke")
    {
        check(store.saveClient(identity,31,true) && store.savePeer(peer,pin,31,true),"Prepare rights");check(store.revoke(),"Durable revoke committed");PersistentMcp loaded;loaded.initialise(path,node);check(!loaded.configured() && !loaded.automatic() && loaded.clientGroups(identity)==0 && loaded.peerGroups(peer,pin)==0,"Revocation survives restart");return;
    }
    if(mode=="h2_corrupt")
    {
        check(store.saveClient(identity,31,true),"Prepare valid grant");cluster::detail::writePrivate(path,"{broken");PersistentMcp loaded;loaded.initialise(path,node);check(!loaded.configured(),"Corrupt trust store fails closed");
        auto fake=identity.clone();fake.getDynamicObject()->setProperty("verified",false);check(!loaded.saveClient(fake,31,true),"Unverified display identity cannot be enrolled");return;
    }
    if(mode=="h2_identity_groups")
    {
        check(store.saveClient(identity,3,true),"Pin verified fixture identity");McpPermissions rights;rights.setIdentityResolver([&](std::uint64_t pid){return pid==42?identity:Json{};},[&](const Json& proof){return store.clientGroups(proof);});
        Request r;r.peerPid=42;r.clientId="untrusted-name";r.name="track_create";r.arguments=object({{"kind","midi"},{"parent_id","0"}});r.session=object({{"token",juce::String::repeatedString("1",64)},{"readOnly",false},{"name","arbitrary label"}});
        check(rights.authorize(r,*tool("track_create"),2,0,1).isVoid(),"Actual identity restores ordinary groups, independent of name");
        rights.policyChanged();check(rights.authorize(r,*tool("track_create"),2,0,1).isVoid(),"Local policy changes invalidate approvals but restore independently pinned durable client rights without reconnecting");
        r.peerPid=43;check(rights.authorize(r,*tool("track_create"),2,0,1)["code"]==Json("permission_denied"),"Matching claimed name without OS identity denied");
        r.peerPid=42;r.clientId="readonly";r.session.getDynamicObject()->setProperty("readOnly",true);check(rights.authorize(r,*tool("track_create"),2,0,1)["code"]==Json("permission_denied"),"Saved rights cannot elevate read-only transport");
        r.clientId="critical";r.session.getDynamicObject()->setProperty("readOnly",false);r.name="host_gateway_call";r.arguments=object({{"tool_name","new_project"},{"arguments",object({})}});
        check(rights.authorize(r,*tool("host_gateway_call"),2,0,1)["code"]==Json("approval_required"),"Nested critical action requires an exact independent approval, even with saved groups");
        r.name="edit_submix";r.arguments=object({{"action","delete"}});check(rights.authorize(r,*tool("edit_submix"),2,0,1)["code"]==Json("approval_required"),"Dual-action tools inherit destructive confirmation without changing published definitions");
        r.clientId="revoked";r.name="track_create";r.arguments=object({{"kind","midi"},{"parent_id","0"}});check(store.revoke(),"Revoke durable store");check(rights.authorize(r,*tool("track_create"),2,0,1)["code"]==Json("permission_denied"),"Revocation immediately prevents automatic regrant");return;
    }
    throw std::runtime_error("Unknown C3.10 Hotfix 2 test");
}
}
