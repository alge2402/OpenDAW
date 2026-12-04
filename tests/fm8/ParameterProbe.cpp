// Minimal JUCE host: no OpenDAW model, Node, or preparation/rejection rules.
// Parameter snapshots precede the separate, explicit audio/write experiment.
#include <juce_audio_processors/juce_audio_processors.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <iostream>
#include <cmath>
#include <numbers>
extern "C" void opendawVst3HostEvent(int,int) noexcept {}
namespace
{
juce::var number(double value){return std::isfinite(value)?juce::var(value):juce::var(juce::String(value));}
juce::String text(const Steinberg::Vst::String128 value){return juce::String(reinterpret_cast<const juce::CharPointer_UTF16::CharType*>(value));}
class Probe final:public juce::JUCEApplication,private juce::Timer
{
public:
    const juce::String getApplicationName() override{return "OpenDAWFm8Probe";}
    const juce::String getApplicationVersion() override{return "0.8.0";}
    void initialise(const juce::String&) override{startTimer(10);}
    void shutdown() override{stopTimer();}
private:
    juce::var snapshot(juce::AudioPluginInstance& plugin,const char* stage)
    {
        auto result=new juce::DynamicObject;result->setProperty("stage",stage);
        auto* extension=plugin.getVST3Client();
        Steinberg::Vst::IEditController* controller=nullptr;
        if(extension && extension->getIComponentPtr())extension->getIComponentPtr()->queryInterface(Steinberg::Vst::IEditController::iid,reinterpret_cast<void**>(&controller));
        struct Release{Steinberg::Vst::IEditController* p;~Release(){if(p)p->release();}} release{controller};
        result->setProperty("raw_controller_available",controller!=nullptr);
        juce::Array<juce::var> parameters;
        const auto& list=plugin.getParameters();
        result->setProperty("parameter_count",list.size());
        for(int i=0;i<list.size();++i)
        {
            auto* p=list[i];const auto current=p->getValue(),def=p->getDefaultValue();
            if(juce::String(stage)!="instantiated" && i!=26 && i!=27 && std::isfinite(current) && current>=0 && current<=1 && std::isfinite(def) && def>=0 && def<=1)continue;
            auto item=new juce::DynamicObject;
            const auto* hosted=dynamic_cast<juce::HostedAudioProcessorParameter*>(p);
            const auto id=hosted?hosted->getParameterID():juce::String();
            item->setProperty("juce_index",i);item->setProperty("id",id);item->setProperty("name",p->getName(200));
            item->setProperty("units",p->getLabel());item->setProperty("juce_current_normalized",number(current));
            item->setProperty("juce_default_normalized",number(def));item->setProperty("juce_num_steps",p->getNumSteps());
            item->setProperty("automatable",p->isAutomatable());item->setProperty("text_at_zero",p->getText(0,100));item->setProperty("text_at_one",p->getText(1,100));
            if(controller)
            {
                const auto pid=static_cast<Steinberg::Vst::ParamID>(id.getLargeIntValue());
                item->setProperty("raw_current_normalized",number(controller->getParamNormalized(pid)));
                item->setProperty("plain_at_zero",number(controller->normalizedParamToPlain(pid,0)));
                item->setProperty("plain_at_one",number(controller->normalizedParamToPlain(pid,1)));
                for(int index=0;index<controller->getParameterCount();++index)
                {
                    Steinberg::Vst::ParameterInfo info{};
                    if(controller->getParameterInfo(index,info)!=Steinberg::kResultOk || info.id!=pid)continue;
                    item->setProperty("raw_index",index);item->setProperty("raw_title",text(info.title));
                    item->setProperty("raw_units",text(info.units));item->setProperty("raw_step_count",info.stepCount);
                    item->setProperty("raw_default_normalized",number(info.defaultNormalizedValue));item->setProperty("raw_flags",info.flags);item->setProperty("raw_unit_id",info.unitId);
                }
            }
            parameters.add(juce::var(item));
        }
        result->setProperty("selected_parameters",parameters);return juce::var(result);
    }
    void timerCallback() override
    {
        stopTimer();const auto args=getCommandLineParameterArray();
        if(args.size()<2){setApplicationReturnValue(2);quit();return;}
        const juce::File directory(args[1]);directory.createDirectory();
        juce::AudioPluginFormatManager formats;formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
        juce::OwnedArray<juce::PluginDescription> descriptions;
        juce::VST3PluginFormat format;format.findAllTypesForFile(descriptions,args[0]);
        juce::Array<juce::var> classes;
        for(auto* description:descriptions)
        {
            auto record=new juce::DynamicObject;record->setProperty("name",description->name);record->setProperty("uid",juce::String::toHexString(description->uniqueId));
            record->setProperty("version",description->version);record->setProperty("vendor",description->manufacturerName);
            juce::String error;auto plugin=formats.createPluginInstance(*description,48000,32,error);
            if(!plugin){record->setProperty("error",error);classes.add(juce::var(record));continue;}
            juce::Array<juce::var> stages;stages.add(snapshot(*plugin,"instantiated"));
            auto layout=plugin->getBusesLayout();
            for(auto& in:layout.inputBuses)in=juce::AudioChannelSet::disabled();for(auto& out:layout.outputBuses)out=juce::AudioChannelSet::disabled();
            if(!description->isInstrument && !layout.inputBuses.isEmpty())layout.inputBuses.getReference(0)=juce::AudioChannelSet::stereo();
            layout.outputBuses.getReference(0)=juce::AudioChannelSet::stereo();
            record->setProperty("buses_ok",plugin->setBusesLayout(layout));stages.add(snapshot(*plugin,"buses_configured"));
            juce::MemoryBlock state;plugin->getStateInformation(state);record->setProperty("state_bytes",static_cast<juce::int64>(state.getSize()));
            directory.getChildFile(description->name+".state").replaceWithData(state.getData(),state.getSize());
            plugin->setStateInformation(state.getData(),static_cast<int>(state.getSize()));stages.add(snapshot(*plugin,"state_restored"));
            plugin->setRateAndBufferSizeDetails(48000,32);plugin->prepareToPlay(48000,32);stages.add(snapshot(*plugin,"prepared"));
            plugin->setStateInformation(state.getData(),static_cast<int>(state.getSize()));stages.add(snapshot(*plugin,"state_restored_after_prepare"));
            const bool rewrite=args.size()>2 && args[2]=="rewrite";
            const int blockSize=args.size()>3?args[3].getIntValue():32;
            for(auto* p:plugin->getParameters())
            {
                const auto name=p->getName(100);const auto* hosted=dynamic_cast<juce::HostedAudioProcessorParameter*>(p);
                if(hosted && hosted->getParameterID()=="26")p->setValue(.25f);
                else if(!description->isInstrument && (name.startsWith("Input On/Off ") || (name.startsWith("FM-Matrix In ") && name.contains("-> Out"))))p->setValue(1);
                else if(rewrite && std::isfinite(p->getValue()) && p->getValue()>=0 && p->getValue()<=1)p->setValue(p->getValue());
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
            double energy=0;float peak=0;std::uint64_t frame=0;
            for(int block=0;block<3200/blockSize;++block)
            {
                juce::AudioBuffer<float> audio(2,blockSize);juce::MidiBuffer midi;
                for(int i=0;i<blockSize;++i,++frame)for(int ch=0;ch<2;++ch)audio.setSample(ch,i,description->isInstrument?0:static_cast<float>(.1*std::sin(2*std::numbers::pi*220*frame/48000)));
                if(block==0 && description->isInstrument)midi.addEvent(juce::MidiMessage::noteOn(1,60,(juce::uint8)100),0);
                plugin->processBlock(audio,midi);
                for(int ch=0;ch<2;++ch)for(int i=0;i<blockSize;++i){const auto value=audio.getSample(ch,i);peak=std::max(peak,std::abs(value));energy+=value*value;}
                if(block%32==0)juce::MessageManager::getInstance()->runDispatchLoopUntil(1);
            }
            stages.add(snapshot(*plugin,"after_render"));
            juce::MemoryBlock changed;plugin->getStateInformation(changed);plugin->setStateInformation(changed.getData(),static_cast<int>(changed.getSize()));
            stages.add(snapshot(*plugin,"changed_state_roundtrip"));
            record->setProperty("program_count",plugin->getNumPrograms());record->setProperty("initial_program",plugin->getCurrentProgram());
            juce::AudioBuffer<float> silent(2,32);silent.clear();juce::MidiBuffer program;program.addEvent(juce::MidiMessage::programChange(1,0),0);plugin->processBlock(silent,program);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(30);stages.add(snapshot(*plugin,"after_program_zero"));
            juce::MemoryBlock programState;plugin->getStateInformation(programState);plugin->setStateInformation(programState.getData(),static_cast<int>(programState.getSize()));stages.add(snapshot(*plugin,"after_program_state_roundtrip"));
            record->setProperty("probe_audio_peak",peak);record->setProperty("probe_audio_rms",std::sqrt(energy/6400));
            plugin->releaseResources();record->setProperty("stages",stages);classes.add(juce::var(record));plugin.reset();
        }
        directory.getChildFile("parameters.json").replaceWithText(juce::JSON::toString(juce::var(classes),true));
        std::cout<<"Probed "<<classes.size()<<" classes"<<std::endl;
        setApplicationReturnValue(classes.size()==2?0:1);quit();
    }
};
}
START_JUCE_APPLICATION(Probe)
