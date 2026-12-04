#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
namespace opendaw::ui
{
juce::Component* createDjLibraryPanel(control::CommandService&);
juce::Component* createDjAutomixPanel(control::CommandService&);
juce::Component* createDjEffectsPanel(control::CommandService&,unsigned deck);
juce::Component* createDjRoutingPanel(control::CommandService&);
}
