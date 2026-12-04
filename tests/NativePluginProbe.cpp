#include "PluginCompatibilityTests.h"
#include <opendaw/model/Diagnostics.h>
#include "WaveFixtures.h"
#include <fstream>
#include <cmath>

// Explicit diagnostic process only. Does not add entries to the user registry
// or bypass production preflight checks. Its real process exit is recorded by
// the external runner separately from the individual native lifecycle checks.
bool runNativePluginProbe(const juce::StringArray& args)
{
    if(args.size()!=4)return false;
    const auto directory=std::filesystem::u8path(args[3].unquoted().toStdString());std::filesystem::create_directories(directory);
    opendaw::diagnostics::configure(directory/"diagnostics");opendaw::diagnostics::Operation operation("native_probe");
    auto* result=new juce::DynamicObject;juce::var owner(result);result->setProperty("scope","isolated native probe; production host admission unchanged");
    auto save=[&]{std::ofstream out(directory/"result.json");out<<juce::JSON::toString(owner,true).toStdString();};
    try
    {
        operation.phase("NATIVE_DISCOVERY");juce::OwnedArray<juce::PluginDescription> descriptions;juce::VST3PluginFormat discovery;discovery.findAllTypesForFile(descriptions,args[2].unquoted());
        if(descriptions.isEmpty())throw std::runtime_error("no plugin classes");
        juce::AudioPluginFormatManager formats;formats.addFormat(std::make_unique<juce::VST3PluginFormat>());juce::String error;
        operation.phase("NATIVE_CREATE");auto plugin=formats.createPluginInstance(*descriptions[0],48000,128,error);if(!plugin)throw std::runtime_error("native create failed");
        result->setProperty("load",true);save();auto layout=plugin->getBusesLayout();for(auto& input:layout.inputBuses)input=juce::AudioChannelSet::disabled();for(auto& output:layout.outputBuses)output=juce::AudioChannelSet::disabled();layout.outputBuses.getReference(0)=juce::AudioChannelSet::stereo();
        if(!plugin->setBusesLayout(layout))throw std::runtime_error("stereo output rejected");plugin->setRateAndBufferSizeDetails(48000,128);plugin->prepareToPlay(48000,128);
        operation.phase("NATIVE_EDITOR");std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorIfNeeded());result->setProperty("native_editor_created",editor!=nullptr);editor.reset();save();
        auto render=[&](int block,const char* label)
        {
            juce::AudioBuffer<float> audio(2,block);juce::MidiBuffer midi;midi.ensureSize(1024);std::vector<float> pcm;pcm.reserve(48000);float peak=0;
            operation.phase(label);
            for(int frame=0;frame<48000;frame+=block)
            {
                audio.clear();midi.clear();if(frame==0)for(int pitch:{36,48,60,72})midi.addEvent(juce::MidiMessage::noteOn(1,pitch,static_cast<juce::uint8>(100)),0);
                if(frame>=24000 && frame<24000+block)for(int pitch:{36,48,60,72})midi.addEvent(juce::MidiMessage::noteOff(1,pitch),0);
                {opendaw::diagnostics::RealtimeScope rt;plugin->processBlock(audio,midi);}
                for(int i=0;i<block;++i){const auto value=audio.getSample(0,i);if(!std::isfinite(value))throw std::runtime_error("nonfinite PCM");peak=std::max(peak,std::abs(value));pcm.push_back(value);}
            }
            result->setProperty(juce::Identifier(std::string(label)+"_peak"),peak);fixtures::wave(directory/(std::string(label)+".wav"),48000,1,pcm);save();return peak;
        };
        const auto one=render(1,"block_1");plugin->releaseResources();plugin->prepareToPlay(48000,128);const auto block=render(128,"block_128");
        operation.phase("NATIVE_CAPTURE");juce::MemoryBlock state;plugin->getStateInformation(state);result->setProperty("state_bytes",static_cast<juce::int64>(state.getSize()));
        plugin->releaseResources();plugin.reset();operation.phase("NATIVE_RECREATE");plugin=formats.createPluginInstance(*descriptions[0],48000,128,error);if(!plugin)throw std::runtime_error("native reload failed");
        plugin->setBusesLayout(layout);plugin->setStateInformation(state.getData(),static_cast<int>(state.getSize()));plugin->setRateAndBufferSizeDetails(48000,128);plugin->prepareToPlay(48000,128);
        const auto restored=render(128,"restored_128");result->setProperty("state_roundtrip",!state.isEmpty());result->setProperty("midi_audible",block>1e-5f || one>1e-5f);result->setProperty("audio_restored",block>1e-5f && restored>1e-5f);
        plugin->releaseResources();plugin.reset();operation.phase("NATIVE_RELEASED");result->setProperty("native_checks_completed",true);save();return true;
    }
    catch(const std::exception& error){result->setProperty("failure",juce::String::fromUTF8(error.what()));save();return false;}
}
