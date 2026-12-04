#pragma once
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
namespace opendaw::ui
{
// Message-thread view state, deliberately outside song/undo/audio state.
class FollowPlayhead final
{
public:
    bool enabled{true},suspended{},playing{};
    double rightMarginPixels{96};
    void manual(bool playing) noexcept {if((playing || this->playing) && enabled)suspended=true;}
    void configurePreference(std::filesystem::path path)
    {preference_=std::move(path);if(preference_.empty())return;std::ifstream in(preference_);std::string value;std::getline(in,value);if(value=="follow=0" || value=="follow=1")enabled=value=="follow=1";}
    void click() {if(suspended){enabled=true;suspended=false;}else enabled=!enabled;if(!preference_.empty()){std::ofstream out(preference_);out<<(enabled?"follow=1\n":"follow=0\n");}}
    bool active() const noexcept{return enabled && !suspended;}
    double start(double tick,double current,double pixelsPerTick,double width,bool playing,bool gesture=false) const noexcept
    {
        if(!active() || !playing || gesture || !std::isfinite(tick) || tick<0 || pixelsPerTick<=0 || width<=1)return current;
        return std::max(0.0,tick-width*.5/pixelsPerTick);
    }
private:
    std::filesystem::path preference_;
};
}
