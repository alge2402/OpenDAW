#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/engine/DjMeter.h>
namespace opendaw::ui
{
class DjDeckMeter final:public juce::Component,public juce::SettableTooltipClient
{
public:
    DjDeckMeter();
    void update(engine::DjMeterStatus status){status_=status;setTitle(l10n::tr("dj5.meter_title"));setTooltip(l10n::tr("dj5.meter_hint"));repaint();}
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override{if(onReset)onReset();}
    std::function<void()> onReset;
private:engine::DjMeterStatus status_;
};
}
