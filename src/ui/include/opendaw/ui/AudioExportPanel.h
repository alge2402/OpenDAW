#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class AudioExportPanel final:public juce::Component,private juce::Timer,private juce::ListBoxModel
{
public:
    explicit AudioExportPanel(control::CommandService&);
    void resized() override;void paint(juce::Graphics&) override;
    std::function<void()> onMetadataRequested,onCoverRequested;
private:
    void timerCallback() override;void choose();void optionsChanged();void refreshTracks();
    int getNumRows() override{return static_cast<int>(tracks_.size());}
    void paintListBoxItem(int,juce::Graphics&,int,int,bool) override;
    control::CommandService& commands_;l10n::ComboBox range_,rate_,format_,container_,scope_,channels_,processing_,selection_;
    l10n::Slider tail_;l10n::ToggleButton pacing_{l10n::tr("export.near_realtime")};
    l10n::Slider compression_;l10n::ToggleButton muteSolo_{l10n::tr("export.mute_solo")};
    l10n::TextButton metadata_{l10n::tr("export.metadata")},cover_{l10n::tr("export.cover")};
    juce::ListBox tracksList_{"Stem-Spuren",this};std::vector<control::TrackSummary> tracks_;std::uint64_t trackRevision_{~std::uint64_t{}};
    l10n::TextButton start_{l10n::tr("export.start")},cancel_{l10n::tr("export.cancel")};l10n::Label title_,options_,tailLabel_,status_,stemInfo_,metadataInfo_,compressionLabel_;
    std::unique_ptr<juce::FileChooser> chooser_;std::uint64_t operation_{};
    juce::String startError_;
};
}
