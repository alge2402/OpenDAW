#pragma once
#include <opendaw/bridge/Protocol.h>
namespace opendaw::bridge::cluster::audioKeys
{
// These fixed protocol names are interned once, off the audio thread. Repeated
// var lookups otherwise enter JUCE's process-wide StringPool on every packet
// and contend with all worker DSP sinks in the same process.
inline const juce::Identifier type{"type"};
inline const juce::Identifier body{"body"};
inline const juce::Identifier kind{"kind"};
inline const juce::Identifier pcm{"pcm"};
inline const juce::Identifier version{"version"};
inline const juce::Identifier origin{"origin"};
inline const juce::Identifier generation{"generation"};
inline const juce::Identifier request{"request"};
inline const juce::Identifier sequence{"sequence"};
inline const juce::Identifier epoch{"epoch"};
inline const juce::Identifier frame{"frame"};
inline const juce::Identifier link{"link"};
inline const juce::Identifier id{"id"};
inline const juce::Identifier master{"master"};
inline const juce::Identifier worker{"worker"};
inline const juce::Identifier track{"track"};
inline const juce::Identifier tick{"tick"};
inline const juce::Identifier rate{"rate"};
inline const juce::Identifier playing{"playing"};
inline const juce::Identifier loopFrame{"loopFrame"};
inline const juce::Identifier object{"object"};
inline const juce::Identifier status{"status"};
inline const juce::Identifier first{"first"};
inline const juce::Identifier second{"second"};
inline const juce::Identifier source{"source"};
inline const juce::Identifier c34MasterSync{"c34MasterSync"};
inline const juce::Identifier contents{"contents"};
inline const juce::Identifier performance{"performance"};
inline const juce::Identifier offline{"offline"};
inline const juce::Identifier transfer{"transfer"};
inline const juce::Identifier index{"index"};
inline const juce::Identifier count{"count"};
inline const juce::Identifier data{"data"};
inline const juce::Identifier tracks{"tracks"};
inline Json make(std::initializer_list<std::pair<juce::Identifier,Json>> values)
{
    auto* result=new juce::DynamicObject;
    for(const auto& [key,value]:values)result->setProperty(key,value);
    return Json(result);
}
}
