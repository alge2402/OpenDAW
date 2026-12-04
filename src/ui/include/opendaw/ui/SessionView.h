#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class SessionView final : public juce::Component,private juce::Timer
{
public:
    explicit SessionView(control::CommandService&);~SessionView() override{stopTimer();}
    std::function<control::Result(const control::Command&)> onCommand;
    void refresh();void paint(juce::Graphics&) override;void resized() override;
    void mouseDown(const juce::MouseEvent&) override;void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override;
    bool runSmokeTest(engine::AudioEngine&);
private:
    control::Result send(const control::Command&);control::Result edit(control::SessionEdit);
    void timerCallback() override;void controls();void selectCell(int row,int column);
    const model::SceneSlot* selectedSlot() const;
    control::CommandService& commands_;std::uint64_t revision_{~std::uint64_t{}};bool syncing_{};
    model::ObjectId sceneId_{},trackId_{};int rowScroll_{},columnScroll_{};
    struct Row{control::SceneSummary scene;std::vector<model::SceneSlot> slots;};std::vector<Row> rows_;
    std::vector<control::TrackSummary> tracks_;std::vector<control::PatternSummary> patterns_,available_;
    std::vector<engine::LiveTrackState> live_;
    l10n::ComboBox scene_,track_,pattern_,quant_;
    l10n::TextEditor name_;
    l10n::TextButton create_{"Scene +"},rename_{l10n::tr("common.rename")},duplicate_{l10n::tr("common.duplicate")},remove_{l10n::tr("style.clear_ascii")},assign_{"Slot zuweisen"},clear_{"Slot leeren"},play_{"Clip starten"},stop_{"Clip stoppen"},playScene_{"Scene starten"},stopAll_{"Session stoppen"},arranger_{"Arranger-Wiedergabe"};
    l10n::Label status_;
};
}
