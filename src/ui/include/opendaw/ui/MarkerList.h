#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class MarkerList final:public juce::Component,private juce::TableListBoxModel,private juce::Timer
{
public:
    explicit MarkerList(control::CommandService&);
    std::function<control::Result(const control::Command&)> onCommand;
    void select(model::ObjectId);
    void resized() override;
    bool runSmokeTest();
private:
    int getNumRows() override{return static_cast<int>(markers_.size());}
    void paintRowBackground(juce::Graphics&,int,int,int,bool) override;
    void paintCell(juce::Graphics&,int,int,int,int,bool) override;
    void selectedRowsChanged(int) override;
    void cellDoubleClicked(int,int,const juce::MouseEvent&) override;
    void timerCallback() override;
    void refresh();void apply();void move(bool bar,bool beat=false);void jump();
    control::Result send(const control::Command&);
    std::optional<model::SongMarker> selected() const;
    control::CommandService& commands_;std::vector<model::SongMarker> markers_;
    model::ObjectId selectedId_{};std::uint64_t revision_{~std::uint64_t{}};
    juce::TableListBox table_{"Songmarker",this};
    l10n::TextEditor name_,position_;l10n::Label nameLabel_,positionLabel_,status_;
    l10n::TextButton add_{"+ Marker"},update_{l10n::tr("common.apply")},remove_{l10n::tr("common.delete")},go_{"Springen"},current_{"Aktuell"},bar_{"Taktanfang"},beat_{"Beat-Snap"};
};
}
