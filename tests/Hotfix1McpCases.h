#pragma once
#include "../src/bridge/McpPermissions.h"
#include "../src/bridge/ClusterSecurity.h"
inline void hotfix1WorkerStop(const std::filesystem::path& directory)
{
    const auto root=directory/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);
    auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio);cluster::Configuration settings;
    settings.enabled=true;settings.lanReviewed=true;settings.interfaceName="QA disabled configuration";settings.bindAddress="192.168.50.21";settings.allowedSubnets={"192.168.50.0/24"};
    const auto file=root/"cluster-c1/worker-configuration.json";const auto identity=root/"cluster-node-id";
    {
        Bridge worker(commands,identity);auto role=worker.clusterHostSettings();role.role=cluster::HostRole::worker;
        check(worker.setClusterHostSettings(role,worker.epoch(),true).isEmpty(),"Explicit QA worker role");
        cluster::detail::writePrivate(file,encode(cluster::configurationJson(settings)).toStdString());
        check(worker.stopClusterWorker().isEmpty(),"Explicit stop saves disabled state without starting a network listener");
        Json json;cluster::Configuration saved;check(decode(juce::String::fromUTF8(cluster::detail::readPrivate(file).c_str()),json) && cluster::parseConfiguration(json,saved) && !saved.enabled,"Explicit worker stop persists across application shutdown");
        settings.enabled=false;check(encode(cluster::configurationJson(saved))==encode(cluster::configurationJson(settings)),"Stop preserves all peer and network fields except enabled");
    }
    {
        Bridge reopened(commands,identity);const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(!bool(reopened.clusterStatus()["initialized"]) && std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(5));
        check(bool(reopened.clusterStatus()["initialized"]) && !bool(reopened.clusterStatus()["enabled"]),"A stopped worker does not silently reactivate on application restart");
    }
}
inline void hotfix1McpPermissions()
{
    McpPermissions permissions;permissions.generation(1);
    Request request;request.clientId="session-client";request.requestId="unique-1";request.name="create_midi_track";request.arguments=object({{"name","MIDI Lokal"},{"request_id","unique-1"},{"expected_revision",id(7)},{"bridge_epoch","test-epoch"}});
    request.peerPid=42;request.session=object({{"token",juce::String::repeatedString("a",64)},{"name","OpenCode (reported)"},{"readOnly",false}});
    const auto* definition=tool(request.name);check(definition,"Published create tool");
    const auto session=permissions.observe(request);check(session.isNotEmpty(),"Verified process plus secret session token observed");
    check(permissions.authorize(request,*definition,2,7,1)["code"].toString()=="permission_denied","No write from successful connection alone");
    check(permissions.idleTimeoutMinutes() == 5, "Existing profiles default to five idle minutes");
    check(int(permissions.status()["sessions"][0]["sessionExpiresIn"]) >= 299, "Unverified local session has an idle countdown");
    permissions.setIdleTimeoutMinutes(0);
    check(permissions.idleTimeoutMinutes() == 1, "Lower bound is one minute");
    check(int(permissions.status()["sessions"][0]["sessionExpiresIn"]) == 60, "Live timeout changes the local countdown");
    permissions.setIdleTimeoutMinutes(61);
    check(permissions.idleTimeoutMinutes() == 60, "Upper bound is sixty minutes");
    check(int(permissions.status()["sessions"][0]["sessionExpiresIn"]) >= 3599, "Longest setting updates the same countdown");
    check(permissions.grant(session,McpPermissions::tracks),"Explicit local grant");
    check(permissions.authorize(request,*definition,2,7,1).isVoid(),"Authorized group permits operation");
    auto other=request;other.peerPid=43;check(permissions.authorize(other,*definition,2,7,1)["code"].toString()=="permission_denied","Process cannot inherit another process grant");
    other=request;other.session=request.session.clone();other.session.getDynamicObject()->setProperty("token",juce::String::repeatedString("b",64));
    check(permissions.authorize(other,*definition,2,7,1)["code"].toString()=="permission_denied","Another token cannot inherit grant even with same client ID and PID");
    other=request;other.peerPid=0;check(permissions.authorize(other,*definition,2,7,1)["code"].toString()=="permission_denied","Envelope cannot supply verified transport PID");
    check(permissions.authorize(request,*definition,0,7,1)["code"].toString()=="permission_denied","Read-only mode overrides group grants");
    permissions.revoke();check(permissions.authorize(request,*definition,2,7,1)["code"].toString()=="permission_denied","Revocation removes existing grants");
    auto pending=permissions.authorize(request,*definition,1,7,1);check(pending["code"].toString()=="approval_required","Per-write mode creates exact pending operation");
    check(permissions.decide(pending["approval_id"].toString(),true),"Local one-operation approval");
    other=request;other.arguments=request.arguments.clone();other.arguments.getDynamicObject()->setProperty("name","Changed payload");
    check(permissions.authorize(other,*definition,1,7,1)["code"].toString()=="approval_required","Changed payload needs different approval");
    check(permissions.authorize(request,*definition,1,7,1).isVoid(),"Exact approved command executes once");
    check(permissions.authorize(request,*definition,1,7,1)["code"].toString()=="approval_required","Permission token itself is consumed once (Bridge caches completed IDs separately)");
    permissions.revoke();pending=permissions.authorize(request,*definition,1,7,1);check(permissions.decide(pending["approval_id"].toString(),false),"Local rejection");
    check(permissions.authorize(request,*definition,1,7,1)["code"].toString()=="permission_denied","Rejected action remains explicitly denied");
    permissions.revoke();pending=permissions.authorize(request,*definition,1,7,1);check(permissions.decide(pending["approval_id"].toString(),true),"Approve prior generation");
    permissions.generation(2);check(permissions.authorize(request,*definition,1,7,2)["code"].toString()=="approval_required","Song generation change invalidates old approval");
    const auto live=permissions.observe(request);check(permissions.grant(live,McpPermissions::all),"Grant all groups explicitly");
    permissions.generation(3);check(permissions.authorize(request,*definition,2,7,3)["code"].toString()=="permission_denied","Song generation change revokes session write grants");
    other=request;other.session=request.session.clone();other.session.getDynamicObject()->setProperty("readOnly",true);const auto readSession=permissions.observe(other);
    check(!permissions.grant(readSession,McpPermissions::all),"Read-only transport cannot receive a GUI write grant");
    check(permissions.authorize(other,*definition,1,7,3)["code"].toString()=="permission_denied","One-operation approval cannot override read-only transport");
}
