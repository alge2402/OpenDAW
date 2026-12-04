#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
class ArrangerAudioTest {public:virtual ~ArrangerAudioTest()=default;};
std::unique_ptr<ArrangerAudioTest> startArrangerAudioTest(const juce::StringArray&,std::function<void(bool)>);

#if defined(_WIN32) || defined(__linux__)
std::unique_ptr<ArrangerAudioTest> startStyleEditorTest(const juce::StringArray&,std::function<void(bool)>);
#endif
