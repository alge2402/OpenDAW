#pragma once
#include "LocalVst3Ipc.h"
#include "PluginPreparation.h"
#include "PreflightProtocol.h"
#include <opendaw/plugins/Vst3Block.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>
#if JUCE_LINUX
#include <sys/prctl.h>
#include <signal.h>
#endif

namespace opendaw::plugins::localVst3
{
class Worker final : private juce::Timer
{
    class Window final : public juce::DocumentWindow
    {
    public:
        Window(const juce::String& name,juce::AudioProcessorEditor* editor)
            : juce::DocumentWindow(name,juce::Colours::black,closeButton)
        {
            setUsingNativeTitleBar(true);
            setContentOwned(editor,true);
            setResizable(editor->isResizable(),false);
            centreWithSize(getWidth(),getHeight());
        }
        void closeButtonPressed() override{setVisible(false);}
    };
    class PlayHead final : public juce::AudioPlayHead
    {
    public:
        engine::PluginContext context;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo position;
            position.setBpm(context.tempo);
            position.setTimeSignature(TimeSignature{context.meter.numerator,context.meter.denominator});
            position.setPpqPosition(context.tick/model::ticksPerQuarter);
            const auto barLength=model::ticksPerBar(context.meter);
            position.setPpqPositionOfLastBarStart(std::floor(context.tick/barLength)*barLength/model::ticksPerQuarter);
            position.setTimeInSeconds(context.songSeconds);
            position.setTimeInSamples(static_cast<juce::int64>(std::llround(context.songSeconds*context.sampleRate)));
            position.setIsPlaying(context.playing);
            position.setIsLooping(context.looping);
            if(context.looping)position.setLoopPoints(LoopPoints{context.loopStartTick/model::ticksPerQuarter,context.loopEndTick/model::ticksPerQuarter});
            return position;
        }
    };
public:
    using Phase=std::function<void(const char*)>;
    Worker(const std::string& token,Mapping& mapping,std::unique_ptr<juce::AudioPluginInstance> instance,const model::PluginSlot& slot,
        double rate,bool offline,const std::filesystem::path& output,Phase phase,std::function<void()> quit,
        const std::function<bool()>& validated)
        : mapping_(mapping),plugin_(std::move(instance)),slot_(slot),phase_(std::move(phase)),quit_(std::move(quit))
    {
        auto* shared=mapping_.get();
        if(!shared || shared->version!=protocol)throw std::runtime_error("Unmatched isolation session");
        playHead_.context.sampleRate=rate;
        plugin_->setNonRealtime(offline);
        prepared_=preparePlugin(*plugin_,slot_,rate,&playHead_,phase_);
        auto metadata=juce::XmlElement("OPENDAW_ISOLATED_PLUGIN");
        metadata.setAttribute("nonce",juce::String(token));
        metadata.setAttribute("latency",prepared_.latency);
        metadata.setAttribute("quantum",static_cast<int>(prepared_.pairProcessing?minQuantum:defaultQuantum));
        metadata.setAttribute("version",plugin_->getPluginDescription().version.substring(0,64));
        for(std::size_t i=0;i<prepared_.parameters.size();++i)
        {
            const auto& item=prepared_.parameters[i];
            auto* p=metadata.createNewChildElement("PARAM");
            p->setAttribute("id",juce::String::fromUTF8(item.id.c_str()));
            p->setAttribute("name",juce::String::fromUTF8(item.name.c_str()));
            p->setAttribute("value",prepared_.desired[i]);p->setAttribute("default",item.defaultValue);
            p->setAttribute("discrete",item.discrete);p->setAttribute("automatable",item.automatable);
            p->setAttribute("steps",item.steps);
        }
        phase_("ISOLATED_PREPARE_OK");
        // Verify the exact variant that will subsequently receive streamed blocks.
        juce::AudioBuffer<float> probe(std::max(slot_.inputs,slot_.outputs),prepared_.pairProcessing?2:32);
        juce::MidiBuffer midi;
        probe.clear();
        phase_("ISOLATED_PROBE_PROCESS_BEGIN");
        plugin_->processBlock(probe,midi);
        for(int channel=0;channel<probe.getNumChannels();++channel)
            for(int offset=0;offset<probe.getNumSamples();++offset)
                if(!std::isfinite(probe.getSample(channel,offset)))throw std::runtime_error("Invalid isolated probe audio");
        if(!validated())throw std::runtime_error("Plugin triggered a host assertion during preparation");
        phase_("ISOLATED_PROBE_PROCESS_OK");
        if(!writeRegistry(output,metadata.toString().toStdString()))throw std::runtime_error("Cannot publish isolated plugin metadata");
        audio_=std::jthread([this](std::stop_token stop){render(stop);});
        shared->stage.store(Stage::prepared,std::memory_order_release);
        startTimer(25);
    }
    ~Worker()
    {
        stopTimer();
        phase_("ISOLATED_AUDIO_STOP_BEGIN");
        audio_.request_stop();
        mapping_.notifyAudioInput();
        if(audio_.joinable())audio_.join();
        phase_("ISOLATED_AUDIO_STOP_OK");
        phase_("ISOLATED_EDITOR_CLOSE_BEGIN");
        editor_.reset();
        phase_("ISOLATED_RELEASE_RESOURCES_BEGIN");
        plugin_->setPlayHead(nullptr);
        plugin_->releaseResources();
        phase_("ISOLATED_DESTROY_BEGIN");
        plugin_.reset();
        phase_("ISOLATED_DESTROY_OK");
    }

private:
    void timerCallback() override
    {
        auto& ipc=*mapping_.get();
        ++ipc.heartbeat;
        if(ipc.stop.load() || ipc.stage.load()==Stage::failed)
        {
            stopTimer();
            if(ipc.stage.load()!=Stage::failed)ipc.stage.store(Stage::stopping);
            quit_();
            return;
        }
        if(ipc.hideEditor.exchange(false) && editor_)editor_->setVisible(false);
        if(ipc.showEditor.exchange(false))
        {
            phase_("ISOLATED_EDITOR_OPEN_BEGIN");
            if(!editor_)
            {
                std::lock_guard lock(native_);
                if(auto* view=plugin_->createEditorIfNeeded())editor_=std::make_unique<Window>(plugin_->getName(),view);
            }
            if(editor_){editor_->setVisible(true);editor_->toFront(true);}
            phase_(editor_?"ISOLATED_EDITOR_OPEN_OK":"ISOLATED_EDITOR_UNAVAILABLE");
        }
        const auto request=ipc.capture.load(std::memory_order_acquire);
        if(request!=ipc.captured.load(std::memory_order_relaxed))
        {
            phase_("ISOLATED_STATE_CAPTURE_BEGIN");
            juce::MemoryBlock state;
            {
                std::lock_guard lock(native_);
                plugin_->getStateInformation(state);
            }
            const auto size=state.getSize();
            if(size<=ipc.state.size() && size)std::memcpy(ipc.state.data(),state.getData(),size);
            ipc.stateSize.store(size<=ipc.state.size()?static_cast<std::uint32_t>(size):UINT32_MAX,std::memory_order_relaxed);
            ipc.captured.store(request,std::memory_order_release);
            phase_(size<=ipc.state.size()?"ISOLATED_STATE_CAPTURE_OK":"ISOLATED_STATE_CAPTURE_TOO_LARGE");
        }
    }
    void render(std::stop_token stop) noexcept
    {
        auto& ipc=*mapping_.get();
        Input input;
        Output output;
        const auto quantum=prepared_.pairProcessing?minQuantum:defaultQuantum;
        juce::MidiBuffer midi;
        midi.ensureSize(32768);
        std::uint64_t epoch{};
        std::array<std::uint64_t,Input{}.events.size()> noteKeys{};
        try
        {
            while(!stop.stop_requested())
            {
                const auto signal=mapping_.audioInputSignal();
                if(!ipc.input.pop(input))
                {
                    mapping_.waitForAudioInput(signal);
                    continue;
                }
                if(input.epoch!=ipc.audioEpoch.load(std::memory_order_acquire)){++ipc.completed;continue;}
                std::lock_guard lock(native_);
                if(input.parameterCount>input.parameters.size() || input.eventCount>input.events.size() || input.midiBytes>input.midi.size())
                    throw std::runtime_error("Invalid isolation payload");
                const auto& parameters=plugin_->getParameters();
                if(parameters.size()!=static_cast<int>(prepared_.hostIndices.size()) ||
                    plugin_->getTotalNumInputChannels()!=slot_.inputs || plugin_->getTotalNumOutputChannels()!=slot_.outputs ||
                    plugin_->getLatencySamples()!=prepared_.latency)
                    throw std::runtime_error("Plugin requires structural reconfiguration");
                if(epoch!=input.epoch)
                {
                    playHead_.context=input.stopContext;
                    std::array<float,32> left{},right{};
                    float* channels[]{left.data(),right.data()};
                    juce::AudioBuffer<float> buffer(channels,std::max(slot_.inputs,slot_.outputs),quantum);
                    midi.clear();
                    Vst3Block block{{},true};
                    const Vst3BlockScope scope(block);
                    plugin_->processBlock(buffer,midi);
                    if(!block.processed){++ipc.completed;continue;}
                    epoch=input.epoch;
                }
                unsigned param=0,event=0;
                for(unsigned pos=0;pos<frames && input.epoch==ipc.audioEpoch.load(std::memory_order_acquire);pos+=quantum)
                {
                    playHead_.context=input.contexts[pos/quantum];
                    while(param<input.parameterCount && input.parameters[param].frame<pos+quantum)
                    {
                        const auto& item=input.parameters[param++];
                        if(item.index>=prepared_.nativeIndices.size() || !validNormalizedParameterValue(item.value))
                            throw std::runtime_error("Invalid isolated parameter");
                        parameters[prepared_.nativeIndices[item.index]]->setValue(item.value);
                    }
                    midi.clear();
                    std::size_t noteCount=0;
                    while(event<input.eventCount && input.events[event].frame<pos+quantum)
                    {
                        const auto& item=input.events[event++];
                        if(item.frame<pos || item.offset+item.size>input.midiBytes || !item.size)
                            throw std::runtime_error("Invalid isolated MIDI");
                        if(midi.addEvent(input.midi.data()+item.offset,item.size,item.frame-pos))
                            noteKeys[noteCount++]=item.noteKey;
                    }
                    float* channels[]{input.left.data()+pos,input.right.data()+pos};
                    if(slot_.inputs==1)for(unsigned i=0;i<quantum;++i)channels[0][i]=(channels[0][i]+channels[1][i])*.5f;
                    if(slot_.instrument)for(auto* channel:channels)std::fill_n(channel,quantum,0.f);
                    juce::AudioBuffer<float> buffer(channels,std::max(slot_.inputs,slot_.outputs),quantum);
                    Vst3Block block{std::span(noteKeys).first(noteCount)};
                    const Vst3BlockScope scope(block);
                    plugin_->processBlock(buffer,midi);
                    for(unsigned i=pos;i<pos+quantum;++i)
                    {
                        output.left[i]=input.left[i];
                        output.right[i]=slot_.outputs==1?output.left[i]:input.right[i];
                        if(!std::isfinite(output.left[i]) || !std::isfinite(output.right[i]))
                            throw std::runtime_error("Non-finite isolated audio");
                    }
                }
                output.block=input.block;output.epoch=input.epoch;
                if(input.epoch==ipc.audioEpoch.load(std::memory_order_acquire) && !ipc.output.push(output))
                    throw std::runtime_error("Isolated result queue overflow");
                ++ipc.completed;
            }
        }
        catch(...){ipc.stage.store(Stage::failed,std::memory_order_release);}
    }

    Mapping& mapping_;
    std::unique_ptr<juce::AudioPluginInstance> plugin_;
    model::PluginSlot slot_;
    Phase phase_;
    std::function<void()> quit_;
    PreparedPlugin prepared_;
    PlayHead playHead_;
    std::mutex native_;
    std::unique_ptr<Window> editor_;
    std::jthread audio_;
};
}
