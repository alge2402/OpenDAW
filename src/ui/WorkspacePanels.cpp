#include <opendaw/ui/WorkspacePanels.h>
#include <opendaw/ui/Theme.h>

#include <utility>

namespace opendaw::ui
{
PlaceholderPanel::PlaceholderPanel(juce::String title, juce::String description)
    : title_(std::move(title)), description_(std::move(description)) {}

void PlaceholderPanel::paint(juce::Graphics& g)
{
    g.fillAll(theme::panel);
    theme::drawPanelHeader(g, getLocalBounds(), title_ + " / PLACEHOLDER");
    auto body = getLocalBounds().withTrimmedTop(32).reduced(16);
    g.setColour(theme::muted);
    g.setFont(juce::FontOptions(14.0f));
    g.drawFittedText(description_, body, juce::Justification::centred, 3);
    g.setColour(theme::line);
    g.drawRect(getLocalBounds());
}
}
