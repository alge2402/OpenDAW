#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace opendaw::ui
{
class AnalyzerPanel final:public juce::Component,private juce::ListBoxModel,private juce::Timer
{
public:
    explicit AnalyzerPanel(control::CommandService&,model::ObjectId selectedTrack=0);
    ~AnalyzerPanel() override;
    std::function<void(const analyzer::Finding&)> onNavigate;
    void paint(juce::Graphics&) override;
    void resized() override;
    void start(analyzer::Mode);
    bool navigateFinding(std::uint64_t);
    std::shared_ptr<const analyzer::Report> displayedReport() const{return report_;}
    bool runInteractionTest();
private:
    struct Tracks:juce::ListBoxModel
    {
        std::vector<control::TrackSummary> rows;
        int getNumRows() override{return int(rows.size());}
        void paintListBoxItem(int,juce::Graphics&,int,int,bool) override;
    } tracksModel_;
    int getNumRows() override{return int(filtered_.size());}
    void paintListBoxItem(int,juce::Graphics&,int,int,bool) override;
    void selectedRowsChanged(int) override;
    void timerCallback() override;
    void updateReport();void filter();void chooseExternal();void exportReport();
    control::CommandService& commands_;std::uint64_t displayedId_{};bool lastStale_{};
    std::shared_ptr<const analyzer::Report> report_;std::vector<std::size_t> filtered_;
    l10n::ComboBox scope_,key_,timing_,grid_,category_,signal_,plot_;
    l10n::Label title_,status_,toleranceLabel_,trackLabel_,optionsLabel_,rangeLabel_;
    l10n::TextButton audio_{l10n::tr("analyzer.audio")},midi_{l10n::tr("analyzer.midi")},combined_{l10n::tr("analyzer.combined")},cancel_{l10n::tr("common.cancel")},external_{l10n::tr("analyzer.external_button")},save_{l10n::tr("analyzer.report_button")};
    l10n::ToggleButton region_{"IN/OUT"},master_{l10n::tr("analyzer.extra_master")},masterFx_{l10n::tr("analyzer.master_fx")},pitch_{l10n::tr("analyzer.pitch")},range_{l10n::tr("analyzer.register")};
    l10n::Slider tolerance_,low_,high_;double progress_{};juce::ProgressBar progressBar_{progress_};
    juce::ListBox tracks_{"Analysespuren",&tracksModel_},findings_{"Analysebefunde",this};
    l10n::TextEditor detail_;std::unique_ptr<juce::FileChooser> chooser_;std::filesystem::path externalFile_;
    juce::Rectangle<int> plotBounds_;
    juce::String startError_;
};
}
