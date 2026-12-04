#include "DjStretch.h"
#include <signalsmith-stretch/signalsmith-stretch.h>
#include <stdexcept>
#include <cmath>
namespace opendaw::engine
{
struct DjStretch::Impl
{
    signalsmith::stretch::SignalsmithStretch<float> processor{0};
    explicit Impl(double rate){processor.presetDefault(2,float(rate),false);processor.setTransposeFactor(1);}
};
DjStretch::DjStretch(double rate)
{
    if(!std::isfinite(rate) || rate<8000 || rate>192000)throw std::runtime_error("dj_stretch_sample_rate");
    impl_=std::make_unique<Impl>(rate);
}
DjStretch::~DjStretch()=default;
int DjStretch::inputLatency() const{return impl_->processor.inputLatency();}
int DjStretch::outputLatency() const{return impl_->processor.outputLatency();}
void DjStretch::seek(const float* const* input,int frames,double speed){impl_->processor.seek(input,frames,speed);}
void DjStretch::process(const float* const* input,int inFrames,float* const* output,int outFrames){impl_->processor.process(input,inFrames,output,outFrames);}
}
