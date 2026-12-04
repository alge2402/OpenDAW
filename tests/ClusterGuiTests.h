#pragma once
#include <juce_core/juce_core.h>
#include <functional>
bool runClusterGuiTests(const juce::StringArray&);
bool runClusterC38Lan(const juce::StringArray&);
void startPairingSaveNativeTest(const juce::StringArray&,std::function<void(bool)>);
#if JUCE_MAC
bool cancelPairingSaveNativePanel();
#endif
