#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/PluginUtilityWindow.h>
#include "McpServerSettings.h"

namespace opendaw::ui
{
using McpAction = ManagedMcp::Action;
using McpPhase = ManagedMcp::Phase;

void MainComponent::configureManagedMcp()
{
#if JUCE_WINDOWS || JUCE_LINUX
    const auto proof = aiBridge_.configureHttpMcp([this]
    {
        if (!managedMcp_) return bridge::Bridge::HttpMcpContext{};
        const auto status = managedMcp_->status();
        if (status.settings.mode != bridge::managedMcp::local || status.settings.tls()
            || !status.settings.authentication || !status.settings.writable)
            return bridge::Bridge::HttpMcpContext{};
        return bridge::Bridge::HttpMcpContext{status.tokenReference,status.settings.port,
            status.settings.enabled && (status.phase == McpPhase::active || status.phase == McpPhase::starting)};
    });
    managedMcp_ = std::make_unique<ManagedMcp>(workspacePreference_,proof);
    addAndMakeVisible(mcpStatus_);
    mcpStatus_.setComponentID("managed-mcp-indicator");
    mcpStatus_.setButtonText(juce::String(u8"● MCP"));
    mcpStatus_.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff242c36));
    mcpStatus_.onClick = [this] { showManagedMcpMenu(); };
    refreshManagedMcp();
#endif
}

void MainComponent::refreshManagedMcp()
{
    if (!managedMcp_) return;
    const auto status = managedMcp_->status();
    if (!managedMcpRestored_ && status.loaded)
    {
        managedMcpRestored_ = true;
        if (!workspacePreference_.empty() && status.settings.autoStart && status.settings.enabled &&
            status.phase != McpPhase::error)
            managedMcpPower(true);
    }
    const auto state = mcpPhaseText(status.phase);
    const auto label = l10n::tr("managed.title").render() + juce::String(u8" · ") + state;
    if (mcpStatus_.getTooltip() == label) return;
    mcpStatus_.setTooltip(label);
    mcpStatus_.setTitle(label);
    const auto colour = [&]
    {
        switch (status.phase)
        {
            case McpPhase::active: return 0xff70de95u;
            case McpPhase::starting: case McpPhase::stopping: return 0xffffbb73u;
            case McpPhase::error: return 0xffff828fu;
            case McpPhase::disabled: return 0xffa5adb9u;
        }
        return 0xffa5adb9u;
    }();
    mcpStatus_.setColour(juce::TextButton::textColourOffId, juce::Colour(colour));
}

void MainComponent::showManagedMcpSettings()
{
    if (!managedMcp_) return;
    if (mcpServerWindow_) { mcpServerWindow_->toFront(true); return; }
    juce::Component::SafePointer<MainComponent> safe(this);
    auto panel = std::make_unique<McpServerSettings>(*managedMcp_,
        [safe](McpAction action, ManagedMcp::Settings settings, juce::String token)
        {
            if (!safe) return;
            safe->applyManagedMcp(action, std::move(settings), std::move(token));
        });
    mcpServerWindow_ = new PluginUtilityWindow(l10n::tr("managed.title"), std::move(panel), *this, false);
}

void MainComponent::applyManagedMcp(McpAction action, ManagedMcp::Settings settings, juce::String token)
{
    if (!managedMcp_) return;
    if (action == McpAction::start && !settings.validate() &&
        (!settings.authentication || (token.isEmpty() ? managedMcp_->status().hasToken
                                                      : bridge::managedMcp::validToken(token))) &&
        !aiBridge_.policy().enabled)
    {
        // Enable the existing local IPC on explicit use (or a saved autostart).
        // It is independent of the listener and stays available for stdio.
        auto policy = aiBridge_.policy();
        policy.enabled = true;
        policy.sessionGate = true;
        aiBridge_.setPolicy(std::move(policy));
    }
    managedMcp_->request(action, settings, std::move(token),
                         aiBridge_.policy().enabled ? aiBridge_.epoch() : juce::String{});
}

void MainComponent::managedMcpPower(bool enable)
{
    if (!managedMcp_) return;
    const auto status = managedMcp_->status();
    if (!status.loaded || status.phase == McpPhase::stopping ||
        (enable && (status.phase == McpPhase::active || status.phase == McpPhase::starting))) return;
    applyManagedMcp(enable ? McpAction::start : McpAction::stop, status.settings, {});
}

void MainComponent::showManagedMcpMenu()
{
    if (!managedMcp_) return;
    const auto status = managedMcp_->status();
    const bool running = status.phase == McpPhase::active || status.phase == McpPhase::starting;
    const bool active = status.phase == McpPhase::active;
    juce::Component::SafePointer<MainComponent> safe(this);
    juce::PopupMenu menu;
    menu.addSectionHeader(l10n::tr("managed.title").render() + juce::String(u8" · ") + mcpPhaseText(status.phase));
    menu.addItem(running ? l10n::tr("managed.stop") : l10n::tr("managed.start"),
                 status.loaded && status.phase != McpPhase::stopping && !status.certificateCheck, false,
                 [safe, running] { if (safe) safe->managedMcpPower(!running); });
    menu.addItem(l10n::tr("managed.settings"), [safe] { if (safe) safe->showManagedMcpSettings(); });
    juce::PopupMenu formats;
    for (const bool version1 : {false,true})
        formats.addItem(version1 ? "OpenCode 1.x" : "OpenCode 2.x", [safe,version1]
        {
            if (!safe || !safe->managedMcp_) return;
            const auto current = safe->managedMcp_->status();
            if (current.phase == McpPhase::active)
                juce::SystemClipboard::copyTextToClipboard(ManagedMcp::openCode(current.settings, false, version1));
        });
    menu.addSubMenu(l10n::tr("managed.copy"), formats, active);
    menu.addItem(l10n::tr("managed.details"), [safe]
    {
        if (!safe || !safe->managedMcp_) return;
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
            l10n::tr("managed.title"), mcpDetails(safe->managedMcp_->status()));
    });
    menu.addItem(l10n::tr("managed.diagnostics"), [safe]
    {
        if (!safe || !safe->managedMcp_) return;
        const auto state = safe->managedMcp_->status();
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
            l10n::tr("managed.diagnostics"), mcpErrorText(state.error));
    });
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&mcpStatus_));
}
void MainComponent::layoutManagedMcp(juce::Rectangle<int> area, bool showFooter)
{
    area.reduce(10,0);
    if (managedMcp_) mcpStatus_.setBounds(area.removeFromRight(88).reduced(0,3));
    if (showFooter)
    {
        dspIndicator_.setBounds(area.removeFromRight(std::min(345,area.getWidth()/2)).reduced(4,3));
        footer_.setBounds(area);
    }
}

}
