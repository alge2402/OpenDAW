#pragma once
#include <opendaw/model/ProjectState.h>
#include <algorithm>
#include <cmath>
#include <functional>

namespace opendaw::ui
{
// GUI-only, song-global coordinates in JUCE logical pixels. A single owner
// publishes changes; attached editors read this object and never echo events.
class TimelineTransform final
{
public:
    explicit TimelineTransform(double quarter=64):quarter_(std::isfinite(quarter)?std::clamp(quarter,7.,224.):64){}
    std::function<void()> onChange,onManual;
    void manual(){if(onManual)onManual();}
    double start() const noexcept{return start_;}
    double quarterPixels() const noexcept{return quarter_;}
    double scale() const noexcept{return quarter_/model::ticksPerQuarter;}
    double left() const noexcept{return left_;}
    double width() const noexcept{return width_;}
    double end() const noexcept{return start_+width_/scale();}
    double x(double songTick) const noexcept{return left_+(songTick-start_)*scale();}
    double tick(double screenX) const noexcept{return start_+(screenX-left_)/scale();}
    void setGeometry(double left,double width)
    {
        if(!std::isfinite(left)||!std::isfinite(width))return;
        left=std::max(0.,left);width=std::max(1.,width);
        if(left_==left && width_==width)return;left_=left;width_=width;changed();
    }
    void setStart(double tick)
    {
        if(!std::isfinite(tick))return;tick=std::clamp(tick,0.,double(model::maxTimelineTicks));
        if(start_==tick)return;start_=tick;changed();
    }
    void scrollPixels(double pixels){if(std::isfinite(pixels))setStart(start_+pixels/scale());}
    void zoom(double quarter,double anchorX)
    {
        if(!std::isfinite(quarter)||!std::isfinite(anchorX))return;
        quarter=std::clamp(quarter,12.,192.);if(quarter_==quarter)return;
        anchorX=std::clamp(anchorX,left_,left_+width_);const auto song=tick(anchorX);
        quarter_=quarter;start_=std::clamp(song-(anchorX-left_)/scale(),0.,double(model::maxTimelineTicks));changed();
    }
private:
    void changed(){if(onChange)onChange();}
    double start_{},quarter_{64},left_{64},width_{1};
};
}
