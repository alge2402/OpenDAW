#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/BuildInfo.h>

namespace opendaw::ui
{
// Native, nonmodal content. No bridge, project, certificate or device access.
class AboutDialog final : public juce::Component, private juce::ChangeListener, private juce::Timer
{
public:
    AboutDialog();
    ~AboutDialog() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    juce::String diagnosticText() const;
    juce::var testState() const;
    std::function<void()> onClose;
private:
    struct Body final : juce::Component
    {
        struct Row { juce::String text; float size; juce::Colour colour; };
        std::vector<Row> rows;
        void update();
        void paint(juce::Graphics&) override;
        int requiredHeight(int width) const;
    } body_;
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    juce::String pendingDiagnostics_;
    int copyAttempts_{};
    juce::Viewport viewport_;
    l10n::TextButton copy_{l10n::tr("about.copy")},close_{l10n::tr("common.close")};
    l10n::Label feedback_;
    juce::Image logo_;
};
}
