#pragma once
#include <opendaw/model/ProjectState.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
namespace opendaw::plugins
{
inline bool validClassId(const std::string& id)
{
    return id.size()==32 && std::all_of(id.begin(),id.end(),[](char c){return (c>='0' && c<='9') || (c>='A' && c<='F');})
        && std::any_of(id.begin(),id.end(),[](char c){return c!='0';});
}
inline model::PluginDescription description(const juce::PluginDescription& d)
{
    // JUCE's createIdentifierString includes a path hash: deliberately don't use it.
    const auto vendor=d.manufacturerName.isEmpty()?juce::String("Unknown"):d.manufacturerName;
    const auto key="vst3:"+juce::String::toHexString(d.uniqueId)+":"+juce::String::toHexString((vendor+"/"+d.name).hashCode64());
    return {key.toStdString(),d.name.substring(0,100).toStdString(),vendor.substring(0,100).toStdString(),d.fileOrIdentifier.toStdString(),d.category.isEmpty()?"VST3":d.category.substring(0,100).toStdString(),d.uniqueId,d.isInstrument,d.numInputChannels,d.numOutputChannels,d.version.substring(0,128).toStdString()};
}
inline juce::PluginDescription nativeDescription(const model::PluginDescription& d)
{
    juce::PluginDescription p;p.name=juce::String::fromUTF8(d.name.c_str());p.descriptiveName=p.name;p.manufacturerName=juce::String::fromUTF8(d.vendor.c_str());p.fileOrIdentifier=juce::String::fromUTF8(d.path.c_str());p.pluginFormatName="VST3";p.category=juce::String::fromUTF8(d.category.c_str());p.uniqueId=d.uid;p.deprecatedUid=d.uid;p.isInstrument=d.instrument;p.numInputChannels=d.inputs;p.numOutputChannels=d.outputs;p.version=juce::String::fromUTF8(d.version.c_str());return p;
}
}
