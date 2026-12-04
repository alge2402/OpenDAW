#pragma once
#include <juce_core/juce_core.h>
#include <opendaw/bridge/Bridge.h>
bool runHotfix1UiTests(const juce::File&);
bool runMcpPermissionsGuiTests(const juce::File&);
opendaw::bridge::Json performHotfix1GuiAction(opendaw::bridge::Bridge&,const opendaw::bridge::Json&,const juce::File& directory);
