#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/ui/AutomationCurveTools.h>
#include <opendaw/ui/PluginAutomationLane.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <opendaw/ui/TimelineTransform.h>
namespace opendaw::ui
{
class TrackAutomationView final : public juce::Component, private juce::Timer
{
public:
    explicit TrackAutomationView(control::CommandService&);
    std::function<void(const juce::MouseEvent&,const juce::MouseWheelDetails&)> onWheel;
    void configureInline(model::ObjectId,std::array<bool,3>,bool plugins);
    void configureStandalone(model::ObjectId id){inline_=false;channelBox_.setVisible(true);setChannel(id);}
    std::function<void(std::array<bool,3>,bool)> onInlineViewChanged;
    std::function<control::Result(const control::Command&)> onCommand;std::function<void()> onClose;
    void bindTimeline(TimelineTransform*);
    void timelineChanged();
    void setPlayhead(double tick){
#if JUCE_LINUX
        if(playhead_==tick)return;
#endif
        playhead_=tick;pluginLane_.setPlayhead(tick);repaint();}
    double songX(double tick) const{return timeline_?double(juce::roundToInt(timeline_->x(tick))):184+(tick-start_)*quarterPixels_/960;}
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override;
    void setChannel(model::ObjectId);model::ObjectId channel() const{return channel_;}
    void setTimeline(double tick){if(timeline_){timeline_->setStart(tick);return;}start_=tick;if(pluginMode_.getToggleState())pluginLane_.refresh(channel_,start_);repaint();}void refresh();
    bool runCurveSmokeTest();
    bool runRangeSmokeTest(model::ObjectId);
    bool matchesMcpState() const;bool editMcpPointForTest(model::ObjectId);
    void showMcpPluginForTest(bool show){pluginMode_.setToggleState(show,juce::dontSendNotification);if(pluginMode_.onClick)pluginMode_.onClick();else refresh();}
    void paint(juce::Graphics&) override;void resized() override;
    void mouseDown(const juce::MouseEvent&) override;void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;bool runSmokeTest(model::ObjectId);
    void setTimelineScale(double quarter){if(timeline_){timeline_->zoom(quarter,timeline_->left());return;}quarterPixels_=quarter;pluginLane_.setTimelineScale(quarter);repaint();}
private:
    friend struct Hotfix1TestAccess;
    friend struct AutomationLayoutTestAccess;
    void timerCallback() override{if(isShowing() && revision_!=commands_.snapshot().revision)refresh();}
    bool laneVisible(unsigned n) const{return inline_?inlineVisible_[n]:info_.visible[n];}
    bool inline_{};std::array<bool,3> inlineVisible_{true,true,false};
    TimelineTransform* timeline_{};double playhead_{-1},panStart_{};int panX_{};bool panning_{};
    std::uint64_t selectionGeneration_{~std::uint64_t{}};
    AutomationCurveToolbar curveTools_;AutomationSegmentSelection segment_;
    double quarterPixels_{28};
    control::Result send(control::MixerEdit);int laneAt(int y) const;juce::Rectangle<int> laneBounds(unsigned) const;
    model::Tick tickAt(int) const;double valueAt(unsigned,int) const;juce::Point<float> position(unsigned,const model::AutomationPoint&) const;
    void erase();void copy();void paste();
    void cut();
    bool rangeDragging_{};
    std::optional<std::pair<model::Tick,model::Tick>> range_;
    std::vector<control::WritePoint> rangeClipboard_;
    model::AutomationTarget rangeTarget_{};model::Tick rangeLength_{};
    control::CommandService& commands_;model::ObjectId channel_{},selected_{};unsigned selectedLane_{};
    control::ChannelAutomationInfo info_;std::uint64_t revision_{};double start_{};
    std::array<std::vector<model::AutomationPoint>,3> points_;std::vector<model::ObjectId> channels_;
    model::AutomationPoint preview_{};bool dragging_{},copyDrag_{};model::Tick pasteTick_{};
    std::optional<std::pair<model::AutomationTarget,model::AutomationPoint>> clipboard_;
    PluginAutomationLane pluginLane_;l10n::ToggleButton pluginMode_{l10n::tr("automation.plugin")};
    l10n::Label masterLabel_;l10n::ComboBox channelBox_;std::array<l10n::ToggleButton,3> visible_,enabled_;
    l10n::TextButton copy_{l10n::tr("common.copy")},paste_{l10n::tr("style.paste_ascii")},delete_{l10n::tr("style.clear_ascii")},close_{"X"};
};
class MixerResizeHandle final : public juce::Component
{
public:
    std::function<void(int,bool)> onResize;std::function<void()> onBegin;
    MixerResizeHandle(){setMouseCursor(juce::MouseCursor::UpDownResizeCursor);}
    void mouseDown(const juce::MouseEvent& e) override{startY_=e.getScreenY();if(onBegin)onBegin();}
    void mouseDrag(const juce::MouseEvent& e) override{if(onResize)onResize(startY_-e.getScreenY(),false);}
    void mouseUp(const juce::MouseEvent& e) override{if(onResize)onResize(startY_-e.getScreenY(),true);}
    void paint(juce::Graphics& g) override{g.setColour(juce::Colour(0xff606775));g.fillRoundedRectangle(float(getWidth()/2-30),2,60,3,1);}
private:
    int startY_{};
};
}
