#include "McpServerSettings.h"

namespace opendaw::ui
{
using Phase = ManagedMcp::Phase;
using Action = ManagedMcp::Action;
using bridge::managedMcp::local;
using bridge::managedMcp::remote;

juce::String mcpPhaseText(Phase phase)
{
    switch (phase)
    {
        case Phase::starting: return l10n::tr("managed.starting");
        case Phase::active: return l10n::tr("managed.active");
        case Phase::stopping: return l10n::tr("managed.stopping");
        case Phase::error: return l10n::tr("managed.error");
        case Phase::disabled: return l10n::tr("managed.disabled");
    }
    return {};
}

juce::String mcpErrorText(const juce::String& code)
{
    return code.isEmpty() ? l10n::tr("managed.no_error").render()
                          : l10n::Localization::instance().translate(juce::String("managed.problem.") + code);
}

juce::String mcpDetails(const ManagedMcp::Status& state)
{
    auto text = mcpPhaseText(state.phase);
    if (state.phase == Phase::active)
    {
        text << "\n" << state.settings.url() << "\n";
        text << (state.settings.authentication ? l10n::tr("managed.auth").render()
                                               : l10n::tr("managed.no_token").render());
        text << "\n" << (state.settings.writable ? l10n::tr("managed.writable").render()
                                                 : l10n::tr("hotfix.mcp.read").render());
    }
    if (state.expiry.isNotEmpty())
        text << "\n" << l10n::tr("managed.expiry", {{"date", state.expiry}}).render();
    if (state.error.isNotEmpty()) text << "\n" << mcpErrorText(state.error);
    return text;
}

McpServerSettings::McpServerSettings(ManagedMcp& service, Run run)
    : service_(service), run_(std::move(run))
{
    for (auto* component : std::initializer_list<juce::Component*>{&heading_, &status_, &warning_, &expiry_,
        &feedback_, &mode_, &protocol_, &clientVersion_, &address_, &host_, &port_, &token_, &certificate_, &key_, &auth_,
        &autoStart_, &writable_, &power_, &apply_, &generate_, &reveal_, &copyToken_, &chooseCert_, &chooseKey_,
        &check_, &copy_, &copyStdio_})
        addAndMakeVisible(component);
    const std::array<l10n::Text, 8> names{l10n::tr("managed.mode"), l10n::tr("managed.transport"),
        l10n::tr("managed.bind"), l10n::tr("managed.host"), l10n::tr("managed.port"),
        l10n::tr("managed.token"), l10n::tr("managed.cert"), l10n::tr("managed.key")};
    for (std::size_t i = 0; i < labels_.size(); ++i)
    {
        addAndMakeVisible(labels_[i]);
        labels_[i].setText(names[i], juce::dontSendNotification);
    }
    for (auto [component, id] : std::initializer_list<std::pair<juce::Component*, const char*>>{
        {&power_, "managed-mcp-power"}, {&port_, "managed-mcp-port"}, {&auth_, "managed-mcp-auth"}, {&writable_, "managed-mcp-writable"},
        {&autoStart_, "managed-mcp-autostart"}, {&generate_, "managed-mcp-generate"}, {&token_, "managed-mcp-token"},
        {&copy_, "managed-mcp-copy"}, {&apply_, "managed-mcp-apply"}, {&feedback_, "managed-mcp-feedback"}})
        component->setComponentID(id);
    clientVersion_.addItem("OpenCode 2.x", 1);
    clientVersion_.addItem("OpenCode 1.x", 2);
    clientVersion_.setSelectedId(1, juce::dontSendNotification);
    heading_.setFont(juce::FontOptions(20.0f));
    heading_.setText(l10n::tr("managed.title"), juce::dontSendNotification);
    warning_.setColour(juce::Label::textColourId, juce::Colour(0xffffb86b));
    auto editing = [this] { if (!filling_) updateControls(service_.status()); };
    for (auto* editor : {&address_, &host_, &port_, &token_, &certificate_, &key_})
        editor->onTextChange = editing;
    address_.setInputRestrictions(15, "0123456789.");
    host_.setInputRestrictions(253, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.");
    port_.setInputRestrictions(5, "0123456789");
    token_.setInputRestrictions(64);
    token_.setPasswordCharacter(0x2022);
    mode_.onChange = [this]
    {
        if (filling_) return;
        if (mode_.getSelectedId() == local) address_.setText("127.0.0.1", false);
        else if (address_.getText().startsWith("127.")) address_.clear();
        if (mode_.getSelectedId() == remote) protocol_.setSelectedId(bridge::managedMcp::automatic, juce::dontSendNotification);
        updateControls(service_.status());
    };
    protocol_.onChange = editing;
    auth_.onClick = editing;
    power_.onClick = [this]
    {
        const auto phase = service_.status().phase;
        submit(phase == Phase::active || phase == Phase::starting ? Action::stop : Action::start);
    };
    apply_.onClick = [this] { submit(Action::apply); };
    check_.onClick = [this] { submit(Action::validateCertificate); };
    generate_.onClick = [this]
    {
        const auto value = ManagedMcp::generateToken();
        notice_ = value.isEmpty() ? l10n::tr("managed.problem.ENTROPY").render() : l10n::tr("managed.rotation").render();
        if (value.isNotEmpty()) token_.setText(value, false);
        updateControls(service_.status());
    };
    reveal_.onClick = [this]
    {
        revealed_ = !revealed_;
        if (revealed_ && token_.getText().isEmpty()) token_.setText(service_.token(), false);
        token_.setPasswordCharacter(revealed_ ? 0 : 0x2022);
        updateControls(service_.status());
    };
    copyToken_.onClick = [this]
    {
        const auto value = token_.getText().isEmpty() ? service_.token() : token_.getText();
        if (bridge::managedMcp::validToken(value))
        {
            juce::SystemClipboard::copyTextToClipboard(value);
            notice_ = l10n::tr("managed.token_copied");
            updateControls(service_.status());
        }
    };
    copy_.onClick = [this]
    {
        const auto current = service_.status();
        if (current.phase == Phase::active)
        {
            juce::SystemClipboard::copyTextToClipboard(ManagedMcp::openCode(current.settings, false, clientVersion_.getSelectedId() == 2));
            notice_ = l10n::tr("managed.copied");
            updateControls(current);
        }
    };
    copyStdio_.onClick = [this]
    {
        juce::SystemClipboard::copyTextToClipboard(ManagedMcp::openCode({}, true, clientVersion_.getSelectedId() == 2));
        notice_ = l10n::tr("managed.copied");
        updateControls(service_.status());
    };
    chooseCert_.onClick = [this] { choosePem(certificate_, true); };
    chooseKey_.onClick = [this] { choosePem(key_, false); };
    l10n::Localization::instance().addChangeListener(this);
    changeListenerCallback(nullptr);
    timerCallback();
    setSize(780, 610);
    startTimer(125);
}

McpServerSettings::~McpServerSettings() { l10n::Localization::instance().removeChangeListener(this); }

void McpServerSettings::changeListenerCallback(juce::ChangeBroadcaster*)
{
    const auto selectedMode = mode_.getSelectedId(), selectedProtocol = protocol_.getSelectedId();
    mode_.clear(juce::dontSendNotification);
    mode_.addItem(l10n::tr("managed.local"), 1);
    mode_.addItem(l10n::tr("managed.lan"), 2);
    mode_.addItem(l10n::tr("managed.remote"), 3);
    mode_.setSelectedId(selectedMode ? selectedMode : 1, juce::dontSendNotification);
    protocol_.clear(juce::dontSendNotification);
    protocol_.addItem(l10n::tr("managed.automatic"), 1);
    protocol_.addItem("HTTP", 2);
    protocol_.addItem(l10n::tr("managed.https"), 3);
    protocol_.setSelectedId(selectedProtocol ? selectedProtocol : 1, juce::dontSendNotification);
    updateControls(service_.status());
}

void McpServerSettings::timerCallback()
{
    const auto state = service_.status();
    if (!loaded_ && state.loaded)
    {
        loaded_ = true;
        fill(state.settings);
    }
    updateControls(state);
}

void McpServerSettings::fill(const ManagedMcp::Settings& value)
{
    juce::ScopedValueSetter<bool> guard(filling_, true);
    mode_.setSelectedId(value.mode, juce::dontSendNotification);
    protocol_.setSelectedId(value.transport, juce::dontSendNotification);
    address_.setText(value.bind(), false);
    host_.setText(value.serverName, false);
    port_.setText(juce::String(value.port), false);
    certificate_.setText(value.certificate, false);
    key_.setText(value.key, false);
    autoStart_.setToggleState(value.autoStart, juce::dontSendNotification);
    auth_.setToggleState(value.authentication, juce::dontSendNotification);
    writable_.setToggleState(value.writable, juce::dontSendNotification);
}

ManagedMcp::Settings McpServerSettings::edited() const
{
    ManagedMcp::Settings value;
    value.mode = mode_.getSelectedId(); value.transport = protocol_.getSelectedId();
    value.address = address_.getText().trim();
    value.serverName = host_.getText().trim(); value.port = port_.getText().getIntValue();
    value.certificate = certificate_.getText().trim(); value.key = key_.getText().trim();
    value.authentication = auth_.getToggleState();
    value.autoStart = autoStart_.getToggleState(); value.writable = writable_.getToggleState();
    return value;
}

void McpServerSettings::submit(Action action)
{
    notice_.clear();
    run_(action, edited(), token_.getText());
}

void McpServerSettings::updateControls(const ManagedMcp::Status& state)
{
    const auto value = edited();
    const bool tls = value.tls(), loopback = value.mode == local;
    const bool busy = !state.loaded || state.phase == Phase::starting || state.phase == Phase::stopping ||
        state.certificateCheck;
    const bool active = state.phase == Phase::active;
    if (!loopback || tls) auth_.setToggleState(true, juce::dontSendNotification);
    if (!tls && !loopback) writable_.setToggleState(false, juce::dontSendNotification);
    auth_.setEnabled(!busy && loopback && !tls);
    writable_.setEnabled(!busy && (tls || loopback));
    mode_.setEnabled(!busy);
    protocol_.setEnabled(!busy && value.mode != remote);
    address_.setEnabled(!busy && !loopback);
    host_.setEnabled(!busy && (!loopback || tls));
    if (loopback && !tls && host_.getText().isNotEmpty()) host_.setText({}, false);
    port_.setEnabled(!busy);
    autoStart_.setEnabled(!busy);
    token_.setEnabled(!busy && auth_.getToggleState());
    generate_.setEnabled(token_.isEnabled());
    reveal_.setEnabled(token_.isEnabled());
    auto stateText = mcpPhaseText(state.phase);
    if (state.certificateCheck) stateText = l10n::tr("managed.checking");
    if (active) stateText << "    " << state.settings.url();
    status_.setText(l10n::Text(stateText), juce::dontSendNotification);
    warning_.setText(value.mode != local && !tls ? l10n::tr("managed.plain_warning")
        : loopback && !tls && value.writable
            ? l10n::tr(auth_.getToggleState() ? "managed.loopback.groups" : "managed.loopback.confirm")
            : !auth_.getToggleState() ? l10n::tr("managed.no_token") : l10n::tr("managed.bridge_note"),
        juce::dontSendNotification);
    expiry_.setText(state.expiry.isNotEmpty() ? l10n::tr("managed.expiry", {{"date", state.expiry}}) : l10n::Text{},
                    juce::dontSendNotification);
    feedback_.setText(l10n::Text(state.error.isNotEmpty() ? mcpErrorText(state.error) : notice_),
                      juce::dontSendNotification);
    token_.setTextToShowWhenEmpty(state.hasToken ? l10n::tr("managed.token_saved").render() : juce::String{},
                                  juce::Colours::grey);
    reveal_.setButtonText(revealed_ ? l10n::tr("managed.hide") : l10n::tr("managed.show"));
    copyToken_.setEnabled(token_.isEnabled() && (state.hasToken || !token_.getText().isEmpty()));
    for (auto* component : std::initializer_list<juce::Component*>{&certificate_, &key_, &chooseCert_, &chooseKey_})
        component->setEnabled(!busy && tls);
    check_.setEnabled(!busy && tls && !active);
    power_.setEnabled(!busy || state.phase == Phase::starting);
    power_.setButtonText(active || state.phase == Phase::starting ? l10n::tr("managed.stop") : l10n::tr("managed.start"));
    apply_.setEnabled(!busy);
    copy_.setEnabled(active);
}

void McpServerSettings::choosePem(juce::TextEditor& editor, bool certificate)
{
    if (chooser_) return;
    chooser_ = std::make_unique<juce::FileChooser>(l10n::tr("managed.browse").render(), juce::File{},
        certificate ? "*.pem;*.crt;*.cer" : "*.pem;*.key");
    juce::Component::SafePointer<McpServerSettings> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe, target = &editor](const juce::FileChooser& result)
        {
            if (!safe) return;
            const auto file = result.getResult();
            if (file != juce::File{}) target->setText(file.getFullPathName());
            juce::MessageManager::callAsync([safe] { if (safe) safe->chooser_.reset(); });
        });
}

void McpServerSettings::resized()
{
    auto layout = getLocalBounds().reduced(18, 12);
    heading_.setBounds(layout.removeFromTop(34));
    status_.setBounds(layout.removeFromTop(32));
    auto switchRow = layout.removeFromTop(34);
    power_.setBounds(switchRow.removeFromLeft(245).reduced(2, 1));
    autoStart_.setBounds(switchRow.removeFromLeft(270).reduced(2, 1));
    layout.removeFromTop(6);
    auto row = [&](std::size_t i, juce::Component& field)
    {
        auto bounds = layout.removeFromTop(35).reduced(0, 3);
        labels_[i].setBounds(bounds.removeFromLeft(165));
        field.setBounds(bounds);
    };
    row(0, mode_); row(1, protocol_); row(2, address_); row(3, host_); row(4, port_);
    auto tick = layout.removeFromTop(33);
    auth_.setBounds(tick.removeFromLeft(345));
    writable_.setBounds(tick);
    row(5, token_);
    auto controls = token_.getBounds();
    copyToken_.setBounds(controls.removeFromRight(112).reduced(2, 0));
    reveal_.setBounds(controls.removeFromRight(94).reduced(2, 0));
    generate_.setBounds(controls.removeFromRight(157).reduced(2, 0));
    token_.setBounds(controls.reduced(2, 0));
    row(6, certificate_); row(7, key_);
    auto certificateRow = certificate_.getBounds(), keyRow = key_.getBounds();
    chooseCert_.setBounds(certificateRow.removeFromRight(120).reduced(2, 0));
    chooseKey_.setBounds(keyRow.removeFromRight(120).reduced(2, 0));
    certificate_.setBounds(certificateRow); key_.setBounds(keyRow);
    auto certStatus = layout.removeFromTop(34);
    check_.setBounds(certStatus.removeFromLeft(220).reduced(2, 1));
    expiry_.setBounds(certStatus);
    warning_.setBounds(layout.removeFromTop(33));
    feedback_.setBounds(layout.removeFromTop(30));
    auto actions = layout.removeFromTop(38);
    apply_.setBounds(actions.removeFromLeft(132).reduced(2, 1));
    clientVersion_.setBounds(actions.removeFromLeft(130).reduced(2, 1));
    copy_.setBounds(actions.removeFromLeft(240).reduced(2, 1));
    copyStdio_.setBounds(actions.removeFromLeft(240).reduced(2, 1));
}
}
