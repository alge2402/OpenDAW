#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
namespace opendaw::ui
{
inline juce::Rectangle<float> remoteEditorBounds(juce::Rectangle<float> area,int width,int height,int zoom)
{
    if(width<=0 || height<=0 || area.isEmpty())return {};
    const auto fit=std::min(area.getWidth()/width,area.getHeight()/height);
    const auto factor=zoom==0?fit:std::min(float(zoom)/100,fit);
    return juce::Rectangle<float>(width*factor,height*factor).withCentre(area.getCentre());
}
inline std::optional<juce::Point<double>> remoteEditorPosition(juce::Rectangle<float> display,juce::Point<float> point,int width,int height,bool dragging)
{
    if(display.isEmpty() || width<=0 || height<=0 || (!dragging && !display.contains(point)))return {};
    return juce::Point<double>{std::clamp(double((point.x-display.getX())/display.getWidth()*width),0.0,double(width)-.001),std::clamp(double((point.y-display.getY())/display.getHeight()*height),0.0,double(height)-.001)};
}
}
