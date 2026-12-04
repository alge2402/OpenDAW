#pragma once
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class SoundFontEditorView final:public juce::Component
{
public:
    explicit SoundFontEditorView(control::CommandService&);
    ~SoundFontEditorView() override;
    void resized() override;
    std::function<void()> onMidiSettings;
    bool runSmokeTest(const std::filesystem::path&,engine::AudioEngine&);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
