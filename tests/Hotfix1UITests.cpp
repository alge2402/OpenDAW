#include "Hotfix1UITests.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/AiSettings.h>
#include <opendaw/ui/ManagedMcp.h>
#include <opendaw/ui/ClusterSettings.h>
#include <opendaw/control/ProjectFile.h>
#include <future>
#include <iostream>

namespace opendaw::ui
{
struct Hotfix1TestAccess
{
    static void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
    static void snapshot(juce::Component& view,const juce::File& file)
    {
        juce::PNGImageFormat png;
        juce::FileOutputStream stream(file);
        check(stream.openedOk() && stream.setPosition(0) && stream.truncate().wasOk()
            && png.writeImageToStream(view.createComponentSnapshot(view.getLocalBounds()),stream),"GUI evidence PNG");
    }
    static bridge::Json action(bridge::Bridge& bridge,const bridge::Json& request,const juce::File& directory)
    {
        const auto action=request["guiAction"].toString();
        if(action=="binding_allow" || action=="binding_revoke")
        {
            check(bridge.clusterHostSettings().role==bridge::cluster::HostRole::worker,"Binding GUI action requires worker role");
            ClusterSettings settings(bridge);settings.setVisible(true);settings.timerCallback();
            if(action=="binding_revoke")settings.bindingRevoke_.onClick();
            else
            {
                const auto peer=request["peer"].toString();const auto at=std::find(settings.nodeIds_.begin(),settings.nodeIds_.end(),peer);
                check(at!=settings.nodeIds_.end(),"Select real paired master in GUI");settings.nodes_.setSelectedId(int(at-settings.nodeIds_.begin())+1,juce::dontSendNotification);settings.bindingAllow_.onClick();
                check(bridge.autoBindingPermission(peer),"GUI persisted explicit automatic binding permission");
            }
            settings.tabs_.setCurrentTabIndex(1);snapshot(settings,directory.getChildFile("binding-permissions.png"));
            return bridge::object({{"ok",true},{"permission",bridge.autoBindingPermission(request["peer"].toString())}});
        }
        if(action=="remote_control_save" || action=="remote_control_revoke" || action=="remote_control_status")
        {
            ClusterSettings settings(bridge);settings.setSize(1000,800);settings.setVisible(true);settings.refreshControlHosts();
            const auto peer=request["peer"].toString();const int at=settings.controlHostIds_.indexOf(peer);check(at>=0,"Select actual authenticated remote host in GUI");
            settings.controlHosts_.setSelectedId(at+1,juce::dontSendNotification);settings.loadControlHost();
            if(action=="remote_control_save")
            {
                settings.controlView_.setToggleState(bool(request["view"]),juce::dontSendNotification);settings.controlEdit_.setToggleState(bool(request["edit"]),juce::dontSendNotification);
                settings.controlCritical_.setToggleState(bool(request["critical"]),juce::dontSendNotification);settings.controlFiles_.setToggleState(bool(request["files"]),juce::dontSendNotification);
                settings.controlPersist_.setToggleState(bool(request["persist"]),juce::dontSendNotification);settings.controlRestore_.setToggleState(bool(request["restore"]),juce::dontSendNotification);settings.controlSave_.onClick();
                check(bridge.remotePeerAllowed(peer,bool(request["edit"])?159u:0u)==bool(request["view"]),"Actual owner applies GUI permission");
            }
            if(action=="remote_control_revoke"){settings.controlRevoke_.onClick();check(!bridge.remotePeerAllowed(peer,1),"Actual owner revokes writes");}
            settings.tabs_.setCurrentTabIndex(3);settings.resized();snapshot(settings,directory.getChildFile("remote-control-permissions.png"));
            return bridge::object({{"grants",bridge.remotePermissionStatus()},{"message",settings.controlFeedback_.getText()},{"mcp",bridge.savedMcpStatus()}});
        }
        AiSettings settings(bridge);settings.setVisible(true);
        const bool stdio = action=="mcp_stdio_authorize" || action=="mcp_stdio_revoke";
        if (stdio || action=="mcp_http_authorize" || action=="mcp_http_revoke")
        {
            if (action=="mcp_http_authorize" || action=="mcp_stdio_authorize")
            {
                const int at = settings.sessionIds_.indexOf(request["session"].toString());
                check(at>=0,"Select the live enrolled MCP session");
                settings.sessions_.setSelectedId(at+1,juce::sendNotificationSync);
                const auto groups = unsigned(int(request["groups"]));
                for (unsigned i=0; i<settings.groups_.size(); ++i)
                    settings.groups_[i].setToggleState((groups&AiSettings::groupBit(i))!=0,juce::dontSendNotification);
                settings.timerCallback();
                check(settings.authorizeHttp_.isEnabled(),"Explicit client grant is enabled");
                settings.authorizeHttp_.onClick();
                for (int attempt=0; attempt<12 && juce::ModalComponentManager::getInstance()->getNumModalComponents()==0; ++attempt)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil(25);
                auto* modal = juce::ModalComponentManager::getInstance()->getModalComponent(0);
                check(dynamic_cast<juce::AlertWindow*>(modal)!=nullptr,"Persistent client grant requests explicit confirmation");
                modal->exitModalState(1);
                juce::MessageManager::getInstance()->runDispatchLoopUntil(70);
                const auto saved = bridge.savedMcpStatus()[stdio ? "stdioClients" : "httpClients"];
                bool found = false;
                for (const auto& client : *saved.getArray())
                    found |= client["id"] == settings.selectedCredential_["id"] && client["credentialState"].toString()=="active";
                check(found,"Explicit JUCE confirmation persisted client authorization");
            }
            else
            {
                const int at = settings.httpIds_.indexOf(request["client"].toString());
                check(at>=0,"Stored client is available independently of a session");
                settings.httpClients_.setSelectedId(at+1,juce::sendNotificationSync);
                check(settings.revokeHttp_.isEnabled(),"Stored client can be revoked");
                settings.revokeHttp_.onClick();
            }
        }
        else if(action=="mcp_peer_save" || action=="mcp_peer_revoke")
        {
            settings.timerCallback();const int at=settings.peerIds_.indexOf(request["peer"].toString());check(at>=0,"Select actual target host in MCP GUI");settings.peers_.setSelectedId(at+1,juce::dontSendNotification);
            settings.peers_.onChange();
            const auto kind = request.hasProperty("profile") ? int(request["profile"]) : 4;
            const auto bits = kind == 2 ? 143u : kind == 3 ? 175u : unsigned(int(request["groups"]));
            for (unsigned i = 0; i < settings.groups_.size(); ++i)
                settings.groups_[i].setToggleState((bits & AiSettings::groupBit(i)) != 0, juce::dontSendNotification);
            settings.automatic_.setToggleState(true,juce::dontSendNotification);settings.bindings_.setToggleState(bridge.autoBindingPermission(request["peer"].toString()),juce::dontSendNotification);
            if(action=="mcp_peer_revoke")settings.revokePeer_.onClick();
            else if(bool(request["combinedSave"]))settings.save_.onClick();else settings.savePeer_.onClick();
        }
        else if(action=="mcp_profile" || action=="mcp_client_revoke" || action=="mcp_session_revoke")
        {
            settings.timerCallback();const int at=settings.sessionIds_.indexOf(request["session"].toString());check(at>=0,"Profile selects observed OS-bound session");settings.sessions_.setSelectedId(at+1,juce::dontSendNotification);settings.sessions_.onChange();
            if(action=="mcp_client_revoke")settings.revokeClient_.onClick();
            else if(action=="mcp_session_revoke")settings.revokeSession_.onClick();
            else
            {
                settings.profile_.setSelectedId(int(request["profile"]),juce::dontSendNotification);settings.selectProfile();const auto features=unsigned(int(request["features"]));settings.createFiles_.setToggleState(features&8,juce::dontSendNotification);settings.overwriteFiles_.setToggleState(features&16,juce::dontSendNotification);
                if(int(request["profile"])==4){for(unsigned i=0;i<settings.groups_.size();++i)settings.groups_[i].setToggleState(unsigned(int(request["groups"]))&AiSettings::groupBit(i),juce::dontSendNotification);settings.effects_.setToggleState(features&1,juce::dontSendNotification);settings.render_.setToggleState(features&2,juce::dontSendNotification);settings.saveProject_.setToggleState(features&4,juce::dontSendNotification);}
                settings.automatic_.setToggleState(true,juce::dontSendNotification);check(settings.grantProfile(bool(request["persist"])),"Actual GUI grants requested bounded profile");
            }
        }
        else if(action=="mcp_configure")
        {
            const int mode=int(request["mode"]);check(mode>=0 && mode<=2,"Valid GUI MCP mode");
            settings.enabled_.setToggleState(true,juce::dontSendNotification);settings.mode_.setSelectedId(mode+1,juce::dontSendNotification);
            settings.external_.setToggleState(bool(request["external"]),juce::dontSendNotification);settings.destructive_.setToggleState(bool(request["destructive"]),juce::dontSendNotification);
            settings.roots_={};if(!bool(request["musicalOnly"]))settings.roots_={std::filesystem::u8path(directory.getFullPathName().toStdString())};settings.apply();
        }
        else if(action=="mcp_save")
        {
            settings.full_.setToggleState(true,juce::dontSendNotification);settings.full_.onClick();settings.timerCallback();
            settings.automatic_.setToggleState(bool(request["automatic"]),juce::dontSendNotification);settings.bindings_.setToggleState(bool(request["bindings"]),juce::dontSendNotification);
            const auto session=request["session"].toString(),peer=request["peer"].toString();
            if(session.isNotEmpty()){const int at=settings.sessionIds_.indexOf(session);check(at>=0,"Save selects an actual observed GUI client");settings.sessions_.setSelectedId(at+1,juce::dontSendNotification);settings.sessions_.onChange();}
            if(peer.isNotEmpty()){const int at=settings.peerIds_.indexOf(peer);check(at>=0,"Save selects an actual paired GUI host");settings.peers_.setSelectedId(at+1,juce::dontSendNotification);settings.peers_.onChange();settings.bindings_.setToggleState(bool(request["bindings"]),juce::dontSendNotification);}
            const int groups=request.hasProperty("groups")?int(request["groups"]):63;check(groups>0 && !(unsigned(groups)&~191u),"Saved GUI action groups bounded");for(unsigned i=0;i<settings.groups_.size();++i)settings.groups_[i].setToggleState((groups&AiSettings::groupBit(i))!=0,juce::dontSendNotification);
            settings.save_.onClick();
        }
        else if(action=="mcp_grant")
        {
            const auto status=bridge.mcpPermissionStatus();juce::String chosen;int matches{};
            for(const auto& row:*status["sessions"].getArray())if(request["session"].toString().isNotEmpty()?row["id"].toString()==request["session"].toString():row["client"].toString()==request["client"].toString()){chosen=row["id"].toString();++matches;}
            check(matches==1,"Select exactly one observed MCP session");settings.timerCallback();const int at=settings.sessionIds_.indexOf(chosen);check(at>=0,"Observed session appears in GUI");settings.sessions_.setSelectedId(at+1,juce::dontSendNotification);settings.sessions_.onChange();
            const int groups=int(request["groups"]);check(groups>=0 && !(unsigned(groups)&~191u),"Bounded action groups");for(unsigned i=0;i<settings.groups_.size();++i)settings.groups_[i].setToggleState((groups&AiSettings::groupBit(i))!=0,juce::dontSendNotification);settings.grant_.onClick();
        }
        else if(action=="mcp_approve" || action=="mcp_reject")
        {
            settings.timerCallback();const int at=settings.pendingIds_.indexOf(request["approval"].toString());check(at>=0,"Exact pending operation appears in GUI");settings.pending_.setSelectedId(at+1,juce::dontSendNotification);
            if(action=="mcp_approve")settings.approve_.onClick();else settings.reject_.onClick();
        }
        else if(action=="mcp_revoke")settings.revoke_.onClick();
        else check(action=="mcp_status","Known isolated GUI action");
        settings.timerCallback();snapshot(settings,directory.getChildFile("mcp-permissions.png"));auto status=bridge.mcpPermissionStatus();status.getDynamicObject()->setProperty("saved",bridge.savedMcpStatus());status.getDynamicObject()->setProperty("saveMessage",settings.savedMessage_);return status;
    }
    static void permissionsReopen(const juce::File& dir)
    {
        const auto isolated = dir.getChildFile("profile-" + juce::Uuid().toString());
        check(isolated.createDirectory().wasOk(), "Create a fresh GUI profile");
        const auto projectFolder = isolated.getChildFile("approved");
        check(projectFolder.createDirectory().wasOk(), "Create an approved folder");
        const auto root = std::filesystem::u8path(isolated.getFullPathName().toStdString());
        auto audio = std::make_unique<engine::AudioEngine>();
        control::CommandService commands(*audio);
        const auto click = [](juce::Button& button)
        {
            check(button.isEnabled(), "GUI action is available");
            button.triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
        };
        const auto open = [](MainComponent& main) -> AiSettings&
        {
            main.menuItemSelected(MainComponent::aiSettingsAction, 0);
            auto* pane = main.aiWindow_ ? dynamic_cast<AiSettings*>(main.aiWindow_->getContentComponent()) : nullptr;
            check(pane && main.aiWindow_->isVisible(), "Open the real KI / MCP options window");
            return *pane;
        };
        const auto close = [](MainComponent& main)
        {
            main.aiWindow_->closeButtonPressed();
            check(!main.aiWindow_, "Closing the window destroys the settings component");
        };
        const auto checkGeneral = [](const AiSettings& pane)
        {
            check(pane.enabled_.getToggleState() && pane.full_.getToggleState() && pane.mode_.getSelectedId() == 3,
                  "Restore the local Bridge and group mode");
            check(pane.automatic_.getToggleState() && !pane.recoverProject_.getToggleState(),
                  "Restore cluster reconnect independently of project recovery");
            check(pane.external_.getToggleState() && pane.roots_.size() == 1, "Restore general folder options");
            check(pane.profile_.getSelectedId() == 0 && pane.actionGroups() == 0 && pane.profileFeatures() == 0,
                  "No selection shows no grant");
        };
        {
            MainComponent main(commands, root / "workspace.pref");
            main.setSize(1280, 900);
            check(!main.aiBridge_.policy().enabled && !main.aiWindow_, "Fresh profile starts with the bridge disabled and dialog closed");
            const auto openRequest = bridge::localExchange(bridge::object({{"command", bridge::mcpAccessPingTool}}),
                1000, bridge::LocalChannel::accessPing);
            check(bool(openRequest["ok"]) && !bool(openRequest["data"]["session_registered"]),
                  "Restricted access ping does not register a session");
            juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
            auto* paneFromPing = main.aiWindow_ ? dynamic_cast<AiSettings*>(main.aiWindow_->getContentComponent()) : nullptr;
            check(paneFromPing && main.aiWindow_->isVisible(), "Access ping opens the real KI / MCP options window");
            auto& pane = *paneFromPing;
            check(!pane.enabled_.getToggleState() && pane.sessionTimeout_.getValue() == 5,
                  "Access ping leaves the bridge disabled and the GUI shows the five-minute default");
            click(pane.showTools_);
            const auto* tools = pane.toolList_.getModel();
            const auto lastTool = static_cast<int>(bridge::tools().size()) - 1;
            pane.toolList_.scrollToEnsureRowIsOnscreen(lastTool);
            check(pane.toolList_.isVisible() && !pane.status_.isVisible() && tools
                  && pane.toolList_.getVerticalPosition() > 0.9,
                  "The tool catalog opens and scrolls independently of the live status");
            click(pane.showTools_);
            check(!pane.toolList_.isVisible() && pane.status_.isVisible(), "Return to the live Bridge status");
            check(pane.sessionTimeout_.getMinimum() == 1 && pane.sessionTimeout_.getMaximum() == 60,
                  "GUI accepts the inclusive one-to-sixty-minute range");
            pane.sessionTimeout_.setValue(17, juce::sendNotificationSync);
            check(main.aiBridge_.mcpSessionTimeoutMinutes() == 17, "Changing the GUI value updates the live timeout");
            click(pane.enabled_);
            click(pane.full_);
            click(pane.automatic_);
            click(pane.external_);
            pane.roots_ = {root / "approved"};
            pane.apply();
            click(pane.save_);
            check(pane.savedMessage_.contains(l10n::tr("mcp.permissions.settings_saved").render())
                  && pane.savedMessage_.contains(l10n::tr("mcp.permissions.select_to_save").render()),
                  "Saving without identity explicitly confirms general settings and explains permanent grants");
            check(main.aiBridge_.savedMcpStatus()["clients"].size() == 0
                  && main.aiBridge_.savedMcpStatus()["peers"].size() == 0, "No identity grant was created");
            close(main);
            checkGeneral(open(main));
            close(main);

            auto& bridge = main.aiBridge_;
            const auto exchange = [&](const char* client, bool readOnly)
            {
                bridge::Request request;
                request.clientId = client;
                request.name = "get_application_info";
                request.requestId = juce::Uuid().toString();
                request.arguments = bridge::object({});
                request.session = bridge::object({{"token", juce::String::repeatedString(readOnly ? "b" : "a", 64)},
                    {"name", client}, {"readOnly", readOnly}});
                auto task = std::async(std::launch::async, [request] { return bridge::localExchange(bridge::requestJson(request)); });
                const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(4);
                while (task.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready && std::chrono::steady_clock::now() < end)
                    bridge.pump();
                return task.get();
            };
            const auto initial = exchange("permissions-writable-qa", false);
            check(bool(initial["ok"]) && !bool(initial["data"]["access"]["edit"]), "Unknown client can read only");
            check(bool(exchange("permissions-readonly-qa", true)["ok"]), "Read-only transport can read");
            const auto choose = [](AiSettings& settings, bool readOnly)
            {
                for (int i = 0; i < settings.sessions_.getNumItems(); ++i)
                    if (settings.sessions_.getItemText(i).startsWith(readOnly ? "permissions-readonly-qa" : "permissions-writable-qa"))
                    {
                        settings.sessions_.setSelectedItemIndex(i, juce::sendNotificationSync);
                        return;
                    }
                check(false, "Client selection is available in the reopened window");
            };
            auto& session = open(main);
            choose(session, false);
            session.profile_.setSelectedId(4, juce::sendNotificationSync);
            for (unsigned i = 0; i < session.groups_.size(); ++i)
                session.groups_[i].setToggleState((191u & AiSettings::groupBit(i)) != 0, juce::dontSendNotification);
            for (auto* feature : {&session.effects_, &session.render_, &session.saveProject_, &session.createFiles_, &session.overwriteFiles_})
                click(*feature);
            click(session.grant_);
            check(session.actionGroups() == 191 && session.profileFeatures() == 31 && session.profile_.getSelectedId() == 4,
                  "Read the actual custom profile and all permission bits");
            click(session.save_);
            check(session.savedMessage_.contains(l10n::tr("mcp.permissions.failed").render())
                  && bridge.savedMcpStatus()["clients"].size() == 0, "Unverified session cannot persist its profile");
            close(main);

            auto& reopened = open(main);
            choose(reopened, true);
            check(reopened.profile_.getSelectedId() == 1 && reopened.actionGroups() == 0
                  && reopened.profileFeatures() == 0 && !reopened.groups_[0].isEnabled(), "Read-only client cannot inherit another session's draft");
            choose(reopened, false);
            check(reopened.profile_.getSelectedId() == 4 && reopened.actionGroups() == 191
                  && reopened.profileFeatures() == 31, "Restore the selected session after reopening the window");
            click(reopened.revokeSession_);
            check(reopened.actionGroups() == 0 && reopened.profileFeatures() == 0
                  && !bool(exchange("permissions-writable-qa", false)["data"]["access"]["edit"]), "Revoke and refresh the current session");
            close(main);
        }
        {
            MainComponent main(commands, root / "workspace.pref");
            main.setSize(1280, 900);
            auto& restarted = open(main);
            checkGeneral(restarted);
            check(restarted.sessions_.getNumItems() == 0, "Process-local grants do not survive Bridge reconstruction");
            check(restarted.sessionTimeout_.getValue() == 17, "Saved timeout survives Bridge reconstruction");
            snapshot(restarted, dir.getChildFile("permissions-reopened.png"));
            close(main);
            bridge::Request request;
            request.clientId = "access-ping-qa";
            request.requestId = juce::Uuid().toString();
            request.name = bridge::mcpAccessPingTool;
            request.arguments = bridge::object({});
            request.session = bridge::object({{"token", juce::String::repeatedString("c", 64)},
                {"name", request.clientId}, {"readOnly", false}});
            auto pending = std::async(std::launch::async, [request] { return bridge::localExchange(bridge::requestJson(request)); });
            juce::MessageManager::getInstance()->runDispatchLoopUntil(400);
            const auto response = pending.get();
            check(bool(response["ok"]) && bool(response["data"]["session_registered"]),
                  "Normal bridge registers the access ping as an MCP session");
            auto* selected = main.aiWindow_ ? dynamic_cast<AiSettings*>(main.aiWindow_->getContentComponent()) : nullptr;
            check(selected && selected->sessions_.getSelectedId() > 0
                  && selected->sessionIds_[selected->sessions_.getSelectedId() - 1] == response["data"]["session_id"].toString(),
                  "Access ping shows and selects the requesting client");
            check(selected->actionGroups() == 0 && selected->profileFeatures() == 0,
                  "The requesting client receives no new access");
            close(main);
        }
        const auto malformedRoot = dir.getChildFile("malformed-" + juce::Uuid().toString());
        const auto malformed = malformedRoot.getChildFile("cluster-c1/mcp-read-startup.json");
        check(malformed.getParentDirectory().createDirectory().wasOk() && malformed.replaceWithText("{broken"),
              "Create an isolated malformed settings file");
        MainComponent main(commands, std::filesystem::u8path(malformedRoot.getFullPathName().toStdString()) / "workspace.pref");
        auto& defaults = open(main);
        check(!defaults.enabled_.getToggleState() && !defaults.full_.getToggleState() && !defaults.automatic_.getToggleState(),
              "Invalid settings start with no active permissions or reconnect");
        close(main);
    }

    static void run(const juce::File& dir)
    {
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio);
        std::vector<model::ObjectId> ids;
        for(const auto kind:{model::TrackKind::midi,model::TrackKind::audio,model::TrackKind::submix,model::TrackKind::clusterHost})
        {const auto result=commands.execute(control::AddTrack{kind,"Automation QA"});check(result.ok(),"Create each arranger track kind");ids.push_back(result.id);}
        for(const auto id:ids)
        {
            check(commands.execute(control::MixerTransaction{{control::AddAutomationPoint{id,model::AutomationTarget::volume,960,.4}}}).ok(),"Stored volume point");
            check(commands.execute(control::MixerTransaction{{control::AddAutomationPoint{id,model::AutomationTarget::pan,1920,-.3}}}).ok(),"Stored pan point");
        }
        const auto root=std::filesystem::u8path(dir.getFullPathName().toStdString());
        MainComponent main(commands,root/"workspace.pref");main.setSize(1680,1500);main.setVisible(true);main.setDawView(control::DawView::combined);
        auto& arranger=main.arranger_;arranger.setAutomationPreference(root/"inline.json");
        const auto before=commands.clusterProject();const auto revision=commands.snapshot().revision;
        for(const auto id:ids){arranger.setAutomationExpanded(id,true);arranger.setAutomationHeight(id,240);}
        check(commands.clusterProject()==before && commands.snapshot().revision==revision,"Opening and resizing automation only changes presentation");
        for(std::size_t i=0;i<ids.size();++i)
        {
            const auto id=ids[i];auto& panel=*arranger.automationPanels_.at(id);auto& view=panel.view;
            check(view.channel_==id && view.inline_ && view.points_[0].size()==1 && view.points_[1].size()==1,"Each inline editor reads its own existing automation");
            check(!view.laneBounds(0).isEmpty() && !view.laneBounds(1).isEmpty(),"Volume and pan are displayed together");
            check(arranger.automationBounds(id).getY()==arranger.timeline().getY()+arranger.trackTop(i)+ArrangerView::rowHeight-int(arranger.scrollY_),"Automation belongs directly below its track");
            const auto bounds=arranger.automationBounds(id);check(arranger.rowAt(bounds.getY()+10)==-1,"Automation click cannot target a clip row");
        }
        auto& first=*arranger.automationPanels_.at(ids[0]);const auto secondTop=arranger.trackTop(1);
        first.grip.onBegin();first.grip.onResize(-80,true);
        check(arranger.trackTop(1)==secondTop+80,"Resizing first automation moves following rows");
        auto& view=first.view;view.visible_[1].setToggleState(false,juce::dontSendNotification);view.visible_[1].onClick();
        check(view.laneBounds(1).isEmpty() && !view.laneBounds(0).isEmpty(),"Individual parameter visibility is independent");
        view.pluginMode_.setToggleState(true,juce::dontSendNotification);view.pluginMode_.onClick();
        check(view.pluginLane_.isVisible() && !view.laneBounds(0).isEmpty() && view.pluginLane_.getY()>=view.laneBounds(0).getBottom(),"Plugin parameter lane coexists with built-in automation");
        check(commands.clusterProject()==before,"Presentation changes never duplicate or edit automation data");
        arranger.setAutomationExpanded(ids[1],false);check(arranger.automationPanels_.contains(ids[0]) && !arranger.automationPanels_.contains(ids[1]),"Each track can collapse independently");
        arranger.setAutomationPreference(root/"inline.json");
        check(arranger.automationExpanded(ids[0]) && !arranger.automationExpanded(ids[1]),"Presentation restored from local preferences");
        check(arranger.automationPanels_.at(ids[0])->view.pluginMode_.getToggleState() && arranger.automationPanels_.at(ids[0])->view.laneBounds(1).isEmpty(),"Parameter visibility restored");
        snapshot(main,dir.getChildFile("inline-automation.png"));
        main.showChannelAutomation(0);main.resized();
        check(main.automationView_.isVisible() && main.automationView_.channel_==0 && main.automationView_.getY()>=main.arranger_.getBottom(),"Master automation docks below arranger");
        check(main.mixer_.isVisible(),"Fixed master mixer remains available");
        snapshot(main,dir.getChildFile("master-automation-dock.png"));
        main.setSize(1280,800);main.resized();check(main.mixer_.isVisible() && main.mixer_.getHeight()>=100 && main.automationView_.isVisible(),"Opening master automation does not hide the right mixer at a smaller window size");
        check(!main.mixer_.getBounds().intersects(main.automationView_.getBounds()),"Small-window master automation and mixer remain separate");main.setSize(1680,1500);
        control::ProjectSaveSnapshot save;check(commands.prepareProjectSave(save).ok(),"Capture automation project");
        const auto file=root/"automation.opendaw";check(control::writeProjectFile(file,*save.project,save.nextId).ok(),"Save automation");
        model::ProjectState restored;check(control::readProjectFile(file,restored).ok() && restored==*save.project,"All existing automation roundtrips without a new format");
        check(commands.execute(control::SaveProject{file}).ok(),"Regular save establishes current file path");arranger.updateScrollbars();
        check(arranger.automationExpanded(ids[0]) && !arranger.automationExpanded(ids[1]),"Save migrates presentation without collapsing inline editors");
        {
            ArrangerView reopened(commands);reopened.setSize(1680,700);reopened.setAutomationPreference(root/"inline.json");
            check(reopened.automationExpanded(ids[0]) && !reopened.automationExpanded(ids[1]),"Legacy project without song UUID restores presentation by local path hash");
        }
        {
            auto otherAudio=std::make_unique<engine::AudioEngine>();control::CommandService other(*otherAudio);
            const auto added=other.execute(control::AddTrack{model::TrackKind::midi,"Another unsaved song"});check(added.ok(),"Second unsaved project");
            ArrangerView isolated(other);isolated.setSize(1680,700);isolated.setAutomationPreference(root/"inline.json");
            check(!isolated.automationExpanded(added.id),"Unrelated unsaved projects never inherit another song's layout");
        }

        model::ClusterAssignment unknown;unknown.mode=model::ClusterExecution::worker;unknown.nodeId=juce::Uuid().toString().toStdString();unknown.displayName="Unpaired QA worker";
        check(commands.execute(control::ConfigureClusterTrack{ids.back(),unknown,{}}).ok(),"Restore a host selection whose peer is not paired locally");arranger.refresh();
        const auto summary=commands.tracks().items.back();const auto hostState=arranger.clusterTrackState(summary);
        check(hostState.contains("Unpaired QA worker") && hostState.contains(l10n::tr("hotfix.binding.unauthorized").render()),"Unknown selected host is reported as unauthorized, retaining its selected name");
        auto& bridge=main.aiBridge_;AiSettings settings(bridge);settings.setVisible(true);
        settings.enabled_.setToggleState(true,juce::dontSendNotification);settings.enabled_.onClick();
        settings.mode_.setSelectedId(3,juce::dontSendNotification);settings.mode_.onChange();
        const auto token=juce::Uuid().toString().removeCharacters("-")+juce::Uuid().toString().removeCharacters("-");
        int sequence{};
        auto request=[&](const char* name,bridge::Json args=bridge::object({}))
        {
            bridge::Request r;r.clientId="hotfix-ui-client";r.requestId=juce::String(++sequence);r.name=name;r.arguments=args;
            r.session=bridge::object({{"token",token},{"name","Hotfix GUI IPC test"},{"readOnly",false}});
            if(bridge::tool(name)->access){args.getDynamicObject()->setProperty("request_id",r.requestId);args.getDynamicObject()->setProperty("bridge_epoch",bridge.epoch());args.getDynamicObject()->setProperty("expected_revision",bridge::id(commands.snapshot().revision));}
            return bridge::requestJson(r);
        };
        auto exchange=[&](const bridge::Json& request)
        {
            auto pending=std::async(std::launch::async,[request]{return bridge::localExchange(request);});
            const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
            while(pending.wait_for(std::chrono::milliseconds(1))!=std::future_status::ready && std::chrono::steady_clock::now()<end)bridge.pump();
            check(pending.wait_for(std::chrono::milliseconds(1))==std::future_status::ready,"Actual local IPC completes");return pending.get();
        };
        const auto initialAccess=exchange(request("get_application_info"));check(bool(initialAccess["ok"]),"Unprivileged session reads project info");
        check(!bool(initialAccess["data"]["access"]["edit"]),"Application info never claims edit permission for an unapproved session");
        auto denied=exchange(request("create_midi_track",bridge::object({{"name","MIDI Lokal"}})));
        check(denied["code"].toString()=="permission_denied","Connection alone grants no writes");
        settings.timerCallback();check(settings.sessionIds_.size()==1,"GUI sees OS-authenticated local session");settings.sessions_.setSelectedId(1,juce::dontSendNotification);settings.sessions_.onChange();
        settings.groups_[0].setToggleState(true,juce::dontSendNotification);settings.grant_.onClick();
        check(bool(exchange(request("get_application_info"))["data"]["access"]["edit"]),"Application info reports the selected session's effective grant");
        auto write=request("create_midi_track",bridge::object({{"name","MIDI Lokal"}}));auto created=exchange(write);check(bool(created["ok"]),"GUI action group authorizes selected client");
        check(bool(exchange(write)["ok"]) && commands.snapshot().trackCount==5,"Identical request ID does not duplicate track");
        check(exchange(request("create_midi_clip",bridge::object({{"track_id",created["data"]["id"]},{"name","Clip"},{"bar",1},{"length_ticks",3840}})))["code"].toString()=="permission_denied","Unchecked MIDI group stays denied");
        settings.timerCallback();settings.sessions_.setSelectedId(1,juce::dontSendNotification);settings.groups_[1].setToggleState(true,juce::dontSendNotification);settings.grant_.onClick();
        auto clip=exchange(request("create_midi_clip",bridge::object({{"track_id",created["data"]["id"]},{"name","Clip"},{"bar",1},{"length_ticks",3840}})));check(bool(clip["ok"]),"GUI grants MIDI group separately");
        check(bool(exchange(request("add_midi_note",bridge::object({{"clip_id",clip["data"]["id"]},{"pitch",60},{"start_tick",0},{"length_ticks",960},{"velocity",100}})))["ok"]),"Authorized MIDI note edit");
        settings.revoke_.onClick();check(exchange(request("rename_track",bridge::object({{"track_id",created["data"]["id"]},{"name","Denied"}})))["code"].toString()=="permission_denied","GUI revocation reliably denies further writes");
        settings.mode_.setSelectedId(2,juce::dontSendNotification);settings.mode_.onChange();
        const auto rejected = request("rename_track", bridge::object({{"track_id", created["data"]["id"]}, {"name", "Rejected"}}));
        check(exchange(rejected)["code"].toString() == "approval_required", "Confirm-each-write mode queues a request for rejection");
        settings.timerCallback();
        settings.pending_.setSelectedId(1, juce::dontSendNotification);
        settings.reject_.onClick();
        check(exchange(rejected)["code"].toString() == "permission_denied", "GUI rejection denies the exact retry");
        auto once=request("rename_track",bridge::object({{"track_id",created["data"]["id"]},{"name","Approved once"}}));
        check(exchange(once)["code"].toString()=="approval_required","Confirm-each-write mode queues exact action");
        settings.timerCallback();settings.pending_.setSelectedId(1,juce::dontSendNotification);settings.approve_.onClick();
        check(bool(exchange(once)["ok"]),"GUI approval permits exact retry once");
        auto changed=once.clone();changed["arguments"].getDynamicObject()->setProperty("name","Altered payload");
        check(exchange(changed)["code"].toString()=="request_id_conflict","Approved ID cannot carry changed arguments");
        settings.timerCallback();snapshot(settings,dir.getChildFile("mcp-permissions.png"));bridge.setPolicy({});
    }
};
}
bool runHotfix1UiTests(const juce::File& dir)
{try{opendaw::ui::Hotfix1TestAccess::run(dir);return true;}catch(const std::exception& e){std::cerr<<"FAIL hotfix1 GUI: "<<e.what()<<'\n';return false;}}
opendaw::bridge::Json performHotfix1GuiAction(opendaw::bridge::Bridge& bridge,const opendaw::bridge::Json& request,const juce::File& directory)
{return opendaw::ui::Hotfix1TestAccess::action(bridge,request,directory);}

bool runMcpPermissionsGuiTests(const juce::File& dir)
{
    try { opendaw::ui::Hotfix1TestAccess::permissionsReopen(dir); return true; }
    catch (const std::exception& e) { std::cerr << "FAIL MCP permissions GUI: " << e.what() << '\n'; return false; }
}
