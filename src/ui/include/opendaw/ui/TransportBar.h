#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/FollowPlayhead.h>

#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace opendaw::ui
{
class TransportBar final : public juce::Component
{
public:
    explicit TransportBar(control::CommandService& commands);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void refresh();
    FollowPlayhead* follow{};
    std::function<void()> onFollowChanged;
    void setSynchronization(const juce::var& value){synchronization_=value;}
    std::function<control::Result(const control::Command&)> onCommand;
    std::function<void()> onOpenMarkers,onUseSelection;
    std::function<control::Result(int)> onTimeDisplay;
    bool runMarkerSmokeTest();
    bool matchesMappedTempo(double bpm);

private:
    friend struct AutomationLayoutTestAccess;
    void dispatch(const control::Command& command);

    control::CommandService& commands_;
    l10n::Label brand_;
    l10n::TextButton metronome_{l10n::tr("transport.metronome")},clickOutput_{l10n::tr("transport.click_muted")},followButton_{l10n::tr("transport.follow_off")};
    l10n::TextButton play_ { l10n::tr("transport.play_button") };
    l10n::TextButton stop_ { l10n::tr("common.stop") };
    l10n::TextButton record_ { l10n::tr("transport.record_button") };
    l10n::TextButton previous_{"|<"},marker_{"+ M"},next_{">|"},markerList_{l10n::tr("transport.marker_list")};
    l10n::Label timecode_;l10n::ComboBox fps_;
    l10n::ComboBox timeDisplay_;int localTimeDisplay_{};
    l10n::Label tempoLabel_;
    l10n::Slider tempo_;
    l10n::Label position_;
    l10n::Label meterLabel_;
    l10n::ComboBox numerator_, denominator_;
    l10n::Label status_;
    juce::var synchronization_;
    l10n::TextEditor seek_,in_,out_;
    l10n::TextButton loop_{l10n::tr("transport.loop")},setIn_{l10n::tr("transport.set_in")},setOut_{l10n::tr("transport.set_out")},goIn_{"> IN"},goOut_{"> OUT"},selection_{l10n::tr("transport.selection_region")};
    l10n::Label regionStatus_;
    void commitRegion();
};
}
