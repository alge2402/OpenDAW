#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::bridge {class Bridge;}
namespace opendaw::ui
{
class HostResourceView;
class InstrumentBrowser final : public juce::Component,private juce::Timer
{
public:
    explicit InstrumentBrowser(control::CommandService&);
    ~InstrumentBrowser() override;
    std::function<control::Result(const control::Command&)> onCommand;
    std::function<void(model::ObjectId)> onOpenSampler;
    void selectTarget(model::ObjectId);
    void setClusterBridge(bridge::Bridge&,const juce::String& selectedHost={});
    void refresh();void resized() override;void paint(juce::Graphics&) override;
    bool runSmokeTest(const std::filesystem::path&);
    static bool runPendingLoadLifetimeTest(control::CommandService&,const std::filesystem::path&);
    static bool runRealBankTest(control::CommandService&,engine::AudioEngine&,const std::filesystem::path&,const std::filesystem::path&,bool defaultPreparation=false);
private:
    void timerCallback() override;
    control::Result send(const control::Command&);
    control::Result edit(control::SessionEdit);
    void rebuildPresets();
    void chooseFontFile(bool relink);
    void chooseDefaultFont();
    void refreshDefaultFont();
    void showSampler();
    control::Result acceptFontFile(const std::filesystem::path&,model::ObjectId replaceId=0,std::optional<std::uint64_t> expectedRevision={});
    void beginFontFileLoad(const std::filesystem::path&,model::ObjectId,std::uint64_t);
    struct PendingFont
    {
        std::filesystem::path path;model::ObjectId replaceId{};std::uint64_t revision{};
        instruments::FontResult result;std::atomic<bool> ready{};
    };
    std::shared_ptr<PendingFont> pendingFont_;
    std::shared_ptr<instruments::SoundFontBank> preparedFont_;
    control::CommandService& commands_;
    std::uint64_t revision_{~std::uint64_t{}},serial_{~std::uint64_t{}};bool building_{},syncing_{};
    model::ObjectId targetId_{},fontId_{};
    struct Target {model::ObjectId id;std::string name;};std::vector<Target> targets_;
    std::vector<model::SoundFontReference> fonts_;
    std::vector<instruments::Preset> presets_,visible_;
    l10n::ComboBox target_,font_,category_,preset_;
    l10n::TextButton load_{"SF2/SF3 laden..."},relink_{"Datei austauschen..."},unload_{"Entladen (Sinus)"},reload_{juce::String::fromUTF8("Neu prüfen")},assign_{"Instrument zuweisen"},sine_{"Sinus-Fallback"},sampler_{"OpenDAW Sampler..."};
    l10n::Label targetLabel_,fontLabel_,categoryLabel_,presetLabel_,status_,hint_;
    l10n::TextButton defaultChoose_{juce::String::fromUTF8("MIDI-Standard wählen / neu zuordnen...")},defaultNone_{"Keine Standard-SoundFont"};
    l10n::ToggleButton defaultAutomatic_{"GM-Instrumente beim MIDI-Import automatisch zuweisen"};
    l10n::ComboBox fileBudget_,sampleBudget_,ramBudget_;
    l10n::Label defaultStatus_,defaultUsage_,budgetLabel_;
    std::unique_ptr<juce::FileChooser> chooser_;
    std::unique_ptr<HostResourceView> hostCatalog_;
    juce::TextButton catalogTab_{"Host-Katalog / SoundFonts"},localTab_{"Lokale Instrumente / Einstellungen"};
    bool catalogVisible_{true};
};
}
