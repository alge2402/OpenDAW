#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
class CursorInputTest
{
public:virtual ~CursorInputTest()=default;
};
std::unique_ptr<CursorInputTest> startCursorInputTest(const juce::StringArray&,std::function<void(bool)>);
