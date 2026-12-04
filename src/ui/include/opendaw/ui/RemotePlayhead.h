#pragma once
#include <opendaw/model/ProjectState.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace opendaw::ui
{
class RemotePlayhead final
{
public:
    void reset() noexcept{value_=0;playing_=recording=false;sequence_=epoch_=generation_=0;}
    double lastPosition() const noexcept{return value_;}
    double position(const model::ProjectState& project,double tick,bool playing,std::uint64_t sequence,std::uint64_t epoch,std::uint64_t generation,double age)
    {
        if(!std::isfinite(tick) || tick<0 || !std::isfinite(age))return value_;
        if(sequence<sequence_ && generation==generation_)return value_;
        auto target=tick;
        if(playing)
        {
            target=model::secondsToTick(project,model::tickToSeconds(project,tick)+std::clamp(age,0.,.25));
            const auto& region=project.songRegion;
            // Confirmed loop/seek epochs alone may move the display backwards.
            if(region.loop && !recording && region.out>region.in && tick<region.out)target=std::min(target,double(region.out)-1e-6);
        }
        if(playing && playing_ && epoch==epoch_ && generation==generation_)target=std::max(value_,target);
        sequence_=sequence;epoch_=epoch;generation_=generation;playing_=playing;value_=std::clamp(target,0.,double(model::maxTimelineTicks));return value_;
    }
    bool recording{};
private:
    double value_{};bool playing_{};std::uint64_t sequence_{},epoch_{},generation_{};
};
}
