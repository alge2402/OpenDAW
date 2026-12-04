#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <opendaw/ui/FollowPlayhead.h>
#include <unordered_set>
#include <unordered_map>
#include <opendaw/ui/TrackAutomationView.h>

namespace opendaw::bridge {class Bridge;}
namespace opendaw::ui
{
class ArrangerView final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer, private juce::ScrollBar::Listener
{
public:
    explicit ArrangerView(control::CommandService&);
    std::function<control::Result(const control::Command&)> onCommand;
    std::function<void()> onSelectionChanged;
    std::function<void(model::ObjectId)> onRecordArm;
    std::function<void(double)> onTimelineChanged;
    std::function<void(model::ObjectId)> onOpenMidiClip;
    std::function<void(model::ObjectId)> onEditMarker;
    bool runMarkerSmokeTest();
    [[nodiscard]] model::ObjectId selectedTrackId() const {return selectedTrack_;}
    [[nodiscard]] std::optional<model::MidiClipSummary> selectedTimelineClipData() const {if(auto* c=selectedClip())return *c;return {};}
    [[nodiscard]] std::optional<model::MidiClipSummary> selectedClipData() const {if(auto* c=selectedClip();c && !audioIds_.contains(c->id))return *c;return {};}
    [[nodiscard]] bool selectedTrackIsMidi() const {auto* t=selectedTrack();return t && t->info.kind==model::TrackKind::midi;}
    double timelineZoom() const noexcept{return pixelsPerQuarter;}
    [[nodiscard]] double viewStartTick() const {return viewStart_;}
    TrackAutomationView* automationEditorForTest(model::ObjectId id) const
    {const auto at=automationPanels_.find(id);return at==automationPanels_.end()?nullptr:&at->second->view;}
    [[nodiscard]] juce::Rectangle<int> trackLaneBounds(std::size_t row) const
    {return timeline().withY(timeline().getY()+trackTop(row)-juce::roundToInt(scrollY_)).withHeight(rowHeight).getIntersection(timeline());}
    std::optional<model::PatternInstance> selectedPatternInstance() const {const auto i=instances_.find(selectedClip_);if(i!=instances_.end())return i->second;return {};}
    model::ObjectId sequenceForClip(model::ObjectId) const;
    bool runPatternSmokeTest(model::ObjectId);
    bool hasSelectedClip() const {return selectedClip()!=nullptr;}
    void setPlayhead(double tick){playhead_=tick;repaint();}
    bool runSubmixSmokeTest();
    void createSubmix(){addTrackToSelection(model::TrackKind::submix,"Submix");}
    void createTrack(model::TrackKind kind){if(kind==model::TrackKind::clusterHost)addCluster_.onClick();else if(kind==model::TrackKind::audio)addAudio_.onClick();else addMidi_.onClick();}
    void setClusterBridge(bridge::Bridge* value){clusterBridge_=value;}
    std::function<void()> onClusterDetails;
    // A model-only worker view supplies presentation from its authenticated
    // owner context, without acquiring the local coordinator's command bridge.
    std::function<juce::String(const control::TrackSummary&)> clusterStateLabel;
    std::function<void(model::ObjectId)> onClusterAutomation;
    void focusTrackName(){trackName_.grabKeyboardFocus();trackName_.selectAll();}
    void createSelectedClip(){addClip_.onClick();}
    void deleteSelectedTrack(){deleteTrack_.onClick();}
    void moveSelectedClipBy(model::Tick);
    void resizeSelectedClipBy(model::Tick);
    ~ArrangerView() override;
    juce::String selectedAudioDescription() const;
    void chooseAudioImport(model::ObjectId,model::Tick,model::ObjectId replaceClip=0);
    void importAudioFiles(const juce::StringArray&,model::ObjectId,model::Tick,model::ObjectId replaceClip=0);
    std::function<bool()> audioImportReady;
    bool isInterestedInFileDrag(const juce::StringArray&) override;
    void filesDropped(const juce::StringArray&,int,int) override;
    FollowPlayhead* follow{};
    void updateTransport(double tick,bool playing);
    bool runFollowSmokeTest();
    void refresh();
    void setEmptyMessage(juce::String message){if(emptyMessage_!=message){emptyMessage_=std::move(message);repaint();}}
    void setAutomationPreference(std::filesystem::path);
    void setAutomationExpanded(model::ObjectId,bool);
    bool automationExpanded(model::ObjectId) const;
    juce::Rectangle<int> automationBounds(model::ObjectId) const;
    void setAutomationHeight(model::ObjectId,int);
    std::function<void()> onMasterAutomation;
    void revealAnalysisTick(double tick){viewStart_=std::max(0.,tick-480);updateScrollbars();if(onTimelineChanged)onTimelineChanged(viewStart_);repaint();}
    void selectTrack(model::ObjectId);
    void selectClip(model::ObjectId);
    void copySelectedClip(); // Existing duplicate-after-end entry point.
    void copyClipsToClipboard(bool cut=false);
    void pasteClips();
    bool keyPressed(const juce::KeyPress&) override;
    bool runClipEditingSmokeTest();
    bool dragClipForTest(model::ObjectId);
    bool matchesClipStateForTest() const;

    void deleteSelection();
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    // Exercises the same gesture-to-command path as mouse interaction, without OS input injection.
    [[nodiscard]] bool runInteractionSmokeTest();
    [[nodiscard]] bool runOpenClipSmokeTest();
    [[nodiscard]] bool runAudioEditingSmokeTest(model::ObjectId);
    [[nodiscard]] bool runAudioSmokeTest(model::ObjectId,model::ObjectId);
private:
    juce::String emptyMessage_;
    friend struct Hotfix1TestAccess;
    friend struct AutomationLayoutTestAccess;
    struct AutomationPanel : juce::Component
    {
        explicit AutomationPanel(control::CommandService& c):view(c){addAndMakeVisible(view);addAndMakeVisible(grip);}
        void resized() override{auto r=getLocalBounds();grip.setBounds(r.removeFromBottom(8));view.setBounds(r);}
        TrackAutomationView view;MixerResizeHandle grip;int resizeStart{};
    };
    int trackTop(std::size_t) const;
    void updateAutomationPanels();void saveAutomationPreference();
    juce::Identifier automationKey(model::ObjectId) const;
    void prepareAutomationIdentity();
    juce::String automationProjectKey_;
    juce::var automationPreferences_;std::filesystem::path automationPreference_;
    std::unordered_map<model::ObjectId,std::unique_ptr<AutomationPanel>> automationPanels_;
    std::unordered_map<model::ObjectId,std::unique_ptr<l10n::TextButton>> automationToggles_;
    juce::Component automationViewport_;l10n::TextButton masterAutomation_{l10n::tr("hotfix.automation.master")};
    std::vector<int> rowOffsets_;
    std::uint64_t automationGeneration_{~std::uint64_t{}};
    control::Result addTrackToSelection(model::TrackKind,const std::string&);
    friend struct ArrangerClusterTestAccess;
    struct ClusterChoice {juce::String nodeId,name,label;bool available{};};
    struct ClusterJobLink {juce::String id;model::ObjectId host{},clip{};std::uint64_t generation{};std::optional<model::AudioClip> source;};
    bridge::Bridge* clusterBridge_{}; // Borrowed; owned by MainComponent, outlives this view.
    std::vector<ClusterJobLink> clusterJobLinks_;
    std::uint64_t clusterGeneration_{};
    std::unique_ptr<juce::FileChooser> clusterRenderChooser_;
    std::unordered_map<model::ObjectId,std::unique_ptr<l10n::Slider>> clusterFaders_;
    std::unordered_map<model::ObjectId,std::unique_ptr<l10n::Slider>> groupPans_;
    std::unordered_map<model::ObjectId,std::unique_ptr<l10n::TextButton>> groupAutomation_;
    std::unordered_map<model::ObjectId,std::unique_ptr<juce::ComboBox>> clusterModes_;
    std::unordered_map<model::ObjectId,std::unique_ptr<l10n::TextButton>> clusterRenderButtons_;
    model::ObjectId clusterMidiHit(juce::Point<int>) const;
    void updateClusterControls();
    std::vector<ClusterChoice> clusterChoices() const;
    static std::vector<ClusterChoice> clusterChoices(const juce::var&);
    static bool clusterWorkerAvailable(const juce::var&);
    juce::String clusterTrackState(const control::TrackSummary&) const;
    juce::String clusterJobText(const ClusterJobLink&,bool result=false) const;
    void showClusterMenu(model::ObjectId);
    void showClusterError(const juce::String&);
    bool setClusterWorker(model::ObjectId,model::ClusterExecution,const juce::String& = {});
    juce::String clusterExecutionWorker(model::ObjectId,bool localOverride,bool& fallback);
    juce::String submitClusterAnalysis(model::ObjectId,bool localOverride=false);
    void submitClusterRender(model::ObjectId);
    void showClusterJob(const juce::String&);
    void showClipClusterJobs(model::ObjectId);
    void updateClusterJobs();
    void drawClusterJobs(juce::Graphics&,const control::TrackSummary&,juce::Rectangle<int>);
    void showClusterLinkMenu(model::ObjectId);
    struct DisplayTrack { control::TrackSummary info; std::vector<model::MidiClipSummary> clips; };
    int headerHeight{98};
    static constexpr int markerHeight=24, rulerHeight = 28+markerHeight, trackWidth = 184, rowHeight = 64, scrollbarSize = 14;
    juce::Rectangle<int> markerBounds(const model::SongMarker&) const;
    std::vector<model::SongMarker> markers_;
    std::optional<model::SongMarker> dragMarker_;model::Tick markerPreview_{};
    double pixelsPerQuarter = 28.0;
    int regionDrag_{};model::SongRegion regionPreview_;
    void scrollBarMoved(juce::ScrollBar*, double) override;
    [[nodiscard]] int rowAt(int y) const;
    [[nodiscard]] model::Tick tickAt(int x) const;
    [[nodiscard]] model::Tick snap(model::Tick) const;
    [[nodiscard]] double pixelsPerTick() const { return pixelsPerQuarter / static_cast<double>(model::ticksPerQuarter); }
    [[nodiscard]] juce::Rectangle<int> timeline() const;
    [[nodiscard]] juce::Rectangle<int> clipBounds(std::size_t row, const model::MidiClipSummary&) const;
    [[nodiscard]] const model::MidiClipSummary* selectedClip() const;
    [[nodiscard]] const DisplayTrack* selectedTrack() const;
    void timerCallback() override;
    void startNextImport();
    void showTrackMenu(model::ObjectId);
    model::ObjectId draggedTrack_{};int trackDropRow_{-1};
    void showAudioMenu(model::ObjectId,model::Tick);
    void drawAudioWaveform(juce::Graphics&,const model::MidiClipSummary&,juce::Rectangle<int>);
    void updateControls();
    void updateAudioRecordingControls();
    void updateScrollbars();
    void addClipAt(model::ObjectId, model::Tick);
    control::Result send(const control::Command&);
    control::CommandService& commands_;
    std::vector<DisplayTrack> tracks_;
    std::unordered_set<model::ObjectId> audioIds_;
    std::unordered_map<model::ObjectId,model::AudioClip> audioClips_;
    std::shared_ptr<const engine::BuildStatus> audioStatus_;
    std::unique_ptr<juce::FileChooser> audioChooser_;
    juce::StringArray importFiles_;
    model::ObjectId importTrack_{},replaceClip_{};
    model::Tick importTick_{};
    std::uint64_t importJob_{},importGeneration_{};
    bool importNextPending_{};
    int importIndex_{};
    juce::String importMessage_;
    void showClipMenu(juce::Point<int>);
    void finishGroupDrag();
    std::vector<control::ClipChange> groupPreview_;
    std::vector<control::ClipCopy> dragGroup_;
    std::vector<model::ObjectId> dragIds_;
    model::ObjectId selectionAnchor_{};
    bool groupGesture_{},toggleSelection_{};
    bool leftTrim_{};
    model::AudioClip dragSource_;
    std::uint64_t previewOffset_{},previewFrames_{};
    std::unordered_map<model::ObjectId,model::PatternInstance> instances_;
    double playhead_{};
    model::TimeSignature meter_;
    std::uint64_t revision_ {};
    model::ObjectId selectedTrack_ {}, selectedClip_ {};
    l10n::TextButton addAudio_ { "+ Audio" }, addMidi_ { "+ MIDI" }, addCluster_ { l10n::tr("cluster.arranger.add") }, rename_ { l10n::tr("arranger.rename") }, deleteTrack_ { l10n::tr("arranger.delete_track") };
    l10n::TextButton addClip_ { "+ Clip" }, copyClip_ { "Dupl." }, deleteClip_ { l10n::tr("arranger.delete_clip") };
    l10n::TextButton arm_{l10n::tr("arranger.arm")};
    l10n::Label inputLabel_,inputStatus_;
    l10n::ComboBox inputChoice_;
    l10n::ToggleButton monitor_{"Monitoring"};
    l10n::TextEditor trackName_;
    juce::ScrollBar vertical_ { true }, horizontal_ { false };
    double scrollY_ {}, viewStart_ {};
    bool dragging_ {}, resizing_ {}, copying_ {},dragAudio_ {};
    model::MidiClipSummary dragOriginal_, preview_;
    model::ObjectId previewTrack_ {};
    int dragStartX_ {};
};
}

