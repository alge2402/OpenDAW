#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/ManagedMcp.h>

#include <opendaw/ui/TransportBar.h>
#include <opendaw/ui/PluginProgressView.h>
#include <opendaw/ui/ClusterTransferView.h>
#include <opendaw/ui/WorkspacePanels.h>
#include <opendaw/ui/ArrangerView.h>
#include <opendaw/ui/MixerView.h>
#include <opendaw/ui/TrackAutomationView.h>
#include <opendaw/ui/AutomationDockLayout.h>
#include <opendaw/ui/PianoRollView.h>
#include <opendaw/ui/PatternWorkspace.h>
#include <opendaw/ui/SessionView.h>
#include <opendaw/ui/InstrumentBrowser.h>
#include <opendaw/ui/MidiSettings.h>
#include <opendaw/ui/KeyboardPerformanceView.h>
#include <opendaw/ui/KeyboardArrangerView.h>
#include <opendaw/control/WorkspaceSettings.h>
#include <opendaw/model/Diagnostics.h>
#include <opendaw/bridge/Bridge.h>

class AccessibilityLifetimeAudit;

namespace opendaw::ui
{
class AnalyzerPanel;
class DjView;
class RemoteHostView;
class MainComponent final : public juce::Component, public juce::MenuBarModel, private juce::Timer, private juce::ChangeListener
{
public:
    explicit MainComponent(control::CommandService& commands,std::filesystem::path workspacePreference={});
    bool setWorkspace(control::Workspace,bool persist=true);
    control::Workspace workspace() const noexcept{return workspace_;}
    bool runPianoAutomationSyncTest(const std::string&,const std::filesystem::path&,engine::AudioEngine*);
    void showMcpAutomationForTest(model::ObjectId,bool plugin=false);
    bool runClipEditingForTest(){return arranger_.runClipEditingSmokeTest();}
    void showAnalyzer();
    AnalyzerPanel* analyzerPanelForTest();
    bool setDjMode(bool);
    DjView* djViewForTest() const noexcept{return djView_.get();}
    bool analysisNoteCurrentForTest(model::ObjectId clip) const{return pianoRoll_.clipId()==clip && pianoRoll_.hasSelection();}
    bool navigateAnalysisFinding(const analyzer::Finding&);
    bool clipViewCurrentForTest() const{return arranger_.matchesClipStateForTest();}
    bool dragClipForTest(model::ObjectId id){return arranger_.dragClipForTest(id);}
    double clipPianoOriginForTest() const{return pianoRoll_.clipOrigin();}
    bool matchesMcpAutomationForTest() const{return automationTestView_ && automationTestView_->matchesMcpState();}
    bool editMcpAutomationForTest(model::ObjectId id){return automationTestView_ && automationTestView_->editMcpPointForTest(id);}
    bool runPatternWorkspaceSmokeTest();
    bool runMixerAutomationSmokeTest(engine::AudioEngine&,const std::filesystem::path&);
    bool runSessionInstrumentSmokeTest(engine::AudioEngine&,const std::filesystem::path&);
    bool runLifetimeSmokeTest(AccessibilityLifetimeAudit&,bool leaveOpen);
    ~MainComponent() override;
    void paint(juce::Graphics& g) override;
    void resized() override;
    [[nodiscard]] bool hasValidLayout() const noexcept;
    bool runViewPreferencesSmokeTest();
    void setDawView(control::DawView);
    bool keyPressed(const juce::KeyPress&) override;
    [[nodiscard]] bool runInteractionSmokeTest();
    [[nodiscard]] bool runWorkspaceSmokeTest();
    bool runExportMetadataSmokeTest(engine::AudioEngine&,const std::string&,const std::filesystem::path&);
    bool runLoopFollowSmokeTest(engine::AudioEngine&,const std::string&,const std::filesystem::path&);
    bool runMarkersSmokeTest();
    bool runClusterRemoteNavigationTest();
    bool runMidiMetadataSmokeTest(engine::AudioEngine&,const std::filesystem::path&);
    [[nodiscard]] bool runPianoSmokeTest();
    [[nodiscard]] bool runControllerSmokeTest();
    [[nodiscard]] bool runFileIoRegression(const std::filesystem::path&);
    [[nodiscard]] bool runAudioSmokeTest(const std::filesystem::path&);
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex(int,const juce::String&) override;
    void menuItemSelected(int,int) override;
    std::function<void()> onProjectChanged;
    bool resolveStyleEditorClose(std::function<void()>);
    juce::String updateShutdownBlocker() const;

private:
    friend struct ClusterC38LanAccess;
    friend struct Hotfix1TestAccess;
    friend struct AutomationLayoutTestAccess;
    friend struct Languages40TestAccess;
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    juce::Component::SafePointer<juce::DialogWindow> languageWindow_;
    control::Result dispatch(const control::Command&);
    control::Result beginFileOperation(const control::Command&);
    void pollFileOperation();
    void beginRemoteFile(bool,std::function<bool()>,std::function<void(control::Result)>);
    std::unique_ptr<juce::FileChooser> remoteFileChooser_;bool remoteFilePending_{};
    std::function<void(std::filesystem::path)> remoteFileChoiceForTest_;
    struct FileJob;std::shared_ptr<FileJob> fileJob_;int fileIoTestDelayMs_{};
    void refresh(const control::Result& = {});
    void chooseSave();
    void chooseSaveAs();void chooseSaveFile(model::ProjectType);void chooseLocalNewSong();
    void chooseLocalLoad();
    void pollProjectLifecycle();
    bool externalLifecycleDecisionsForTest_{};
    juce::String lifecycleDialogOperation_,lifecycleDisplayedError_;
    juce::String lifecycleFileDialogOperation_;
    juce::String lifecycleOpenDialogOperation_;
    std::uint64_t lifecycleDisplayedGeneration_{};
    void chooseNewSong();void resolveNewSong(int,std::uint64_t);void continueNewSong();void performNewSong();
    void showMarkers(model::ObjectId selected=0);
    void showMidiInformation();
    int pendingNewChoice_{};bool saveThenNew_{};
    void chooseLoad();
    void chooseLoadFile();
    void chooseImport();
    void showInstrumentBrowser();
    void showSamplerEditor(model::ObjectId);
    void closeInvalidSamplerEditor();
    void showChannelAutomation(model::ObjectId);
    void toggleMasterAutomation();
    void chooseMidiImport();
    void chooseMidiExport(unsigned);
    void mouseDown(const juce::MouseEvent&) override;
    void timerCallback() override;
    void showMidiLearn(const control::ControlTarget&);
    bool openingMidiLearn_{};
    std::uint64_t displayedRevision_{~std::uint64_t{}};
    std::filesystem::path displayedFilePath_;
    bool displayedDirty_{};
    void openPiano(model::ObjectId);
    void showArranger();
    enum MenuAction {openSong=1,saveSong,saveAsSong,undoEdit,redoEdit,toggleMaster,addAudio,addMidi,renameTrack,deleteTrack,
        addClip,copyClip,deleteClip,moveClipLeft,moveClipRight,shortenClip,lengthenClip,masterEffects,aboutApp,systemDiagnosticsAction,
        openPianoAction,showArrangerAction,copyNotes,pasteNotes,deleteNotes,selectAllNotes,quantizeNotes,transposeNotesUp,transposeNotesDown,importMidi,exportMidi0,exportMidi1,markersAction,
        midiInformationAction=50,aiSettingsAction,followPlayheadAction,followMargin48,followMargin96,followMargin160,audioExportAction,songMetadataAction,workspaceClassic=100,workspacePattern,workspaceGroups,makeIndependentAction,workspaceSession,instrumentBrowserAction,returnArrangerPlayback,stopSessionPlayback,
        toggleMixer=300,compactMixer,expandedMixer,showTrackAutomation,pluginBrowserAction,midiSettingsAction,
        keyboardPerformanceAction=350,keyboardDawAction,keyboardArrangerAction,styleEditorAction=354,analyzerAction=355,languageSettingsAction=356,djModeAction=357,arrangerViewAction,mixerViewAction,combinedViewAction,soundFontEditorAction,signalDiagnosisAction,dspMonitorAction,
        clusterSettingsAction=400,clusterCloseSongAction,autoStopAtOutAction,sampleBrowserAction,futureNew=1000,futureImport,futureRecord,futurePlugin,futureDevices};
    bool menuEnabled(int) const;
    void setKeyboardMode(bool);
    std::unique_ptr<KeyboardPerformanceView> keyboardView_;
    std::unique_ptr<DjView> djView_;
    std::unique_ptr<KeyboardArrangerView> keyboardArrangerView_;
    void setKeyboardArrangerMode();
    void showStyleEditor();
    void showSoundFontEditor();
    void showSampleBrowser();
    juce::Component::SafePointer<juce::DialogWindow> sampleBrowserWindow_;
    juce::Component::SafePointer<juce::DialogWindow> soundFontWindow_;
    juce::Component::SafePointer<juce::DialogWindow> styleEditorWindow_;
    l10n::TextButton keyboardMode_{l10n::tr("keyboard.mode")};
    control::CommandService& commands_;
    FollowPlayhead follow_;
    bridge::Bridge aiBridge_{commands_};
    std::unique_ptr<RemoteHostView> remoteView_;
    juce::TextButton clusterNavigate_{"Cluster"},homeNavigate_{"Home"},instrumentNavigate_{"Instrumente / Hosts"},pluginNavigate_{"Plugins / Hosts"};
    juce::Label hostContext_;
    void chooseClusterHost();
    juce::String activateClusterHostContext(const juce::String& peer,const juce::String& label);
    juce::Component::SafePointer<juce::DialogWindow> aiWindow_,exportWindow_,clusterWindow_;
    juce::Component::SafePointer<juce::DialogWindow> analyzerWindow_,signalWindow_;
    juce::Component::SafePointer<juce::DialogWindow> songMetadataWindow_;
    PluginProgressView pluginProgress_;
    ClusterTransferView clusterTransfers_{aiBridge_};
    TransportBar transport_;
    ArrangerView arranger_;
    MixerView mixer_;
    void selectMasterChannel();
    AutomationDockPreference masterDock_;
    TrackAutomationView automationView_;
    juce::Component::SafePointer<TrackAutomationView> automationTestView_;
    MixerResizeHandle mixerResize_,automationResize_;
    int automationHeight_{220},automationResizeStart_{};
    void saveViewPreference();
    model::MixerLayout effectiveMixerLayout() const;
    control::DawViewPreferences editableViewPreferences() const;
    void applyViewPreferences(const control::DawViewPreferences&,bool persist=true);
    std::filesystem::path dawViewPreferencePath() const;
    std::uint64_t displayedViewGeneration_{~std::uint64_t{}};
    bool dawViewSavePending_{};
    double dawViewSaveAfter_{};
    void flushDawViewPreference();
    l10n::ComboBox dawView_;
    bool showAutomation_{};int resizeStartHeight_{};std::optional<int> mixerHeightPreview_;
    juce::MenuBarComponent menuBar_ {this};
    bool masterSelected_ {},testingArranger_ {},pianoActive_ {};
    PianoRollView pianoRoll_;
    PatternWorkspace patternWorkspace_;
    SessionView sessionView_;
    control::Workspace workspace_{control::Workspace::classic};
    std::filesystem::path workspacePreference_;
    std::vector<model::ObjectId> linkPatternIds_;
    std::uint64_t linkMenuRevision_{};
    juce::TooltipWindow tooltips_{this,600};
    l10n::Label footer_;
    l10n::TextButton dspIndicator_;
    juce::Component::SafePointer<juce::DialogWindow> dspMonitorWindow_;
    std::uint64_t nextDspIndicatorUs_{}, dspIndicatorPool_{}, dspIndicatorMisses_{}, dspIndicatorDeviceMisses_{};
    void refreshDspIndicator();
    void showDspMonitor();
    juce::TextButton mcpStatus_{"MCP"};
    std::unique_ptr<ManagedMcp> managedMcp_;
    juce::Component::SafePointer<juce::DialogWindow> mcpServerWindow_;
    bool managedMcpRestored_{};
    void configureManagedMcp();
    void refreshManagedMcp();
    void showManagedMcpMenu();
    void showManagedMcpSettings();
    void showAiSettings(const juce::String& session = {});
    void applyManagedMcp(ManagedMcp::Action, ManagedMcp::Settings, juce::String token);
    void managedMcpPower(bool enable);
    void layoutManagedMcp(juce::Rectangle<int> area, bool showFooter);
    std::optional<control::ImportMidiFile> pendingDefaultMidi_;
    std::uint64_t pendingDefaultRevision_{};
    l10n::TextButton load_ { l10n::tr("common.open") }, save_ { l10n::tr("common.save") }, saveAs_ { l10n::tr("common.save_as") }, undo_ { l10n::tr("common.undo") }, redo_ { l10n::tr("common.redo") };
    l10n::Label songTitle_, hints_;
    std::unique_ptr<juce::FileChooser> chooser_;
    std::unique_ptr<MidiInputRouter> midiInput_;
    juce::Component::SafePointer<juce::DialogWindow> midiWindow_;
    juce::Component::SafePointer<juce::DialogWindow> settingsWindow_,instrumentWindow_,pluginWindow_,diagnosticsWindow_;
    static constexpr int languageLocaleFirst=8000;
    juce::Component::SafePointer<juce::DialogWindow> aboutWindow_;
    juce::Component::SafePointer<juce::DialogWindow> samplerWindow_;
    juce::Component::SafePointer<juce::DialogWindow> markersWindow_;
    juce::Component::SafePointer<juce::DialogWindow> midiInformationWindow_;
    model::ObjectId samplerTrack_{};
    std::uint64_t samplerRevision_{~std::uint64_t{}};
};
}
