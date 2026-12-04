#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/ManagedMcp.h>

namespace opendaw::ui
{
juce::String mcpPhaseText(ManagedMcp::Phase);
juce::String mcpErrorText(const juce::String&);
juce::String mcpDetails(const ManagedMcp::Status&);

class McpServerSettings final : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    using Run = std::function<void(ManagedMcp::Action, ManagedMcp::Settings, juce::String)>;
    McpServerSettings(ManagedMcp&, Run);
    ~McpServerSettings() override;
    void resized() override;
private:
    void timerCallback() override;
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void fill(const ManagedMcp::Settings&);
    void updateControls(const ManagedMcp::Status&);
    ManagedMcp::Settings edited() const;
    void choosePem(juce::TextEditor&, bool certificate);
    void submit(ManagedMcp::Action);

    ManagedMcp& service_;
    Run run_;
    bool loaded_{}, revealed_{}, filling_{};
    juce::String notice_;
    l10n::Label heading_, status_, warning_, expiry_, feedback_;
    std::array<l10n::Label, 8> labels_;
    juce::ComboBox mode_, protocol_, clientVersion_;
    juce::TextEditor address_, host_, port_, token_, certificate_, key_;
    l10n::ToggleButton auth_{l10n::tr("managed.auth")}, autoStart_{l10n::tr("managed.auto_start")},
        writable_{l10n::tr("managed.writable")};
    l10n::TextButton power_, apply_{l10n::tr("common.apply")}, generate_{l10n::tr("managed.generate")},
        reveal_, copyToken_{l10n::tr("managed.copy_token")},
        chooseCert_{l10n::tr("managed.browse")}, chooseKey_{l10n::tr("managed.browse")},
        check_{l10n::tr("managed.check")}, copy_{l10n::tr("managed.copy")},
        copyStdio_{l10n::tr("managed.copy_stdio")};
    std::unique_ptr<juce::FileChooser> chooser_;
};
}
