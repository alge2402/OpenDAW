#pragma once
#include <opendaw/ui/TimelineTransform.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/control/CommandService.h>

namespace opendaw::ui
{
// Shared musical grid: meter changes come from the canonical song map.
inline void drawTimelineGrid(juce::Graphics& g,const control::CommandService& commands,const TimelineTransform& view,
                             juce::Rectangle<int> area,int rulerY,int rulerHeight)
{
    juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(area);
    auto tick=static_cast<model::Tick>(view.start());tick-=commands.musicalPosition(tick).tick;
    int labelRight=-1000;unsigned lines=0;
    while(tick<=std::min(double(model::maxTimelineTicks),view.end()) && lines++<16384)
    {
        const auto p=commands.musicalPosition(tick);const auto beat=model::ticksPerBeat(commands.musicalMeter(tick));
        const auto x=juce::roundToInt(view.x(double(tick)));const bool bar=p.beat==1;
        const auto beatPixels=beat*view.scale();
        if(bar || beatPixels>=14)
        {
            g.setColour(bar?theme::line.brighter(.3f):theme::line.withAlpha(.65f));g.drawVerticalLine(x,float(area.getY()),float(area.getBottom()));
            if((bar || beatPixels>=65) && x>=area.getX() && x>=labelRight+6)
            {
                const auto text=bar?juce::String(p.bar):juce::String(p.bar)+":"+juce::String(p.beat);
                const int width=std::max(28,text.length()*7+8);g.setColour(bar?theme::text:theme::muted);
                g.drawText(text,x+3,rulerY,width,rulerHeight,juce::Justification::centredLeft);labelRight=x+3+width;
            }
        }
        if(beatPixels>=80)for(int n=1;n<4;++n)
        {const auto sub=tick+beat*n/4;g.setColour(theme::line.withAlpha(.3f));g.drawVerticalLine(juce::roundToInt(view.x(double(sub))),float(area.getY()),float(area.getBottom()));}
        auto next=tick+beat;if(auto change=commands.nextMeterChange(tick);change && *change<next)next=*change;
        if(next<=tick)break;tick=next;
    }
}
}
