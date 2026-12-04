#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace opendaw::ui::theme
{
inline const juce::Colour background { 0xff171a20 };
inline const juce::Colour panel { 0xff20242c };
inline const juce::Colour header { 0xff292e38 };
inline const juce::Colour line { 0xff363d49 };
inline const juce::Colour text { 0xffe3e7ee };
inline const juce::Colour muted { 0xffa4aebd };
inline const juce::Colour accent { 0xff60cfaf };

inline void drawPanelHeader(juce::Graphics& g, juce::Rectangle<int> bounds,
                            const juce::String& title)
{
    g.setColour(header);
    g.fillRect(bounds.removeFromTop(32));
    g.setColour(text);
    g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    g.drawText(title, bounds.getX() + 12, bounds.getY() - 32, bounds.getWidth() - 24,
               32, juce::Justification::centredLeft);
}
}
