#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
class SamplerWindowTest
{
public:
    virtual ~SamplerWindowTest() = default;
};
std::unique_ptr<SamplerWindowTest> startSamplerWindowTest(const juce::StringArray&, std::function<void(bool)>);
