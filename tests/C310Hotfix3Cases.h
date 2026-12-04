#pragma once
#include "C310Hotfix2Cases.h"
namespace
{
void hotfix3Case(const std::string& mode,const std::filesystem::path& root)
{
    std::filesystem::create_directories(root);
    if(mode=="h3_schema")
    {
        const auto frozen=juce::JSON::parse(juce::File(OPENDAW_C310_H3_BASELINE).loadFileAsString());
        check(frozen.isArray() && frozen.size()==396 && tools().size()==419,"396 unchanged definitions, three Hotfix7 metronome tools and two read-only signal tools");
        for(const auto* name:{"get_metronome","set_metronome","set_metronome_output"})check(tool(name)!=nullptr,"All three new metronome tools present");
        std::map<juce::String,Json> current;for(std::size_t at=0;;){std::size_t next{};const auto page=toolList(at,&next);for(const auto& row:*page.getArray())current[row["name"].toString()]=row;if(!next)break;at=next;}
        for(const auto& row:*frozen.getArray())check(encode(current.at(row["name"].toString()))==encode(row),"Complete published definition is unchanged");return;
    }
    if(mode=="h3_metronome")
    {
        Environment e(root);const auto revision=e.commands.snapshot().revision;
        good(e.call("get_metronome"));good(e.call("set_metronome",object({{"enabled",true}})));
        check(e.commands.metronomeEnabled() && !e.commands.metronomeLocalOutput(),"MCP enabled does not imply monitoring output");
        auto request=e.request("set_metronome_output",object({{"local",true}}),"fixture","same-output-request");
        for(int i=0;i<2;++i){auto pending=e.bridge.post(request);e.bridge.pump(8);good(pending->wait());}
        const auto state=e.call("get_metronome");good(state);check(bool(state["data"]["local_output"]) && !bool(state["data"]["count_in_supported"]),"MCP reports explicit actual settings and count-in capability");
        check(e.commands.snapshot().revision==revision && !e.commands.snapshot().dirty,"MCP host settings do not edit song");
        request["arguments"].getDynamicObject()->setProperty("local",false);auto changed=e.bridge.post(request);e.bridge.pump(8);check(changed->wait()["code"].toString()=="request_id_conflict","Same request cannot change its output payload");
        check(e.call("set_metronome",object({{"enabled","true"}}))["ok"]==Json(false),"String bool rejected by public schema");
        e.bridge.setPolicy({true,false,false,false,root});check(!bool(e.call("set_metronome",object({{"enabled",false}}))["ok"]) && e.commands.metronomeEnabled(),"Read-only MCP cannot change metronome");return;
    }
    const auto identity=h2Identity();const auto node=juce::Uuid().toString(),peer=juce::Uuid().toString(),pin=juce::String::repeatedString("c",64);
    PersistentMcp store;store.initialise(root/"trust.json",node);
    check(store.saveClient(identity,8|128,false) && store.savePeer(peer,pin,31|128,false),"Explicit instrument editing saved independently of file/destructive access");
    PersistentMcp loaded;loaded.initialise(root/"trust.json",node);
    check(loaded.clientGroups(identity)==136 && loaded.peerGroups(peer,pin)==159,"New capability survives restart for exact client and peer");
    auto unverified=identity.clone();unverified.getDynamicObject()->setProperty("verified",false);
    check(loaded.clientGroups(unverified)==0,"Matching hashes without verified OS identity never authorize");
    check(!loaded.saveClient(identity,64,false),"Destructive bypass is not a persistable musical group");
    McpPermissions rights;rights.setIdentityResolver([&](std::uint64_t pid){return pid==42?identity:Json{};},[&](const Json& proof){return loaded.clientGroups(proof);});
    Request r;r.peerPid=42;r.clientId="fixture";r.name="soundfont_assign_to_track";r.arguments=object({{"track_id","7"},{"sha256",juce::String::repeatedString("d",64)},{"bank",0},{"program",0}});r.session=object({{"token",juce::String::repeatedString("1",64)},{"readOnly",false},{"name","OpenCode fixture"}});
    check(rights.authorize(r,*tool(r.name),2,7,1).isVoid(),"Saved scoped assignment does not create a 60-second approval");
    check(rights.status()["pending"].size()==0,"No unnecessary approval dialog");
    r.arguments.getDynamicObject()->setProperty("program",1);check(rights.authorize(r,*tool(r.name),2,8,1).isVoid(),"Preset changes use the same explicit instrument capability");
    r.name="host_gateway_call";r.arguments=object({{"tool_name","soundfont_assign_to_track"},{"arguments",r.arguments}});
    check(rights.authorize(r,*tool(r.name),2,8,1).isVoid(),"Nested gateway uses the same narrow instrument capability");
    r.arguments.getDynamicObject()->setProperty("tool_name","open_project");r.arguments.getDynamicObject()->setProperty("arguments",object({{"path","/unapproved/song.opendaw"}}));
    check(rights.authorize(r,*tool(r.name),2,8,1)["code"]==Json("approval_required"),"Instrument scope does not bypass file/project confirmation");
    r.arguments.getDynamicObject()->setProperty("tool_name","new_project");r.arguments.getDynamicObject()->setProperty("arguments",object({}));
    check(rights.authorize(r,*tool(r.name),2,8,1)["code"]==Json("approval_required"),"Project deletion remains critical");
    r.name="soundfont_assign_to_track";r.arguments=object({});
    r.session.getDynamicObject()->setProperty("readOnly",true);r.clientId="readonly";
    check(rights.authorize(r,*tool(r.name),2,8,1)["code"]==Json("permission_denied"),"Read-only transport cannot use saved instruments");
    r.session.getDynamicObject()->setProperty("readOnly",false);r.clientId="fixture";
    check(loaded.saveClient(identity,8,false),"Remove only instrument-edit capability");rights.policyChanged();
    check(rights.authorize(r,*tool(r.name),2,8,1)["code"]==Json("approval_required"),"Legacy groups retain exact one-time confirmation");
    check(loaded.revoke(),"Revoke all persistent permissions");rights.policyChanged();
    check(rights.authorize(r,*tool(r.name),2,8,1)["code"]==Json("permission_denied"),"Revoked client cannot assign again or regain a grant");
    PersistentMcp after;after.initialise(root/"trust.json",node);check(!after.configured(),"Revocation survives restart");
}
}
