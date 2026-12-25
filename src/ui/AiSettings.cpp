#include <opendaw/ui/Localization.h>
#include <opendaw/ui/AiSettings.h>
#include <opendaw/bridge/McpIdleTimeout.h>
#include <opendaw/ui/ManagedMcp.h>
namespace opendaw::ui
{
namespace
{
const char* credentialStatusKey(const juce::String& status, bool stdio)
{
    if (status == "pending") return "mcp.http.pending";
    if (status == "active") return "mcp.http.active";
    if (status == "revoked") return stdio ? "mcp.stdio.revoked" : "mcp.http.revoked";
    if (status == "rotated") return "mcp.http.rotated";
    if (status == "expired") return "mcp.http.expired";
    if (status == "offline") return "mcp.http.offline";
    if (status == "store_error") return stdio ? "mcp.stdio.store_error" : "mcp.http.store_error";
    return stdio ? "mcp.stdio.unknown" : "mcp.http.unknown";
}
}
AiSettings::AiSettings(bridge::Bridge& bridge):bridge_(bridge),node_(bridge::cluster::localNode(bridge.localNodeId()))
{
    for(auto* c:std::initializer_list<juce::Component*>{&heading_,&enabled_,&destructive_,&external_,&directory_,&remove_,&clear_,&directories_,&revoke_,&folder_,&cluster_,&status_})addAndMakeVisible(c);
    for(auto* c:std::initializer_list<juce::Component*>{&mode_,&sessions_,&pending_,&grant_,&approve_,&reject_})addAndMakeVisible(c);
    for(auto* c:std::initializer_list<juce::Component*>{&full_,&automatic_,&recoverProject_,&bindings_,&peers_,&save_,&savePeer_,&revokePeer_,&savedStatus_})addAndMakeVisible(c);
    for(auto* c:std::initializer_list<juce::Component*>{&profile_,&effects_,&render_,&saveProject_,&createFiles_,&overwriteFiles_,&revokeClient_})addAndMakeVisible(c);
    for (auto* component : std::initializer_list<juce::Component*>{&generalHeading_, &sessionHeading_, &savedHeading_, &activeStatus_, &revokeSession_})
        addAndMakeVisible(component);
    for (auto* component : std::initializer_list<juce::Component*>{&httpClients_, &httpStatus_, &issueStdio_, &issueHttp_, &copyHttp_,
            &authorizeHttp_, &revokeHttp_, &httpExternal_, &httpDestructive_})
        addAndMakeVisible(component);
    generalHeading_.setText(l10n::tr("mcp.permissions.general"), juce::dontSendNotification);
    sessionHeading_.setText(l10n::tr("mcp.permissions.session"), juce::dontSendNotification);
    savedHeading_.setText(l10n::tr("mcp.permissions.saved"), juce::dontSendNotification);
    addAndMakeVisible(sessionTimeoutLabel_);
    addAndMakeVisible(sessionTimeout_);
    sessionTimeoutLabel_.setText(l10n::tr("mcp.permissions.idle_minutes"), juce::dontSendNotification);
    sessionTimeout_.setTitle(l10n::tr("mcp.permissions.idle_minutes"));
    sessionTimeout_.setRange(bridge::minMcpIdleMinutes, bridge::maxMcpIdleMinutes, 1);
    sessionTimeout_.setSliderStyle(juce::Slider::IncDecButtons);
    sessionTimeout_.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 44, 24);
    sessionTimeout_.onValueChange = [this]
    {
        bridge_.setMcpSessionTimeoutMinutes(int(sessionTimeout_.getValue()));
        timerCallback();
    };

    auto profileNames = juce::StringArray::fromTokens(l10n::tr("mcp.profile.names").render(), "|", "");
    profileNames.trim();
    profile_.addItemList(profileNames, 1);
    profile_.addItem(l10n::tr("mcp.permissions.legacy"), 5);
    profile_.setTextWhenNothingSelected(l10n::tr("mcp.permissions.select_target"));
    profile_.onChange = [this] { selectProfile(); };

    const auto saved = bridge_.savedMcpStatus();
    automatic_.setToggleState(bool(saved["automatic"]), juce::dontSendNotification);
    recoverProject_.setToggleState(bool(saved["recoverClusterProject"]), juce::dontSendNotification);
    full_.setTooltip(l10n::tr("mcp.permissions.group_mode_hint"));
    full_.onClick = [this]
    {
        mode_.setSelectedId(full_.getToggleState() ? 3 : 1, juce::dontSendNotification);
        apply();
    };
    peers_.setTextWhenNothingSelected(l10n::tr("h2.mcp.select_peer"));
    sessions_.setTextWhenNothingSelected(l10n::tr("mcp.permissions.select_client"));
    peers_.onChange = [this]
    {
        sessions_.setSelectedId(0, juce::dontSendNotification);
        httpClients_.setSelectedId(0, juce::dontSendNotification);
        displayedPermission_.clear();
        savedMessage_.clear();
        timerCallback();
    };
    sessions_.onChange = [this]
    {
        peers_.setSelectedId(0, juce::dontSendNotification);
        httpClients_.setSelectedId(0, juce::dontSendNotification);
        displayedPermission_.clear();
        savedMessage_.clear();
        timerCallback();
    };
    httpClients_.setTextWhenNothingSelected(l10n::tr("mcp.client.select"));
    httpClients_.onChange = [this]
    {
        peers_.setSelectedId(0, juce::dontSendNotification);
        sessions_.setSelectedId(0, juce::dontSendNotification);
        displayedPermission_.clear();
        savedMessage_.clear();
        timerCallback();
    };
    issueStdio_.onClick = [this]
    {
        const auto key = bridge_.issueStdioMcpKey();
        if (key.isNotEmpty())
        {
            juce::SystemClipboard::copyTextToClipboard(key);
            savedMessage_ = l10n::tr("mcp.stdio.key_copied");
        }
        else
            savedMessage_ = bridge_.mcpClientError();
        timerCallback();
    };
    issueHttp_.onClick = [this]
    {
        const auto key = bridge_.issueHttpMcpKey();
        if (key.isNotEmpty())
        {
            juce::SystemClipboard::copyTextToClipboard(key);
            savedMessage_ = l10n::tr("mcp.http.key_copied");
        }
        else
            savedMessage_ = bridge_.mcpClientError();
        timerCallback();
    };
    copyHttp_.onClick = [this]
    {
        const auto context = bridge_.httpMcpContext();
        if (!context.port) return;
        ManagedMcp::Settings settings;
        settings.port = context.port;
        settings.writable = true;
        juce::PopupMenu menu;
        const auto safe = juce::Component::SafePointer<AiSettings>(this);
        for (const bool v1 : {false,true})
            menu.addItem(v1 ? "OpenCode 1.x" : "OpenCode 2.x", [safe,settings,v1]
            {
                if (safe) juce::SystemClipboard::copyTextToClipboard(ManagedMcp::openCode(settings,false,v1,true));
            });
        menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&copyHttp_));
    };
    authorizeHttp_.onClick = [this] { confirmCredentialGrant(); };
    revokeHttp_.onClick = [this]
    {
        const auto id = selectedCredential_["id"].toString();
        const bool ok = selectedStdio_ ? bridge_.revokeStdioMcpGrant(id) : bridge_.revokeHttpMcpGrant(id);
        savedMessage_ = ok ? l10n::tr(credentialStatusKey("revoked",selectedStdio_)).render() : bridge_.mcpClientError();
        displayedPermission_.clear();
        timerCallback();
    };
    save_.onClick = [this] { saveSettingsAndPermissions(); };
    savePeer_.onClick = [this] { saveSettingsAndPermissions(); };
    revokeClient_.onClick = [this]
    {
        const auto id = sessionIds_[sessions_.getSelectedId()-1];
        const bool ok = bridge_.revokeMcpClient(id);
        savedMessage_ = ok ? l10n::tr("mcp.permissions.client_revoked").render()
                           : l10n::tr("mcp.permissions.failed").render() + " " + bridge_.mcpClientError();
        displayedPermission_.clear();
        timerCallback();
    };
    revokeSession_.onClick = [this]
    {
        const bool ok = bridge_.revokeMcpSession(sessionIds_[sessions_.getSelectedId()-1]);
        savedMessage_ = l10n::tr(ok ? "mcp.permissions.session_revoked" : "mcp.permissions.session_missing");
        displayedPermission_.clear();
        timerCallback();
    };
    revokePeer_.onClick = [this]
    {
        const auto id = peerIds_[peers_.getSelectedId()-1];
        const bool ok = bridge_.revokeMcpPeer(id);
        savedMessage_ = ok ? l10n::tr("mcp.permissions.host_revoked").render()
                           : l10n::tr("mcp.permissions.failed").render() + " " + bridge_.mcpPeerError();
        displayedPermission_.clear();
        timerCallback();
    };
    mode_.addItem(l10n::tr("hotfix.mcp.read"),1);mode_.addItem(l10n::tr("hotfix.mcp.confirm"),2);mode_.addItem(l10n::tr("hotfix.mcp.groups"),3);
    mode_.setSelectedId(bridge_.policy().sessionGate?bridge_.policy().writeMode+1:1,juce::dontSendNotification);
    mode_.onChange=[this]{apply();};
    const char* names[]={"hotfix.mcp.tracks","hotfix.mcp.midi","hotfix.mcp.mixer","hotfix.mcp.instruments","hotfix.mcp.cluster","hotfix.mcp.files","h3.mcp.instrument_edit"};
    for(std::size_t i=0;i<groups_.size();++i){addAndMakeVisible(groups_[i]);groups_[i].setButtonText(l10n::tr(names[i]));}
    grant_.setButtonText(l10n::tr("mcp.permissions.grant_session"));approve_.setButtonText(l10n::tr("hotfix.mcp.approve"));reject_.setButtonText(l10n::tr("hotfix.mcp.reject"));
    groups_[6].setTooltip(l10n::tr("h3.mcp.instrument_edit_hint"));
    grant_.onClick = [this] { grantProfile(false); timerCallback(); };
    pending_.onChange = [this] { timerCallback(); };
    approve_.onClick=[this]{const int at=pending_.getSelectedId()-1;if(at>=0 && at<pendingIds_.size())bridge_.decideMcpOperation(pendingIds_[at],true);timerCallback();};
    reject_.onClick=[this]{const int at=pending_.getSelectedId()-1;if(at>=0 && at<pendingIds_.size())bridge_.decideMcpOperation(pendingIds_[at],false);timerCallback();};
    heading_.setText(l10n::tr("h2.mcp.heading"),juce::dontSendNotification);
    syncPolicy();
    for(auto* toggle:{&enabled_,&destructive_,&external_})toggle->onClick=[this]{apply();};
    external_.setTooltip(l10n::tr("mcp.external_hint"));
    destructive_.setTooltip(l10n::tr("mcp.destructive_hint"));
    directory_.onClick=[this]
    {
        chooser_=std::make_unique<juce::FileChooser>(l10n::tr("mcp.choose_directory").render(),juce::File::getCurrentWorkingDirectory());juce::Component::SafePointer<AiSettings> safe(this);
        chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories,[safe](const juce::FileChooser& chooser){if(safe&&chooser.getResult().isDirectory()){safe->roots_.push_back(std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString()));safe->apply();}});
    };
    remove_.onClick=[this]{const int row=directories_.getSelectedRow();if(row>=0 && row<int(roots_.size())){roots_.erase(roots_.begin()+row);apply();}};
    clear_.onClick=[this]{roots_.clear();apply();};
    directories_.setRowHeight(28);directories_.setOutlineThickness(1);
    revoke_.setButtonText(l10n::tr("h2.mcp.revoke"));
    revoke_.onClick = [this]
    {
        const bool ok = bridge_.revokeSavedMcp();
        const auto saved = bridge_.savedMcpStatus();
        automatic_.setToggleState(bool(saved["automatic"]), juce::dontSendNotification);
        recoverProject_.setToggleState(bool(saved["recoverClusterProject"]), juce::dontSendNotification);
        syncPolicy();
        displayedPermission_.clear();
        savedMessage_ = l10n::tr(ok ? "h2.mcp.revoked" : "h2.mcp.revoke_failed");
        if (!ok && bridge_.mcpSettingsError().isNotEmpty())
            savedMessage_ += " " + bridge_.mcpSettingsError();
        timerCallback();
    };
    status_.setMultiLine(true);status_.setReadOnly(true);status_.setScrollbarsShown(true);status_.setFont(juce::FontOptions(12));
    // Keep the tool catalog out of the live TextEditor, which shapes every paragraph on update.
    addAndMakeVisible(showTools_);
    addChildComponent(toolList_);
    toolList_.setTitle(showTools_.getButtonText());
    toolList_.setRowHeight(20);
    toolList_.updateContent();
    showTools_.onClick = [this]
    {
        const auto showTools = showTools_.getToggleState();
        status_.setVisible(!showTools);
        toolList_.setVisible(showTools);
    };
    cluster_.setText("Cluster Mode: Disabled | Foundation 1.0 | lokaler Node: "+node_.hostname+" / "+node_.architecture+" | keine Remote-Nodes, kein Remote-Audio",juce::dontSendNotification);
    savedStatus_.setJustificationType(juce::Justification::centredLeft);
    setSize(1120,1040);timerCallback();startTimerHz(2);
}
unsigned AiSettings::actionGroups() const
{
    unsigned bits{};
    for (unsigned i = 0; i < groups_.size(); ++i)
        if (groups_[i].getToggleState())
            bits |= groupBit(i);
    return bits;
}

unsigned AiSettings::profileFeatures() const
{
    return (effects_.getToggleState() ? 1u : 0u) | (render_.getToggleState() ? 2u : 0u)
        | (saveProject_.getToggleState() ? 4u : 0u) | (createFiles_.getToggleState() ? 8u : 0u)
        | (overwriteFiles_.getToggleState() ? 16u : 0u);
}

void AiSettings::saveSettingsAndPermissions()
{
    const bool clientSelected = sessions_.getSelectedId() > 0;
    const bool peerSelected = peers_.getSelectedId() > 0;
    juce::String permissionsMessage;
    if (clientSelected)
    {
        const auto status = bridge_.mcpPermissionStatus()["sessions"];
        const auto id = sessionIds_[sessions_.getSelectedId()-1];
        const auto http = std::any_of(status.getArray()->begin(),status.getArray()->end(),[&](const auto& row)
        { return row["id"].toString()==id && row["httpTransport"].toString().isNotEmpty(); });
        if (http)
            permissionsMessage = l10n::tr("mcp.http.use_controls");
        else
        {
            grantProfile(true);
            permissionsMessage = savedMessage_;
        }
    }
    else if (peerSelected)
    {
        saveSelectedPeer();
        permissionsMessage = savedMessage_;
    }
    else
        permissionsMessage = l10n::tr("mcp.permissions.select_to_save");

    const bool saved = bridge_.saveMcpSettings(automatic_.getToggleState(), recoverProject_.getToggleState());
    savedMessage_ = l10n::tr(saved ? "mcp.permissions.settings_saved" : "mcp.permissions.settings_failed");
    if (!saved)
        savedMessage_ += " " + bridge_.mcpSettingsError();
    savedMessage_ += "\n" + permissionsMessage;
    timerCallback();
}

bool AiSettings::saveSelectedPeer()
{
    const auto peer = peerIds_[peers_.getSelectedId()-1];
    if (peer.isEmpty())
        return false;
    const bool saved = bridge_.saveMcpPeer(peer, actionGroups(), automatic_.getToggleState(), bindings_.getToggleState());
    savedMessage_ = l10n::tr(saved ? "mcp.permissions.host_saved" : "mcp.permissions.failed").render()
        + " " + (saved ? peers_.getText() : bridge_.mcpPeerError());
    displayedPermission_.clear();
    return saved;
}

void AiSettings::confirmCredentialGrant()
{
    const auto id = selectedCredential_["id"].toString();
    const auto session = sessionIds_[sessions_.getSelectedId()-1];
    const bool stdio = selectedStdio_;
    const auto mask = actionGroups();
    if (id.isEmpty() || mask == 0) return;
    const auto features = profileFeatures();
    const bool external = httpExternal_.getToggleState(), destructive = httpDestructive_.getToggleState();
    const auto folders = bridge_.policy().directories;
    juce::String details = l10n::tr(stdio ? "mcp.stdio.confirm" : "mcp.http.confirm",{{"id",id}}).render();
    for (unsigned i=0; i<groups_.size(); ++i)
        if ((mask & groupBit(i)) != 0) details << "\n" << groups_[i].getButtonText();
    for (const auto* feature : {&effects_,&render_,&saveProject_,&createFiles_,&overwriteFiles_,&httpExternal_,&httpDestructive_})
        if (feature->getToggleState()) details << "\n" << feature->getButtonText();
    if (external)
        for (const auto& folder : folders)
        {
            const auto utf8 = folder.u8string();
            details << "\n" << juce::String::fromUTF8(reinterpret_cast<const char*>(utf8.data()),int(utf8.size()));
        }
    const auto safe = juce::Component::SafePointer<AiSettings>(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withAssociatedComponent(this)
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(authorizeHttp_.getButtonText())
        .withMessage(details).withButton(l10n::tr("common.save")).withButton(l10n::tr("common.cancel")),
        [safe,id,session,mask,features,destructive,external,folders,stdio](int answer)
        {
            if (!safe || answer != 1) return;
            if (external && safe->bridge_.policy().directories != folders)
                safe->savedMessage_ = l10n::tr("mcp.http.folders_changed");
            else
            {
                const bool ok = stdio ? safe->bridge_.saveStdioMcpGrant(id,session,mask,features,destructive,external)
                                      : safe->bridge_.saveHttpMcpGrant(id,session,mask,features,destructive,external);
                safe->savedMessage_ = ok ? l10n::tr("mcp.permissions.client_saved").render()
                                         : safe->bridge_.mcpClientError();
            }
            safe->displayedPermission_.clear();
            safe->timerCallback();
        });
}

void AiSettings::loadSelection(const bridge::Json& session, const bridge::Json& peer, const bridge::Json& http)
{
    // Bridge snapshots change when a grant is restored, expires, or is revoked.
    // Keep an edit in progress while the selected identity's state is stable.
    auto stableSession = session.clone();
    if (auto* object = stableSession.getDynamicObject())
    {
        object->removeProperty("sessionExpiresIn");
        for (const auto* key : {"httpIdentity","stdioIdentity"})
            if (auto* identity = stableSession[key].getDynamicObject())
                identity->removeProperty("lastUsedAt");
    }
    auto stableHttp = http.clone();
    if (auto* fields = stableHttp.getDynamicObject()) fields->removeProperty("lastUsedAt");
    const auto snapshot = bridge::encode(bridge::object({{"session",stableSession},{"peer",peer},{"http",stableHttp}}));
    if (snapshot == displayedPermission_)
        return;
    displayedPermission_ = snapshot;
    editingClient_ = session.isObject();
    editingPeer_ = peer.isObject();
    const auto httpState = http["credentialState"].toString();
    writableSession_ = editingClient_ && !bool(session["transportReadOnly"])
        && session["httpTransport"].toString() != "loopback-http-session"
        && (httpState.isEmpty() || httpState == "active" || httpState == "pending");
    editingHttp_ = (httpState == "active" || (writableSession_ && httpState == "pending"));
    const auto profile = editingHttp_ ? http["profile"] : session["profile"];
    const auto kind = editingHttp_ ? 4 : editingClient_
        ? (profile.isObject() ? int(profile["kind"]) : writableSession_ ? 5 : 1) : 0;
    profile_.setSelectedId(kind, juce::dontSendNotification);
    const auto bits = unsigned(editingHttp_ ? int(http["groups"])
        : editingClient_ ? int(session["groups"]) : bool(peer["pinChanged"]) ? 0 : int(peer["groups"]));
    for (unsigned i = 0; i < groups_.size(); ++i)
        groups_[i].setToggleState((bits & groupBit(i)) != 0, juce::dontSendNotification);
    const auto features = unsigned(int(profile["features"]));
    unsigned feature = 1;
    for (auto* button : {&effects_, &render_, &saveProject_, &createFiles_, &overwriteFiles_})
    {
        button->setToggleState((features & feature) != 0, juce::dontSendNotification);
        feature <<= 1;
    }
    bindings_.setToggleState(bool(peer["bindings"]), juce::dontSendNotification);
    httpExternal_.setToggleState(bool(http["external"]),juce::dontSendNotification);
    httpDestructive_.setToggleState(bool(http["destructive"]),juce::dontSendNotification);
}

void AiSettings::selectProfile(bool applyPreset)
{
    const auto kind = profile_.getSelectedId();
    const bool custom = kind == 4;
    profile_.setEnabled(writableSession_ && !editingHttp_);
    for (auto& group : groups_)
        group.setEnabled(editingPeer_ || editingHttp_ || (writableSession_ && (custom || kind == 5)));
    for (auto* button : {&effects_, &render_, &saveProject_})
    {
        button->setEnabled((writableSession_ || editingHttp_) && custom);
        if (applyPreset && !custom)
            button->setToggleState(kind == 3, juce::dontSendNotification);
    }
    for (auto* button : {&createFiles_, &overwriteFiles_})
    {
        button->setEnabled((writableSession_ || editingHttp_) && (kind == 3 || custom));
        if (applyPreset && kind != 3 && !custom)
            button->setToggleState(false, juce::dontSendNotification);
    }
    if (applyPreset && kind >= 1 && kind <= 3)
    {
        const unsigned bits = kind == 1 ? 0u : kind == 2 ? 143u : 175u;
        for (unsigned i = 0; i < groups_.size(); ++i)
            groups_[i].setToggleState((bits & groupBit(i)) != 0, juce::dontSendNotification);
    }
    grant_.setEnabled(editingClient_ && writableSession_ && (kind <= 4 || mode_.getSelectedId() == 3));
}

bool AiSettings::grantProfile(bool persist)
{
    const auto id = sessionIds_[sessions_.getSelectedId()-1];
    if (id.isEmpty())
        return false;
    const auto kind = profile_.getSelectedId();
    const bool legacy = kind == 5;
    const bool granted = legacy
        ? (persist ? bridge_.saveMcpClient(id, actionGroups(), automatic_.getToggleState()) : bridge_.grantMcpSession(id, actionGroups()))
        : bridge_.grantMcpProfile(id, kind, actionGroups(), profileFeatures(), persist, automatic_.getToggleState());
    if (granted)
    {
        savedMessage_ = l10n::tr(persist ? "mcp.permissions.client_saved" : "mcp.permissions.session_granted");
        displayedPermission_.clear();
        syncPolicy();
    }
    else
    {
        savedMessage_ = l10n::tr("mcp.permissions.failed");
        savedMessage_ += " " + (legacy && !persist ? l10n::tr("mcp.permissions.session_unavailable").render() : bridge_.mcpClientError());
    }
    return granted;
}

void AiSettings::selectMcpSession(const juce::String& session)
{
    if (session.isEmpty()) return;
    timerCallback();
    const auto index = sessionIds_.indexOf(session);
    if (index >= 0)
    {
        sessions_.setSelectedId(index + 1, juce::dontSendNotification);
        peers_.setSelectedId(0, juce::dontSendNotification);
        httpClients_.setSelectedId(0, juce::dontSendNotification);
        displayedPermission_.clear();
        savedMessage_.clear();
        timerCallback();
    }
}

void AiSettings::syncPolicy()
{
    sessionTimeout_.setValue(bridge_.mcpSessionTimeoutMinutes(), juce::dontSendNotification);
    const auto& policy = bridge_.policy();
    roots_ = policy.directories;
    directories_.updateContent();
    directories_.repaint();
    enabled_.setToggleState(policy.enabled, juce::dontSendNotification);
    external_.setToggleState(policy.allowExternal, juce::dontSendNotification);
    destructive_.setToggleState(policy.allowDestructive, juce::dontSendNotification);
    mode_.setSelectedId(policy.sessionGate ? policy.writeMode + 1 : 1, juce::dontSendNotification);
    full_.setToggleState(mode_.getSelectedId() == 3, juce::dontSendNotification);
}

void AiSettings::apply()
{
    const auto requested = roots_.size();
    bridge_.setPolicy({enabled_.getToggleState(), mode_.getSelectedId() > 1, destructive_.getToggleState(),
        external_.getToggleState(), {}, roots_, true, mode_.getSelectedId() - 1});
    syncPolicy();
    folderMessage_ = roots_.size() < requested
        ? juce::String::fromUTF8(" | Doppelter oder unzulässiger Ordner; nur lokale feste Laufwerke ohne Reparse Points") : "";
    timerCallback();
}

void AiSettings::refreshPermissions(const bridge::Json& permissions, const bridge::Json& saved, const bridge::Json& nodes)
{
    if (sessions_.isPopupActive() || pending_.isPopupActive() || peers_.isPopupActive() || httpClients_.isPopupActive())
        return;
    const auto oldSession = sessionIds_[sessions_.getSelectedId()-1];
    const auto oldPeer = peerIds_[peers_.getSelectedId()-1];
    const auto oldPending = pendingIds_[pending_.getSelectedId()-1];
    const auto oldHttp = httpIds_[httpClients_.getSelectedId()-1];
    sessions_.clear(juce::dontSendNotification);
    peers_.clear(juce::dontSendNotification);
    pending_.clear(juce::dontSendNotification);
    httpClients_.clear(juce::dontSendNotification);
    sessionIds_.clear();
    peerIds_.clear();
    pendingIds_.clear();
    httpIds_.clear();

    const auto add = [](juce::ComboBox& box, juce::StringArray& ids, const juce::String& id,
                        const juce::String& name, const juce::String& selected)
    {
        ids.add(id);
        box.addItem(name, ids.size());
        if (id == selected)
            box.setSelectedId(ids.size(), juce::dontSendNotification);
    };
    if (nodes.isArray())
        for (const auto& row : *nodes.getArray())
        {
            const auto id = row["nodeId"].toString();
            if (id != bridge_.localNodeId())
                add(peers_, peerIds_, id, row["name"].toString() + " | " + id.substring(0,8), oldPeer);
        }

    bridge::Json peer;
    for (const auto& row : *saved["peers"].getArray())
    {
        const auto id = row["peer"].toString();
        if (!peerIds_.contains(id))
            add(peers_, peerIds_, id, id + " | " + l10n::tr("h2.mcp.offline").render(), oldPeer);
        if (id == oldPeer)
            peer = row.clone();
    }
    const bool savedPeer = peer.isObject();
    if (peers_.getSelectedId() > 0)
    {
        if (!savedPeer)
            peer = bridge::object({{"peer", oldPeer}});
        peer.getDynamicObject()->setProperty("bindings", bridge_.autoBindingPermission(oldPeer));
    }

    bridge::Json session;
    for (const auto& row : *permissions["sessions"].getArray())
    {
        const auto id = row["id"].toString();
        const auto transport = row["httpTransport"].toString();
        const auto* transportLabel = transport == "loopback-http-session" ? "mcp.permissions.loopback_http_session"
            : transport == "loopback-http-token" ? "mcp.permissions.loopback_http_token"
            : transport == "lan-http" ? "mcp.permissions.lan_http" : "mcp.permissions.https";
        const auto stdioState = row["stdioIdentity"]["credentialState"].toString();
        const auto* verification = stdioState == "active" || stdioState == "pending" ? "mcp.stdio.key_verified"
            : bool(row["verifiedIdentity"]["verified"]) ? "h2.mcp.verified" : "h2.mcp.unverified";
        const auto source = transport.isEmpty()
            ? "STDIO | PID " + row["pid"].toString() + " | " + l10n::tr(verification).render()
            : l10n::tr(transportLabel).render() + " | " + id.substring(0,8);
        const auto label = row["reportedName"].toString() + " | " + source
            + " | " + l10n::tr(bool(row["transportReadOnly"]) ? "hotfix.mcp.transport_read"
                : transport == "loopback-http-session" ? "mcp.permissions.exact" : "hotfix.mcp.transport_write").render();
        add(sessions_, sessionIds_, id, label, oldSession);
        if (id == oldSession)
            session = row;
    }
    for (const auto& row : *permissions["pending"].getArray())
        add(pending_, pendingIds_, row["id"].toString(), row["command"].toString() + " | "
            + row["reportedName"].toString() + " | " + row["session"].toString().substring(0,8)
            + " | " + row["expiresIn"].toString() + " s"
            + (bool(row["approved"]) ? " | OK" : ""), oldPending);

    selectedStdio_ = session["stdioIdentity"].isObject();
    selectedCredential_ = session[selectedStdio_ ? "stdioIdentity" : "httpIdentity"];
    for (const bool stdio : {false,true})
        for (const auto& row : *saved[stdio ? "stdioClients" : "httpClients"].getArray())
        {
            const auto id = row["id"].toString();
            const auto label = row["label"].toString();
            juce::String title = stdio ? "STDIO | " : "HTTP | ";
            if (label.isNotEmpty()) title << label << " | ";
            title << id.substring(0,8) << " | " << l10n::tr(credentialStatusKey(row["credentialState"].toString(),stdio)).render();
            add(httpClients_,httpIds_,id,title,oldHttp);
            if (id == oldHttp)
            {
                selectedCredential_ = row;
                selectedStdio_ = stdio;
            }
        }
    loadSelection(session, peer, selectedCredential_);
    selectProfile(false);
    const bool hasSession = session.isObject();
    const bool sessionWrites = bridge_.policy().enabled && bridge_.policy().allowEdit && bridge_.policy().writeMode == 2
        && int(session["groups"]) != 0 && !bool(session["transportReadOnly"]);
    const char* status = "mcp.permissions.no_target";
    if (hasSession)
        status = sessionWrites ? (bool(session["durable"]) ? "mcp.permissions.active_saved" : "mcp.permissions.active_session")
                               : "mcp.permissions.no_group_grant";
    else if (peer.isObject())
        status = bool(peer["active"]) ? "mcp.permissions.active_host"
                                      : savedPeer ? "mcp.permissions.inactive_host" : "mcp.permissions.no_host_grant";
    auto active = l10n::tr(status).render();
    if (hasSession && !bool(session["transportReadOnly"]) &&
        session["httpTransport"].toString() == "loopback-http-session" && bridge_.policy().allowEdit)
        active = l10n::tr("mcp.permissions.exact");
    if (hasSession && bool(session["saved"]) && !sessionWrites)
        active += " " + l10n::tr("mcp.permissions.inactive_client").render();
    if (hasSession && int(session["sessionExpiresIn"]) > 0)
        active += " | " + l10n::tr("mcp.permissions.session_time", {{"seconds", session["sessionExpiresIn"].toString()}}).render();
    if (!hasSession && selectedCredential_.isObject())
        active = l10n::tr(selectedStdio_ ? "mcp.stdio.stored_selection" : "mcp.http.stored_selection");
    activeStatus_.setText(active, juce::dontSendNotification);
    activeStatus_.setTooltip(savedPeer ? juce::String("TLS ") + peer["fingerprint"].toString() : juce::String{});

    revokeSession_.setEnabled(hasSession);
    revokeClient_.setEnabled(hasSession && bool(session["verifiedIdentity"]["verified"]) && bool(session["saved"]));
    approve_.setEnabled(pending_.getSelectedId() > 0);
    reject_.setEnabled(pending_.getSelectedId() > 0);
    savePeer_.setEnabled(peer.isObject());
    revokePeer_.setEnabled(savedPeer);
    bindings_.setEnabled(peer.isObject() && bridge_.clusterHostSettings().role == bridge::cluster::HostRole::worker);
    const auto http = bridge_.httpMcpContext();
    const auto state = selectedCredential_["credentialState"].toString();
    const auto id = selectedCredential_["id"].toString();
    const bool canIssue = http.running && http.reference.isNotEmpty();
    issueHttp_.setEnabled(canIssue);
    copyHttp_.setEnabled(http.port > 0 && http.reference.isNotEmpty());
    authorizeHttp_.setButtonText(l10n::tr(state == "active" ? "mcp.http.edit" : "mcp.http.authorize"));
    authorizeHttp_.setEnabled(id.isNotEmpty() && actionGroups() != 0
        && (state == "active" || (state == "pending" && hasSession && writableSession_ && (selectedStdio_ || canIssue)
            && bridge_.policy().enabled && bridge_.policy().sessionGate && bridge_.policy().writeMode == 2)));
    revokeHttp_.setButtonText(l10n::tr(selectedStdio_ ? "mcp.client.revoke" : "mcp.http.revoke"));
    revokeHttp_.setEnabled(id.isNotEmpty() && state != "revoked");
    httpExternal_.setEnabled(editingHttp_);
    httpDestructive_.setEnabled(editingHttp_);
    auto httpMessage = l10n::tr("mcp.client.use_controls").render();
    if (state.isNotEmpty())
    {
        httpMessage = l10n::tr(credentialStatusKey(state,selectedStdio_)).render();
        if (id.isNotEmpty()) httpMessage << " | " << id;
        if (state == "pending" && hasSession && bridge_.policy().writeMode != 2)
            httpMessage << " | " << l10n::tr("mcp.http.group_mode").render();
        if ((state == "pending" || state == "active") && editingHttp_ && actionGroups() == 0)
            httpMessage << " | " << l10n::tr("mcp.http.pick_groups").render();
    }
    httpStatus_.setText(httpMessage,juce::dontSendNotification);
}
void AiSettings::timerCallback()
{
    const auto saved=bridge_.savedMcpStatus();
    const auto permissions=bridge_.mcpPermissionStatus();
    const auto cluster = bridge_.clusterStatus();
    const auto hosts = cluster["nodes"];
    refreshPermissions(permissions, saved, hosts);
    int savedClients = saved["clients"].size();
    for (const auto& client : *saved["httpClients"].getArray())
        if (client["status"].toString() == "active" && client["credentialState"].toString() != "rotated")
            ++savedClients;
    for (const auto& client : *saved["stdioClients"].getArray())
        if (client["credentialState"].toString() == "active") ++savedClients;
    savedStatus_.setText(l10n::tr("h2.mcp.summary",{{"clients",juce::String(savedClients)},{"peers",juce::String(saved["peers"].size())}}).render()+"\n"+savedMessage_,juce::dontSendNotification);
    savedStatus_.setTooltip(savedMessage_);
    cluster_.setText("Cluster: "+cluster["hostRole"].toString()+" | "+cluster["state"].toString()+" | Optionen > Cluster | Offline-Analyse / Rendering",juce::dontSendNotification);
    folder_.setText(juce::String(int(roots_.size()))+" freigegebene Ordner | "+(external_.getToggleState()?"Dateizugriff erlaubt":"Dateizugriff gesperrt")+folderMessage_,juce::dontSendNotification);
    const auto state=bridge_.diagnostics();
   #if JUCE_LINUX || JUCE_MAC
    juce::String value=bool(state["ipc_listening"])?l10n::tr("mcp.unix_listening").render():"AI Bridge inaktiv / kein lokaler Unix-Socket.\n";
   #else
    juce::String value=bool(state["ipc_listening"])?l10n::tr("mcp.windows_listening").render():"AI Bridge inaktiv / keine lokale Pipe.\n";
   #endif
    const int pendingAt=pending_.getSelectedId()-1;
    const auto selectedSession=sessions_.getSelectedId()-1;
    if (selectedSession >= 0 && selectedSession < sessionIds_.size())
        for (const auto& client : *permissions["sessions"].getArray())
            if (client["id"].toString() == sessionIds_[selectedSession])
            {
                const auto groupNames = [this](const bridge::Json& groups)
                {
                    juce::StringArray names;
                    for (unsigned i = 0; i < groups_.size(); ++i)
                        if (unsigned(int(groups)) & groupBit(i)) names.add(groups_[i].getButtonText());
                    return names.isEmpty() ? juce::String("-") : names.joinIntoString(", ");
                };
                const auto transport = client["httpTransport"].toString();
                const auto credential = client[transport.isEmpty() ? "stdioIdentity" : "httpIdentity"];
                const auto state = credential["credentialState"].toString();
                const auto time = juce::int64(credential["lastUsedAt"]);
                value << "\n" << client["reportedName"].toString() << " | " << (transport.isEmpty() ? "STDIO" : transport)
                    << " | PID " << client["pid"].toString() << "\n";
                if (state.isNotEmpty())
                    value << l10n::tr(credentialStatusKey(state,transport.isEmpty())).render() << "\n";
                else
                    value << l10n::tr(bool(client["verifiedIdentity"]["verified"]) ? "h2.mcp.verified" : "h2.mcp.unverified").render() << "\n";
                value << l10n::tr("mcp.client.details",{{"session",client["id"].toString()},
                    {"id",client["persistentClientId"].toString().isEmpty() ? juce::String("-") : client["persistentClientId"].toString()},
                    {"current",groupNames(client["groups"])},{"saved",groupNames(client["savedGroups"])},
                    {"used",time > 0 ? juce::Time(time).toString(true,true) : juce::String("-")}}).render() << "\n\n";
                break;
            }
    if (selectedCredential_.isObject()) value += juce::JSON::toString(selectedCredential_) + "\n\n";
    if(pendingAt>=0 && pendingAt<pendingIds_.size())for(const auto& action:*permissions["pending"].getArray())if(action["id"].toString()==pendingIds_[pendingAt])value+=juce::JSON::toString(action)+"\n\n";
    value+=savedMessage_+"\n\n"+l10n::tr("mcp.lifecycle_hint").render();
    value+="\n"+l10n::tr("h2.mcp.identity_hint").render()+"\n";
    const auto sync=bridge_.clusterMasterSyncStatus();const auto remote=sync["remoteContext"];
    if(hosts.isArray())for(const auto& host:*hosts.getArray())
    {
        const auto peer=host["nodeId"].toString();bool active{},coupled{},synchronized{};
        for(const auto& grant:*saved["peers"].getArray())if(grant["peer"].toString()==peer)active=bool(grant["active"]);
        if(sync["channels"].isArray())for(const auto& channel:*sync["channels"].getArray())if(channel["peer"].toString()==peer){coupled=true;synchronized=channel["state"].toString()=="synchronized";}
        value+=host["name"].toString()+" | "+peer+" | "+l10n::tr(bool(host["online"])?"h2.mcp.connected":"h2.mcp.offline").render()+" | "+l10n::tr(bool(host["online"]) && bool(host["trusted"])?"h2.mcp.authenticated":"h2.mcp.not_authenticated").render()+" | "+l10n::tr(active?"hotfix.mcp.session_authorized":"hotfix.mcp.session_denied").render()+" | "+host["masterSyncState"].toString()+" | "+l10n::tr(synchronized?"h2.mcp.synchronized":coupled?"h2.mcp.coupled":"h2.mcp.not_coupled").render()+"\n";
        if(remote["peer"].toString()==peer && bool(remote["ready"]))value+="  "+l10n::tr("h2.mcp.owner_status",{{"version",remote["ownerContext"]["gateway_version"].toString()},{"groups",remote["ownerContext"]["worker_groups"].toString()}}).render()+"\n";
    }
    value+=sync["projectLifecycle"]["state"].toString()+" | "+sync["projectLifecycle"]["error"].toString()+"\n";
    value+="\nAPI "+juce::String(bridge::apiVersion)+" | "+juce::String(int(state["tool_count"]))+" Tools | Queue "+juce::String(int(state["queue_size"]))+"/64\n";
    value+=l10n::tr("hotfix.mcp.mode_label").render()+mode_.getText();if(destructive_.getToggleState())value+=" / Destructive";if(external_.getToggleState())value+=" / External";
    value+="\n\nZuletzt aktive Clients:\n"+juce::JSON::toString(state["clients"])+"\n\nLetzte Kommandos / Fehler:\n";
    for(const auto& line:*state["audit"].getArray())value+=line.toString()+"\n";
    if(status_.getText()!=value)status_.setText(value,false);
}
int AiSettings::ToolListModel::getNumRows()
{
    return static_cast<int>(bridge::tools().size());
}

juce::String AiSettings::ToolListModel::getNameForRow(int row)
{
    if (!juce::isPositiveAndBelow(row, getNumRows())) return {};
    const auto& tool = bridge::tools()[static_cast<std::size_t>(row)];
    const auto access = tool.access
        ? juce::String("Edit") + (tool.access & bridge::destructive ? "+Destructive" : "")
                               + (tool.access & bridge::external ? "+External" : "")
        : l10n::tr("automation.read").render();
    return tool.name + " [" + access + "]";
}

void AiSettings::ToolListModel::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (selected) g.fillAll(juce::Colour(0xff375269));
    g.setColour(juce::Colours::white);
    g.setFont(14.0f);
    g.drawText(getNameForRow(row), 8, 0, width - 16, height, juce::Justification::centredLeft);
}

juce::String AiSettings::getTooltipForRow(int row)
{
    if(row<0 || row>=int(roots_.size()))return {};
    const auto path=roots_[row].u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(path.c_str()));
}
void AiSettings::paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected)
{
    if(selected)g.fillAll(juce::Colour(0xff375269));
    g.setColour(juce::Colours::white);g.setFont(14.0f);g.drawText((external_.getToggleState()?"[freigegeben] ":"[gesperrt] ")+getTooltipForRow(row),8,0,width-16,height,juce::Justification::centredLeft,false);
}
void AiSettings::resized()
{
    auto r=getLocalBounds().reduced(12);heading_.setBounds(r.removeFromTop(26));
    generalHeading_.setBounds(r.removeFromTop(24));
    auto general = r.removeFromTop(28);
    enabled_.setBounds(general.removeFromLeft(general.getWidth()/2));
    automatic_.setBounds(general);
    auto recoveryAndTimeout = r.removeFromTop(28);
    recoverProject_.setBounds(recoveryAndTimeout.removeFromLeft(recoveryAndTimeout.getWidth()/2));
    sessionTimeout_.setBounds(recoveryAndTimeout.removeFromRight(92).reduced(2, 0));
    sessionTimeoutLabel_.setBounds(recoveryAndTimeout.reduced(4, 0));
    auto modes = r.removeFromTop(30);
    full_.setBounds(modes.removeFromLeft(modes.getWidth()/2));
    mode_.setBounds(modes);
    auto fileOptions = r.removeFromTop(28);
    external_.setBounds(fileOptions.removeFromLeft(fileOptions.getWidth()/2));
    destructive_.setBounds(fileOptions);
    auto row=r.removeFromTop(30);directory_.setBounds(row.removeFromLeft(230));remove_.setBounds(row.removeFromLeft(200).reduced(4,0));clear_.setBounds(row.removeFromLeft(230).reduced(4,0));
    folder_.setBounds(r.removeFromTop(24));directories_.setBounds(r.removeFromTop(60));

    sessionHeading_.setBounds(r.removeFromTop(24));
    auto targets = r.removeFromTop(30);
    sessions_.setBounds(targets.removeFromLeft(targets.getWidth()/2).reduced(2, 0));
    peers_.setBounds(targets.reduced(2, 0));
    activeStatus_.setBounds(r.removeFromTop(26));
    profile_.setBounds(r.removeFromTop(30));
    auto features=r.removeFromTop(28);for(auto* b:{&effects_,&render_,&saveProject_})b->setBounds(features.removeFromLeft(features.getWidth()/int(b==&effects_?3:b==&render_?2:1)));
    createFiles_.setBounds(r.removeFromTop(28));overwriteFiles_.setBounds(r.removeFromTop(28));
    auto permissionsRow=r.removeFromTop(30);for(unsigned i=0;i<6;++i)groups_[i].setBounds(permissionsRow.removeFromLeft(permissionsRow.getWidth()/int(6-i)));
    groups_[6].setBounds(r.removeFromTop(30));
    auto sessionActions = r.removeFromTop(30);
    grant_.setBounds(sessionActions.removeFromLeft(sessionActions.getWidth()/2).reduced(2,0));
    revokeSession_.setBounds(sessionActions.reduced(2,0));
    pending_.setBounds(r.removeFromTop(30));auto approvalRow=r.removeFromTop(30);approve_.setBounds(approvalRow.removeFromLeft(approvalRow.getWidth()/2));reject_.setBounds(approvalRow);

    savedHeading_.setBounds(r.removeFromTop(24));
    auto httpTargets = r.removeFromTop(28);
    httpClients_.setBounds(httpTargets.removeFromLeft(httpTargets.getWidth()/2).reduced(2,0));
    httpStatus_.setBounds(httpTargets.reduced(2,0));
    auto httpScope = r.removeFromTop(26);
    httpExternal_.setBounds(httpScope.removeFromLeft(httpScope.getWidth()/2));
    httpDestructive_.setBounds(httpScope);
    auto httpActions = r.removeFromTop(30);
    const int httpWidth = httpActions.getWidth()/5;
    for (auto* button : {&issueStdio_,&issueHttp_,&copyHttp_,&authorizeHttp_,&revokeHttp_})
        button->setBounds(httpActions.removeFromLeft(httpWidth).reduced(2,0));
    bindings_.setBounds(r.removeFromTop(26));
    auto savedActions = r.removeFromTop(30);
    for (auto* button : {&save_, &savePeer_, &revokeClient_})
        button->setBounds(savedActions.removeFromLeft(savedActions.getWidth() / (button == &save_ ? 4 : button == &savePeer_ ? 3 : 2)).reduced(2,0));
    revokePeer_.setBounds(savedActions.reduced(2,0));
    savedStatus_.setBounds(r.removeFromTop(60));
    auto statusActions = r.removeFromTop(30);
    revoke_.setBounds(statusActions.removeFromLeft(300));
    showTools_.setBounds(statusActions.removeFromRight(190));
    cluster_.setBounds(r.removeFromTop(30));r.removeFromTop(8);status_.setBounds(r);
    toolList_.setBounds(r);
}
}
