#include <juce_audio_processors/juce_audio_processors.h>
#include <filesystem>
#include <fstream>
#include <future>
#include <cmath>

// Standalone comparison against pristine JUCE: no OpenDAW host, scanner,
// preflight protocol, watchdog, registry admission or JUCE adaptations.
class MinimalHost final:public juce::JUCEApplication,private juce::Timer,private juce::Logger
{
public:
    const juce::String getApplicationName() override{return "OpenDAWBatteryProbe";}
    const juce::String getApplicationVersion() override{return "0.8.0";}
    bool moreThanOneInstanceAllowed() override{return true;}
    void initialise(const juce::String&) override
    {
        args_=getCommandLineParameterArray();
        if(args_.size()<2 || args_.size()>3){setApplicationReturnValue(2);quit();return;}
        const auto output=std::filesystem::u8path(args_[1].toStdString());
        std::filesystem::create_directories(output);log_.open(output/"phases.txt");
        juce::Logger::setCurrentLogger(this);formats_.addFormat(std::make_unique<juce::VST3PluginFormat>());
        phase("MESSAGE_LOOP_READY");startTimer(10);
    }
    void shutdown() override
    {
        stopTimer();editor_.reset();plugin_.reset();juce::Logger::setCurrentLogger(nullptr);
    }
private:
    void phase(const char* code)
    {
        log_<<juce::Time::getMillisecondCounterHiRes()<<" "<<code
            <<" message_thread="<<juce::MessageManager::getInstance()->isThisTheMessageThread()<<std::endl;
    }
    void logMessage(const juce::String& text) override
    {
        if(text.containsIgnoreCase("Assertion failure"))assertion_=true;
        log_<<text<<std::endl;juce::Logger::outputDebugString(text);
    }
    void configure()
    {
        auto layout=plugin_->getBusesLayout();
        for(auto& bus:layout.inputBuses)bus=juce::AudioChannelSet::disabled();
        for(auto& bus:layout.outputBuses)bus=juce::AudioChannelSet::disabled();
        layout.outputBuses.getReference(0)=juce::AudioChannelSet::stereo();
        if(!plugin_->setBusesLayout(layout))throw std::runtime_error("stereo layout rejected");
        plugin_->setRateAndBufferSizeDetails(48000,128);plugin_->prepareToPlay(48000,128);
    }
    void startRender()
    {
        phase("AUDIO_MIDI_BEGIN");
        render_=std::async(std::launch::async,[this]
        {
            float peak=0;
            juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;midi.ensureSize(2048);
            for(int frame=0;frame<48000;frame+=128)
            {
                audio.clear();midi.clear();
                if(frame==0)for(int note:{36,48,60,72})midi.addEvent(juce::MidiMessage::noteOn(1,note,juce::uint8(100)),0);
                if(frame==24064)for(int note:{36,48,60,72})midi.addEvent(juce::MidiMessage::noteOff(1,note),0);
                plugin_->processBlock(audio,midi);
                for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)
                {const auto sample=audio.getSample(ch,i);if(!std::isfinite(sample))throw std::runtime_error("nonfinite audio");peak=std::max(peak,std::abs(sample));}
            }
            return peak;
        });
    }
    void create()
    {
        phase("CREATE_BEGIN");
        formats_.createPluginInstanceAsync(description_,48000,128,
            [this](std::unique_ptr<juce::AudioPluginInstance> instance,const juce::String&)
            {
                try
                {
                    JUCE_ASSERT_MESSAGE_THREAD;
                    if(!instance)throw std::runtime_error("create failed");
                    plugin_=std::move(instance);phase("CREATE_OK");
                    if(!state_.isEmpty()){phase("STATE_RESTORE_BEGIN");plugin_->setStateInformation(state_.getData(),int(state_.getSize()));phase("STATE_RESTORE_OK");}
                    configure();phase("PREPARE_OK");
                    editor_.reset(plugin_->createEditorIfNeeded());
                    if(editor_){editor_->addToDesktop(0);editor_->setVisible(true);phase("EDITOR_VISIBLE");}
                    else phase("EDITOR_UNAVAILABLE");
                    // Give the real event loop time to display and initialise the editor.
                    renderAfter_=juce::Time::getMillisecondCounterHiRes()+500;stage_=1;
                }
                catch(const std::exception& e){fail(e.what());}
            });
    }
    void fail(const char* reason){log_<<"FAILED "<<reason<<std::endl;setApplicationReturnValue(1);quit();}
    void timerCallback() override
    {
        try
        {
            JUCE_ASSERT_MESSAGE_THREAD;
            if(stage_==0)
            {
                stage_=-1;
                if(args_.size()==3)
                {
                    phase("CACHED_DESCRIPTION_BEGIN");
                    auto xml=juce::XmlDocument::parse(juce::File(args_[2]));
                    const auto* entry=xml?xml->getChildByName("ENTRY"):nullptr;
                    const auto* description=entry?entry->getChildByName("PLUGIN"):nullptr;
                    if(!description || !description_.loadFromXml(*description))throw std::runtime_error("cached description invalid");
                    phase("CACHED_DESCRIPTION_OK");
                }
                else
                {
                    phase("DISCOVERY_BEGIN");juce::OwnedArray<juce::PluginDescription> found;juce::VST3PluginFormat format;
                    format.findAllTypesForFile(found,args_[0]);
                    if(found.isEmpty())throw std::runtime_error("no classes");
                    description_=*found[0];phase("DISCOVERY_OK");
                }
                create();
            }
            else if(stage_==1 && juce::Time::getMillisecondCounterHiRes()>=renderAfter_){stage_=2;startRender();}
            else if(stage_==2 && render_.wait_for(std::chrono::milliseconds(0))==std::future_status::ready)
            {
                const auto peak=render_.get();log_<<"FINITE_AUDIO peak="<<peak<<" audible="<<(peak>1e-5f)<<std::endl;
                phase("AUDIO_MIDI_OK");editor_.reset();phase("EDITOR_CLOSED");
                if(!reloaded_)
                {
                    phase("STATE_CAPTURE_BEGIN");plugin_->getStateInformation(state_);
                    log_<<"STATE_BYTES "<<state_.getSize()<<std::endl;
                    if(state_.isEmpty())throw std::runtime_error("empty state");
                    phase("STATE_CAPTURE_OK");plugin_->releaseResources();plugin_.reset();phase("DESTROY_OK");
                    reloaded_=true;stage_=-1;create();
                }
                else
                {plugin_->releaseResources();plugin_.reset();phase("RELOADED_DESTROY_OK");phase("COMPLETED");setApplicationReturnValue(assertion_?3:0);quit();}
            }
        }
        catch(const std::exception& e){fail(e.what());}
    }
    juce::StringArray args_;std::ofstream log_;juce::AudioPluginFormatManager formats_;
    juce::PluginDescription description_;std::unique_ptr<juce::AudioPluginInstance> plugin_;
    std::unique_ptr<juce::AudioProcessorEditor> editor_;juce::MemoryBlock state_;
    std::future<float> render_;int stage_{};double renderAfter_{};bool reloaded_{},assertion_{};
};
START_JUCE_APPLICATION(MinimalHost)
