#pragma once
#include "../src/plugins/PluginPreparation.h"
#include <limits>
namespace parameter_fixture
{
class Parameter final:public juce::HostedAudioProcessorParameter
{
public:
    Parameter(juce::String key,float initial,float def,int steps):id(std::move(key)),value(initial),defaultValue(def),steps_(steps){}
    juce::String getParameterID() const override{return id;}
    float getValue() const override{return value;}
    void setValue(float v) override{++writes;value=v;}
    float getDefaultValue() const override{return defaultValue;}
    int getNumSteps() const override{return steps_;}
    juce::String getName(int) const override{return id;}
    juce::String getLabel() const override{return {};}
    juce::String getText(float v,int) const override{return juce::String(v);}
    float getValueForText(const juce::String& v) const override{return v.getFloatValue();}
    juce::String id;float value{},defaultValue{};int steps_{},writes{};
};
class Plugin final:public juce::AudioPluginInstance
{
public:
    Plugin():AudioPluginInstance(BusesProperties().withOutput("Output",juce::AudioChannelSet::stereo(),true)){}
    parameter_fixture::Parameter& add(const char* id,float value,float def=.5f,int steps=2147483647)
    {auto p=std::make_unique<parameter_fixture::Parameter>(id,value,def,steps);auto& ref=*p;addHostedParameter(std::move(p));return ref;}
    void fillInPluginDescription(juce::PluginDescription&) const override{}
    bool isBusesLayoutSupported(const BusesLayout& layout) const override{return layout.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();}
    const juce::String getName() const override{return "Malformed parameter fixture";}
    void prepareToPlay(double,int) override{}void releaseResources() override{}
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override{}
    bool acceptsMidi() const override{return false;}bool producesMidi() const override{return false;}
    double getTailLengthSeconds() const override{return 0;}
    bool hasEditor() const override{return false;}juce::AudioProcessorEditor* createEditor() override{return nullptr;}
    int getNumPrograms() override{return 1;}int getCurrentProgram() override{return 0;}
    void setCurrentProgram(int) override{}const juce::String getProgramName(int) override{return {};}
    void changeProgramName(int,const juce::String&) override{}
    void getStateInformation(juce::MemoryBlock&) override{}void setStateInformation(const void*,int) override{restored=true;}
    bool restored{};
};
template<class Check> void run(Check check)
{
    using namespace opendaw;
    Plugin plugin;
    auto& badFirst=plugin.add("bad-first",-.010101f);
    auto& before=plugin.add("before",.1f);
    auto& nan=plugin.add("nan",std::numeric_limits<float>::quiet_NaN());
    auto& def=plugin.add("bad-default",.5f,2);
    auto& steps=plugin.add("bad-steps",.5f,.5f,1);
    auto& after=plugin.add("after",.9f);
    auto& badLast=plugin.add("bad-last",std::numeric_limits<float>::infinity());
    model::PluginSlot slot;slot.inputs=0;slot.outputs=2;slot.state={1};
    slot.parameters.push_back({"after","after",.375});
    slot.parameters.push_back({"bad-first","bad-first",.8});
    const auto prepared=plugins::preparePlugin(plugin,slot,48000,nullptr,[](const char*){});
    check(plugin.restored,"State restored before parameter audit");
    check(prepared.nativeIndices==std::vector<int>{1,5} && prepared.hostIndices==std::vector<int>{-1,0,-1,-1,-1,1,-1},"Native/host mapping across first/middle/last quarantine");
    check(prepared.parameters.size()==2 && prepared.parameters[1].id=="after" && prepared.desired[1]==.375f,"Stable ID and desired value behind quarantined parameters");
    check(after.value==.375f && after.writes==1 && before.writes==0,"Stored parameter writes correct native index only");
    check(badFirst.writes==0 && nan.writes==0 && def.writes==0 && steps.writes==0 && badLast.writes==0,"No clamping, guessed defaults or writes to malformed parameters");
    Plugin duplicate;duplicate.add("same",-.1f);duplicate.add("different-at-registration",.5f).id="same";
    bool rejected=false;try{(void)plugins::preparePlugin(duplicate,slot,48000,nullptr,[](const char*){});}catch(const std::runtime_error&){rejected=true;}
    check(rejected,"Duplicate IDs rejected even if first parameter quarantined");
}
}
