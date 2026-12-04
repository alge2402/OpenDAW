#pragma once
#include <cmath>

namespace opendaw::plugins
{
inline bool validNormalizedParameterValue(double value)
{
    return std::isfinite(value) && value>=0 && value<=1;
}
// JUCE has already translated VST3 stepCount == 0 to its continuous sentinel.
// A positive VST3 stepCount describes stepCount + 1 states, hence at least two.
// Do not infer a physical domain from text conversion or invent replacement bounds.
inline bool validHostedParameterDomain(int numSteps,double current,double defaultValue)
{
    return numSteps>=2 && validNormalizedParameterValue(current) && validNormalizedParameterValue(defaultValue);
}
}
