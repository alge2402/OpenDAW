#include <opendaw/devices/JuceAudioService.h>
#include <algorithm>
#include <stdexcept>
#include <opendaw/model/Diagnostics.h>

namespace opendaw::devices
{
namespace
{
bool unreliableDirectSoundBuffer(const juce::String& backend, double rate, int frames)
{
    // On the QA Realtek device, very small DirectSound blocks delivered
    // samples faster than wall time, even when the API reported zero XRuns.
    return backend == "DirectSound" && frames > 0 &&
        (frames <= 64 || (frames <= 128 && (rate == 0 || rate >= 48000)));
}

juce::String directSoundBufferError()
{
    return juce::String::fromUTF8("DirectSound: Für diese Samplerate ist der kleine Audiopuffer unzuverlässig. 256 Samples oder mehr bzw. WASAPI wählen.");
}

std::filesystem::file_time_type preferenceWriteTime(const juce::File& file)
{
    const auto name=file.getFullPathName();
    std::error_code error;
    const auto utf8=reinterpret_cast<const char8_t*>(name.toRawUTF8());
    return std::filesystem::last_write_time(std::filesystem::path(utf8),error);
}
}

JuceAudioService::JuceAudioService(engine::AudioEngine& engine):JuceAudioService(engine,{}) {}
JuceAudioService::JuceAudioService(engine::AudioEngine& engine,std::unique_ptr<juce::AudioDeviceManager> manager):engine_(engine)
{
    // Check before creating the manager: its MIDI connection is message-thread bound
    // even when no MIDI inputs or outputs have been enabled.
    auto* messages=juce::MessageManager::getInstanceWithoutCreating();
    if(!messages || !messages->isThisTheMessageThread())
    {
        diagnostics::record("audio","THREAD_VIOLATION","construct");
        throw std::logic_error("JuceAudioService requires the JUCE message thread");
    }
    state_.store(std::make_shared<engine::DeviceState>());
    auto failure=std::make_shared<engine::DeviceState>();failure->phase=engine::DevicePhase::failed;
    failure->error=std::string("Audio-Geräteverwaltung fehlgeschlagen (Speicher oder Treiber)");failureState_=std::move(failure);
    manager_=manager?std::move(manager):std::make_unique<juce::AudioDeviceManager>();
    manager_->addChangeListener(this);
    startTimer(5);
}
JuceAudioService::~JuceAudioService()
{
    JUCE_ASSERT_MESSAGE_THREAD;
    // Timer and ChangeBroadcaster unregister their pending deliveries. No queued
    // lambda borrows this, and no worker can be waiting for this thread at shutdown.
    stopTimer();manager_->removeChangeListener(this);
    close();manager_.reset();
    Request* item=nullptr;while(requests_.pop(item))delete item;
}
bool JuceAudioService::request(engine::DeviceAction action,const engine::DeviceConfig& config)
{
    auto* messages=juce::MessageManager::getInstanceWithoutCreating();
    if(!messages || !messages->isThisTheMessageThread()){diagnostics::record("audio","THREAD_VIOLATION","request");return false;}
    try
    {
        auto job=std::make_unique<Request>(Request{action,config,++nextId_});
        if(!requests_.push(job.get()))return false;
        job.release();return true;
    }
    catch(const std::exception&){diagnostics::record("audio","REQUEST_EXCEPTION");return false;}
    catch(...){diagnostics::record("audio","REQUEST_UNKNOWN_EXCEPTION");return false;}
}
void JuceAudioService::close()
{
    JUCE_ASSERT_MESSAGE_THREAD;
    // removeAudioCallback synchronises with any in-flight render. Only then may
    // suspend touch the engine's render-consumer state or the engine be destroyed.
    manager_->removeAudioCallback(this);manager_->closeAudioDevice();engine_.suspend();
    deviceError_.store(false);dspPrepareDeferred_.store(false);
    deviceDropouts_=-1;nextDropoutCheck_={};
}
juce::String JuceAudioService::open(const engine::DeviceConfig& config)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    if(unreliableDirectSoundBuffer(juce::String::fromUTF8(config.backend.c_str()),config.sampleRate,config.bufferSize))
        return directSoundBufferError();
    close();deviceError_.store(false);
    if(config.backend.empty() && config.outputDevice.empty())
    {
        const auto error=manager_->initialise(0,2,nullptr,true);if(error.isNotEmpty())return error;
    }
    else
    {
        juce::AudioIODeviceType* selected=nullptr;
        for(auto* type:manager_->getAvailableDeviceTypes())if(type->getTypeName().toStdString()==config.backend)selected=type;
        if(!selected)return juce::String::fromUTF8("Audio-Backend nicht verfügbar");
        selected->scanForDevices();
        if(!selected->getDeviceNames(false).contains(juce::String::fromUTF8(config.outputDevice.c_str())))return juce::String::fromUTF8("Audio-Ausgang nicht verfügbar");
        if(config.inputChannels>0)
        {
            if(!selected->getDeviceNames(true).contains(juce::String::fromUTF8(config.inputDevice.c_str())))return juce::String::fromUTF8("Audio-Eingang nicht verfügbar");
            if(!selected->hasSeparateInputsAndOutputs() && config.inputDevice!=config.outputDevice)return juce::String::fromUTF8("Dieses Backend verwendet Ein- und Ausgang desselben Interfaces. Bitte dasselbe Gerät wählen.");
            // Probe the requested pair without opening it. Separate endpoints are
            // a backend capability, not permission to aggregate arbitrary drivers.
            std::unique_ptr<juce::AudioIODevice> pair(selected->createDevice(juce::String::fromUTF8(config.outputDevice.c_str()),juce::String::fromUTF8(config.inputDevice.c_str())));
            if(!pair)return juce::String::fromUTF8("Ein-/Ausgangskombination vom Backend nicht unterstützt. Anderen Ausgang oder gemeinsame Samplerate wählen.");
        }
        manager_->setCurrentAudioDeviceType(selected->getTypeName(),true);
    }
    auto setup=manager_->getAudioDeviceSetup();
    if(!config.outputDevice.empty())setup.outputDeviceName=juce::String::fromUTF8(config.outputDevice.c_str());
    setup.inputDeviceName=config.inputChannels>0?juce::String::fromUTF8(config.inputDevice.c_str()):juce::String();setup.inputChannels.clear();setup.useDefaultInputChannels=false;
    if(config.inputChannels>0)setup.inputChannels.setRange(config.inputStart,config.inputChannels,true);
    setup.useDefaultOutputChannels=false;setup.outputChannels.clear();setup.outputChannels.setRange(config.outputStart,config.outputChannels,true);
    if(config.sampleRate>0)setup.sampleRate=config.sampleRate;
    if(config.bufferSize>0)setup.bufferSize=config.bufferSize;
    if(auto error=manager_->setAudioDeviceSetup(setup,true);error.isNotEmpty())return juce::String::fromUTF8("Ein-/Ausgang konnte nicht geöffnet werden: ")+error+juce::String::fromUTF8(". Backend, gemeinsame Samplerate und Bluetooth-Freisprechprofil prüfen.");
    auto* device=manager_->getCurrentAudioDevice();
    if(device && unreliableDirectSoundBuffer(manager_->getCurrentAudioDeviceType(),device->getCurrentSampleRate(),device->getCurrentBufferSizeSamples()))
        return directSoundBufferError();
    if(!device || device->getActiveOutputChannels().countNumberOfSetBits()!=config.outputChannels
        || device->getOutputChannelNames().size()<config.outputStart+config.outputChannels)return juce::String::fromUTF8("Gewählte Ausgangskanäle nicht verfügbar (ggf. Mono wählen)");
    if(device->getActiveInputChannels().countNumberOfSetBits()!=config.inputChannels)return juce::String::fromUTF8("Gewählte Eingangskanäle nicht verfügbar");
    manager_->addAudioCallback(this);return {};
}
void JuceAudioService::scan(engine::DeviceState& state,bool rescan)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    auto previous=std::move(state.devices);
    state.devices.clear();
    for(auto* type:manager_->getAvailableDeviceTypes())
    {
        if(rescan)type->scanForDevices();
        for(bool input:{false,true})for(const auto& name:type->getDeviceNames(input))
        {
            if(state.devices.size()>=64)return;
            const auto cached=std::find_if(previous.begin(),previous.end(),[&](const auto& item)
                {return item.backend==type->getTypeName().toStdString() && item.name==name.toStdString() && item.input==input;});
            // Start/stop/rate and MIDI notifications also reach this listener.
            // Reuse capabilities for known devices; explicit rescans refresh them.
            if(!rescan && cached!=previous.end()){state.devices.push_back(std::move(*cached));continue;}
            engine::DeviceDescription description{type->getTypeName().toStdString(),name.toStdString(),{},{},{}};
            description.input=input;description.separateInputsAndOutputs=type->hasSeparateInputsAndOutputs();
            std::unique_ptr<juce::AudioIODevice> probe(type->createDevice(input?juce::String():name,input?name:juce::String()));
            if(probe)
            {
                for(const auto& channel:probe->getOutputChannelNames())description.outputs.push_back(channel.toStdString());
                for(const auto& channel:probe->getInputChannelNames())description.inputs.push_back(channel.toStdString());
                for(auto rate:probe->getAvailableSampleRates())description.sampleRates.push_back(rate);
                for(auto size:probe->getAvailableBufferSizes())description.bufferSizes.push_back(size);
            }
            state.devices.push_back(std::move(description));
        }
    }
}
void JuceAudioService::refresh(engine::DeviceState& next,bool rescan)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    if(next.phase!=engine::DevicePhase::running)next.activeOutputs.clear();
    if(next.phase==engine::DevicePhase::running)
    {
        auto* device=manager_->getCurrentAudioDevice();
        if(device && device->isOpen() && device->isPlaying())
        {
            const auto setup=manager_->getAudioDeviceSetup();
            next.config={manager_->getCurrentAudioDeviceType().toStdString(),setup.outputDeviceName.toStdString(),
                device->getCurrentSampleRate(),device->getCurrentBufferSizeSamples(),setup.outputChannels.findNextSetBit(0),setup.inputDeviceName.toStdString(),
                std::max(0,setup.inputChannels.findNextSetBit(0)),device->getActiveInputChannels().countNumberOfSetBits(),device->getActiveOutputChannels().countNumberOfSetBits()};
            next.activeInputs.clear();const auto names=device->getInputChannelNames();const auto active=device->getActiveInputChannels();
            for(int i=0;i<names.size();++i)if(active[i])next.activeInputs.push_back(names[i].toStdString());
            next.activeOutputs.clear();const auto outputNames=device->getOutputChannelNames();const auto activeOutputs=device->getActiveOutputChannels();
            for(int i=0;i<outputNames.size();++i)if(activeOutputs[i])next.activeOutputs.push_back(outputNames[i].toStdString());
            next.inputLatencySamples=device->getInputLatencyInSamples();next.outputLatencySamples=device->getOutputLatencyInSamples();
        }
        else
        {
            close();next.phase=engine::DevicePhase::failed;
            next.error=std::string("Audiogerät wurde getrennt oder meldet einen Fehler");
        }
    }
    scan(next,rescan);
}
void JuceAudioService::changeListenerCallback(juce::ChangeBroadcaster*)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    devicesChanged_=true; // Includes native hotplug/default-device/rate changes.
}
void JuceAudioService::process(const Request& job)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    diagnostics::GuiOperation guiOperation("AUDIO_DEVICE_REQUEST",0,{},true);
    auto next=std::make_shared<engine::DeviceState>(*state());next->requestId=job.id;next->error.clear();
    if(job.action==engine::DeviceAction::stop){close();next->phase=engine::DevicePhase::closed;}
    else if(job.action==engine::DeviceAction::rescan)refresh(*next,true);
    else
    {
        next->phase=engine::DevicePhase::starting;state_.store(std::make_shared<engine::DeviceState>(*next));
        const auto config=job.action==engine::DeviceAction::configure?job.config:next->config;
        const auto error=open(config);
        if(error.isNotEmpty()){close();next->phase=engine::DevicePhase::failed;next->error=error.toStdString();diagnostics::record("audio","DEVICE_OPEN_FAILED");}
        else next->phase=engine::DevicePhase::running;
        refresh(*next,true);
    }
    state_.store(std::move(next));
}
void JuceAudioService::setDspPreferenceFile(juce::File file)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    dspPreferenceFile_=std::move(file);
    dspPreferenceModified_={};
    nextDspPreferenceCheck_={};
    dspPreferencePresent_=dspPreferenceValid_=false;
    refreshDspPreferences();
}

engine::DspPreferenceState JuceAudioService::dspPreferenceState() const noexcept
{
    using enum engine::DspPreferenceState;
    if (dspPreferenceFile_==juce::File{}) return unavailable;
    return dspPreferencePresent_?(dspPreferenceValid_?saved:invalid):defaults;
}

bool JuceAudioService::saveDspConfiguration(engine::DspConfiguration config,bool allowLiveChange)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    if (dspPreferenceFile_ == juce::File{} || dspPreferenceFile_.getParentDirectory().createDirectory().failed())
        return false;
    config=engine_.validateDspConfiguration(config);
    const auto mode=[](engine::DspMode value)
    {
        switch(value)
        {
            case engine::DspMode::automatic: return "AUTO";
            case engine::DspMode::manual: return "MANUAL";
            case engine::DspMode::serial: return "SERIAL";
        }
        return "SERIAL";
    };
    auto json=juce::var(new juce::DynamicObject);
    auto& object=*json.getDynamicObject();
    object.setProperty("version",1);
    object.setProperty("realtime_mode",mode(config.realtime.mode));
    object.setProperty("offline_mode",mode(config.offline.mode));
    object.setProperty("realtime_workers",static_cast<int>(std::max(1u,config.realtime.manualWorkers)));
    object.setProperty("offline_workers",static_cast<int>(std::max(1u,config.offline.manualWorkers)));
    object.setProperty("audio_tracks",config.categories.audioTracks);
    object.setProperty("sampler",config.categories.sampler);
    object.setProperty("soundfont",config.categories.soundFont);
    object.setProperty("vsti",config.categories.vst3Instruments);
    object.setProperty("vst_fx",config.categories.vst3Effects);
    object.setProperty("allow_live_change",allowLiveChange);
    juce::TemporaryFile staging(dspPreferenceFile_);
    if (!staging.getFile().replaceWithText(juce::JSON::toString(json)) || !staging.overwriteTargetFileWithTemporary())
        return false;
    dspPreferencePresent_=dspPreferenceValid_=true;
    dspPreferenceModified_=preferenceWriteTime(dspPreferenceFile_);
    engine_.configureDsp(config,allowLiveChange);
    return true;
}

void JuceAudioService::refreshDspPreferences()
{
    const auto now=juce::Time::getCurrentTime();
    if (dspPreferenceFile_ == juce::File{} || now < nextDspPreferenceCheck_)
        return;
    nextDspPreferenceCheck_=now+juce::RelativeTime::seconds(1);
    const auto exists=dspPreferenceFile_.existsAsFile();
    const auto modified=preferenceWriteTime(dspPreferenceFile_);
    if (exists == dspPreferencePresent_ && modified == dspPreferenceModified_)
        return;
    dspPreferencePresent_=exists;
    dspPreferenceValid_=false;
    dspPreferenceModified_=modified;
    if (!exists)
    {
        engine_.configureDsp({});
        return;
    }
    const auto invalid=[] { diagnostics::record("audio","DSP_PREFERENCES_INVALID"); };
    if (dspPreferenceFile_.getSize()>4096)
    {
        invalid();
        return;
    }
    const auto json=juce::JSON::parse(dspPreferenceFile_.loadFileAsString());
    if (!json.isObject() || !json["version"].isInt() || int(json["version"])!=1)
    {
        invalid();
        return;
    }
    engine::DspConfiguration config;
    auto readMode=[&](const char* modeKey, const char* workersKey, engine::DspModeConfig& value)
    {
        const auto mode=json[modeKey];
        const auto workers=json[workersKey];
        if (!mode.isVoid())
        {
            if (mode=="SERIAL") value.mode=engine::DspMode::serial;
            else if (mode=="AUTO") value.mode=engine::DspMode::automatic;
            else if (mode=="MANUAL") value.mode=engine::DspMode::manual;
            else return false;
        }
        if (!workers.isVoid())
        {
            if (!workers.isInt() || int(workers)<1) return false;
            value.manualWorkers=static_cast<unsigned>(int(workers));
        }
        return true;
    };
    auto readBool=[&](const char* key, bool& value)
    {
        const auto entry=json[key];
        if (entry.isVoid()) return true;
        if (!entry.isBool()) return false;
        value=bool(entry);
        return true;
    };
    bool allowLive=false;
    auto& categories=config.categories;
    if (!readMode("realtime_mode","realtime_workers",config.realtime) ||
        !readMode("offline_mode","offline_workers",config.offline) ||
        !readBool("audio_tracks",categories.audioTracks) || !readBool("sampler",categories.sampler) ||
        !readBool("soundfont",categories.soundFont) || !readBool("vsti",categories.vst3Instruments) ||
        !readBool("vst_fx",categories.vst3Effects) || !readBool("allow_live_change",allowLive))
    {
        invalid();
        return;
    }
    dspPreferenceValid_=true;
    engine_.configureDsp(config,allowLive);
}

void JuceAudioService::timerCallback()
{
    JUCE_ASSERT_MESSAGE_THREAD;
    diagnostics::GuiOperation guiOperation("AUDIO_DEVICE_TIMER");
    if(processing_)return; // Also guard against a driver's nested message loop.
    const juce::ScopedValueSetter<bool> processing(processing_,true);
    try
    {
        refreshDspPreferences();
        engine_.serviceDspConfiguration();
        const auto dsp=engine_.dspStatus();
        if (dsp.change!=lastDspChange_ || dsp.appliedMode!=lastDspMode_ || dsp.effectiveWorkers!=lastDspWorkers_)
        {
            lastDspChange_=dsp.change;lastDspMode_=dsp.appliedMode;lastDspWorkers_=dsp.effectiveWorkers;
            const auto code=[&] {
                switch (dsp.change)
                {
                    case engine::DspChangeState::awaitingStop: return "DSP_AWAITING_STOP";
                    case engine::DspChangeState::awaitingWorker: return "DSP_AWAITING_WORKER";
                    case engine::DspChangeState::poolUnavailable: return "DSP_POOL_UNAVAILABLE";
                    case engine::DspChangeState::deadlineMiss: return "DSP_DEADLINE";
                    case engine::DspChangeState::suspended: return "DSP_POOL_SUSPENDED";
                    case engine::DspChangeState::pending: return "DSP_PENDING";
                    case engine::DspChangeState::applied: return "DSP_APPLIED";
                }
                return "DSP_UNKNOWN";
            }();
            const auto mode=dsp.appliedMode==engine::DspMode::manual ? "MANUAL" :
                dsp.appliedMode==engine::DspMode::automatic ? "AUTO" : "SERIAL";
            diagnostics::record("audio",code,std::string(mode)+" "+std::to_string(dsp.effectiveWorkers));
        }
        if (dspPrepareDeferred_.load() && dsp.change!=engine::DspChangeState::awaitingWorker)
        {
            manager_->removeAudioCallback(this);
            manager_->addAudioCallback(this);
        }
        const auto fault=engine_.telemetry().fault;
        if(fault!=lastFault_){lastFault_=fault;if(fault!=engine::RenderFault::none)diagnostics::record("engine","RENDER_FAULT",std::to_string(static_cast<int>(fault)));}
        // Some JUCE backends/adapters do not forward audioDeviceError. Detect a
        // silently stopped/closed device as well, without waiting for a notification.
        auto* device=manager_->getCurrentAudioDevice();
        const auto now=juce::Time::getCurrentTime();
        if (now>=nextDropoutCheck_)
        {
            nextDropoutCheck_=now+juce::RelativeTime::milliseconds(200);
            // AudioDeviceManager mixes the driver value with a software
            // callback overrun estimate. Use only the backend's counter here.
            deviceDropouts_=device && state()->phase==engine::DevicePhase::running ? device->getXRunCount() : -1;
        }
        const bool lost=state()->phase==engine::DevicePhase::running
            && (!device || !device->isOpen() || !device->isPlaying());
        if(deviceError_.exchange(false) || lost)
        {
            diagnostics::record("audio","DEVICE_LOST",lost?"stopped":"driver_error");
            close();auto failed=std::make_shared<engine::DeviceState>(*state());
            failed->phase=engine::DevicePhase::failed;failed->error=std::string("Audiogerät wurde getrennt oder meldet einen Fehler");state_.store(std::move(failed));
        }
        if(std::exchange(devicesChanged_,false))
        {
            auto next=std::make_shared<engine::DeviceState>(*state());refresh(*next);state_.store(std::move(next));
        }
        Request* raw=nullptr;
        // One operation per tick keeps the queue bounded without draining forever.
        if(requests_.pop(raw)){const std::unique_ptr<Request> job(raw);process(*job);}
    }
    catch(const std::exception&){close();state_.store(failureState_);diagnostics::record("audio","DEVICE_EXCEPTION");}
    catch(...){close();state_.store(failureState_);diagnostics::record("audio","DEVICE_UNKNOWN_EXCEPTION");}
}
void JuceAudioService::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    const auto frames=static_cast<unsigned>(std::max(0,device->getCurrentBufferSizeSamples()));
    const auto prepared=engine_.prepare(device->getCurrentSampleRate(),frames);
    dspPrepareDeferred_.store(!prepared);
    if (!prepared)
        return;
    engine_.setAudioInputCount(static_cast<unsigned>(device->getActiveInputChannels().countNumberOfSetBits()));
    engine_.setAudioOutputCount(static_cast<unsigned>(device->getActiveOutputChannels().countNumberOfSetBits()),true);
}
void JuceAudioService::audioDeviceStopped(){engine_.suspend();}
void JuceAudioService::audioDeviceIOCallbackWithContext(const float* const* inputs,int inputCount,float* const* outputs,int channels,int samples,const juce::AudioIODeviceCallbackContext&)
{
    const auto begin=engine::AudioEngine::transportMicroseconds();
    engine_.renderOutputs(outputs,channels,samples,inputs,inputCount);
    const auto elapsed=engine::AudioEngine::transportMicroseconds()-begin;
    engine_.recordDeviceCallback(elapsed,unsigned(std::max(0,samples)),begin);
    auto& stream=engine_.clusterStream();
    if(stream.qaTraceEnabled() && samples>0 && outputs)
    {
        float peak=0;
        for(int channel=0;channel<channels;++channel)if(const auto* output=outputs[channel])
            for(int frame=0;frame<samples;++frame)peak=std::max(peak,std::abs(output[frame]));
        const auto rate=engine_.telemetry().sampleRate;
        stream.traceCallback(engine::QaAudioTraceEntry::Stage::device,begin,unsigned(samples),
            unsigned(elapsed),rate>0?unsigned(samples*1000000.0/rate):0,peak,unsigned(channels));
    }
}
}
