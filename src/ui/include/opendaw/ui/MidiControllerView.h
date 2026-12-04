#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <unordered_set>
#include <opendaw/ui/TimelineTransform.h>
namespace opendaw::ui
{
class MidiControllerView final : public juce::Component,private juce::ScrollBar::Listener
{
public:
    explicit MidiControllerView(control::CommandService&);
    std::function<control::Result(const control::Command&)> onCommand;
    void bindTimeline(TimelineTransform* view,double origin){timeline_=view;origin_=origin;keyWidth=view?int(view->left()):64;}
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override;
    void setPlayhead(double tick){playhead_=tick;repaint();}
    void setTimeline(double start,double scale){start_=start;scale_=scale;repaint();}
    void refresh(model::ObjectId,double viewStart,double pixelsPerTick,model::Tick snapTicks);
    void paint(juce::Graphics&) override;void resized() override;
    void mouseDown(const juce::MouseEvent&) override;void mouseDrag(const juce::MouseEvent&) override;void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    bool runInteractionSmokeTest();
private:
    friend class PianoRollView;
    struct Lane {model::MidiEventKind kind{model::MidiEventKind::cc};int number{1},channel{1};};
    static constexpr int header=64,laneHeight=72;
    int keyWidth{64};TimelineTransform* timeline_{};double origin_{};
    void scrollBarMoved(juce::ScrollBar*,double) override;void syncControls();void configureLane();void eraseSelection();void applySelection();
    bool matches(const Lane&,const model::MidiEventSummary&) const;
    int x(model::Tick) const;model::Tick tick(int x) const;int maximum(model::MidiEventKind) const;
    int laneAt(int y) const;juce::Rectangle<int> laneBounds(int) const;juce::Point<int> eventPoint(const model::MidiEventSummary&,int) const;
    std::vector<model::MidiEvent> selectedData();std::optional<std::vector<std::uint8_t>> payloadText() const;
    control::Result send(const control::Command&);
    control::CommandService& commands_;model::ObjectId clipId_{};model::Tick length_{},snap_{};std::uint64_t revision_{};
    double playhead_{-1};
    double start_{},scale_{1},scroll_{};std::vector<Lane> lanes_{{model::MidiEventKind::cc,1,1},{model::MidiEventKind::pitchBend,0,1},{model::MidiEventKind::cc,7,1}};
    std::vector<model::MidiEventSummary> events_;std::unordered_set<model::ObjectId> selection_;
    std::vector<model::MidiEvent> original_,draft_;bool creating_{},dragging_{};int gestureLane_{};juce::Point<int> down_;
    l10n::ComboBox lane_,kind_,channel_;l10n::Slider number_,value_;l10n::TextEditor position_,hex_;
    l10n::TextButton add_{"Lane +"},remove_{"Lane -"},apply_{l10n::tr("automation.values")},erase_{l10n::tr("common.delete")};l10n::Label status_;
    juce::ScrollBar vertical_{true};
    model::Tick firstTick_{};

};
}
