#pragma once
#include <opendaw/model/ProjectState.h>
#include <opendaw/plugins/ParameterDomain.h>
#include <opendaw/model/Diagnostics.h>
#include <opendaw/plugins/ParameterResources.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <stdexcept>
#include <set>

namespace opendaw::plugins
{
struct PreparedPlugin
{
    struct Parameter{std::string id,name;double value{};bool automatable{},discrete{};double defaultValue{};int steps{};};
    std::vector<Parameter> parameters;
    std::vector<float> desired;
    // Host indices are compact; native indices must survive quarantined parameters.
    std::vector<int> nativeIndices,hostIndices;
    int programs{},initialProgram{},latency{};
    bool pairProcessing{};
};
// Identical setup in the sacrificial helper and the real host. Never run this
// on the audio thread. The callback records the phase before entering plugin code.
template<class Phase>
PreparedPlugin preparePlugin(juce::AudioPluginInstance& plugin,const model::PluginSlot& slot,
                             double rate,juce::AudioPlayHead* playHead,Phase&& phase)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    PreparedPlugin result;
    // Measured with the independent JUCE probe: both classes lose processor
    // parameter changes for numSamples=1 (FX also returns silence). Two frames
    // preserve actual audio and parameter state, including a native roundtrip.
    const auto nativeDescription=plugin.getPluginDescription();
    result.pairProcessing=(slot.description.uid==static_cast<std::int32_t>(0x9dc54432u) || slot.description.uid==static_cast<std::int32_t>(0xada157d8u))
        && nativeDescription.manufacturerName=="Native Instruments" && nativeDescription.version=="1.4.6 (R3)";
    if(result.pairProcessing)diagnostics::record("plugin_load","FM8_PAIR_PROCESSING","version=1.4.6_R3 native_block=2 adapter_latency=2",slot.description.key);
    phase("bus_configuration");
    auto layout=plugin.getBusesLayout();
    for(auto& in:layout.inputBuses)in=juce::AudioChannelSet::disabled();
    for(auto& out:layout.outputBuses)out=juce::AudioChannelSet::disabled();
    if(slot.inputs && !layout.inputBuses.isEmpty())
        layout.inputBuses.getReference(0)=slot.inputs==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo();
    if(layout.outputBuses.isEmpty())throw std::runtime_error("Plugin besitzt keinen Audio-Hauptausgang");
    layout.outputBuses.getReference(0)=slot.outputs==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo();
    if((slot.inputs && layout.inputBuses.isEmpty()) || !plugin.setBusesLayout(layout))
        throw std::runtime_error("Plugin unterstützt den gewählten Mono-/Stereo-Hauptbus nicht");
    phase("state_restore");
    if(!slot.state.empty())plugin.setStateInformation(slot.state.data(),static_cast<int>(slot.state.size()));
    if(!plugin.setBusesLayout(layout))throw std::runtime_error("Gespeicherter Zustand ist mit dem gewählten Hauptbus nicht kompatibel");
    phase("parameter_metadata");
    const auto& list=plugin.getParameters();
    if(!parameterResourcesAllowed(static_cast<std::size_t>(list.size())))throw std::runtime_error("Plugin-Parametertabelle überschreitet das Ressourcenbudget");
    diagnostics::record("plugin_load","PARAMETER_RESOURCES","native_count="+std::to_string(list.size())+" reserved_bytes="+std::to_string(parameterMemory(list.size())));
    result.parameters.reserve(list.size());result.nativeIndices.reserve(list.size());result.desired.reserve(list.size());
    result.hostIndices.resize(static_cast<std::size_t>(list.size()),-1);
    std::set<std::string> ids;
    for(int nativeIndex=0;nativeIndex<list.size();++nativeIndex)
    {
        auto* param=list[nativeIndex];
        const auto* hosted=dynamic_cast<juce::HostedAudioProcessorParameter*>(param);
        const auto id=hosted?hosted->getParameterID().toStdString():std::string();
        if(!model::validName(id)){diagnostics::record("plugin_load","PARAMETER_ID_REJECTED","index="+std::to_string(nativeIndex)+" length="+std::to_string(id.size()),slot.description.key);throw std::runtime_error("Plugin liefert keine gültige stabile Parameterkennung");}
        if(!ids.insert(id).second)
        {diagnostics::record("plugin_load","DUPLICATE_PARAMETER_ID","index="+std::to_string(nativeIndex),slot.description.key);throw std::runtime_error("Doppelte Plugin-Parameterkennung");}
        const auto current=param->getValue();
        const auto defaultValue=param->getDefaultValue();
        const auto name=param->getName(100);
        auto displayName=name.toStdString();
        if(displayName.size()>model::maxNameBytes){auto length=model::maxNameBytes;while(length>0 && (static_cast<unsigned char>(displayName[length])&0xc0)==0x80)--length;displayName.resize(length);}
        if(!model::validName(displayName))displayName=id;
        if(!validHostedParameterDomain(param->getNumSteps(),current,defaultValue))
        {
            // Invalid normalised data is neither a physical range nor a request to
            // write a guessed default. Leave this parameter entirely to the plugin
            // and its opaque state; do not expose it to host UI or automation.
            diagnostics::record("plugin_load","PARAMETER_QUARANTINED","native_index="+std::to_string(nativeIndex)
                +" id="+id+" name="+name.toStdString()+" api=AudioProcessorParameter::getValue/getDefaultValue"
                +" steps="+std::to_string(param->getNumSteps())+" domain=invalid"
                +" state_restored="+std::to_string(!slot.state.empty())+" policy=opaque_state_only",slot.description.key);
            continue;
        }
        result.hostIndices[static_cast<std::size_t>(nativeIndex)]=static_cast<int>(result.parameters.size());
        result.nativeIndices.push_back(nativeIndex);
        result.parameters.push_back({id,std::move(displayName),current,param->isAutomatable(),param->isDiscrete(),defaultValue,param->getNumSteps()});
        result.desired.push_back(current);
    }
    phase("parameter_values");
    for(const auto& stored:slot.parameters)
    {
        const auto found=std::find_if(result.parameters.begin(),result.parameters.end(),[&](const auto& p){return p.id==stored.id;});
        if(found==result.parameters.end())continue;
        const auto index=static_cast<int>(std::distance(result.parameters.begin(),found));
        if(!validNormalizedParameterValue(stored.value))throw std::runtime_error("Gespeicherter Plugin-Parameter ist nicht normalisiert");
        result.desired[index]=static_cast<float>(stored.value);list[result.nativeIndices[index]]->setValue(result.desired[index]);
    }
    phase("program_metadata");
    result.programs=plugin.getNumPrograms();result.initialProgram=plugin.getCurrentProgram();
    phase("prepare");
    plugin.setPlayHead(playHead);plugin.setRateAndBufferSizeDetails(rate,32);plugin.prepareToPlay(rate,32);
    if(plugin.getTotalNumInputChannels()!=slot.inputs || plugin.getTotalNumOutputChannels()!=slot.outputs)
        throw std::runtime_error("Plugin hat den ausgehandelten Hauptbus beim Vorbereiten geändert; Sidechains werden nicht geroutet");
    phase("latency");result.latency=plugin.getLatencySamples();
    if(result.latency<0 || result.latency>65536-(result.pairProcessing?2:0))throw std::runtime_error("Plugin-Latenz außerhalb 0..65536 Samples");
    return result;
}
}
