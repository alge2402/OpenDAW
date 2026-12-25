#pragma once

#include <juce_core/juce_core.h>

namespace opendaw::update
{
inline bool pending()
{
#if JUCE_WINDOWS || JUCE_LINUX
    // Resolve the executable rather than the profile or working directory.
    static const auto gate = juce::File::getSpecialLocation(juce::File::currentExecutableFile)
                                 .getSiblingFile(".opendaw-update");
    return gate.isDirectory();
#else
    return false;
#endif
}
}
