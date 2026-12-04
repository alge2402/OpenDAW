#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <opendaw/ui/RangeValue.h>
#include <opendaw/ui/SamplerZonesView.h>
#include <opendaw/ui/SamplerPresetBar.h>
namespace opendaw::ui
{
class SamplerEditor final:public juce::Component,public juce::FileDragAndDropTarget,private juce::Timer
{
public:
    SamplerEditor(control::CommandService&,model::ObjectId);
    ~SamplerEditor() override;
    std::function<control::Result(const control::Command&)> onCommand;
    void beginFileLoad(const std::filesystem::path&,std::optional<model::ObjectId> zone={}); // Same asynchronous path as the file chooser.
    bool loading() const noexcept {return static_cast<bool>(job_) || static_cast<bool>(batch_);}
    void beginZoneFiles(const std::vector<std::filesystem::path>&);
    bool isInterestedInFileDrag(const juce::StringArray&) override;
    void filesDropped(const juce::StringArray&,int,int) override;
    void focusFileSelection();
    bool hasUnappliedChanges() const;
    void paint(juce::Graphics&) override;void resized() override;
private:
    void timerCallback() override;void refresh();void refreshStreamingInfo();void apply();void choose(bool add=false);
    control::Result assign(const model::SamplerSettings&);
    struct Job {std::filesystem::path path;std::uint64_t revision{};model::ObjectId zone{};std::stop_source stop;engine::WaveResult result;std::atomic<bool> ready{};};
    struct BatchJob {std::vector<std::filesystem::path> paths;std::vector<model::SamplerZone> zones;std::string errors;std::uint64_t revision{};bool drum{};std::array<int,128> keys{};std::stop_source stop;std::atomic<bool> ready{};};
    control::CommandService& commands_;model::ObjectId track_;model::SamplerSettings settings_;
    std::uint64_t revision_{~std::uint64_t{}},serial_{~std::uint64_t{}};bool valid_{},building_{};
    std::shared_ptr<Job> job_;std::unique_ptr<juce::FileChooser> chooser_;bool choosing_{};
    std::shared_ptr<BatchJob> batch_;model::ObjectId selectedZone_{};SamplerZonesView zonesView_;SamplerPresetBar presets_;
    l10n::TextButton load_{juce::String::fromUTF8("Audiodatei auswählen...")},apply_{"Einstellungen anwenden"};
    l10n::Label file_,info_,streamingStatus_,status_;
    std::array<l10n::Label,7> labels_;
    l10n::Slider root_,tune_,gain_,voices_;
    RangeValue start_{120},end_{120};
    l10n::ComboBox mode_;l10n::ToggleButton loop_{juce::String::fromUTF8("Vorwärts-Loop (nur Gate)")};
    struct Waveform:juce::Component {std::array<std::array<float,2>,512> peaks{};void paint(juce::Graphics&) override;} waveform_;
};
}
