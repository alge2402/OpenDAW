#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/AudioSettings.h>
#include <opendaw/ui/Theme.h>
#include <set>

namespace opendaw::ui
{
AudioSettings::AudioSettings(control::CommandService& commands):commands_(commands),dspSettings_(commands)
{
    addAndMakeVisible(devicePage_);addChildComponent(dspSettings_);
    addAndMakeVisible(deviceTab_);addAndMakeVisible(dspTab_);
    deviceTab_.setRadioGroupId(1);dspTab_.setRadioGroupId(1);
    deviceTab_.setClickingTogglesState(true);dspTab_.setClickingTogglesState(true);
    deviceTab_.setComponentID("dsp.tab.device");dspTab_.setComponentID("dsp.tab.settings");
    deviceTab_.onClick=[this]{selectPage(false);};dspTab_.onClick=[this]{selectPage(true);};
    selectPage(false);
    for(auto* c:std::initializer_list<juce::Component*>{&backend_,&device_,&outputs_,&input_,&inputChannels_,&rate_,&buffer_,&apply_,&start_,&stop_,&scan_,&status_})devicePage_.addAndMakeVisible(c);
    const std::vector<l10n::Text> titles{"Backend",l10n::tr("audio.output"),l10n::tr("audio.output_channels"),l10n::tr("audio.input"),l10n::tr("audio.input_channels"),l10n::tr("audio.rate"),l10n::tr("audio.buffer")};
    for(int i=0;i<7;++i){labels_[i].setText(titles[i],juce::dontSendNotification);devicePage_.addAndMakeVisible(labels_[i]);}
    rate_.setEditableText(true);buffer_.setEditableText(true);
    backend_.onChange=[this]{rebuildDevices();};device_.onChange=[this]{rebuildOptions();rebuildInputs();};input_.onChange=[this]{rebuildInputChannels();};
    apply_.onClick=[this]
    {
        engine::DeviceConfig config{backend_.getText().toStdString(),device_.getText().toStdString(),rate_.getText().getDoubleValue(),buffer_.getText().getIntValue(),std::max(0,outputs_.getSelectedId()-1)};
        if(outputs_.getSelectedId()==2001)
        {
            config.outputStart=0;for(const auto& d:state_->devices)if(!d.input && d.backend==config.backend && d.name==config.outputDevice)config.outputChannels=std::min(32,int(d.outputs.size()))/2*2;
        }
        else if(outputs_.getSelectedId()>=1001){config.outputStart=outputs_.getSelectedId()-1001;config.outputChannels=1;}
        if(input_.getSelectedId()>1)
        {
            config.inputDevice=input_.getText().toStdString();const auto id=inputChannels_.getSelectedId();
            config.inputChannels=id>=1001?2:1;config.inputStart=std::max(0,id>=1001?id-1001:id-1);
        }
        const auto result=commands_.execute(control::ConfigureAudioDevice{std::move(config)});
        if(!result.ok())status_.setText(l10n::errorText(result.error),juce::dontSendNotification);
    };
    start_.onClick=[this]{(void)commands_.execute(control::StartAudioEngine{});};
    stop_.onClick=[this]{(void)commands_.execute(control::StopAudioEngine{});};
    scan_.onClick=[this]{(void)commands_.execute(control::RescanAudioDevices{});};
    status_.setColour(l10n::Label::textColourId,theme::text);status_.setJustificationType(juce::Justification::topLeft);
    input_.setTooltip(juce::String::fromUTF8("Eingänge werden erst mit Anwenden geöffnet. Bluetooth kann dabei in den Freisprechmodus wechseln; ggf. Mono-Ausgang und gemeinsame Rate wählen."));
    setSize(720,626);scan_.onClick();startTimerHz(5);timerCallback();
}
void AudioSettings::timerCallback()
{
    auto next=commands_.deviceState();if(!next)return;
    if(next==state_)return;
    const auto previous=state_;state_=std::move(next);
    const auto completed=previous && previous->phase==engine::DevicePhase::starting;
    if(state_->phase!=engine::DevicePhase::starting && (backend_.getNumItems()==0 || state_->requestId!=seenRequest_ || completed))
    {
        seenRequest_=state_->requestId;
        const auto current=backend_.getText().isEmpty() || completed?juce::String::fromUTF8(state_->config.backend.c_str()):backend_.getText();
        if(completed){device_.setText(juce::String::fromUTF8(state_->config.outputDevice.c_str()),juce::dontSendNotification);input_.setText(juce::String::fromUTF8(state_->config.inputDevice.c_str()),juce::dontSendNotification);}
        std::set<std::string> types;for(const auto& d:state_->devices)types.insert(d.backend);
        backend_.clear(juce::dontSendNotification);int id=1;for(const auto& type:types)backend_.addItem(juce::String::fromUTF8(type.c_str()),id++);
        backend_.setText(current,juce::dontSendNotification);if(backend_.getSelectedId()==0)backend_.setSelectedItemIndex(0,juce::dontSendNotification);
        rebuildDevices();
    }
    const auto running=state_->phase==engine::DevicePhase::running;
    status_.setText(juce::String(running?"Aktiv: ":state_->phase==engine::DevicePhase::starting?juce::String::fromUTF8("Gerät wird geöffnet... "):"Engine geschlossen. ")
        +juce::String::fromUTF8(state_->config.backend.c_str())+" / "+juce::String::fromUTF8(state_->config.outputDevice.c_str())
        +juce::String::fromUTF8("\nTatsächlich: ")+juce::String(state_->config.sampleRate,0)+" Hz / "+juce::String(state_->config.bufferSize)+" Samples | Eingang: "+juce::String(state_->config.inputChannels)
        +" Kan. | Treiberlatenz In/Out: "+juce::String(state_->inputLatencySamples)+" / "+juce::String(state_->outputLatencySamples)+" Samples\n"
        +juce::String::fromUTF8(state_->error.c_str())+juce::String::fromUTF8("\nBluetooth: Freisprechprofil kann Ausgabe/Qualität ändern. Gerätepaar und gemeinsame Rate prüfen."),juce::dontSendNotification);
    apply_.setEnabled(device_.getSelectedId()!=0 && state_->phase!=engine::DevicePhase::starting);
}
void AudioSettings::rebuildDevices()
{
    if(!state_)return;
    auto current=device_.getText();if(current.isEmpty())current=juce::String::fromUTF8(state_->config.outputDevice.c_str());
    device_.clear(juce::dontSendNotification);int id=1;
    for(const auto& d:state_->devices)if(!d.input && d.backend==backend_.getText().toStdString())device_.addItem(juce::String::fromUTF8(d.name.c_str()),id++);
    device_.setText(current,juce::dontSendNotification);if(!device_.getSelectedId())device_.setSelectedItemIndex(0,juce::dontSendNotification);
    rebuildOptions();rebuildInputs();
}
void AudioSettings::rebuildOptions()
{
    outputs_.clear(juce::dontSendNotification);rate_.clear(juce::dontSendNotification);buffer_.clear(juce::dontSendNotification);
    if(!state_)return;
    for(const auto& d:state_->devices)if(!d.input && d.backend==backend_.getText().toStdString() && d.name==device_.getText().toStdString())
    {
        for(std::size_t c=0;c+1<d.outputs.size();++c)outputs_.addItem(juce::String::fromUTF8(d.outputs[c].c_str())+" + "+juce::String::fromUTF8(d.outputs[c+1].c_str()),static_cast<int>(c)+1);
        for(std::size_t c=0;c<d.outputs.size();++c)outputs_.addItem("Mono: "+juce::String::fromUTF8(d.outputs[c].c_str()),1001+static_cast<int>(c));
        const int multi=std::min(32,int(d.outputs.size()))/2*2;if(multi>=4)outputs_.addItem(l10n::tr("audio.multi_outputs",{{"count",juce::String(multi)}}),2001);
        int id=1;for(auto rate:d.sampleRates)rate_.addItem(juce::String(rate,0),id++);
        id=1;for(auto size:d.bufferSizes)buffer_.addItem(juce::String(size),id++);
    }
    if(outputs_.getNumItems()==0)outputs_.addItem("1 + 2",1);
    outputs_.setSelectedId(state_->config.outputChannels>2?2001:state_->config.outputStart+(state_->config.outputChannels==1?1001:1),juce::dontSendNotification);if(!outputs_.getSelectedId())outputs_.setSelectedItemIndex(0,juce::dontSendNotification);
    rate_.setText(juce::String(state_->config.sampleRate>0?state_->config.sampleRate:48000,0),juce::dontSendNotification);
    buffer_.setText(juce::String(state_->config.bufferSize>0?state_->config.bufferSize:256),juce::dontSendNotification);
}
void AudioSettings::rebuildInputs()
{
    auto current=input_.getText();if(current.isEmpty() && state_)current=juce::String::fromUTF8(state_->config.inputDevice.c_str());
    input_.clear(juce::dontSendNotification);input_.addItem(l10n::tr("audio.no_input"),1);int id=2;
    if(state_)for(const auto& d:state_->devices)if(d.input && d.backend==backend_.getText().toStdString()
        && (d.separateInputsAndOutputs || d.name==device_.getText().toStdString()))input_.addItem(juce::String::fromUTF8(d.name.c_str()),id++);
    input_.setText(current,juce::dontSendNotification);if(!input_.getSelectedId())input_.setSelectedId(1,juce::dontSendNotification);
    rebuildInputChannels();
}
void AudioSettings::rebuildInputChannels()
{
    inputChannels_.clear(juce::dontSendNotification);
    if(state_ && input_.getSelectedId()>1)for(const auto& d:state_->devices)if(d.input && d.backend==backend_.getText().toStdString() && d.name==input_.getText().toStdString())
    {
        for(std::size_t c=0;c<d.inputs.size() && c<127;++c)inputChannels_.addItem("Mono: "+juce::String::fromUTF8(d.inputs[c].c_str()),static_cast<int>(c)+1);
        for(std::size_t c=0;c+1<d.inputs.size() && c<127;++c)inputChannels_.addItem("Stereo: "+juce::String::fromUTF8(d.inputs[c].c_str())+" + "+juce::String::fromUTF8(d.inputs[c+1].c_str()),1001+static_cast<int>(c));
    }
    if(state_)inputChannels_.setSelectedId(state_->config.inputStart+(state_->config.inputChannels==2?1001:1),juce::dontSendNotification);
    if(!inputChannels_.getSelectedId())inputChannels_.setSelectedItemIndex(0,juce::dontSendNotification);
    inputChannels_.setEnabled(input_.getSelectedId()>1);
    if(state_ && input_.getSelectedId()>1)
    {
        std::vector<double> rates;
        for(const auto& d:state_->devices)if(!d.input && d.backend==backend_.getText().toStdString() && d.name==device_.getText().toStdString())rates=d.sampleRates;
        for(const auto& d:state_->devices)if(d.input && d.backend==backend_.getText().toStdString() && d.name==input_.getText().toStdString())
            std::erase_if(rates,[&](double r){return std::find(d.sampleRates.begin(),d.sampleRates.end(),r)==d.sampleRates.end();});
        const auto previous=rate_.getText().getDoubleValue();rate_.clear(juce::dontSendNotification);rate_.addItem(l10n::tr("common.automatic"),1);int id=2;
        for(auto r:rates)rate_.addItem(juce::String(r,0),id++);
        if(std::find(rates.begin(),rates.end(),previous)!=rates.end())rate_.setText(juce::String(previous,0),juce::dontSendNotification);
        else rate_.setSelectedId(1,juce::dontSendNotification);
    }
}
void AudioSettings::selectPage(bool dsp)
{
    deviceTab_.setToggleState(!dsp,juce::dontSendNotification);
    dspTab_.setToggleState(dsp,juce::dontSendNotification);
    devicePage_.setVisible(!dsp);
    dspSettings_.setVisible(dsp);
}
void AudioSettings::paint(juce::Graphics& g){g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));}
void AudioSettings::resized()
{
    auto area=getLocalBounds().reduced(10);
    auto tabs=area.removeFromTop(38);
    deviceTab_.setBounds(tabs.removeFromLeft(170).reduced(2));
    dspTab_.setBounds(tabs.removeFromLeft(170).reduced(2));
    devicePage_.setBounds(area);dspSettings_.setBounds(area);
    area=devicePage_.getLocalBounds().reduced(10);
    int index=0;for(auto* box:{&backend_,&device_,&outputs_,&input_,&inputChannels_,&rate_,&buffer_})
    {auto row=area.removeFromTop(40);labels_[index++].setBounds(row.removeFromLeft(170));box->setBounds(row.reduced(0,5));}
    auto buttons=area.removeFromTop(40);for(auto* button:{&apply_,&start_,&stop_,&scan_})button->setBounds(buttons.removeFromLeft(140).reduced(3));
    status_.setBounds(area.reduced(3));
}
}
