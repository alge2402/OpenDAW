#pragma once
#include <juce_core/juce_core.h>

namespace opendaw::ui::manual
{
enum class Status { opened, englishFallback, missing, launchFailed };

struct Result
{
    Status status;
    juce::File requested;
    juce::File attempted;
};

using Launcher = bool (*)(const juce::File&);
Result open(const juce::File& executable, const juce::String& locale, Launcher);
bool launch(const juce::File&);
void show();
}
