#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/ui/AutomationCurveTools.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <opendaw/ui/TimelineTransform.h>
namespace opendaw::ui
{
class PluginAutomationLane final:public juce::Component
{
public:
    std::function<void(const juce::MouseEvent&,const juce::MouseWheelDetails&)> onWheel;
    explicit PluginAutomationLane(control::CommandService&);
    std::function<control::Result(const control::Command&)> onCommand;
    void bindTimeline(TimelineTransform* view){timeline_=view;repaint();}
    void setPlayhead(double tick){playhead_=tick;repaint();}
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override;
    void refresh(model::ObjectId,double start);
    void selectPlugin(model::ObjectId slot);
    void resized() override;void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;void mouseUp(const juce::MouseEvent&) override;
    bool runCurveSmokeTest();
    bool matchesMcpState() const;
    bool keyPressed(const juce::KeyPress&) override;
    void setTimelineScale(double quarter){quarterPixels_=quarter;repaint();}
private:
    TimelineTransform* timeline_{};double playhead_{-1},panStart_{};int panX_{};bool panning_{};
    std::uint64_t selectionGeneration_{~std::uint64_t{}};
    AutomationCurveToolbar curveTools_;AutomationSegmentSelection segment_;
    std::string selectionParameter_;model::ObjectId selectionSlot_{};
    double quarterPixels_{28};
    std::size_t parameterOffset_{};bool moreParameters_{};
    l10n::TextButton previousParameters_{"<"},nextParameters_{">"};
    void selectSlot();void selectParameter();void commit();void erase();
    model::Tick tickAt(float) const;double valueAt(float) const;juce::Point<float> position(const model::AutomationPoint&) const;
    control::CommandService& commands_;model::ObjectId channel_{},slot_{},selected_{};std::uint64_t revision_{};double start_{};bool refreshing_{},dragging_{};
    std::vector<model::PluginSlot> slots_;std::vector<control::PluginParameterInfo> parameters_;std::vector<model::AutomationPoint> points_;model::AutomationPoint preview_{};
    l10n::ComboBox slotsBox_,parameterBox_;l10n::ToggleButton enabled_{"Kurve aktiv"};l10n::TextButton remove_{l10n::tr("automation.delete_point")};
};
}
