#include <opendaw/engine/DjEffects.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <cmath>
#include <numbers>
namespace opendaw::engine
{
namespace
{
class NativeEffect final:public PluginProcessor
{
public:
    NativeEffect(DjEffectKind kind,double rate):kind_(kind),rate_(rate),smooth_(1-std::exp(-1/(rate*.005)))
    {
        if(kind==DjEffectKind::filter){ids_={"cutoff","highpass","mix"};values_={.75,0,1};}
        else if(kind==DjEffectKind::delay){ids_={"time","feedback","mix"};values_={.25,.35,.25};buffer_.resize(std::size_t(std::ceil(rate*2))+2);}
        else {ids_={"room","damping","mix"};values_={.5,.5,.2};reverb_.setSampleRate(rate);}
        targets_=values_;
    }
    int parameterIndex(const std::string& id) const override{for(unsigned n=0;n<3;++n)if(ids_[n]==id)return int(n);return -1;}
    bool parameterIsDiscrete(int index) const noexcept override{return kind_==DjEffectKind::filter && index==1;}
    void parameter(int index,double value) noexcept override{if(index>=0 && index<3 && std::isfinite(value) && value>=0 && value<=1)targets_[unsigned(index)]=value;}
    void midi(std::uint8_t,std::span<const std::uint8_t>) noexcept override{}
    void stop() noexcept override{} // FX tails decay naturally when the source pauses.
    int latency() const noexcept override{return 0;}
    std::vector<DjEffectParameter> effectParameters(std::size_t offset,std::size_t limit) const override
    {
        std::vector<DjEffectParameter> result;const std::array<double,3> defaults=kind_==DjEffectKind::filter?std::array<double,3>{.75,0,1}:kind_==DjEffectKind::delay?std::array<double,3>{.25,.35,.25}:std::array<double,3>{.5,.5,.2};
        for(auto n=offset;n<std::min(std::size_t{3},offset+limit);++n)result.push_back({ids_[n],ids_[n],defaults[n],defaults[n],parameterIsDiscrete(int(n)),parameterIsDiscrete(int(n))?2:0});return result;
    }
    void process(float& left,float& right,const PluginContext&) noexcept override
    {
        for(unsigned n=0;n<3;++n)values_[n]+=smooth_*(targets_[n]-values_[n]);
        const std::array<double,2> input{left,right};std::array<double,2> wet=input;
        if(kind_==DjEffectKind::filter)
        {
            if((counter_++&15u)==0){const double hz=20*std::pow(1000.,values_[0]);coefficient_=1-std::exp(-2*std::numbers::pi*std::min(hz,rate_*.45)/rate_);}
            for(unsigned c=0;c<2;++c){low_[c]+=coefficient_*(input[c]-low_[c]);wet[c]=low_[c]*(1-values_[1])+(input[c]-low_[c])*values_[1];}
        }
        else if(kind_==DjEffectKind::delay)
        {
            const double delay=(.001+values_[0]*1.499)*rate_,at=std::fmod(double(position_)+buffer_.size()-delay,buffer_.size());
            const auto first=std::size_t(at),next=(first+1)%buffer_.size();const double fraction=at-first;
            for(unsigned c=0;c<2;++c){wet[c]=buffer_[first][c]*(1-fraction)+buffer_[next][c]*fraction;buffer_[position_][c]=float(input[c]+wet[c]*values_[1]*.85);}
            position_=(position_+1)%buffer_.size();
        }
        else
        {
            if((counter_++&31u)==0){juce::Reverb::Parameters p;p.roomSize=float(values_[0]);p.damping=float(values_[1]);p.wetLevel=1;p.dryLevel=0;p.width=1;p.freezeMode=0;reverb_.setParameters(p);}
            float l=left,r=right;reverb_.processStereo(&l,&r,1);wet={l,r};
        }
        left=float(input[0]*(1-values_[2])+wet[0]*values_[2]);right=float(input[1]*(1-values_[2])+wet[1]*values_[2]);
    }
private:
    DjEffectKind kind_;double rate_,smooth_,coefficient_{.1};unsigned counter_{};
    std::array<std::string,3> ids_;std::array<double,3> targets_{},values_{};std::array<double,2> low_{};
    std::vector<std::array<float,2>> buffer_;std::size_t position_{};juce::Reverb reverb_;
};
}
std::shared_ptr<PluginProcessor> makeDjEffect(DjEffectKind kind,double rate)
{if(kind==DjEffectKind::vst3 || !std::isfinite(rate) || rate<8000 || rate>192000)return {};return std::make_shared<NativeEffect>(kind,rate);}
}
