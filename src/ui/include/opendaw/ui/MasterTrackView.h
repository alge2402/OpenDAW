#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/ui/AutomationCurveTools.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace opendaw::ui
{
class MasterTrackView final : public juce::Component
{
public:
    explicit MasterTrackView(control::CommandService&);
    std::function<control::Result(const control::Command&)> onCommand;
    std::function<void()> onSelected;
    void refresh();
    void setTimeline(double startTick);
    void showEffects();
    bool runCurveSmokeTest();
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    bool runInteractionSmokeTest();
    void setTimelineScale(double quarter){quarterPixels_=quarter;repaint();}
private:
    std::uint64_t selectionGeneration_{~std::uint64_t{}};
    AutomationCurveToolbar curveTools_;AutomationSegmentSelection segment_;
    double quarterPixels_{28};
    control::Result send(const control::Command&);
    model::MasterParameter parameter() const;
    juce::Rectangle<int> graph() const;
    model::Tick tickAt(int x) const;
    double valueAt(int y) const;
    juce::Point<float> pointPosition(const model::AutomationPoint&) const;
    void updateControls();
    void deletePoint();
    const model::EffectSlot* selectedEffect() const;
    control::CommandService& commands_;
    control::MasterSummary master_;
    model::TimeSignature meter_;
    std::vector<model::AutomationPoint> points_;
    std::vector<model::EffectSlot> effects_;
    std::uint64_t revision_ {};
    double viewStart_ {};
    model::ObjectId selectedPoint_ {}, selectedEffect_ {};
    model::AutomationPoint preview_;
    bool dragging_ {}, volumeEditing_ {}, panEditing_ {};
    l10n::Slider volume_,pan_;
    l10n::ComboBox mode_,effectList_;
    l10n::ToggleButton enabled_ {"Aktiv"},bypass_ {l10n::tr("fx.bypass")};
    l10n::TextButton deletePoint_ {l10n::tr("automation.delete_point")},addFx_ {"Slot +"},applyFx_ {l10n::tr("common.apply")},removeFx_ {"Slot -"},upFx_ {l10n::tr("fx.move_up")},downFx_ {l10n::tr("fx.move_down")};
    l10n::TextEditor effectName_,effectIdentifier_;
};
}
