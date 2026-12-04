#include <opendaw/ui/DjDeckMeter.h>
#include <opendaw/ui/Theme.h>
#include <cmath>
namespace opendaw::ui
{
namespace
{
double db(float value){return value>0?std::max(-120.,20*std::log10(double(value))):-120.;}
juce::String label(float value){return value>1e-5f?juce::String(db(value),1):juce::String::fromUTF8("\xe2\x88\x92\xe2\x88\x9e");}
}
DjDeckMeter::DjDeckMeter(){setTitle(l10n::tr("dj5.meter_title"));setTooltip(l10n::tr("dj5.meter_hint"));setMouseCursor(juce::MouseCursor::PointingHandCursor);}
void DjDeckMeter::paint(juce::Graphics& g)
{
    g.setColour(theme::background);g.fillRoundedRectangle(getLocalBounds().toFloat(),4);auto area=getLocalBounds().reduced(5,2);g.setColour(theme::muted);g.setFont(juce::FontOptions(11));g.drawText(l10n::tr("dj5.meter_title"),area.removeFromTop(16),juce::Justification::centredLeft);g.setFont(juce::FontOptions(12));
    const auto barWidth=std::max(30,area.getWidth()-151);const auto x=area.getX()+15;
    for(unsigned channel=0;channel<2;++channel)
    {
        const auto row=area.removeFromTop(18);g.setColour(theme::text);g.drawText(channel?"R":"L",row.withWidth(13),juce::Justification::centredLeft);const auto bar=juce::Rectangle<float>(float(x),float(row.getY()+3),float(barWidth),11);
        g.setColour(theme::line);g.fillRect(bar);const auto position=[&](float value){return bar.getX()+float(std::clamp((db(value)+60)/60,0.,1.))*bar.getWidth();};
        const auto peak=bar.withWidth(position(status_.peak[channel])-bar.getX());g.setGradientFill({juce::Colour(0xff238f69),bar.getX(),bar.getY(),juce::Colour(0xffedb64a),bar.getRight(),bar.getY(),false});g.fillRect(peak);
        g.setColour(juce::Colour(0xff81f4cc));g.fillRect(bar.withY(bar.getY()+4).withHeight(3).withWidth(position(status_.rms[channel])-bar.getX()));g.setColour(theme::text);g.drawVerticalLine(int(position(status_.hold[channel])),bar.getY()-1,bar.getBottom()+1);
        g.setColour(status_.clipped[channel]?juce::Colour(0xffff5b62):theme::text);g.drawText(label(status_.peak[channel])+" / "+label(status_.rms[channel]),x+barWidth+7,row.getY(),105,row.getHeight(),juce::Justification::centredRight);g.setColour(status_.clipped[channel]?juce::Colour(0xffff5b62):theme::line);g.fillRoundedRectangle(float(row.getRight()-20),float(row.getY()+3),18,11,2);
    }
    g.setColour(theme::muted);g.setFont(juce::FontOptions(10));for(int tick:{-60,-36,-18,-6,0}){const auto tx=x+barWidth*(tick+60)/60;g.drawText(juce::String(tick),tx-10,area.getY(),24,12,juce::Justification::centred);}
}
}
