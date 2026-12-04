#pragma once
#include <opendaw/AtomicSharedPtr.h>
#include <opendaw/engine/ControlPreview.h>
#include <opendaw/engine/AudioRecorder.h>
#include <opendaw/engine/MixerState.h>
#include <opendaw/engine/RenderGraph.h>
#include <opendaw/engine/SpscRing.h>
#include <opendaw/engine/MidiSink.h>
#include <opendaw/engine/KeyboardArranger.h>
#include <opendaw/engine/Session.h>
#include <opendaw/engine/ClusterStream.h>
#include <atomic>
#include <chrono>
#include <span>
#include <thread>
#include <mutex>

namespace opendaw::engine
{
class DjEngine;
struct SignalProbe;
enum class RenderFault {none,invalidBuffer,eventOverload,graphFailure};
struct EngineTelemetry
{
    bool prepared{},playing{};
    double sampleRate{},positionTicks{};
    float peakLeft{},peakRight{};
    std::uint64_t activeRevision{},voiceSteals{},droppedMidiRecords{};
    std::size_t activeVoices{};
    RenderFault fault{};
    std::uint64_t unhandledMidiEvents{},droppedEventRecords{},fontFallbackStarts{};
};
struct DeviceCallbackStats {std::uint64_t calls{},lastUs{},maxUs{},deadlineMisses{};unsigned frames{};};
struct ScheduledTransport
{
    std::uint64_t epoch{},sequence{},atMicroseconds{};
    double tick{};bool playing{},suspendLoop{};
};
struct TransportTiming
{
    std::uint64_t appliedSequence{},lateActions{},cancelledActions{},positionMicroseconds{};
    double maxLatenessUs{},positionTicks{};
};
struct BuildStatus {std::uint64_t revision{},serial{};bool building{};std::string error;std::size_t midiWithoutSynthEffect{};std::vector<instruments::FontCatalog> fonts;std::vector<std::string> warnings;bool staged{};std::vector<SamplerInfo> samplers;std::vector<AudioClipInfo> audioClips;GraphReadiness readiness;};
struct MidiRecord
{
    std::uint64_t sampleFrame{};model::ObjectId noteId{};
    std::uint8_t pitch{},velocity{},channel{};bool on{};
};

// Raw input capture; independent from the diagnostic playback MIDI queues.
struct MidiInputRecord
{
    double tick{}, elapsedSeconds{};
    std::uint8_t status{},first{},second{};
};
enum class AuditionState {idle,playing,engineUnavailable,instrumentUnavailable,invalidTrack,muted,sustainActive,pitchOutOfRange,noteOccupied,queueFull};

// One render consumer. prepare()/destruction require a detached, quiescent device.
class AudioEngine final
{
public:
    // Independent hardware route. Processing engines retain local output by default.
    // GUI workers choose Automatic: local in Off, network only in Live/Render.
    void setWorkerAudioOutput(int mode) noexcept{workerAudioOutput_.store(mode,std::memory_order_relaxed);}
    void setModelOnly() noexcept{modelOnly_.store(true,std::memory_order_relaxed);}
    explicit AudioEngine(StreamingConfig = defaultStreamingConfig());
    std::shared_ptr<StreamingCache> streamingCache() const {return streaming_;} // Non-RT only.
    DjEngine& dj(); // Lazy creation on the control owner, never the audio thread.
    DjEngine* djIfCreated() const noexcept{return djPublished_.load(std::memory_order_acquire);}
    bool djActive() const noexcept;
    StreamingStats samplerStreamingStats() const noexcept{return streaming_->statistics();}
    ~AudioEngine();
    void shutdown(); // Detached, control thread. Idempotent; drains graphs before GUI teardown.
    std::shared_ptr<PluginFactory> offlinePluginFactory(bool realtimePacing=true){const auto factory=pluginFactory_.load();return factory?factory->offlineFactory(realtimePacing):nullptr;}
    // Detached, single-consumer offline engine only; same render() implementation.
    bool installOfflineGraph(std::unique_ptr<RenderGraph>);
    bool attachOfflineSignalProbe(SignalProbe*) noexcept;
    bool seekOffline(double tick) noexcept; // Detached offline consumer, fractional sample-accurate origin.
    ClusterStream& clusterStream() noexcept{return *clusterStream_;}
    bool warmOfflineBlock(int samples,std::stop_token);
    void setOfflineEnd(model::Tick tick) noexcept{offlineEnd_=tick;offlineEnded_=false;}
    bool offlinePluginsHealthy() const noexcept;
    int outputLatency() const noexcept{return publishedOutputLatency_.load(std::memory_order_acquire);}
    void setPluginFactory(std::shared_ptr<PluginFactory>);
    AudioEngine(const AudioEngine&)=delete;
    AudioEngine& operator=(const AudioEngine&)=delete;
    bool prepare(double sampleRate) noexcept;
    void suspend() noexcept;
    void setPlaying(bool) noexcept;
    void setMetronome(bool value) noexcept{metronome_.store(value,std::memory_order_relaxed);}
    void setMetronomeLocalOutput(bool value) noexcept{metronomeOutput_.store(value,std::memory_order_relaxed);}
    bool metronomeEnabled() const noexcept{return metronome_.load(std::memory_order_relaxed);}
    bool metronomeLocalOutput() const noexcept{return metronomeOutput_.load(std::memory_order_relaxed);}
    std::uint64_t transportDiscontinuity() const noexcept{return transportDiscontinuity_.load(std::memory_order_relaxed);}

    void setProjectBarrier(bool value) noexcept;
    bool projectBarrier() const noexcept{return projectBarrier_.load(std::memory_order_acquire);}
    void suspendLoopForCapture(bool value) noexcept{captureLoopSuspended_.store(value,std::memory_order_release);}
    bool isPlaying() const noexcept{return playing_.load(std::memory_order_relaxed);}
    bool seek(model::Tick) noexcept;
    static std::uint64_t transportMicroseconds() noexcept;
    bool scheduleTransport(ScheduledTransport) noexcept; // One control producer.
    void cancelScheduledTransport() noexcept;
    TransportTiming transportTiming() const noexcept;
    bool canScheduleTransport() const noexcept{return scheduledTransport_.canPush();}
    void captureNotBefore(std::uint64_t at) noexcept{captureStartUs_.store(at,std::memory_order_release);}
    bool submitProject(std::shared_ptr<const model::ProjectState>,std::uint64_t,PreparedAsset={}) noexcept;
    EngineTelemetry telemetry() const noexcept;
    void recordDeviceCallback(std::uint64_t elapsedUs,unsigned frames) noexcept;
    DeviceCallbackStats deviceCallbackStats() const noexcept;
    std::shared_ptr<const BuildStatus> buildStatus() const {return buildStatus_.load();} // Non-RT only.
    // Presets prepare a separate graph; no model or render change until publication.
    bool stageSamplerPreset(std::shared_ptr<const model::ProjectState>,std::uint64_t,model::ObjectId track);
    bool stageInstrumentPreset(std::shared_ptr<const model::ProjectState>,std::uint64_t,model::ObjectId,const std::string&);
    bool publishInstrumentPreset(std::uint64_t);
    bool instrumentPresetPreparationPending() const {const auto p=presetPending_.load();return p && p->load();}
    void cancelInstrumentPreset();
    bool waitForGraph(std::uint64_t,std::chrono::milliseconds timeout=std::chrono::seconds(3),std::stop_token stop={}) const; // Detached/offline owners only.
    void cancelGraphBuild() noexcept; // Control/offline owner; never the audio callback.
    std::size_t drainMidi(std::span<MidiRecord>) noexcept; // Single non-RT consumer; diagnostic only.
    std::size_t drainMidiEvents(std::span<MidiEventRecord>) noexcept;
    bool setMidiSink(MidiSink* sink) noexcept {if(prepared_.load())return false;sink_=sink;return true;} // Detached/quiescent consumer only.
    std::uint64_t launch(LaunchAction,model::ObjectId,std::uint64_t,model::LaunchQuantization) noexcept;
    SessionStatus sessionStatus() const noexcept;
    std::uint64_t sessionGeneration() const noexcept;
    void resetPlaybackToArranger() noexcept{resetArranger_.store(true,std::memory_order_release);}
    LiveTrackState liveTrack(std::size_t index) const noexcept;
    bool mixerGesture(const AutomationGesture&) noexcept;
    bool controlPreview(const ControlPreview&) noexcept;
    // Private offline worker engine only. Call on the same thread as render().
    struct OfflineTrackMixer
    {
        model::ObjectId track{};
        model::MixerState mix;
        std::array<model::AutomationCurve,3> automation;
    };
    void setOfflineTrackMixer(std::shared_ptr<const OfflineTrackMixer> mixer) noexcept
    {if(offlineOutput_)offlineMixer_=std::move(mixer);}
    void cancelAutomationThrough(std::uint64_t) noexcept;
    std::size_t drainAutomationWrites(std::span<AutomationWriteRecord>) noexcept;
    std::uint64_t droppedAutomationWrites() const noexcept;
    std::uint64_t mixerGeneration() const noexcept;
    std::size_t mixerChannelCount() const noexcept;
    bool mixerChannel(std::size_t,MixerChannelState&) const noexcept;
    void render(float* left,float* right,int samples) noexcept;
    void render(float* left,float* right,int samples,const float* const* inputs,int inputCount) noexcept;
    // Shared device callback, compact active outputs, independent DJ cue pairs.
    void renderOutputs(float* const* outputs,int outputCount,int samples,const float* const* inputs=nullptr,int inputCount=0) noexcept;
    void setAudioOutputCount(unsigned,bool running) noexcept;
    AudioRecorder& audioRecorder() noexcept{return audioRecorder_;}
    void setAudioInputCount(unsigned n) noexcept{audioInputCount_.store(n);}
    unsigned audioInputCount() const noexcept{return audioInputCount_.load();}
    void setAudioInputRoute(model::ObjectId track,unsigned first,unsigned channels,bool monitor) noexcept
    {audioInputRoute_.store((first&127)|((channels&3)<<8)|(monitor?1024:0));audioInputTrack_.store(track);}
    std::array<float,2> audioInputPeaks() const noexcept{return {inputPeakL_.load(),inputPeakR_.load()};}
    // Multiple non-audio producers; bounded queue, no lock on the render thread.
    // source 0 = virtual keyboard, 1 = selected physical input.
    bool sendLiveMidi(model::ObjectId,std::uint8_t status,std::uint8_t first,std::uint8_t second,std::uint8_t source=0,double inputAgeSeconds=0) noexcept;
    // Control-owner preview, independent of capture, keyboard splits and hardware input.
    bool auditionNote(model::ObjectId,int pitch,int velocity,int channel=1) noexcept;
    void stopAudition() noexcept;
    AuditionState auditionState() const noexcept;
    // Standalone SoundFont editor bus. Prepared synths are retired off the callback.
    bool setInstrumentPreview(std::shared_ptr<instruments::SoundFontSynth>,bool preserveMidiCapture=false);
    bool sendInstrumentPreviewMidi(std::uint8_t status,std::uint8_t first,std::uint8_t second,std::uint8_t source=0) noexcept;
    void stopInstrumentPreview() noexcept;
    bool setInstrumentPreviewCapture(bool) noexcept;
    bool instrumentPreviewCapture() const noexcept;
    bool instrumentPreviewReady() const noexcept;
    void collectInstrumentPreviewGarbage();
    bool requestArranger(ArrangerRequest) noexcept;
    ArrangerStatus arrangerStatus() const noexcept;
    std::size_t drainArrangerTake(std::span<ArrangerRecord>) noexcept;
    unsigned keyboardInputSerial() const noexcept;
    int keyboardInputNote() const noexcept;
    bool keyboardKeyDown(int) const noexcept;
    unsigned keyboardZoneActivity(std::size_t) const noexcept;
    void panicLiveMidi() noexcept { livePanic_.fetch_add(1,std::memory_order_release);stopInstrumentPreview(); }
    // Control-thread lifecycle; callback producer uses try_lock only.
    bool beginMidiCapture(model::ObjectId track,std::uint8_t source) noexcept;
    void endMidiCapture() noexcept;
    std::size_t drainMidiCapture(std::span<MidiInputRecord>) noexcept;
    bool midiCaptureFailed() const noexcept;
    MidiInputRecord midiCapturePosition() const noexcept;
private:
    std::atomic<int> workerAudioOutput_{1};
    std::atomic<bool> metronome_{false},metronomeOutput_{false};
    std::atomic<std::uint64_t> transportDiscontinuity_{};
    double clickTick_{-1},clickAge_{1},clickFrequency_{1000};
    model::Tick clickBeat_{-1},clickMeterTick_{-1};
    float metronomeSample() noexcept;

    std::atomic<bool> modelOnly_{false};
    std::atomic<bool> projectBarrier_{false};bool projectBarrierSeen_{};
    struct InstrumentPreviewRuntime;
    std::unique_ptr<InstrumentPreviewRuntime> instrumentPreview_;
    void receiveInstrumentPreview() noexcept;
    std::array<float,2> renderInstrumentPreview() noexcept;
    void renderInternal(float*,float*,int,const float* const*,int,DjEngine*,float*,float*) noexcept;
    void renderSegment(float*,float*,int,const float* const*,int,DjEngine*,float*,float*) noexcept;
    SpscRing<ScheduledTransport,64> scheduledTransport_;
    std::atomic<std::uint64_t> transportEpoch_{1},transportApplied_{},transportLate_{},transportCancelled_{},transportPositionTime_{};
    std::atomic<double> transportMaxLateUs_{};
    std::atomic<std::uint64_t> transportSnapshotSerial_{};
    std::atomic<double> transportPositionTick_{};
    std::atomic<int> publishedOutputLatency_{};
    std::atomic<std::uint64_t> captureStartUs_{};
    std::uint64_t renderSegmentUs_{};
    std::unique_ptr<std::array<std::array<float,8192>,2>> monoOutputs_;
    std::atomic<unsigned> audioOutputState_{};
    std::unique_ptr<DjEngine> dj_;
    std::atomic<DjEngine*> djPublished_{};
    bool djRendering_{};
    void discardDjMidi() noexcept;
    AudioRecorder audioRecorder_;
    std::atomic<unsigned> audioInputCount_{},audioInputRoute_{256};
    std::atomic<model::ObjectId> audioInputTrack_{};
    std::atomic<float> inputPeakL_{},inputPeakR_{};
    std::shared_ptr<StreamingCache> streaming_;
    bool preserveLiveControllers_{};
    bool stagePresetGraph(std::shared_ptr<const model::ProjectState>,std::uint64_t,model::ObjectId,const std::string&,PreparedAsset={});

    struct ControlRuntime;
    std::unique_ptr<ControlRuntime> controls_;
    void receiveControlPreviews() noexcept;
    void publishInputClock() noexcept;
    struct ArrangerRuntime;
    std::unique_ptr<ArrangerRuntime> arranger_;
    void observeArrangerMidi(std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t) noexcept;
    void arrangerBlock() noexcept;
    void beginArrangerSection(int,double) noexcept;
    void emitArrangerNote(const model::StyleEvent&,double,double) noexcept;
    void finishArrangerTake() noexcept;
    void arrangerStep() noexcept;
    void applyArrangerChord() noexcept;
    void arrangerGraph(const RenderGraph*) noexcept;
    void flushArrangerNotes() noexcept;
    void panicArranger() noexcept;
    void publishArranger() noexcept;
    struct LiveMessage {model::ObjectId track{};std::uint64_t generation{};std::uint8_t status{},first{},second{},source{};};
    void dispatchLiveMidi(const LiveMessage&) noexcept;
    void routeKeyboardMidi(const LiveMessage&) noexcept;
    struct LiveNote {RenderNote note;model::ObjectId track{};std::uint8_t input{},source{};bool active{},pressed{};};
    struct LiveRuntime;
    std::unique_ptr<LiveRuntime> live_; // Bounded buffers allocated at construction, never on the audio thread.
    std::atomic<std::uint64_t> livePanic_{};
    std::uint64_t seenLivePanic_{},nextLiveId_{};
    void receiveLiveMidi() noexcept;
    enum class ResetReason { transport, loopWrap };
    void flushLiveMidi(ResetReason=ResetReason::transport) noexcept;
    void receiveAudition() noexcept;
    void releaseAudition() noexcept;
    void renderStoppedVoices() noexcept;
    struct MixerRuntime;
    SignalProbe* signalProbe_{};
    std::unique_ptr<MixerRuntime> mixer_;
    void prepareMixer() noexcept;
    void remapMixer() noexcept;
    std::shared_ptr<const OfflineTrackMixer> offlineMixer_;
    void resetMixerParameters() noexcept;
    void receiveMixerGestures() noexcept;
    void cancelMixerWrite(bool finish=false) noexcept;
    void writeRecord(WritePhase) noexcept;
    void beginMixerSample() noexcept;
    void routeMixerSample(model::ObjectId,std::size_t,double,double,double,double) noexcept;
    std::array<float,2> finishMixerSample() noexcept;
    void publishMixer() noexcept;
    struct Request {std::shared_ptr<const model::ProjectState> project;std::uint64_t revision{},serial{};PreparedAsset asset;std::shared_ptr<std::stop_source> cancellation;model::ObjectId requiredPlugin{};std::string classId;std::shared_ptr<std::atomic<bool>> presetPending;bool staged{};~Request(){if(presetPending)presetPending->store(false);}};
    struct Voice
    {
        bool active{},releasing{},sustained{},external{},live{},arranger{};
        model::ObjectId id{};
        model::ObjectId trackId{},sessionSlot{};
        std::uint16_t track{};
        std::uint8_t pitch{},velocity{},channel{};
        double phase{},step{},level{},releaseStep{};
        float left{},right{}; // Routing values retained safely after a graph/track disappears.
        std::uint64_t age{};
        std::uint32_t releaseRemaining{};
        double bend{1};float midiLeft{1},midiRight{1};
    };
    struct Residual
    {
        double left{},right{},stepLeft{},stepRight{};
        std::uint32_t remaining{};model::ObjectId trackId{};std::uint16_t track{};float gainLeft{1},gainRight{1};
    };
    struct RegionState {model::ObjectId id{};const WaveData* audio{};model::Tick start{};double frame{};bool active{};};
    void worker(std::stop_token);
    void adoptGraph() noexcept;
    void resetEvents(bool resetAudio,bool preserveVoices=false,ResetReason=ResetReason::transport) noexcept;
    void wrapLoop() noexcept;
    void chase(std::size_t node,std::size_t first,std::size_t last,std::size_t& count) noexcept;
    bool noteOn(const RenderNote&,bool allowFallback=true) noexcept;
    void noteOff(model::ObjectId) noexcept;
    void releaseVoice(Voice&) noexcept;
    void retireVoice(std::size_t) noexcept;
    double sampleValue(const Voice&) const noexcept;
    double renderVoice(Voice&) noexcept;
    void panic(ResetReason=ResetReason::transport) noexcept;
    void record(const Voice&,bool on) noexcept;
    void applyMidi(const RenderMidiEvent&,bool chased=false,const RenderGraph* source=nullptr) noexcept;
    void restoreControllers(bool notifyDefaults=true) noexcept;
    void updateVoiceMidi(Voice&) noexcept;
    void emitNote(const RenderNote&,bool on,bool chased=false) noexcept;
    void resetSink(bool plugins=true) noexcept;
    std::array<bool,model::maxTracks> skipPluginChase_{};
    void restoreInstruments() noexcept;
    struct SessionRuntime;
    void receiveLaunches() noexcept;
    void applyLaunches() noexcept;
    void publishSession() noexcept;
    void cancelSession(bool discardRequests=true) noexcept;
    void remapSession() noexcept;
    void stopSessionTrack(std::size_t) noexcept;
    void renderSession(std::size_t&,std::size_t&) noexcept;
    bool dispatchEvent(const RenderGraph&,const ScheduledEvent&,std::size_t&,std::size_t&,model::ObjectId slot=0,std::uint64_t cycle=0) noexcept;
    std::unique_ptr<SessionRuntime> session_;
    std::uint64_t currentSessionSlot_{},currentSessionEpoch_{};
    bool sessionMode_{};
    std::atomic<bool> resetArranger_{};
    const RenderGraph* transitionGraph_{};
    std::uint32_t transitionRemaining_{};
    struct ChannelState
    {
        std::array<std::uint8_t,128> cc{},poly{};std::uint16_t bend{8192};std::uint8_t pressure{},program{};bool programSet{};int selectedBank{};
        ChannelState(){cc[7]=cc[11]=cc[39]=cc[43]=127;cc[10]=64;}
    };
    double automation(std::size_t lane,double tick,double fallback) noexcept;
    static_assert(std::atomic<double>::is_always_lock_free && std::atomic<float>::is_always_lock_free
                  && std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<const RenderGraph*>::is_always_lock_free);
    std::atomic<bool> captureLoopSuspended_{};
    std::atomic<bool> playing_{false},prepared_{false};
    std::unique_ptr<ClusterStream> clusterStream_;
    std::atomic<double> sampleRate_{0},position_{0};
    std::atomic<std::uint64_t> seekMailbox_{0},acknowledgedSeek_{0},panicSerial_{0},requestSerial_{0},latestRequestedRevision_{0},activeRevision_{0},voiceSteals_{0},droppedRecords_{0};
    std::atomic<std::size_t> activeVoices_{0};
    std::atomic<float> peakL_{0},peakR_{0};
    std::atomic<std::uint64_t> callbackCalls_{},callbackLastUs_{},callbackMaxUs_{},callbackMisses_{};std::atomic<unsigned> callbackFrames_{};
    std::atomic<RenderFault> fault_{RenderFault::none};
    std::atomic<std::uint64_t> unhandledMidi_{0},droppedEventRecords_{0},fontFallbackStarts_{0};
    opendaw::AtomicSharedPtr<const model::ProjectState> latestPluginProject_;
    std::atomic<Request*> request_{nullptr};
    opendaw::AtomicSharedPtr<std::stop_source> latestBuildCancellation_;
    opendaw::AtomicSharedPtr<PluginFactory> pluginFactory_;
    std::atomic<const RenderGraph*> pending_{nullptr};
    SpscRing<const RenderGraph*,8> retired_;
    SpscRing<MidiRecord,2048> midiRecords_;
    std::unique_ptr<SpscRing<MidiEventRecord,2048>> eventRecords_;
    MidiSink* sink_{};
    std::unique_ptr<std::array<ChannelState,model::maxTracks*16>> channelStates_;
    std::unique_ptr<std::array<double,16384>> bendRatios_;
    std::array<model::ObjectId,model::maxTracks> channelTrackIds_{};
    std::array<std::uint32_t,maxControllerLanes> restoreIndices_{};
    bool restoring_{};
    opendaw::AtomicSharedPtr<const BuildStatus> buildStatus_;
    std::shared_ptr<const BuildStatus> failureStatus_;
    const RenderGraph* graph_{}; // Render-thread-owned borrow, retired off RT.
    std::array<Voice,maxVoices> voices_{};
    std::array<Voice,maxVoices> tails_{};
    std::array<Residual,model::maxTracks+1> residuals_{};
    std::size_t voiceExtent_{},residualExtent_{}; // Audio-owned occupied prefixes, including release tails.
    std::array<RegionState,model::maxAudioClips> regions_{};
    std::array<StreamCursor,model::maxAudioClips> regionCursors_;
    std::array<float,2048> sine_{};
    std::array<double,128> frequencies_{};
    std::array<std::size_t,2> curveIndex_{};
    double rate_{},tick_{},originTick_{};
    double originSeconds_{};
    std::size_t tempoIndex_{};
    double attackStep_{1};
    std::uint32_t releaseFrames_{1};
    std::uint64_t segmentFrames_{},deviceFrame_{},seenSeek_{},seenPanic_{};
    std::size_t nextEvent_{};
    model::Tick offlineEnd_{};bool offlineEnded_{},offlineOutput_{};
    bool actualPlaying_{};
    opendaw::AtomicSharedPtr<std::atomic<bool>> presetPending_;
    std::mutex stagedMutex_;
    std::unique_ptr<RenderGraph> stagedGraph_;
    std::shared_ptr<const model::ProjectState> stagedProject_;
    std::uint64_t stagedSerial_{};
    std::shared_ptr<const BuildStatus> beforePresetBuild_;
    std::jthread worker_;
};
}
