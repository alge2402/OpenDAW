#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MidiSettings.h>
#include <opendaw/ui/ArrangerPartControls.h>
namespace opendaw::ui
{
class StylePatternCanvas final : public juce::Component
{
  public:
    explicit StylePatternCanvas(control::CommandService &);
    void configure(int section, int part, int grid, int root, model::ChordType);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    bool keyPressed(const juce::KeyPress &) override;
    void addLane(int);
    std::function<void(std::uint64_t)> onSelect;
    std::function<void(const control::Result &)> onResult;

  private:
    juce::Rectangle<float> noteBounds(const model::StyleEvent &) const;
    model::StyleEvent at(juce::Point<float>) const;
    void send(control::StylePattern);
    control::CommandService &commands_;
    model::ArrangerStyle style_;
    int section_{1}, part_{}, grid_{240}, root_{};
    model::ChordType chord_{};
    std::vector<int> lanes_{36, 38, 42, 46, 41, 43, 45, 47, 48, 49, 51, 54, 56, 60, 64, 75};
    std::uint64_t selected_{}, generation_{};
    model::StyleEvent drag_, original_;
    juce::Point<float> anchor_;
    bool dragging_{}, resize_{};
};
class StyleEditorView final : public juce::Component, private juce::Timer
{
  public:
    explicit StyleEditorView(control::CommandService &);
    ~StyleEditorView() override;
    void resized() override;
    void paint(juce::Graphics &) override;
    bool keyPressed(const juce::KeyPress &) override;
    void requestClose(std::function<void()>);
    std::function<void(model::ObjectId)> onInstrument, onSampler, onVst, onMidiSettings;
    bool runSmokeTest(bool piano = false);
    bool runGenerationGuardSmokeTest();
    bool runDynamicPartsSmokeTest();

  private:
    void timerCallback() override;
    void refresh();
    void metadata();
    void settings();
    void selectNote(std::uint64_t);
    void noteSettings();
    bool send(const control::Command &);
    void chooseFile(bool save, bool import = false, std::function<void()> after = {});
    void resolveDirty(std::function<void()>);
    void pattern(control::StylePattern::Action);
    void library(control::StyleLibrary::Action);
    int section() const;
    int part() const;
    int grid() const;
    std::pair<int, model::ChordType> testChord() const;
    control::CommandService &commands_;
    ArrangerPartControls partControls_;
    StylePatternCanvas canvas_;
    juce::Viewport viewport_;
    l10n::Label title_, status_, help_, format_, actualInstrument_;
    std::array<l10n::TextButton, 10> files_;
    std::array<l10n::TextEditor, 6> meta_;
    std::array<l10n::Label, 6> metaLabels_;
    l10n::ComboBox sections_, parts_, library_, grid_, transition_, next_, target_, test_, role_, clip_,
        refType_, quantum_;
    std::array<l10n::Label, 21> labels_;
    l10n::Slider bars_, tempo_, channel_, register_, low_, high_, volume_, pan_, velocityPercent_,
        noteVelocity_, octave_, chromatic_, sourceDrum_, destDrum_, refMidi_;
    l10n::ToggleButton enabled_{l10n::tr("style.part_active")}, allowChromatic_{l10n::tr("style.allow_chromatic")};
    l10n::TextEditor instrument_;
    l10n::TextButton midi_{"MIDI / Transposition"};
    l10n::TextButton preview_{l10n::tr("style.listen")}, stop_{l10n::tr("common.stop")}, tempoButton_{l10n::tr("style.apply_tempo")},
        copy_{l10n::tr("common.copy")}, paste_{l10n::tr("style.paste_ascii")}, double_{l10n::tr("style.double")}, clear_{l10n::tr("style.clear_ascii")},
        quantize_{l10n::tr("style.quantize")}, map_{l10n::tr("style.drum_map")}, lane_{l10n::tr("style.drum_lane")},
        importClip_{l10n::tr("style.import_clip")}, font_{"SoundFont"}, sampler_{"Sampler"}, vst_{"VST3"};
    std::unique_ptr<juce::FileChooser> chooser_;
    std::vector<control::ArrangerStyleEntry> catalog_;
    std::vector<model::ObjectId> clips_;
    std::vector<model::StyleEvent> clipboard_;
    int clipboardBars_{1};
    std::uint64_t selected_{}, revision_{~std::uint64_t{}}, generation_{};
    bool updating_{}, pendingPreview_{}, modal_{};
};
class StyleEditorWindow final : public juce::DialogWindow
{
  public:
    explicit StyleEditorWindow(StyleEditorView *);
    void closeButtonPressed() override;
};
} // namespace opendaw::ui
