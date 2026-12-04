#pragma once
#include <opendaw/bridge/Protocol.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui {class MainComponent;}
bool runAutomationLayoutTests(const juce::File&);
opendaw::bridge::Json performAutomationLayoutGuiAction(opendaw::ui::MainComponent&,const opendaw::bridge::Json&,const juce::File&);
