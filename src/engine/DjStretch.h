#pragma once
#include <memory>
namespace opendaw::engine
{
// Worker-only wrapper. No instance or method is used by the device callback.
class DjStretch final
{
public:
    explicit DjStretch(double sampleRate);~DjStretch();
    int inputLatency() const;
    int outputLatency() const;
    void seek(const float* const* input,int frames,double speed);
    void process(const float* const* input,int inputFrames,float* const* output,int outputFrames);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
