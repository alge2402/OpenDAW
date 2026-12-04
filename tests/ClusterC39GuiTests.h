#pragma once
#include "../src/ui/RemoteEditorGeometry.h"
#include "../src/plugins/NativeEditorService.h"
#include <opendaw/bridge/HostResources.h>
#include "../src/bridge/ClusterSecurity.h"
#include "../src/bridge/HostCatalogTarget.h"
inline bool runC39Tests(const juce::String& mode,const std::filesystem::path& root)
{
    using namespace opendaw;using namespace bridge;
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    if(mode=="c39_catalog_reconnect")
    {
        using namespace bridge::cluster;
        auto masterAudio=std::make_unique<engine::AudioEngine>(),workerAudio=std::make_unique<engine::AudioEngine>();
        control::CommandService master(*masterAudio),worker(*workerAudio);
        const auto workerTrack=worker.execute(control::AddTrack{model::TrackKind::midi,"Worker catalog original"});
        check(workerTrack.ok(),"Create isolated owner fixture");
        check(master.execute(control::AddTrack{model::TrackKind::midi,"Local sentinel"}).ok(),"Create distinct local fixture");
        const auto masterId=juce::Uuid().toString(),workerId=juce::Uuid().toString(),unknown=juce::Uuid().toString();
        std::uint64_t connection=1;unsigned sends{};HostResources* controllerPtr{};HostResources* ownerPtr{};
        HostResources controller(master,masterId,root/"controller-resources",
            [&](const auto& peer,const auto& packet){++sends;if(peer!=workerId || !ownerPtr)return false;ownerPtr->receive(masterId,connection,packet);return true;},
            [&](const auto& peer){return peer==workerId?connection:std::uint64_t{};});
        HostResources owner(worker,workerId,root/"owner-resources",
            [&](const auto& peer,const auto& packet){++sends;if(peer!=masterId || !controllerPtr)return false;controllerPtr->receive(workerId,connection,packet);return true;},
            [&](const auto& peer){return peer==masterId?connection:std::uint64_t{};});
        controllerPtr=&controller;ownerPtr=&owner;
        check(prepareHostCatalogTarget(controller,workerId,false) && controller.refresh(workerId,"tracks").isEmpty(),"First authenticated catalogue query");
        check(controller.catalog(workerId,"tracks")["rows"][0]["name"]==Json("Worker catalog original"),"Catalogue originates at the exact worker");
        const auto oldConnection=connection;connection=2;
        check(!bool(controller.catalog(workerId,"tracks")["online"]),"Cached catalogue retains its old verified connection");
        check(!prepareHostCatalogTarget(controller,workerId,false),"Stale cache cannot authorize a mutation or an implicit refresh");
        check(worker.execute(control::RenameTrack{workerTrack.id,"Worker after reconnect"}).ok(),"Owner changes while view is stale");
        check(prepareHostCatalogTarget(controller,workerId,true),"Explicit MCP track read refreshes a reauthenticated owner without GUI");
        const auto fresh=controller.catalog(workerId,"tracks");
        check(bool(fresh["online"]) && !bool(fresh["busy"]) && fresh["rows"][0]["name"]==Json("Worker after reconnect"),"Readback uses the new connection and current owner contents");
        const auto count=sends;connection=0;
        check(!prepareHostCatalogTarget(controller,workerId,true) && sends==count,"Offline or revoked authorization cannot send a refresh");
        check(!prepareHostCatalogTarget(controller,unknown,true) && !prepareHostCatalogTarget(controller,{},true),"Unknown and empty hosts never fall back locally");
        connection=3;check(prepareHostCatalogTarget(controller,workerId,true),"A later verified connection can refresh again");
        check(master.clusterProject()->tracks[0].name=="Local sentinel" && oldConnection==1,"Reconnect catalogue reads never mutate the local project");
        return true;
    }
    if(mode=="c39_worker_configuration")
    {
        using namespace bridge::cluster;auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio);const auto folder=root/"cluster";detail::secureDirectory(folder);
        const auto peer=juce::Uuid().toString();Configuration configuration;configuration.enabled=true;configuration.peers.push_back({peer,"master-profile","192.168.50.20","QA parser fixture, no TLS connection",juce::String::repeatedString("a",64),true});
        detail::writePrivate(folder/"configuration.json",encode(configurationJson(configuration)).toStdString());configuration.peers[0].name="worker-profile";detail::writePrivate(folder/"worker-configuration.json",encode(configurationJson(configuration)).toStdString());
        HostSettings settings;settings.role=HostRole::worker;detail::writePrivate(folder/"host-settings.json",encode(hostSettingsJson(settings)).toStdString());
        HostResources resources(commands,juce::Uuid().toString(),folder/"resources",[](const auto&,const auto&){return false;},[](const auto&){return std::uint64_t{};});
        check(resources.hostLabel(peer)=="worker-profile","Worker identity rules must read the active worker pairing file");settings.role=HostRole::master;detail::writePrivate(folder/"host-settings.json",encode(hostSettingsJson(settings)).toStdString());
        check(resources.hostLabel(peer)=="master-profile","Master identity rules must read the master pairing file");detail::writePrivate(folder/"host-settings.json","{}");check(resources.hostLabel(peer)==peer,"Invalid role file cannot inherit another profile's identity");return true;
    }
    if(mode=="c39_geometry")
    {
        for(int width:{440,913,1600})for(int height:{240,619,1000})for(int zoom:{0,100,125,150,175,200})for(float dpi:{1.f,1.25f,2.f})
        {
            const auto area=juce::Rectangle<float>(8,90,1800*dpi,1100*dpi);const auto display=ui::remoteEditorBounds(area,width,height,zoom);
            check(std::abs(display.getWidth()/display.getHeight()-float(width)/height)<.0001f,"Preserve native logical aspect at all DPIs");
            const auto p=ui::remoteEditorPosition(display,{display.getX()+display.getWidth()*.25f,display.getY()+display.getHeight()*.75f},width,height,false);
            check(p && std::abs(p->x-width*.25)<.001 && std::abs(p->y-height*.75)<.001,"Scaled gestures target exactly the same logical control");
            check(!ui::remoteEditorPosition(display,{display.getX()-1,display.getY()},width,height,false),"Letterbox click must not hit an edge control");
            const auto drag=ui::remoteEditorPosition(display,{display.getRight()+100,display.getBottom()+100},width,height,true);check(drag && drag->x<width && drag->y<height,"Held drag clamps safely to plugin bounds");
        }
        check(!ui::remoteEditorPosition({}, {},440,240,false),"No mapping without image");return true;
    }
    control::RemotePluginPreferences settings;const auto file=juce::File(juce::String((root/"remote-plugins.json").string()));settings.initialise(file);
    const auto identity=juce::Uuid().toString()+":"+juce::String::repeatedString("a",64);const juce::String plugin="vst3:test:class",session="connection-1";
    if(mode=="c39_preferences")
    {
        settings.mode=1;check(!settings.allows(identity,plugin,session),"Unknown combination requires approval");check(settings.grant(identity,plugin,session,true),"Persist exact grant");
        control::RemotePluginPreferences reopened;reopened.initialise(file);check(reopened.allows(identity,plugin,session),"Known exact identity restored");
        check(!reopened.allows(identity.replaceCharacter('a','b'),plugin,session),"Changed TLS identity cannot inherit grant");check(!reopened.allows(identity,plugin+"new",session),"New plugin cannot inherit grant");
        reopened.mode=0;check(!reopened.allows(identity,plugin,session),"Manual mode ignores durable grants");check(reopened.grant(identity,plugin,session,false),"Session-only local consent");check(reopened.allows(identity,plugin,session) && !reopened.allows(identity,plugin,"connection-2"),"Session grant never crosses connection");
        reopened.endSession(identity,session);check(!reopened.allows(identity,plugin,session),"Ended session revoked");
        reopened.mode=2;check(reopened.allows(identity,plugin,session),"Confirmed persisted combination restored");check(reopened.revoke(reopened.entries()[0]),"Local revocation persisted");
        control::RemotePluginPreferences revoked;revoked.initialise(file);check(!revoked.allows(identity,plugin,session),"Revocation survives restart");
        check(settings.storeWindow(identity,plugin,1700,950,175),"Persist plugin/host window");control::RemotePluginPreferences geometry;geometry.initialise(file);check(int(geometry.window(identity,plugin)["width"])==1700 && int(geometry.window(identity,plugin)["scale"])==175,"Restore per host/plugin geometry");return true;
    }
    if(mode=="c39_native_approval")
    {
        struct Window:juce::DocumentWindow{juce::Component editor;Window():DocumentWindow("C39 scoped QA",juce::Colours::navy,closeButton){editor.setSize(120,80);setContentNonOwned(&editor,false);setVisible(true);}void closeButtonPressed()override{setVisible(false);}} window;
        struct Surface:plugins::NativeEditorSurface
        {
            juce::String name()const override{return "QA owned surface";}
            plugins::NativeEditorCapture capture(juce::Component& c)override{return {juce::Image(juce::Image::RGB,120,80,true),c.getWidth(),c.getHeight(),double(control::pluginProgressClock()),0,{}};}
            bool input(juce::Component&,const control::EditorInput&,juce::String&,control::Error&)override{return true;}
        };
        auto instance=std::make_shared<int>(1);plugins::NativeEditorService service([&](model::ObjectId)->plugins::NativeEditorHandle{return {instance,&window.editor,plugin};},[](juce::Component&)->std::unique_ptr<plugins::NativeEditorSurface>{return std::make_unique<Surface>();});
        settings.mode=1;
        const auto peer=identity.upToFirstOccurrenceOf(":",false,false).toStdString();
        const auto pin=std::string(64,'a');
        bool authorized=true;
        const auto open=[&](const std::string& fingerprint=std::string(64,'a'),const juce::String& connection="connection-1")
        {
            const auto request=juce::Uuid().toString().toStdString();
            check(service.requestAuthorized(1,request,peer,fingerprint,connection.toStdString(),&settings,
                                            {"QA master",[&]{return authorized;}}).ok(),"Open isolated editor request");
            return request;
        };
        const auto button=[&](const juce::String& label)->juce::Button&
        {
            const auto find=[&](auto&& self,juce::Component* component)->juce::Button*
            {
                if(auto* b=dynamic_cast<juce::Button*>(component);b && b->getButtonText()==label)return b;
                for(auto* child:component->getChildren())if(auto* b=self(self,child))return b;
                return nullptr;
            };
            auto* dialog=juce::Component::getCurrentlyModalComponent();
            check(dialog && dialog->getName()=="Remote-Pluginfenster freigeben","Actual local approval dialog");
            auto* b=find(find,dialog);
            check(b && b->isVisible() && !b->getBounds().isEmpty(),"Approval button visible and laid out");
            return *b;
        };
        const auto decision=[&](const juce::String& label)
        {
            button(label).triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
        };
        auto request=open();
        check(service.status(request).state=="pending" && !service.frame(request),"Unknown combination exposes no pixels");
#if JUCE_WINDOWS
        const auto scale=juce::Desktop::getInstance().getGlobalScaleFactor();
        struct RestoreScale {float value;~RestoreScale(){juce::Desktop::getInstance().setGlobalScaleFactor(value);}} restoreScale{scale};
        for(const auto percent:{100,125,150,175,200})
        {
            service.close(request);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
            juce::Desktop::getInstance().setGlobalScaleFactor(percent/100.0f);
            request=open();
            auto* dialog=juce::Component::getCurrentlyModalComponent();
            for(const auto& label:juce::StringArray{"Einmal zulassen",juce::String::fromUTF8("Für diese Sitzung zulassen"),
                                                    "Host + Plugin dauerhaft zulassen","Ablehnen"})
            {
                auto& control=button(label);
                auto& textButton=dynamic_cast<juce::TextButton&>(control);
                const auto font=textButton.getLookAndFeel().getTextButtonFont(textButton,textButton.getHeight());
                check(dialog->getLocalBounds().contains(dialog->getLocalArea(&control,control.getLocalBounds())) &&
                      int(juce::GlyphArrangement::getStringWidth(font,label))+24<control.getWidth(),
                      "Each approval label fits at the configured DPI scale");
            }
            const auto image=dialog->createComponentSnapshot(dialog->getLocalBounds(),true,percent/100.0f);
            const auto path=root/("c312-approval-"+std::to_string(percent)+".png");
            auto stream=juce::File(juce::String(path.string())).createOutputStream();
            check(stream && juce::PNGImageFormat().writeImageToStream(image,*stream),"Save isolated DPI evidence");
        }
        service.close(request);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
        juce::Desktop::getInstance().setGlobalScaleFactor(scale);
        request=open();
#endif
        auto& once=button("Einmal zulassen");
        once.grabKeyboardFocus();
        static_cast<juce::Component&>(once).keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        check(service.status(request).state=="pending","Enter on focused approval does not grant");
        decision("Einmal zulassen");
        check(service.status(request).approval=="once" && service.activeEditors().size()==1,"One operation activates and exposes scope");
        const auto duplicate=service.requestAuthorized(1,juce::Uuid().toString().toStdString(),peer,pin,session.toStdString(),&settings);
        check(!duplicate.ok(),"Second operation cannot take over the same editor");
        service.close(request);
        request=open();
        check(service.status(request).state=="pending","One-time approval cannot authorize the next operation");
        decision(juce::String::fromUTF8("Für diese Sitzung zulassen"));
        check(service.status(request).approval=="session","UTF-8 session button activates the session scope");
        service.close(request);
        request=open();
        check(service.status(request).approval=="session","Same authorized connection reuses its scope");
        service.close(request);
        request=open(pin,"connection-2");
        check(service.status(request).state=="pending","Reconnection requires fresh consent");
        decision("Host + Plugin dauerhaft zulassen");
        check(service.status(request).state=="pending" && settings.entries().isEmpty(),"Permanent scope requires explicit second confirmation");
        decision(juce::String::fromUTF8("Dauerhafte Freigabe bestätigen"));
        check(service.status(request).approval=="persistent" && settings.entries().size()==1,"Confirmation saves the bound rule");
        service.close(request);
        request=open(pin,"connection-3");
        check(service.status(request).approval=="persistent","Known persistent rule reused after reconnect");
        check(settings.revoke(settings.entries()[0]),"Revoke active grant");
        check(service.status(request).state=="closed" && !service.frame(request),"Revocation stops capture and clears pixels");
        request=open();
        auto* dialog=juce::Component::getCurrentlyModalComponent();
        check(dialog && dialog->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)),"Escape dismisses the approval");
        juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
        check(service.status(request).state=="denied" && !service.frame(request),"Escape denies without exposing a frame");
        request=open(std::string(64,'b'));
        check(service.status(request).state=="pending","Changed TLS certificate gets a fresh prompt");
        authorized=false;
        decision("Ablehnen");
        check(service.status(request).state!="active" && settings.entries().isEmpty(),"Disconnected host cannot receive an approval");
        authorized=true;
        request=open();
        decision("Host + Plugin dauerhaft zulassen");
        authorized=false;
        button(juce::String::fromUTF8("Dauerhafte Freigabe bestätigen")).triggerClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
        check(service.status(request).state=="closed" && settings.entries().isEmpty(),"Disconnect before confirmation cannot persist a grant");
        service.closeAll();
        return true;
    }
    if(mode=="c39_mcp")
    {
        check((tool("plugin_delete_automation_point")->access & destructive)!=0,"Plugin automation deletion requires the same destructive grant as other automation deletion");
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio);Bridge bridge(commands,root/"node");Policy policy;policy.enabled=true;policy.allowEdit=true;policy.allowDestructive=true;policy.allowExternal=true;policy.directories={root};bridge.setPolicy(policy);
        unsigned sequence{};const auto call=[&](const char* name,Json args=object({}),const char* client="qa-c39")
        {std::cerr<<"C39 QA tool "<<name<<std::endl;Request req;req.clientId=client;req.requestId=juce::String(++sequence);req.name=name;req.arguments=args;const auto* def=tool(name);check(def!=nullptr,"C39 tool exists");if(def->access){auto* o=req.arguments.getDynamicObject();o->setProperty("request_id",req.requestId);o->setProperty("expected_revision",id(commands.snapshot().revision));o->setProperty("bridge_epoch",bridge.epoch());}auto p=bridge.post(requestJson(req));bridge.pump();return p->wait();};
        const auto hosts=call("cluster_list_hosts");check(bool(hosts["ok"]) && hosts["data"]["hosts"].size()==1,"List local host without authorizing peers");
        const auto tracks=call("cluster_list_tracks",object({{"host_id",bridge.localNodeId()}}));check(bool(tracks["ok"]),"Read current target guards");const auto scope=tracks["data"];
        auto args=object({{"host_id",bridge.localNodeId()},{"host_revision",scope["revision"]},{"host_generation",scope["projectGeneration"]},{"song_id",scope["song"]},{"name","C39 isolated MIDI"}});
        const auto added=call("host_create_midi_track",args);if(!bool(added["ok"]))std::cerr<<encode(added)<<'\n';check(bool(added["ok"]) && commands.snapshot().trackCount==1,"Host MIDI tool uses existing transaction");
        check(call("host_create_midi_track",args)["code"].toString()=="stale_host_revision" && commands.snapshot().trackCount==1,"Stale target cannot create duplicate track");
        auto wrong=args.clone();wrong.getDynamicObject()->setProperty("host_id",juce::Uuid().toString());check(!bool(call("host_create_midi_track",wrong)["ok"]) && commands.snapshot().trackCount==1,"Unknown host never falls back to local");
        check(!bool(call("plugin_get_remote_window_status",object({{"operation_id",juce::Uuid().toString()}}),"another-client")["ok"]),"Another client cannot inspect window");
        check(call("host_get_track",object({{"host_id",bridge.localNodeId()},{"host_revision",id(commands.snapshot().revision)},{"host_generation",id(commands.projectGeneration()+1)},{"song_id",juce::String(commands.clusterProject()->identity.songId)},{"track_id",added["data"]["id"]}}))["code"].toString()=="stale_host_revision","Host readers reject a different song generation");
        const auto audioTrack=call("create_audio_track",object({{"name","C39 import target"}}));check(bool(audioTrack["ok"]),"Create isolated audio target");
        const auto path=root/"c39-audio.wav";fixtures::wave(path,48000,1,std::vector<float>(4800,.1f));
        const auto current=call("cluster_list_tracks",object({{"host_id",bridge.localNodeId()}}))["data"];
        auto imported=call("host_import_audio",object({{"host_id",bridge.localNodeId()},{"host_revision",current["revision"]},{"host_generation",current["projectGeneration"]},{"song_id",current["song"]},{"track_id",audioTrack["data"]["id"]},{"path",juce::String(path.string())},{"start_tick",0}}));
        check(bool(imported["ok"]),"Approved audio import starts through shared importer");
        const auto operation=imported["data"]["operation_id"];const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        do{juce::MessageManager::getInstance()->runDispatchLoopUntil(10);imported=call("cluster_get_operation",object({{"operation_id",operation}}));}while(bool(imported["ok"]) && imported["data"]["status"].toString()=="pending" && std::chrono::steady_clock::now()<deadline);
        if(!bool(imported["ok"]))std::cerr<<encode(imported)<<'\n';check(bool(imported["ok"]) && imported["data"]["status"].toString()=="completed","Audio commit waits for real decoded media");
        check(commands.clusterProject()->tracks.back().audioClips.size()==1 && commands.clusterProject()->tracks.back().audioClips[0].sourceFrames==4800,"Shared transaction installs the actual imported clip");
        const auto info=call("song_get_info");check(bool(info["ok"]),"Compatible song info alias");policy.allowEdit=false;bridge.setPolicy(policy);check(call("cluster_select_host",object({{"host_id",bridge.localNodeId()}}))["code"].toString()=="permission_denied","Host selection follows GUI Bridge permission");return true;
    }
    throw std::runtime_error("Unknown C39 test case");
}
