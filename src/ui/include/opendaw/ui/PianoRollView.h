#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <opendaw/ui/FollowPlayhead.h>
#include <opendaw/ui/MidiControllerView.h>
#include <unordered_set>
#include <opendaw/ui/TimelineTransform.h>

namespace opendaw::ui
{
class PianoRollView final : public juce::Component,private juce::ScrollBar::Listener
{
public:
    explicit PianoRollView(control::CommandService&);
    ~PianoRollView() override;
    void applyViewPreferences();
    std::function<void(const control::DawViewPreferences&)> onViewPreferences;
    void visibilityChanged() override;
    void focusLost(FocusChangeType) override;
    juce::String displayedNote(int pitch) const;
    std::function<control::Result(const control::Command&)> onCommand;
    std::function<void()> onClose,onActivated;
    void setReturnLabel(const juce::String& label){back_.setButtonText(label);}
    bool openClip(model::ObjectId);
    bool focusAnalysisNote(model::ObjectId,double songTick);
    void clearClip();
    FollowPlayhead* follow{};
    void updateTransport(double tick,bool playing);
    bool runFollowSmokeTest();
    void refresh();
    int minimumEditorHeight() const{return controllers_.isVisible()?toolbarHeight+rulerHeight+64+scrollbarSize+48+MidiControllerView::header+2*MidiControllerView::laneHeight:270;}
    std::function<void()> onLayoutRequirementsChanged;
    TimelineTransform& timeline() noexcept{return timeline_;}
    double clipOrigin() const;
    int songX(double tick) const{return juce::roundToInt(timeline_.x(tick));}
    void setTimelineGutter(int);
    std::function<void()> onTimelineChanged;
    bool runTimelineSyncTest(const std::string&);
    [[nodiscard]] double viewStartTick() const noexcept{return viewStart_;}
    [[nodiscard]] bool hasClip() const {return clipId_!=0;}
    [[nodiscard]] bool hasSelection() const {return !selection_.empty();}
    [[nodiscard]] bool hasClipboard() const {return !clipboard_.empty();}
    [[nodiscard]] bool canQuantize() const {return hasClip() && snapTicks()>0 && !notes_.empty();}
    [[nodiscard]] model::ObjectId clipId() const {return clipId_;}
    void selectAll();
    void copySelection();
    void paste();
    void deleteSelection();
    void quantizeSelection();
    void transpose(int semitones);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    bool runInteractionSmokeTest();
    bool runAuditionSmokeTest(engine::AudioEngine&);
    bool runControllerSmokeTest();
private:
    friend struct AutomationLayoutTestAccess;
    enum class Gesture {none,create,move,resize,velocity,marquee};
    static constexpr int toolbarHeight=96,rulerHeight=24,scrollbarSize=14;
    int rowHeight{14};
    void startAudition(int pitch,int channel);
    void stopAudition();
    void auditionOptions();
    int auditionPitch_{-1},auditionChannel_{1};
    bool keyAudition_{};
    l10n::ToggleButton audition_{l10n::tr("piano.audition")};
    l10n::TextButton auditionOptions_{l10n::tr("piano.audition_options")};
    l10n::Slider auditionVelocity_,verticalZoom_;
    l10n::Label auditionStatus_;
    control::Result send(const control::Command&);
    void scrollBarMoved(juce::ScrollBar*,double) override;
    void updateScrollbars();
    void updateControls();
    juce::Rectangle<int> grid() const;
    juce::Rectangle<int> velocities() const;
    double pixelsPerTick() const;
    model::Tick tickAt(int x) const;
    model::Tick snapTicks() const;
    model::Tick snap(model::Tick tick) const;
    int pitchAt(int y) const;
    juce::Rectangle<int> noteBounds(const model::MidiNote&) const;
    int noteX(model::Tick tick) const;
    std::vector<model::ObjectId> selectedIds() const;
    std::vector<model::MidiNote> selectedNotes() const;
    const model::MidiNote* hitNote(juce::Point<int>) const;
    void changeVelocity(int);
    void changeChannel(int);
    void commitGesture();
    int keyWidth{64};
    TimelineTransform timeline_;bool syncingTimeline_{},panning_{};double panStart_{};
    void timelineChanged();
    control::CommandService& commands_;
    MidiControllerView controllers_;
    l10n::ToggleButton showControllers_{l10n::tr("piano.controllers")};
    model::ObjectId clipId_ {};
    model::MidiClipSummary clip_;
    model::TimeSignature meter_;
    std::uint64_t revision_ {};
    std::vector<model::MidiNote> notes_,original_,preview_;
    std::vector<model::NoteData> clipboard_;
    std::unordered_set<model::ObjectId> selection_,selectionBefore_;
    Gesture gesture_ {Gesture::none};
    juce::Point<int> down_;
    juce::Rectangle<int> marquee_;
    model::MidiNote anchor_;
    model::Tick cursor_ {};
    double playhead_{-1};
    bool transportPlaying_{};
    double viewStart_ {},scrollY_ {};
    int insertVelocity_ {100},insertChannel_ {1};
    std::optional<int> centrePitch_;
    bool velocityEditing_ {};
    l10n::TextButton back_ {"Arranger"},all_ {l10n::tr("common.all")},copy_ {l10n::tr("common.copy_short")},paste_ {l10n::tr("common.paste")},remove_ {l10n::tr("common.delete")},quantize_ {l10n::tr("piano.quantize_short")},addBar_ {l10n::tr("piano.add_bar")};
    l10n::TextButton octaveDown_ {"-12"},downButton_ {"-1"},upButton_ {"+1"},octaveUp_ {"+12"};
    l10n::Label title_,snapLabel_,zoomLabel_,velocityLabel_,channelLabel_;
    l10n::ComboBox snap_,channel_;
    l10n::Slider zoom_,velocity_;
    juce::ScrollBar horizontal_ {false},vertical_ {true};
};
}
