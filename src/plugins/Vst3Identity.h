#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <opendaw/model/ProjectState.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace opendaw::plugins
{
struct NativeInstrumentIdentity {std::string classId,version;};
// The documented Steinberg preset container records the full component FUID.
// Read only its standard header, never interpret proprietary NI state payloads.
// This calls native getState: message thread, under the node's state lock.
inline NativeInstrumentIdentity nativeInstrumentIdentity(juce::AudioPluginInstance& plugin)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    const auto* client=plugin.getVST3Client();if(!client)throw std::runtime_error("Keine VST3-Identität verfügbar");
    const auto preset=client->getPreset();
    if(preset.getSize()<48 || preset.getSize()>model::maxPluginStateBytes+16384 || std::memcmp(preset.getData(),"VST3",4))
        throw std::runtime_error("VST3-Identität nicht sicher lesbar oder State-Budget überschritten");
    const auto* bytes=static_cast<const char*>(preset.getData());std::string id(bytes+8,32);
    if(!std::all_of(id.begin(),id.end(),[](char c){return (c>='0' && c<='9') || (c>='A' && c<='F');}) || std::all_of(id.begin(),id.end(),[](char c){return c=='0';}))
        throw std::runtime_error("Ungültige VST3-Klassen-ID");
    return {std::move(id),plugin.getPluginDescription().version.toStdString()};
}
}
