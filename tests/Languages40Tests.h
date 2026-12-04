#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class MainComponent;
bool runLanguages40Tests(const juce::String& mode,const juce::File& directory);
juce::var language40GuiAction(MainComponent&,const juce::var&,const juce::File&);
}
