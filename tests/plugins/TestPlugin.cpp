// Original OpenDAW test instrument/effect. No samples, commercial code or preset data.
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#if JUCE_WINDOWS
#include "../ArrangerPluginTrace.h"
#endif
#include <cmath>
#include <numbers>
#include <iostream>
#include <thread>
#include <chrono>
#include <csignal>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace
{
// Only the original OpenDAW QA fixtures read this variable.
void lifecycleFault(const char* phase)
{
#if JUCE_WINDOWS
    if(juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_LIFECYCLE_CRASH",{})==phase)
        RaiseException(EXCEPTION_ACCESS_VIOLATION,EXCEPTION_NONCONTINUABLE,0,nullptr);
#elif JUCE_LINUX || JUCE_MAC
    if(juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_LIFECYCLE_CRASH",{})==phase)
        std::raise(SIGSEGV);
#endif
    if(juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_LIFECYCLE_FAULT",{})==phase)
        std::this_thread::sleep_for(std::chrono::seconds(60));
}
}
// Original native QA control deliberately consumes event coordinates/state,
// as a custom renderer would. The ordinary JUCE button below remains present:
// JUCE Button's global-cursor polling is NOT claimed to work with scoped input.
class NativeEventPad final:public juce::Component
{
public:
    explicit NativeEventPad(juce::AudioProcessor& p):processor_(p){setWantsKeyboardFocus(true);}
    void paint(juce::Graphics& g) override{g.fillAll(juce::Colour(0xff27536b));g.setColour(juce::Colours::white);g.drawText("Native event pad",getLocalBounds(),juce::Justification::centred);}
    void mouseDown(const juce::MouseEvent& e) override{std::cout<<"QA_PAD_MOUSE_DOWN "<<e.position.toString()<<std::endl;held_=true;origin_=e.position;grabKeyboardFocus();}
    void mouseDrag(const juce::MouseEvent& e) override{if(held_ && getLocalBounds().toFloat().contains(e.position) && e.getDistanceFromDragStart()>3){dragged_=true;set(1,std::clamp(double(e.position.x)/getWidth(),0.0,1.0));}}
    void mouseUp(const juce::MouseEvent& e) override{std::cout<<"QA_PAD_MOUSE_UP "<<e.position.toString()<<std::endl;if(held_ && !dragged_ && getLocalBounds().toFloat().contains(e.position))toggle();held_=dragged_=false;}
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails& wheel) override{set(1,std::clamp(double(processor_.getParameters()[1]->getValue())+wheel.deltaY,0.0,1.0));}
    bool keyPressed(const juce::KeyPress& key) override
    {
        if(key.getKeyCode()==juce::KeyPress::spaceKey){toggle();return true;}
        if(juce::CharacterFunctions::toLowerCase(key.getTextCharacter())=='p')
        {processor_.setCurrentProgram(1-processor_.getCurrentProgram());processor_.updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withProgramChanged(true).withNonParameterStateChanged(true));return true;}
        return false;
    }
private:
    juce::AudioProcessor& processor_;bool held_{},dragged_{};juce::Point<float> origin_;
    void set(int index,double value){auto* p=processor_.getParameters()[index];p->beginChangeGesture();p->setValueNotifyingHost(float(value));p->endChangeGesture();}
    void toggle(){std::cout<<"QA_NATIVE_EVENT_PAD"<<std::endl;set(0,processor_.getParameters()[0]->getValue()>.5f?.2:.8);}
};
class QAEditor final:public juce::AudioProcessorEditor,private juce::Timer
{
public:
    explicit QAEditor(juce::AudioProcessor& p):AudioProcessorEditor(p),processor(p),eventPad(p)
    {
        for(int i=0;i<2;++i){auto& slider=sliders[i];addAndMakeVisible(slider);slider.setRange(0,1,.0001);slider.setTextBoxStyle(juce::Slider::TextBoxRight,false,80,24);slider.onDragStart=[this,i]{processor.getParameters()[i]->beginChangeGesture();};slider.onValueChange=[this,i]{processor.getParameters()[i]->setValueNotifyingHost(static_cast<float>(sliders[i].getValue()));};slider.onDragEnd=[this,i]{processor.getParameters()[i]->endChangeGesture();};}
        addAndMakeVisible(inputButton);inputButton.setWantsKeyboardFocus(true);
        addAndMakeVisible(eventPad);
        inputButton.onClick=[this]{std::cout<<"QA_NATIVE_BUTTON_CLICK"<<std::endl;auto* parameter=processor.getParameters()[0];parameter->beginChangeGesture();parameter->setValueNotifyingHost(parameter->getValue()>.5f?.2f:.8f);parameter->endChangeGesture();};
        setResizable(true,true);setResizeLimits(340,230,800,440);setSize(440,240);startTimerHz(20);
        // Opt-in fault in the original QA plugin only. The host must observe,
        // not overwrite, a cursor deliberately chosen by a native editor.
        if(juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_CURSOR_NO_CURSOR",{})=="1")
        {setMouseCursor(juce::MouseCursor::NoCursor);for(auto& slider:sliders)slider.setMouseCursor(juce::MouseCursor::NoCursor);inputButton.setMouseCursor(juce::MouseCursor::NoCursor);}
#if JUCE_WINDOWS
        // Emulate a native editor that dispatches host messages before its
        // constructor returns. The host test closes editors during this call.
        if(juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_EDITOR_PUMP",{})=="1")
        {
            const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(60);
            while(std::chrono::steady_clock::now()<end)
            {
                MSG message{};
                if(PeekMessageW(&message,nullptr,0,0,PM_REMOVE))
                {if(message.message==WM_QUIT){PostQuitMessage(static_cast<int>(message.wParam));break;}TranslateMessage(&message);DispatchMessageW(&message);}
                else std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
#endif
    }
    void paint(juce::Graphics& g) override{g.fillAll(juce::Colour(0xff1b2538));g.setColour(juce::Colours::white);g.setFont(20);g.drawText("OpenDAW QA Sine",15,8,getWidth()-30,30,juce::Justification::centredLeft);g.setFont(13);g.drawText("Gain / Offset - original test instrument, no sample library",15,getHeight()-28,getWidth()-30,20,juce::Justification::centredLeft);}
    void resized() override{auto area=getLocalBounds().reduced(15);area.removeFromTop(40);for(auto& s:sliders)s.setBounds(area.removeFromTop(45));area.removeFromTop(10);auto row=area.removeFromTop(28);inputButton.setBounds(row.removeFromLeft(230));row.removeFromLeft(10);eventPad.setBounds(row);}
private:
    void timerCallback() override{for(int i=0;i<2;++i)if(!sliders[i].isMouseButtonDown())sliders[i].setValue(processor.getParameters()[i]->getValue(),juce::dontSendNotification);}
    juce::AudioProcessor& processor;std::array<juce::Slider,2> sliders;juce::TextButton inputButton{"QA input: toggle Gain"};
    NativeEventPad eventPad;
};
class TestPlugin final:public juce::AudioProcessor
{
public:
    TestPlugin():AudioProcessor(
#if QA_SYNTH
        BusesProperties().withOutput("Output",juce::AudioChannelSet::stereo(),true)
#else
        BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)
#endif
    )
    {
        lifecycleFault("initialize");
#if JUCE_WINDOWS
        trace.enabled=juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_MIDI_TRACE",{})=="1";
        trace.channel=juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_MIDI_CHANNEL",{}).getIntValue();
#endif
        arpeggiator=QA_SYNTH && juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_STOP_ARPEGGIATOR",{})=="1";
        addParameter(gain=new juce::AudioParameterFloat(juce::ParameterID("gain",1),"Gain",0.0f,1.0f,.5f));
        addParameter(offset=new juce::AudioParameterFloat(juce::ParameterID("offset",1),"Offset",0.0f,1.0f,0.0f));
        addParameter(latency=new juce::AudioParameterBool(juce::ParameterID("latency",1),"Latency (16 samples)",false));
        const auto requested=juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_PARAMETER_COUNT",{}).getIntValue();
        for(int i=3;i<std::clamp(requested,0,262144);++i)addParameter(new juce::AudioParameterFloat(juce::ParameterID("large_"+juce::String(i),1),"Large "+juce::String(i),0.0f,1.0f,.5f));
    }
    const juce::String getName() const override{return JucePlugin_Name;}
    bool acceptsMidi() const override{return true;}bool producesMidi() const override{return false;}bool isMidiEffect() const override{return false;}
    bool hasEditor() const override{return QA_SYNTH!=0;}
    juce::AudioProcessorEditor* createEditor() override{return QA_SYNTH?new QAEditor(*this):nullptr;}
    double getTailLengthSeconds() const override{return QA_SYNTH?.02:0;}
    int getNumPrograms() override{return 2;}int getCurrentProgram() override{return program;}
    void setCurrentProgram(int p) override{program=p%2;}const juce::String getProgramName(int p) override{return p?"Soft":"Standard";}void changeProgramName(int,const juce::String&) override{}
    bool isBusesLayoutSupported(const BusesLayout& l) const override
    {return (l.getMainOutputChannelSet()==juce::AudioChannelSet::mono() || l.getMainOutputChannelSet()==juce::AudioChannelSet::stereo()) && (QA_SYNTH || l.getMainInputChannelSet()==l.getMainOutputChannelSet());}
    void prepareToPlay(double r,int) override{lifecycleFault("prepare");rate=r;voices={};delay={};delayPos=0;setLatencySamples(juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_PRESET_INIT",{})=="incomplete"?70000:latency->get()?16:0);}
    void releaseResources() override{lifecycleFault("release");}
    void reset() override{voices={};sustain={};delay={};delayPos=0;}
    void processBlock(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals noDenormals;const auto desiredLatency=latency->get()?16:0;if(desiredLatency!=getLatencySamples())setLatencySamples(desiredLatency);
        auto it=midi.begin();const auto end=midi.end();
        juce::Optional<juce::AudioPlayHead::PositionInfo> position;
        if(arpeggiator && getPlayHead())position=getPlayHead()->getPosition();
        const bool arpeggiating=position && position->getIsPlaying();
        for(int n=0;n<audio.getNumSamples();++n)
        {
            while(it!=end && (*it).samplePosition<=n){const auto m=(*it).getMessage();const auto ch=m.getChannel()-1;
                #if JUCE_WINDOWS
                const bool accepted=!trace.channel || m.getChannel()==trace.channel;
                if(m.isNoteOn() || m.isNoteOff())trace.add((*it).samplePosition,audio.getNumSamples(),m.getRawData()[0],m.getNoteNumber(),m.getRawData()[2],accepted);
                if(!accepted){++it;continue;}
#endif
                if(m.isNoteOn()){Voice* v=nullptr;for(auto& a:voices)if(!a.on && a.level==0){v=&a;break;}if(!v)v=&voices[0];*v={true,false,m.getNoteNumber(),ch,0,0,m.getFloatVelocity()};}
                if(m.isNoteOff())for(auto& v:voices)if(v.on && v.pitch==m.getNoteNumber() && v.channel==ch){v.on=false;v.sustained=sustain[ch];}
                if(m.isController() && m.getControllerNumber()==64){sustain[ch]=m.getControllerValue()>=64;if(!sustain[ch])for(auto& v:voices)if(v.channel==ch)v.sustained=false;}
                if(m.isAllNotesOff() || m.isAllSoundOff())for(auto& v:voices)if(v.channel==ch)v.on=v.sustained=false;
                if(m.isPitchWheel())bend[ch]=std::pow(2.0,(m.getPitchWheelValue()-8192)*2.0/(8192*12));++it;
                if(m.isProgramChange())program=m.getProgramChangeNumber()%2;
                if(m.isSysEx() && m.getSysExDataSize()==3 && m.getSysExData()[0]==0x7d && m.getSysExData()[1]==1)sysExGain=m.getSysExData()[2]/127.0f;
            }
            float sample=0;
            unsigned step=0;
            if(arpeggiating)
            {
                const auto held=std::count_if(voices.begin(),voices.end(),[](const auto& voice){return voice.on || voice.sustained;});
                const auto ppq=position->getPpqPosition().orFallback(0.0)+n*position->getBpm().orFallback(120.0)/(60*rate);
                if(held)step=static_cast<unsigned>(std::floor(std::max(0.0,ppq)*4))%held;
            }
            if(QA_SYNTH)for(auto& v:voices)if(v.on || v.sustained || v.level>0)
            {
                const bool held=v.on || v.sustained;
                v.level=std::clamp(v.level+(held?1/(rate*.005):-1/(rate*.02)),0.0,1.0);
                if(!arpeggiating || (held && step--==0))sample+=static_cast<float>(std::sin(v.phase)*v.level*v.velocity*.1);
                v.phase+=2*std::numbers::pi*440*std::pow(2.0,(v.pitch-69)/12.0)*bend[v.channel]/rate;
            }
            for(int ch=0;ch<audio.getNumChannels();++ch){auto value=(QA_SYNTH?sample*(program?.5f:1.0f)*sysExGain:audio.getSample(ch,n))*(gain->get()*2)+offset->get()*.1f;if(desiredLatency){const auto old=delay[ch][delayPos];delay[ch][delayPos]=value;value=old;}audio.setSample(ch,n,value);}if(desiredLatency)delayPos=(delayPos+1)%16;
        }
#if JUCE_WINDOWS
        trace.frames+=unsigned(audio.getNumSamples());
#endif
        midi.clear();
    }
    void getStateInformation(juce::MemoryBlock& data) override{juce::MemoryOutputStream out(data,false);out.writeInt(0x4f445141);out.writeFloat(gain->get());out.writeFloat(offset->get());out.writeBool(latency->get());out.writeInt(program);if(getParameters().size()>3){out.writeInt(getParameters().size()-3);for(int i=3;i<getParameters().size();++i)out.writeFloat(getParameters()[i]->getValue());}
#if JUCE_WINDOWS
        if(trace.enabled){out.write(arrangerqa::traceMagic.data(),arrangerqa::traceMagic.size());out.writeInt(int(trace.count));out.writeInt(int(trace.overflow));for(unsigned i=0;i<trace.count;++i){const auto& e=trace.events[i];out.writeInt64(juce::int64(e.frame));for(int n:{e.offset,e.blockSize,e.status,e.first,e.second,e.accepted})out.writeInt(n);}}
#endif
    }
    void setStateInformation(const void* data,int size) override{lifecycleFault("state");juce::MemoryInputStream in(data,static_cast<std::size_t>(size),false);if(size<17 || in.readInt()!=0x4f445141)return;gain->setValueNotifyingHost(in.readFloat());offset->setValueNotifyingHost(in.readFloat());latency->setValueNotifyingHost(in.readBool()?1:0);program=in.readInt();if(in.getNumBytesRemaining()>=4){const auto count=in.readInt();if(count==getParameters().size()-3 && in.getNumBytesRemaining()>=count*4)for(int i=3;i<getParameters().size();++i)getParameters()[i]->setValueNotifyingHost(in.readFloat());}}
private:
#if JUCE_WINDOWS
    arrangerqa::Trace trace;
#endif
    bool arpeggiator{};
    struct Voice{bool on{},sustained{};int pitch{},channel{};double phase{},level{},velocity{};};
    juce::AudioParameterFloat *gain{},*offset{};juce::AudioParameterBool* latency{};int program{};float sysExGain{1};double rate{48000};std::array<Voice,128> voices{};std::array<bool,16> sustain{};std::array<double,16> bend{1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};std::array<std::array<float,16>,2> delay{};int delayPos{};
};
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new TestPlugin();}
