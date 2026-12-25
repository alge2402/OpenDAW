#pragma once
#include <opendaw/control/CommandService.h>
#include <opendaw/engine/PluginProcessor.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <filesystem>
namespace opendaw::plugins
{
std::vector<std::string> defaultVst3Directories();
class Vst3Host final:public engine::PluginFactory,public control::PluginController,private juce::Timer
{
public:
    Vst3Host(std::filesystem::path data,std::filesystem::path scanner);
    ~Vst3Host() override;
    void connect(control::CommandService*);
    void closeEditors();
    void drainDisposals();
    std::shared_ptr<engine::PluginFactory> offlineFactory(bool realtimePacing=true) override;
    std::shared_ptr<engine::PluginProcessor> create(const model::PluginSlot&,double,std::string&,std::stop_token) override;
    std::shared_ptr<engine::PluginProcessor> createIndependentEffect(const model::PluginSlot&,double,std::string&,std::stop_token) override;
    std::shared_ptr<engine::PluginProcessor> existingLive(const model::PluginSlot&,double) override;
    std::shared_ptr<engine::PluginProcessor> retryLive(const model::PluginSlot&,double,std::string&,std::stop_token) override;
    std::shared_ptr<engine::PluginProcessor> createVerified(const model::PluginSlot&,double,std::string&,std::stop_token,const std::string&) override;
    control::Result instrumentIdentity(model::ObjectId,control::InstrumentPluginIdentity&) override;
    std::uint64_t vst3Instance(model::ObjectId) const override;
    control::Result inspectVst3(model::ObjectId,control::Vst3InstrumentView&) override;
    control::Result changeVst3Preset(const control::Vst3PresetChange&,control::Vst3PresetResult&,
        const control::Vst3PresetCommit&) override;
    void reservePresetSlot(const model::PluginSlot&,std::uint64_t) override;
    void releasePresetSlot(model::ObjectId) override;
    std::vector<control::PluginEntry> catalog() const override;
    std::shared_ptr<const std::vector<control::PluginEntry>> catalogSnapshot() const override;
    std::uint64_t catalogGeneration() const noexcept override;
    std::uint64_t generation() const noexcept override;
    std::string scanStatus() const override;
    control::PluginScanProgress scanProgress() const override;
    std::shared_ptr<const control::PluginLoadProgressSnapshot> loadProgress() const override;
    void loadRequested(model::ObjectId,const std::string&,std::uint64_t) override;
    void slotsChanged(const model::ProjectState&) override;
    void resetProjectSlots() override;
    void closeProjectEditors() override {closeEditors();}
    void editorQueued(model::ObjectId,bool) override;
    control::Result requestRemoteEditor(model::ObjectId,const std::string&,const std::string&) override;
    control::Result requestRemoteEditorAuthorized(model::ObjectId,const std::string&,const std::string&,const std::string&,const std::string&,control::EditorRequester={}) override;
    std::vector<control::EditorStatus> activeRemoteEditors() const override;
    control::EditorStatus remoteEditorStatus(const std::string&) const override;
    std::shared_ptr<const control::EditorFrame> remoteEditorFrame(const std::string&) const override;
    control::Result remoteEditorInput(const std::string&,const std::string&,const control::EditorInput&) override;
    void closeRemoteEditor(const std::string&) override;
    void dismissRemoteEditor(const std::string&) override;
    bool approveRemoteEditorForTest(const std::string&); // Local QA only; never exposed by RPC.
    control::Result action(const control::PluginAction&,std::uint64_t) override;
    std::vector<control::PluginStatus> statuses() const override;
    std::optional<std::uint64_t> dspStateLockConflicts() const override;
    struct DspTestCounters
    {
        model::ObjectId slot{};
        std::uint64_t stateLock{}, stateCapture{}, sampleRate{}, juceLock{}, midiRejected{},
            midiQueueFull{}, midiOutput{}, midiEventListFull{}, midiUnmapped{};
    };
    std::vector<DspTestCounters> dspTestCounters() const; // Local QA snapshot on the control owner.
    std::size_t parameterCount(model::ObjectId) const override;
    std::vector<control::PluginParameterInfo> parameters(model::ObjectId,std::size_t offset=0,std::size_t limit=model::maxPluginParameters) const override;
    std::optional<control::PluginParameterInfo> parameterInfo(model::ObjectId,const std::string&) const override;
    int parameterIndex(model::ObjectId,const std::string&) const override;
    control::Result capture(model::ObjectId,std::vector<std::uint8_t>&) override;
    control::Result capturePresetState(model::ObjectId,std::vector<std::uint8_t>&) override;
    std::vector<control::PluginWriteResult> pollWrites() override;
    void scanTimeout(std::chrono::milliseconds); // Tests/control thread; 250ms..120s.
    void scanParallelism(int);
    void serialScanPlugins(std::vector<std::string>);
    void isolatedModules(std::vector<std::string>);
    void loadTimeout(std::chrono::milliseconds); // Legacy: applies to preflight and host load.
    void preflightTimeout(std::chrono::milliseconds);
    void instanceTimeout(std::chrono::milliseconds);
    void inactivityTimeout(std::chrono::milliseconds);
    void processingBlockSize(int); // 1 for exact sample probes, 32 for normal hosting. New instances only.
    std::uint32_t activeLoadProcessId() const noexcept;
private:
    friend struct Vst3HostTestAccess;
    control::Result captureInternal(model::ObjectId,std::vector<std::uint8_t>&,bool);
    std::shared_ptr<engine::PluginProcessor> createInternal(const model::PluginSlot&,double,std::string&,std::stop_token,const std::string&,bool independent=false,bool retry=false);
    void timerCallback() override;
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
}
