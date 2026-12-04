#pragma once
#include <opendaw/bridge/Protocol.h>
namespace opendaw::bridge::cluster::detail
{
// Byte-compatible single-line JUCE JSON. Copy safe ASCII strings in bulk;
// JUCE retains responsibility for Unicode, escaping and number formatting.
juce::String encodeJson(const Json&,int decimalPlaces=15);
// The existing bounded JSON transport, with bulk copying for ASCII PCM strings.
juce::String encodeTransport(const Json&);
bool decodeTransport(const char*,std::size_t,Json&);
}
