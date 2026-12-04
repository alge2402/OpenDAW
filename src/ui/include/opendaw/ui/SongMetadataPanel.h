#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <thread>
namespace opendaw::ui
{
class SongMetadataPanel final:public juce::Component
{
public:
    explicit SongMetadataPanel(control::CommandService&);
    ~SongMetadataPanel() override;
    void resized() override;void paint(juce::Graphics&) override;
    bool runSmokeTest(const std::filesystem::path&);
    void requestCover(){chooseCover();}
private:
    void reload();void apply();void chooseCover();void loadCover(const std::filesystem::path&);void refreshCover();void preparePreview();
    control::CommandService& commands_;model::SongMetadata loaded_;
    std::shared_ptr<const model::CoverImage> cover_;
    juce::Viewport viewport_;juce::Component content_;
    std::array<l10n::Label,model::songMetadataFieldCount> labels_;
    std::array<l10n::TextEditor,model::songMetadataFieldCount> fields_;
    juce::ImageComponent preview_;l10n::Label coverInfo_,status_;
    l10n::TextButton choose_{l10n::tr("metadata.choose_cover")},clear_{l10n::tr("metadata.clear_cover")},apply_{l10n::tr("common.apply")},reload_{l10n::tr("common.refresh")};
    std::unique_ptr<juce::FileChooser> chooser_;std::jthread coverWorker_;bool loading_{};
};
}
