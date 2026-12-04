#pragma once
#include <opendaw/engine/DjMeter.h>
#include <algorithm>
#include <atomic>
#include <cmath>

namespace opendaw::engine
{
class DjMeterRuntime final
{
    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<std::uint64_t>::is_always_lock_free);
public:
    void requestReset() noexcept{resetSerial_.fetch_add(1,std::memory_order_release);}
    void beginBlock(double rate) noexcept
    {
        if(!std::isfinite(rate) || rate<1)rate=48000;
        const auto reset=resetSerial_.load(std::memory_order_acquire);
        if(reset!=seenReset_ || rate!=rate_){resetInAudio();seenReset_=reset;rate_=rate;}
        coefficient_=1-std::exp(-1/(rate_*.300));blockPeak_={};
    }
    void resetInAudio() noexcept
    {power_={};blockPeak_={};hold_={};holdFrames_={};clipped_={};frames_=0;publish();}
    void push(float left,float right) noexcept
    {
        const std::array<float,2> values{left,right};
        for(unsigned channel=0;channel<2;++channel)
        {
            const double value=std::isfinite(values[channel])?std::clamp(double(values[channel]),-64.,64.):0.;
            blockPeak_[channel]=std::max(blockPeak_[channel],float(std::abs(value)));
            power_[channel]+=coefficient_*(value*value-power_[channel]);
            clipped_[channel]|=std::abs(value)>=1;
        }
        ++frames_;
    }
    void endBlock(unsigned frames) noexcept
    {
        const auto decay=float(std::pow(10.,-12./20*frames/rate_));
        for(unsigned channel=0;channel<2;++channel)
        {
            if(blockPeak_[channel]>=hold_[channel]){hold_[channel]=blockPeak_[channel];holdFrames_[channel]=std::uint64_t(rate_*1.5);}
            else if(holdFrames_[channel]>frames)holdFrames_[channel]-=frames;
            else{holdFrames_[channel]=0;hold_[channel]=std::max(blockPeak_[channel],hold_[channel]*decay);}
        }
        publish();
    }
    DjMeterStatus snapshot() const noexcept
    {
        DjMeterStatus status;
        for(unsigned channel=0;channel<2;++channel){status.peak[channel]=peakPublished_[channel].load(std::memory_order_relaxed);status.rms[channel]=rmsPublished_[channel].load(std::memory_order_relaxed);status.hold[channel]=holdPublished_[channel].load(std::memory_order_relaxed);status.clipped[channel]=clipPublished_[channel].load(std::memory_order_relaxed);}
        status.sampleFrames=framesPublished_.load(std::memory_order_acquire);return status;
    }
private:
    void publish() noexcept
    {
        for(unsigned channel=0;channel<2;++channel){if(power_[channel]<1e-24)power_[channel]=0;if(hold_[channel]<1e-12f)hold_[channel]=0;peakPublished_[channel].store(blockPeak_[channel],std::memory_order_relaxed);rmsPublished_[channel].store(float(std::sqrt(std::max(0.,power_[channel]))),std::memory_order_relaxed);holdPublished_[channel].store(hold_[channel],std::memory_order_relaxed);clipPublished_[channel].store(clipped_[channel],std::memory_order_relaxed);}
        framesPublished_.store(frames_,std::memory_order_release);
    }
    std::atomic<std::uint64_t> resetSerial_{},framesPublished_{};
    std::array<std::atomic<float>,2> peakPublished_{},rmsPublished_{},holdPublished_{};
    std::array<std::atomic<bool>,2> clipPublished_{};
    std::uint64_t seenReset_{},frames_{};double rate_{48000},coefficient_{};
    std::array<double,2> power_{};std::array<float,2> blockPeak_{},hold_{};
    std::array<std::uint64_t,2> holdFrames_{};std::array<bool,2> clipped_{};
};
}
