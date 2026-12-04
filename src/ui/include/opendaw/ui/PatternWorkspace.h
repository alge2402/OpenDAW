#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/ui/RangeValue.h>
namespace opendaw::ui
{
class PatternWorkspace final : public juce::Component
{
public:
    explicit PatternWorkspace(control::CommandService&);
    std::function<control::Result(const control::Command&)> onCommand;
    std::function<void(model::ObjectId)> onOpenSequence;
    void setGroupsMode(bool);
    void refresh();
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override;
    bool runSmokeTest();
    model::ObjectId currentPattern() const noexcept{return patternId_;}
private:
    struct Row {control::TrackSummary track;model::ObjectId sequence{};std::vector<model::MidiNote> notes;int pitch{60},channel{1};};
    control::Result send(const control::Command&);
    control::Result edit(control::PatternEdit);
    void createSound(bool drum);
    void openSelected();
    void applyStep(int row,int cell,bool enabled,int velocity);
    int rowAt(int y) const;
    juce::Rectangle<int> grid() const;
    const control::PatternSummary* selectedPattern() const;
    control::CommandService& commands_;
    bool groupsMode_{},overview_{true},syncing_{},dragVelocity_{};
    std::uint64_t revision_{};
    model::ObjectId patternId_{},groupId_{},selectedTrack_{};
    int rowScroll_{},selectedStep_{-1},dragRow_{-1},dragStep_{-1},dragStartY_{},dragValue_{};
    std::uint64_t dragRevision_{};
    std::vector<control::PatternSummary> patterns_;
    std::vector<control::GroupSummary> groups_;
    std::vector<control::TrackSummary> tracks_;
    std::vector<model::SoundSlot> slots_;
    std::vector<Row> rows_;
    l10n::ComboBox patternBox_,groupBox_,trackBox_,resolution_,bars_;
    l10n::TextEditor patternName_,groupName_,soundName_,length_;
    RangeValue page_;
    l10n::Slider velocity_,pitch_,channel_;
    l10n::TextButton newPattern_{"Pattern +"},copyPattern_{l10n::tr("common.copy_short")},renamePattern_{l10n::tr("common.rename")},deletePattern_{l10n::tr("style.clear_ascii")},place_{"Im Song platzieren"};
    l10n::TextButton applyLength_{juce::String::fromUTF8("Länge setzen")},applyVelocity_{"Step-Velocity"},piano_{"Piano Roll"},addLane_{"Spur zuordnen"},removeLane_{"Lane entfernen"};
    l10n::TextButton drum_{"+ Drum"},instrument_{"+ Instrument"},newGroup_{"Group +"},renameGroup_{l10n::tr("common.rename")},deleteGroup_{juce::String::fromUTF8("Group löschen")},editSound_{juce::String::fromUTF8("Slot ändern")},deleteSound_{juce::String::fromUTF8("Slot löschen")},overviewButton_{"Pattern-Editor"};
};
}
