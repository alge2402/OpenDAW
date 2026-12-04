#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace opendaw::ui
{
class PlaceholderPanel final : public juce::Component
{
public:
    PlaceholderPanel(juce::String title, juce::String description);
    void paint(juce::Graphics& g) override;

private:
    juce::String title_;
    juce::String description_;
};
}
