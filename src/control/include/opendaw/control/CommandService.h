#include <opendaw/control/ClipEditing.h>
#include <opendaw/control/DspTelemetry.h>
#pragma once
#include <opendaw/control/KeyboardCommands.h>
#include <opendaw/control/ArrangerCommands.h>
#include <opendaw/control/StyleEditor.h>

#include <opendaw/control/Result.h>
#include <opendaw/control/DawViewPreferences.h>
#include <opendaw/control/DefaultSoundFont.h>
#include <opendaw/control/InstrumentPresets.h>
#include <opendaw/control/SamplerPresets.h>
#include <opendaw/control/ControlParameters.h>
#include <opendaw/control/PluginCommands.h>
#include <opendaw/control/RemotePluginPreferences.h>
#include <opendaw/control/MixerCommands.h>
#include <opendaw/control/AutomationEditing.h>
#include <opendaw/control/UndoHistory.h>
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/AudioExport.h>
#include <opendaw/analyzer/Analyzer.h>
#include <opendaw/engine/DeviceController.h>
#include <opendaw/midi/MidiFile.h>
#include <filesystem>
#include <span>
#include <functional>
#include <opendaw/control/PatternCommands.h>
#include <opendaw/control/SessionCommands.h>
#include <variant>

namespace opendaw::engine {class DjWorkspace;}
namespace opendaw::control
{
struct ExportAudio {engine::AudioExportOptions options;};
struct CancelAudioExport {std::uint64_t id{};};
struct SetLoopRegion {model::Tick in{},out{};};
struct SetLoopEnabled {bool enabled{};};
struct SetSongMetadata {model::SongMetadata metadata;};
struct SetMetronome {bool enabled{};};
struct SetMetronomeOutput {bool local{};}; // Explicit owner hardware monitor; never network or export.
struct SetAutoStopAtOut {bool enabled{};};
struct Play {};
struct Stop {};
struct Record {};
struct SetRecordArm {model::ObjectId trackId{};std::uint8_t source{1};}; // trackId 0 disarms; one input/track.
struct MidiRecordingStatus
{
    model::ObjectId armedTrack{},clipId{};
    std::uint8_t source{1};
    bool recording{},ready{},interrupted{};
    Result result;
    std::size_t notes{},events{},lateEvents{};
};
struct AudioRecordingStatus
{
    model::ObjectId armedTrack{},targetTrack{},clipId{};
    unsigned first{},channels{1};bool monitor{},ready{},busy{};
    engine::AudioCaptureStatus capture;std::array<float,2> peaks{};
    Result result;std::filesystem::path file;std::string message;
};
struct SetTempo { double bpm; };
struct SetTimeSignature { model::TimeSignature value; };
struct AddTrack { model::TrackKind kind; std::string name; model::ObjectId parent{}; }; // Optional submix/cluster parent, one undo step.
struct ConfigureClusterTrack
{
    model::ObjectId trackId{};
    std::optional<model::ClusterAssignment> assignment;
    std::optional<model::ObjectId> hostId;
};
struct ConfigureSubmix
{
    model::ObjectId group{}; // 0 creates a new bus in this same history step.
    std::optional<std::string> name;
    std::optional<std::uint32_t> colour;
    std::optional<std::size_t> index;
    std::vector<model::ObjectId> members;
    std::optional<double> volume,pan;
    std::optional<bool> mute,solo;
};
struct RenameTrack { model::ObjectId trackId; std::string name; };
struct DeleteTrack { model::ObjectId trackId; };
struct DuplicateTrack {model::ObjectId trackId;std::string name;};
struct SetTrackMidiTranspose { model::ObjectId trackId; int semitones{}; };
struct SetPluginMidiTranspose { model::ObjectId slotId; int semitones{}; };
struct AddMidiClip
{
    model::ObjectId trackId;
    model::MusicalPosition position;
    model::Tick lengthTicks;
    std::string name { "MIDI Clip" };
};
struct MoveMidiClip { model::ObjectId clipId, targetTrackId; model::MusicalPosition position; };
struct CopyMidiClip { model::ObjectId clipId, targetTrackId; model::MusicalPosition position; };
struct ResizeMidiClip { model::ObjectId clipId; model::Tick lengthTicks; };
struct ScaleMidiClip {model::ObjectId clipId;unsigned numerator{1},denominator{1};};
struct DeleteMidiClip { model::ObjectId clipId; };
struct Undo {};
struct Redo {};
struct SaveProject { std::filesystem::path path; };
struct LoadProject { std::filesystem::path path; };
struct SetTrackMixerParameter { model::ObjectId trackId; model::MixerParameter parameter; double value; };
struct SetMasterParameter { model::MasterParameter parameter; double value; };
struct SetMasterTrackVisible { bool visible; };
struct SetMasterAutomationEnabled { model::MasterParameter parameter; bool enabled; };
struct AddMasterAutomationPoint { model::MasterParameter parameter; model::Tick tick; double value; };
struct EditMasterAutomationPoint { model::MasterParameter parameter; model::ObjectId pointId; model::Tick tick; double value; };
struct DeleteMasterAutomationPoint { model::MasterParameter parameter; model::ObjectId pointId; };
struct AddMasterEffect { std::string name, identifier; };
struct EditMasterEffect { model::ObjectId effectId; std::string name, identifier; bool bypassed; };
struct MoveMasterEffect { model::ObjectId effectId; std::size_t index; };
struct DeleteMasterEffect { model::ObjectId effectId; };
// Each note command is one atomic transaction / Undo step, unlike executeBatch's ordered envelope.
struct CreateNotes { model::ObjectId clipId; std::vector<model::NoteData> notes; };
struct UpdateNotes { model::ObjectId clipId; std::vector<model::MidiNote> notes; };
struct DeleteNotes { model::ObjectId clipId; std::vector<model::ObjectId> noteIds; };
struct TransformNotes { model::ObjectId clipId; std::vector<model::ObjectId> noteIds; model::Tick tickDelta {}; int pitchDelta {}; };
struct QuantizeNotes { model::ObjectId clipId; std::vector<model::ObjectId> noteIds; model::Tick gridTicks; };
struct Seek {model::Tick tick;};
struct StartAudioEngine {};
struct StopAudioEngine {};
struct RescanAudioDevices {};
struct ConfigureAudioDevice {engine::DeviceConfig config;};
struct ImportWav {model::ObjectId trackId;std::filesystem::path path;model::MusicalPosition position;model::ObjectId replaceClipId{};};
struct AttachAudioClip {model::ObjectId trackId;model::AudioClip clip;};
struct MoveAudioClip {model::ObjectId clipId,targetTrackId;model::MusicalPosition position;};
struct DeleteAudioClip {model::ObjectId clipId;};
struct CopyAudioClip {model::ObjectId clipId,targetTrackId;model::MusicalPosition position;};
struct TrimAudioClip {model::ObjectId clipId;model::MusicalPosition position;std::uint64_t offsetFrames,lengthFrames;};
struct SetAudioClip {model::ObjectId clipId;double gain;bool enabled;};
struct RelinkAudioClip {model::ObjectId clipId;std::string sourcePath;std::uint64_t frames;std::uint32_t sampleRate,channels;};
struct CreateMidiEvents {model::ObjectId clipId;std::vector<model::MidiEventData> events;};
struct UpdateMidiEvents {model::ObjectId clipId;std::vector<model::MidiEvent> events;};
struct DeleteMidiEvents {model::ObjectId clipId;std::vector<model::ObjectId> ids;};
struct SetTempoMap {std::vector<model::ProjectState::TempoPoint> points;};
struct SetMeterMap {std::vector<model::ProjectState::MeterPoint> points;};
struct ImportMidiFile {std::filesystem::path path;bool replaceSong{false};model::Tick offset{};bool importMaps{true};};
// Worker parses SMF; the same revision-checked import transaction commits on the owner thread.
struct ImportPreparedMidi {ImportMidiFile options;std::shared_ptr<midi::ImportResult> parsed;};
struct AssignDefaultSoundFont {model::ObjectId trackId;int bank{},program{};};
struct ExportMidiFile {std::filesystem::path path;unsigned format{1},ppq{960};bool includeControlData{};};
struct NewProject {}; // UI must resolve unsaved edits before requesting this boundary.
struct AddMarker {model::Tick tick{};std::string name;std::uint32_t colour{0xffd5ae60};};
struct UpdateMarker {model::SongMarker marker;};
struct DeleteMarker {model::ObjectId id{};};
struct NavigateMarker {bool forward{};};
struct SetTimecodeRate {int fps{25};};
// Uses the existing project clock/marker/region types. No network identities,
// permissions, device settings or recording routes are part of this snapshot.
struct SharedTimeline
{
    double tempo{120};model::TimeSignature meter;
    std::vector<model::ProjectState::TempoPoint> tempos;
    std::vector<model::ProjectState::MeterPoint> meters;
    std::vector<model::SongMarker> markers;model::SongRegion region;int fps{25};
    bool operator==(const SharedTimeline&) const=default;
};
using Command = std::variant<Play, Stop, ExportAudio, CancelAudioExport, SetSongMetadata, SetLoopRegion, SetLoopEnabled, SetTempo, SetTimeSignature, AddTrack, ConfigureClusterTrack, ConfigureSubmix, RenameTrack, DeleteTrack, DuplicateTrack, SetTrackMidiTranspose, SetPluginMidiTranspose,
                             AddMidiClip, MoveMidiClip, CopyMidiClip, ResizeMidiClip, ScaleMidiClip, DeleteMidiClip,
                             Undo, Redo, SaveProject, LoadProject, SetTrackMixerParameter, SetMasterParameter,
                             SetMasterTrackVisible, SetMasterAutomationEnabled, AddMasterAutomationPoint,
                             EditMasterAutomationPoint, DeleteMasterAutomationPoint, AddMasterEffect,
                             EditMasterEffect, MoveMasterEffect, DeleteMasterEffect,CreateNotes,UpdateNotes,DeleteNotes,TransformNotes,QuantizeNotes,
                             ImportPreparedMidi,AssignDefaultSoundFont,NewProject,AddMarker,UpdateMarker,DeleteMarker,NavigateMarker,SetTimecodeRate,Seek,StartAudioEngine,StopAudioEngine,RescanAudioDevices,ConfigureAudioDevice,ImportWav,AttachAudioClip,MoveAudioClip,DeleteAudioClip,CopyAudioClip,TrimAudioClip,SetAudioClip,RelinkAudioClip,
                             CreateMidiEvents,UpdateMidiEvents,DeleteMidiEvents,SetTempoMap,SetMeterMap,ImportMidiFile,ExportMidiFile,PatternTransaction,SessionTransaction,LaunchScene,LaunchSlot,StopSlot,ReturnToArranger,StopSession,ReloadSoundFonts,MixerTransaction,BeginAutomationWrite,UpdateAutomationWrite,EndAutomationWrite,CancelAutomationWrite,ResetMeterClipping,PluginTransaction,PluginAction,Record,SetRecordArm,ListSavedInstrumentPresets,SaveInstrumentPreset,LoadInstrumentPreset,RenameInstrumentPreset,DeleteInstrumentPreset,CancelInstrumentPreset,ListSamplerPresets,SaveSamplerPreset,LoadSamplerPreset,RenameSamplerPreset,DeleteSamplerPreset,ControlGesture,KeyboardCommand,PerformancePreset,LoadArrangerStyle,ArrangerEdit,ArrangerPartsEdit,ArrangerAction,CommitArrangerToMidi,StyleLibrary,StylePattern,StylePreview,AutomationPointsEdit,ClipTransaction,ClipClipboard,SetMetronome,SetMetronomeOutput,SetAutoStopAtOut>;
enum class ImportPhase {queued,complete,failed,cancelled};
struct ImportStatus {std::uint64_t jobId{};ImportPhase phase{ImportPhase::queued};Result result;std::string message;};
class MediaImporter;
class SoundFontEditor;
struct AudioExportStatus
{
    std::uint64_t id{},completedFrames{},totalFrames{};bool running{},done{};
    engine::AudioExportResult result;engine::AudioExportOptions options;
    int effectiveDspWorkers{-1};
};

struct MasterSummary
{
    double volume {1.0}, pan {};
    bool arrangerVisible {true};
    std::size_t effectCount {};
    std::array<std::size_t,2> pointCounts {};
    std::array<bool,2> automationEnabled {true,true};
};

// Metadata only. Tracks/clips are read in bounded, revision-checked pages.
struct Snapshot
{
    model::ProjectSettings project;
    bool playing {}, canUndo {}, canRedo {}, dirty {};
    std::size_t trackCount {}, clipCount {};
    std::uint64_t revision {};
    std::filesystem::path filePath;
    MasterSummary master;
    std::size_t noteCount {};
    std::string projectDisplayName() const
    {
        if(filePath.empty())return project.name;
        const auto name=filePath.stem().u8string();return {name.begin(),name.end()};
    }
};
struct ProjectSaveSnapshot
{
    std::shared_ptr<const model::ProjectState> project;
    model::ObjectId nextId{};std::uint64_t songGeneration{};
};
struct TrackSummary
{
    model::ObjectId id;
    model::TrackKind kind;
    std::string name;
    std::size_t clipCount;
    model::MixerState mixer;
    model::InstrumentState instrument;
    std::uint32_t colour{};
    int midiTranspose{};
    model::ObjectId submixId{};bool submixCollapsed{};
    model::ClusterAssignment cluster;
    model::ObjectId clusterHostId{};
    bool clusterWorkerBus{};
};
struct AutomationSegment
{
    model::AutomationPoint first,last;
};
template<class T> struct Page
{
    Result result;
    std::vector<T> items;
    std::optional<std::size_t> nextOffset;
    std::uint64_t revision {};
    std::uint64_t runtimeGeneration {};
};
struct BatchResult { Result result; std::size_t processed {}; };
struct ClipResult {Result result; model::MidiClipSummary clip; std::uint64_t revision {};};

// Single owner: control/JUCE message thread. Never call from an audio callback.
class CommandService final
{
public:
    Page<AutomationSegment> automationSegments(model::ObjectId channel,model::AutomationTarget,model::ObjectId slot=0,const std::string& parameter={},std::size_t offset=0,std::size_t limit=128,std::optional<std::uint64_t> expected={}) const;
    std::vector<model::ObjectId> clipSelection() const;
    void selectClips(std::vector<model::ObjectId> ids);
    std::size_t clipClipboardSize() const noexcept{return clipClipboard_.size();}
    Result executeClipClipboard(const ClipClipboard&);
    static constexpr std::size_t maxBatchSize = 64, maxPageSize = 128;
    // Owner-thread model transactions only: no devices, files, transport or jobs.
    Result executeAtomicEdits(std::span<const Command>,std::uint64_t expectedRevision,std::vector<Result>&);
    static constexpr std::size_t maxNoteBatchSize = model::maxNotesPerClip;
    static constexpr double minTempoBpm = 20.0, maxTempoBpm = 400.0;
    Page<model::SongMarker> markers(std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> revision={}) const;
    Result startAudioExport(engine::AudioExportOptions);
    // Local application preference; never part of a project/export preset.
    void setExportPreferenceFile(std::filesystem::path);
    double exportTailSeconds() const noexcept{return exportTailSeconds_;}
    bool rememberExportTail(double seconds);
    AudioExportStatus audioExportStatus() const;
    int effectiveOfflineDspWorkers() const noexcept;
    bool cancelAudioExport(std::uint64_t id=0);
    void shutdownAudioExport();
    engine::AudioEngine& clusterAudioEngine() noexcept{return engine_;} // Owner-thread bridge; callbacks use only fixed engine queues.
    Result startAnalysis(analyzer::Options);
    analyzer::Service& analyzer() noexcept{return analyzer_;}
    bool analysisStale(const analyzer::Status& status) const noexcept{return status.revision!=revision_ || status.songGeneration!=songGeneration_;}
    model::SongRegion loopRegion() const noexcept{return model::effectiveSongRegion(*history_.current());}
    model::Tick songContentEnd() const noexcept{return model::songContentEnd(*history_.current());}
    const model::SongMetadata& songMetadata() const noexcept{return history_.current()->songMetadata;}
    int timecodeRate() const noexcept;
    std::string timecode(double tick) const;
    explicit CommandService(engine::AudioEngine& engine,std::filesystem::path presetDirectory=defaultInstrumentPresetDirectory(),std::filesystem::path samplerDirectory=defaultSamplerPresetDirectory());
    std::filesystem::path userStyleDirectory() const;
    std::filesystem::path styleEditorFile() const;
    bool styleEditorDirty() const;
    bool stylePreviewActive() const noexcept{return stylePreviewOwned_&&stylePreviewGeneration_==songGeneration_;}
    const std::string& styleEditorMessage()const noexcept{return styleEditorMessage_;}
    const model::ArrangerSettings& arrangerSettings() const noexcept{return history_.current()->arranger;}
    ArrangerCommitInfo arrangerCommitInfo() const noexcept{return arrangerCommit_;}
    engine::ArrangerStatus arrangerStatus() const noexcept{return engine_.arrangerStatus();}
    std::vector<ArrangerStyleEntry> arrangerStyles() const;
    std::filesystem::path arrangerStyleDirectory() const;
    void setArrangerStyleDirectory(std::filesystem::path p){arrangerStyleDirectory_=std::move(p);}
    const model::KeyboardPerformance& keyboardPerformance() const noexcept{return history_.current()->keyboard;}
    std::vector<std::string> performancePresets() const;
    std::filesystem::path performancePresetDirectory() const;
    unsigned keyboardInputSerial() const noexcept{return engine_.keyboardInputSerial();}
    int keyboardInputNote() const noexcept{return engine_.keyboardInputNote();}
    bool keyboardKeyDown(int note) const noexcept{return engine_.keyboardKeyDown(note);}
    unsigned keyboardZoneActivity(std::size_t i) const noexcept{return engine_.keyboardZoneActivity(i);}
    int middleCOctave() const noexcept { return middleCOctave_; }
    const DawViewPreferences& dawViewPreferences() const noexcept{return dawViewPreferences_;}
    bool setDawViewPreferences(const DawViewPreferences& p) noexcept{if(!validDawViewPreferences(p))return false;if(p!=dawViewPreferences_){dawViewPreferences_=p;++viewGeneration_;}return true;}
    std::uint64_t viewGeneration() const noexcept{return viewGeneration_;}
    bool setMiddleCOctave(int value) noexcept { if(value!=3 && value!=4)return false;middleCOctave_=value;return true; }
    // Only this forwarding entry point may be used from a MIDI input callback.
    bool sendLiveMidi(model::ObjectId track,std::uint8_t status,std::uint8_t first,std::uint8_t second,std::uint8_t source=0,double inputAgeSeconds=0) noexcept { return engine_.sendLiveMidi(track,status,first,second,source,inputAgeSeconds); }
    void panicLiveMidi() noexcept { engine_.panicLiveMidi(); }
    bool auditionNote(model::ObjectId track,int pitch,int velocity,int channel=1) noexcept{if(engine_.telemetry().activeRevision!=revision_){engine_.stopAudition();return false;}return engine_.auditionNote(track,pitch,velocity,channel);}
    model::ObjectId sequenceTrack(model::ObjectId id) const noexcept
    {const auto& p=*history_.current();for(const auto& t:p.tracks)for(const auto& c:t.clips)if(c.id==id)return t.id;for(const auto& pattern:p.patterns)for(const auto& lane:pattern.lanes)if(lane.sequence.id==id)return lane.trackId;return 0;}
    void stopAudition() noexcept{engine_.stopAudition();}
    engine::AuditionState auditionState() const noexcept{return engine_.auditionState();}
    ~CommandService();
    void setMidiInputRoute(model::ObjectId track,bool hardwareAvailable);
    void midiInputLost();
    std::uint64_t midiRouteGeneration() const noexcept {return midiRouteGeneration_.load();}
    MidiRecordingStatus midiRecordingStatus() const noexcept;
    bool pollMidiRecording();
    AudioRecordingStatus audioRecordingStatus() const;
    Result configureAudioRecording(model::ObjectId,unsigned first,unsigned channels,bool monitor);
    bool pollAudioRecording();
    void setRecordingDirectory(std::filesystem::path path){recordingDirectory_=std::move(path);}
    ControlValue controlValue(const ControlTarget&) const;
    std::optional<model::ObjectId> controllerPlugin(model::ObjectId channel,const std::string& key,bool instrument) const;
    bool controlGesturePending() const noexcept{return !controlEdits_.empty();}
    void setControllerChannel(std::optional<model::ObjectId>);
    std::optional<model::ObjectId> controllerChannel() const noexcept{return controllerChannel_;}
    void setPluginController(PluginController* controller){plugins_=controller;}
    bool pluginsAvailable() const noexcept{return plugins_!=nullptr;}
    Result requestRemoteEditor(model::ObjectId slot,const std::string& request,const std::string& peer){return plugins_?plugins_->requestRemoteEditor(slot,request,peer):Result{Error::pluginUnavailable};}
    RemotePluginPreferences remotePluginPreferences;
    Result requestRemoteEditorAuthorized(model::ObjectId slot,const std::string& request,const std::string& peer,const std::string& fingerprint,const std::string& session,EditorRequester requester={}){return plugins_?plugins_->requestRemoteEditorAuthorized(slot,request,peer,fingerprint,session,std::move(requester)):Result{Error::pluginUnavailable};}
    std::vector<EditorStatus> activeRemoteEditors() const{return plugins_?plugins_->activeRemoteEditors():std::vector<EditorStatus>{};}
    EditorStatus remoteEditorStatus(const std::string& request) const{return plugins_?plugins_->remoteEditorStatus(request):EditorStatus{};}
    std::shared_ptr<const EditorFrame> remoteEditorFrame(const std::string& request) const{return plugins_?plugins_->remoteEditorFrame(request):nullptr;}
    Result remoteEditorInput(const std::string& request,const std::string& token,const EditorInput& input){return plugins_?plugins_->remoteEditorInput(request,token,input):Result{Error::pluginUnavailable};}
    void closeRemoteEditor(const std::string& request){if(plugins_)plugins_->closeRemoteEditor(request);}
    void dismissRemoteEditor(const std::string& request){if(plugins_)plugins_->dismissRemoteEditor(request);}
    std::uint64_t pluginCatalogGeneration() const noexcept{return plugins_?plugins_->catalogGeneration():0;}
    std::uint64_t pluginRuntimeGeneration() const noexcept{return plugins_?plugins_->generation():0;}
    void pluginEditorQueued(model::ObjectId slot,bool cancelled=false){if(plugins_)plugins_->editorQueued(slot,cancelled);}
    PluginScanProgress pluginScanProgress() const{return plugins_?plugins_->scanProgress():PluginScanProgress{};}
    std::shared_ptr<const PluginLoadProgressSnapshot> pluginLoadProgress() const{return plugins_?plugins_->loadProgress():nullptr;}
    std::string pluginScanStatus() const{return plugins_?plugins_->scanStatus():"VST3-Host nicht verfügbar";}
    Page<PluginEntry> pluginCatalog(std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> generation={}) const;
    Page<model::PluginSlot> pluginSlots() const; // Complete owner-thread metadata, without state or automation points.
    Page<model::PluginSlot> pluginSlots(std::size_t offset,std::size_t limit=maxPageSize,std::optional<std::uint64_t> revision={}) const;
    Page<PluginParameterInfo> pluginParameters(model::ObjectId,std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> revision={}) const;
    Page<model::AutomationPoint> pluginPoints(model::ObjectId,const std::string&,std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> revision={}) const;
    Page<std::uint8_t> pluginState(model::ObjectId,std::size_t offset=0,std::size_t limit=4096,std::optional<std::uint64_t> revision={}) const;
    std::vector<PluginStatus> pluginStatuses() const{return plugins_?plugins_->statuses():std::vector<PluginStatus>{};}
    Result snapshotNativeInstrument(model::ObjectId slot, std::vector<std::uint8_t>& state)
    {return plugins_?plugins_->capturePresetState(slot,state):Result{Error::pluginUnavailable};}
    std::uint64_t vst3Instance(model::ObjectId slot) const {return plugins_?plugins_->vst3Instance(slot):0;}
    Result inspectVst3(model::ObjectId slot,Vst3InstrumentView& out)
    {return plugins_?plugins_->inspectVst3(slot,out):Result{Error::pluginUnavailable};}
    Result changeVst3Preset(const Vst3PresetChange&,std::uint64_t,Vst3PresetResult&,const std::function<bool()>& authorized);
    void holdNativePluginNotifications(model::ObjectId slot) {heldNativePlugin_=slot;}
    bool nativePluginNotificationsHeld(model::ObjectId slot) const {return slot==heldNativePlugin_ || changingNativePreset_;}
    bool viewingRemoteProject() const {return remoteView_;}
    bool pollPluginWrites();
    bool pollInstrumentPresets();
    InstrumentPresetStatus instrumentPresetStatus() const;
    Page<SavedInstrumentPreset> savedInstrumentPresets(std::size_t offset=0,std::size_t limit=maxPageSize) const;
    const std::filesystem::path& instrumentPresetDirectory() const;
    bool instrumentPresetBusy() const;
    bool pollSamplerPresets();
    bool samplerPresetBusy() const;
    bool samplerPresetLoading() const;
    SamplerPresetStatus samplerPresetStatus() const;
    SamplerPresetBinding samplerPresetBinding(model::ObjectId) const;
    Page<SavedSamplerPreset> savedSamplerPresets(std::size_t offset=0,std::size_t limit=maxPageSize) const;
    const std::filesystem::path& samplerPresetDirectory() const;

    engine::DeviceController* setDeviceController(engine::DeviceController* controller){auto* previous=devices_;devices_=controller;return previous;}
    engine::EngineTelemetry engineTelemetry() const noexcept{return engine_.telemetry();}
    engine::DjEngine& dj();
    engine::DjWorkspace& djWorkspace();
    engine::DjWorkspace* djWorkspaceIfCreated() const noexcept{return djWorkspace_.get();}
    SoundFontEditor& soundFontEditor();
    SoundFontEditor* soundFontEditorIfCreated() const noexcept{return soundFontEditor_.get();}
    bool setDjMode(bool enabled);
    engine::DjEngine* djIfCreated() const noexcept{return engine_.djIfCreated();}
    std::shared_ptr<const engine::BuildStatus> audioBuildStatus() const{return engine_.buildStatus();}
    std::shared_ptr<const engine::DeviceState> deviceState() const{return devices_?devices_->state():nullptr;}
    int audioDeviceDropouts() const noexcept{return devices_?devices_->deviceDropouts():-1;}
    engine::DspCapabilities dspCapabilities(){return engine_.dspCapabilities();}
    engine::DspConfiguration dspConfiguration() const noexcept{return engine_.dspConfiguration();}
    engine::DspPreferenceState dspPreferenceState() const noexcept
    {return devices_?devices_->dspPreferenceState():engine::DspPreferenceState::unavailable;}
    bool allowsLiveDspChange() const noexcept{return engine_.allowsLiveDspChange();}
    bool saveDspConfiguration(engine::DspConfiguration config,bool live){return devices_ && devices_->saveDspConfiguration(config,live);}
    unsigned estimateOfflineDspWorkers(engine::DspConfiguration config,double rate){return engine_.estimateOfflineDspWorkers(config,rate);}
    engine::DspStatus dspStatus() const noexcept{return engine_.dspStatus();}
    engine::DspMonitorSnapshot dspMonitorSnapshot() const noexcept{return engine_.dspMonitorSnapshot();}
    engine::DeviceCallbackStats deviceCallbackStats() const noexcept{return engine_.deviceCallbackStats();}
    void monitorDeviceCallbacks(bool enabled) noexcept;
    const DspTelemetry& dspTelemetry(bool fromClient = false);
    std::uint64_t resetDspTelemetry();
    void pollDspTelemetry();
    std::size_t drainDeviceCallbacks(std::span<engine::DspCallbackSample> out) noexcept{return engine_.drainDeviceCallbacks(out);}
    bool prepareSamplerAudio(std::function<void(std::stop_token)>);
    engine::StreamingStats samplerStreamingStats() const noexcept{return engine_.samplerStreamingStats();}
    bool pollImports();
    bool pollAutomationWrites();
    AutomationWriteStatus automationWriteStatus() const noexcept{return writeStatus_;}
    AutomationTargetResult automationTarget(const AutomationAddress&,std::optional<std::uint64_t> expected={}) const;
    Page<AutomationTargetInfo> automationTargets(std::optional<model::ObjectId> channel={},const std::string& type={},std::size_t offset=0,std::size_t limit=64,std::optional<std::uint64_t> expected={}) const;
    Page<model::AutomationPoint> automationPoints(const AutomationAddress&,std::optional<model::Tick> first={},std::optional<model::Tick> last={},std::size_t offset=0,std::size_t limit=64,std::optional<std::uint64_t> expected={}) const;
    ChannelInfoResult channelAutomation(model::ObjectId,std::optional<std::uint64_t> expected={}) const;
    Page<model::AutomationPoint> automationPoints(model::ObjectId,model::AutomationTarget,std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<model::EffectSlot> channelEffects(model::ObjectId,std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<engine::MixerChannelState> mixerChannels(std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={},std::optional<std::uint64_t> generation={}) const;
    model::MixerLayout mixerLayout() const{return history_.current()->mixerLayout;}
    std::optional<ImportStatus> importStatus(std::uint64_t jobId=0) const;
    const midi::FileReport& midiFileReport() const noexcept{return midiReport_;}
    bool configureDefaultSoundFont(std::filesystem::path settings,std::filesystem::path first={}){return defaultFont_.configure(std::move(settings),std::move(first));}
    bool setDefaultSoundFont(DefaultFontSettings settings){return defaultFont_.set(std::move(settings));}
    DefaultFontStatus defaultSoundFont() const{return defaultFont_.status();}
    std::string midiSongInformation() const;
    model::MusicalPosition musicalPosition(model::Tick t) const noexcept{return model::mappedPosition(*history_.current(),t);}
    std::optional<model::Tick> musicalTick(model::MusicalPosition p) const noexcept{return model::mappedTick(*history_.current(),p);}
    model::TimeSignature musicalMeter(model::Tick t) const noexcept{return model::meterAt(*history_.current(),t);}
    std::uint64_t projectGeneration() const noexcept{return songGeneration_;}
    double songTickAtSeconds(double seconds) const noexcept{return model::secondsToTick(*history_.current(),seconds);}
    double songSeconds(model::Tick tick) const noexcept{return model::tickToSeconds(*history_.current(),double(tick));}
    std::optional<model::Tick> audioDuration(model::MusicalPosition p,std::uint64_t frames,std::uint32_t rate) const noexcept{return model::audioDurationTicks(*history_.current(),p,frames,rate);}
    double musicalTempo(model::Tick t) const noexcept{return model::tempoAt(*history_.current(),double(t));}
    std::optional<model::Tick> nextMeterChange(model::Tick t) const noexcept;
    Page<model::MidiEventSummary> midiEvents(model::ObjectId clipId,std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<std::uint8_t> midiPayload(model::ObjectId clipId,model::ObjectId eventId,std::size_t offset=0,std::size_t limit=4096,std::optional<std::uint64_t> expected={}) const;
    Page<model::ProjectState::TempoPoint> tempoMap(std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<model::ProjectState::MeterPoint> meterMap(std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<PatternSummary> patterns(std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<PatternLaneSummary> patternLanes(model::ObjectId id,std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<GroupSummary> groups(std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<model::SoundSlot> soundSlots(model::ObjectId id,std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<model::PatternInstance> patternInstances(model::ObjectId track,std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<SceneSummary> scenes(std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<model::SceneSlot> sceneSlots(model::ObjectId id,std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<model::SoundFontReference> soundFonts(std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    Page<instruments::Preset> soundFontPresets(model::ObjectId,std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={}) const;
    engine::SessionStatus sessionStatus() const noexcept{return engine_.sessionStatus();}
    Page<engine::LiveTrackState> liveTracks(std::size_t offset=0,std::size_t limit=maxPageSize,std::optional<std::uint64_t> expected={},std::optional<std::uint64_t> runtimeGeneration={}) const;
    model::LaunchQuantization launchQuantization() const noexcept{return history_.current()->launchQuantization;}
    [[nodiscard]] Result execute(const Command&, std::optional<std::uint64_t> expectedRevision = {});
    // Single owner-thread MasterSync interceptor. Confirmed application uses a
    // scoped bypass in MasterSync, never GUI notification callbacks.
    std::uint64_t transportDiscontinuity() const noexcept{return engine_.transportDiscontinuity();}
    bool metronomeEnabled() const noexcept{return engine_.metronomeEnabled();}
    bool metronomeLocalOutput() const noexcept{return engine_.metronomeLocalOutput();}
    bool autoStopAtOut() const noexcept{return engine_.autoStopAtOut();}
    engine::TransportStopReason lastStopReason() const noexcept{return engine_.lastStopReason();}
    void configureMetronomePreference(std::filesystem::path);
    std::function<std::optional<Result>(const Command&)> transportCommand;
    SharedTimeline sharedTimeline() const;
    model::ObjectId nextClusterObjectId() const noexcept{return nextId_;} // Owner only; includes IDs retained across Undo.
    bool undoChangesSharedTimeline(bool redo) const;
    Result acceptSharedTimeline(const SharedTimeline&,bool foreignChange);
    Result prepareSynchronizedRecord(model::Tick start,std::uint64_t localMicroseconds);
    [[nodiscard]] BatchResult executeBatch(std::span<const Command>, std::span<Result>);
    [[nodiscard]] Snapshot snapshot() const;
    // Owner-thread channel access/commit; never an arbitrary remote command API.
    std::optional<model::Track> clusterMasterTrack(model::ObjectId) const;
    Result acceptClusterMasterState(const ReplaceClusterMasterState&,bool foreignChange,const ReplaceClusterTracks* tracks=nullptr);
    std::shared_ptr<const model::ProjectState> clusterProject() const {return history_.current();}
    void setRecoveryInvalidator(std::function<bool()> callback){history_.setBeforeChange(std::move(callback));}
    void setSoundFontResolver(std::function<std::string(const model::SoundFontReference&)> resolver){soundFontResolver_=std::move(resolver);}
    void enableRemoteView(){remoteView_=true;engine_.setModelOnly();}
    void setRemoteRecordingStatus(MidiRecordingStatus midi,AudioRecordingStatus audio)
    {if(remoteView_){remoteMidiRecording_=std::move(midi);remoteAudioRecording_=std::move(audio);}}
    void setRemoteChannelProvider(std::function<std::optional<engine::MixerChannelState>(model::ObjectId)> p){remoteChannelProvider_=std::move(p);}
    Result installRemoteView(std::shared_ptr<const model::ProjectState>,bool ownAcknowledgement=false);
    Result acceptRemoteProject(std::shared_ptr<model::ProjectState>,std::uint64_t expectedRevision);
    std::string projectSwitchBlocker(bool ignoreGraph=false) const;
    void setProjectLifecycleLocked(bool, bool pauseAudio=true);
    bool projectLifecycleLocked() const noexcept{return projectLifecycleLocked_;}
    void setProjectFileBusy(bool value) noexcept{projectFileBusy_=value;}
    Result installCoordinatedProject(std::shared_ptr<const model::ProjectState>,std::uint64_t expectedRevision);
    Result captureProjectForLifecycle(ProjectSaveSnapshot&);
    // Internal immutable DSP snapshot. This never writes/marks a cluster song saved.
    Result captureProjectForProcessing(ProjectSaveSnapshot&);
    void setClusterExportValidator(std::function<Result(const model::ProjectState&,model::DirectoryAccess*)> validator)
    {clusterExportValidator_=std::move(validator);}
    // Message-thread display overlay. No engine graph, controls or audio writes.
    void setClusterMeterProvider(std::function<engine::StereoMeter(model::ObjectId)> provider){clusterMeterProvider_=std::move(provider);}
    Result prepareClusterIdentities(model::ObjectId,const std::string&,std::uint64_t sequence=0);
    Result rememberClusterMedia(model::ObjectId,const std::string& expectedPath,const std::string& path,const std::string& hash,std::uint64_t bytes);
    // Prepare/commit stay on the control thread; immutable data and file I/O may
    // be passed to a worker. A stale load never overwrites intervening edits.
    Result prepareProjectSave(ProjectSaveSnapshot&);
    Result finishProjectSave(std::filesystem::path,const ProjectSaveSnapshot&);
    Result installLoadedProject(std::filesystem::path,std::shared_ptr<const model::ProjectState>,std::uint64_t expectedRevision);
    [[nodiscard]] Page<TrackSummary> tracks(std::size_t offset = 0, std::size_t limit = maxPageSize,
                                          std::optional<std::uint64_t> expectedRevision = {}) const;
    [[nodiscard]] Page<model::MidiClipSummary> clips(model::ObjectId trackId, std::size_t offset = 0,
                                            std::size_t limit = maxPageSize,
                                            std::optional<std::uint64_t> expectedRevision = {}) const;
    [[nodiscard]] ClipResult clip(model::ObjectId clipId, std::optional<std::uint64_t> expectedRevision = {}) const;
    [[nodiscard]] Page<model::MidiNote> notes(model::ObjectId clipId, std::size_t offset = 0, std::size_t limit = maxPageSize,
        std::optional<std::uint64_t> expectedRevision = {}) const;
    [[nodiscard]] Page<model::AudioClip> audioClips(model::ObjectId trackId,std::size_t offset=0,std::size_t limit=maxPageSize,
        std::optional<std::uint64_t> expectedRevision={}) const;
    [[nodiscard]] Page<model::AutomationPoint> masterPoints(model::MasterParameter, std::size_t offset = 0,
        std::size_t limit = maxPageSize, std::optional<std::uint64_t> expectedRevision = {}) const;
    [[nodiscard]] Page<model::EffectSlot> masterEffects(std::size_t offset = 0, std::size_t limit = maxPageSize,
        std::optional<std::uint64_t> expectedRevision = {}) const;
private:
    Result captureDetachedPluginStates(model::ProjectState&);
    bool projectLifecycleLocked_{},projectFileBusy_{},coordinatedProjectIo_{};
    std::function<std::string(const model::SoundFontReference&)> soundFontResolver_;
    std::function<engine::StereoMeter(model::ObjectId)> clusterMeterProvider_;
    std::function<Result(const model::ProjectState&,model::DirectoryAccess*)> clusterExportValidator_;
    std::function<std::optional<engine::MixerChannelState>(model::ObjectId)> remoteChannelProvider_;
    analyzer::Service analyzer_;
    struct ExportJob;std::shared_ptr<ExportJob> exportJob_;std::uint64_t nextExportId_{1};
    std::filesystem::path exportPreferenceFile_;double exportTailSeconds_{5.0};
    DefaultSoundFont defaultFont_;
    AudioRecordingStatus audioRecording_;
    std::filesystem::path recordingDirectory_;
    std::uint64_t audioImport_{};
    bool audioBusy_{},audioActivated_{},audioStopping_{},audioCommit_{};
    Result startAudioRecording();
    void stopAudioRecording();
    Result controlGesture(const ControlGesture&);
    struct ControlEdit {ControlTarget target;double original{},value{};int parameterIndex{-1};};
    std::vector<ControlEdit> controlEdits_;
    std::optional<model::ObjectId> controllerChannel_;
    struct SamplerPresetSession;
    std::shared_ptr<SamplerPresetSession> samplerPresets_;
    void initSamplerPresets(std::filesystem::path);
    void shutdownSamplerPresets();
    void clearSamplerPresetBindings();
    std::filesystem::path arrangerStyleDirectory_;
    std::vector<engine::ArrangerRecord> arrangerTake_;
    ArrangerCommitInfo arrangerCommit_;
    std::filesystem::path styleFile_;model::ArrangerStyle savedStyle_;std::uint64_t styleEditorGeneration_{},stylePreviewGeneration_{};bool stylePreviewOwned_{};std::string styleEditorMessage_;
    Result executeStyleLibrary(const StyleLibrary&);Result executeStylePattern(const StylePattern&);Result executeStylePreview(const StylePreview&);
    Result installArrangerStyle(model::ArrangerStyle,bool newParts=false);
    Result loadArrangerStyle(const LoadArrangerStyle&);
    Result arrangerAction(const ArrangerAction&);
    Result commitArrangerTake();
    Result executePerformancePreset(const PerformancePreset&);
    Result executeSamplerPreset(const SamplerPresetCommand&);
    Result executeInstrumentPreset(const InstrumentPresetCommand&);
    struct InstrumentPresetSession;
    std::unique_ptr<InstrumentPresetSession> presets_;
    bool djStorageConfigured_{};
    std::unique_ptr<engine::DjWorkspace> djWorkspace_;
    std::unique_ptr<SoundFontEditor> soundFontEditor_;
    struct MidiCapture
    {
        model::ObjectId track{};
        model::Tick start{},last{};
        model::MidiClip clip;
        std::array<int,16*128> pending{};
        std::array<bool,16> sustain{};
        std::size_t noteLimit{},eventLimit{};
        std::uint32_t order{};
    };
    std::unique_ptr<MidiCapture> midiCapture_;
    MidiRecordingStatus midiRecording_;
    bool synchronizedCapture_{};model::Tick synchronizedCaptureTick_{};std::uint64_t synchronizedCaptureUs_{};
    std::atomic<std::uint64_t> midiRouteGeneration_{};
    model::ObjectId midiRoute_{};
    bool hardwareMidiAvailable_{};
    Result startMidiRecording();
    Result finishMidiRecording(bool interrupted=false);
    void drainMidiRecording();
    model::Tick captureTick(const engine::MidiInputRecord&) const noexcept;
    bool mixerRuntimeCommand(const Command&,Result&);
    void cancelAutomationCapture(Error error=Error::none);
    struct WriteCapture {std::uint64_t token{},revision{},lastFrame{},dropped{};model::ObjectId channel{};model::AutomationTarget target{};std::vector<WritePoint> points;};
    std::optional<WriteCapture> writeCapture_;
    AutomationWriteStatus writeStatus_;
    std::uint64_t nextWriteToken_{1};
    Result executeImpl(const Command&);
    engine::AudioEngine& engine_;
    DspTelemetryState dspTelemetry_;
    std::filesystem::path metronomePreference_;
    bool saveTransportPreference(bool metronome,bool localOutput,bool autoStop);
    int middleCOctave_{4}; // Application preference, outside project history/render graphs.
    DawViewPreferences dawViewPreferences_;
    std::uint64_t viewGeneration_{};
    UndoHistory history_;
    bool remoteView_{};
    std::optional<MidiRecordingStatus> remoteMidiRecording_;
    std::optional<AudioRecordingStatus> remoteAudioRecording_;
    std::shared_ptr<const model::ProjectState> saved_;
    model::ObjectId nextId_ { 1 }; // High-water mark; Undo never rewinds IDs.
    std::uint64_t revision_ {};
    model::ObjectId heldNativePlugin_{};
    bool changingNativePreset_{};
    std::filesystem::path filePath_;
    std::unique_ptr<MediaImporter> importer_;
    std::array<std::optional<ImportStatus>,8> imports_;
    std::uint64_t nextImportId_{1},songGeneration_{};
    engine::PreparedAsset preparedAsset_;
    engine::DeviceController* devices_{};
    midi::FileReport midiReport_;
    PluginController* plugins_{};
    std::vector<ClipCopy> clipClipboard_;
    std::vector<model::ObjectId> clipSelection_;

};
}
