#pragma once
#include <opendaw/AtomicSharedPtr.h>
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/DeviceController.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <filesystem>

namespace opendaw::devices
{
// Construct, request and destroy on the JUCE message/control thread, before JUCE
// shutdown and while engine is alive. Requests are bounded and processed later.
// Driver callbacks never dispatch or wait for the message thread.
class JuceAudioService final : public engine::DeviceController, private juce::AudioIODeviceCallback,
                               private juce::Timer, private juce::ChangeListener
{
public:
    explicit JuceAudioService(engine::AudioEngine&);
    // Allows a custom device backend; ownership must be transferred on the message thread.
    JuceAudioService(engine::AudioEngine&,std::unique_ptr<juce::AudioDeviceManager>);
    ~JuceAudioService() override;
    void setDspPreferenceFile(juce::File);
    bool saveDspConfiguration(engine::DspConfiguration, bool allowLiveChange) override;
    engine::DspPreferenceState dspPreferenceState() const noexcept override;
    int deviceDropouts() const noexcept override {return deviceDropouts_;}
    bool request(engine::DeviceAction,const engine::DeviceConfig& = {}) override;
    std::shared_ptr<const engine::DeviceState> state() const override {return state_.load();}
private:
    struct Request {engine::DeviceAction action;engine::DeviceConfig config;std::uint64_t id;};
    void timerCallback() override;
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void process(const Request&);
    void refresh(engine::DeviceState&,bool rescan=false);
    void scan(engine::DeviceState&,bool rescan);
    juce::String open(const engine::DeviceConfig&);
    void close();
    void refreshDspPreferences();
    void audioDeviceIOCallbackWithContext(const float* const*,int,float* const*,int,int,const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart(juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceError(const juce::String&) override {deviceError_.store(true);}
    engine::AudioEngine& engine_;
    engine::SpscRing<Request*,8> requests_;
    opendaw::AtomicSharedPtr<const engine::DeviceState> state_;
    std::shared_ptr<const engine::DeviceState> failureState_;
    std::atomic<bool> deviceError_{false}, dspPrepareDeferred_{false};
    juce::File dspPreferenceFile_;
    std::filesystem::file_time_type dspPreferenceModified_{};
    juce::Time nextDspPreferenceCheck_;
    bool dspPreferencePresent_{}, dspPreferenceValid_{};
    juce::Time nextDropoutCheck_;
    int deviceDropouts_{-1};
    engine::DspChangeState lastDspChange_{engine::DspChangeState::applied};
    engine::DspMode lastDspMode_{engine::DspMode::serial};
    unsigned lastDspWorkers_{};
    std::uint64_t nextId_{}; // Message thread only.
    bool devicesChanged_{},processing_{};
    engine::RenderFault lastFault_{engine::RenderFault::none};
    std::unique_ptr<juce::AudioDeviceManager> manager_; // Entire lifetime on message thread.
};
}
