#include <opendaw/engine/DjAnalysis.h>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace opendaw::engine
{
DjTempoAnalyzer::DjTempoAnalyzer(unsigned rate):rate_(rate),hop_(std::max(1u,rate/100))
{envelope_.reserve(18002);}
void DjTempoAnalyzer::add(const float* data,std::size_t frames,unsigned channels)
{
    if(!rate_ || !data || channels<1 || channels>2)return;
    const auto limit=std::uint64_t(rate_)*180;
    for(std::size_t n=0;n<frames && received_<limit;++n,++received_)
    {
        for(unsigned c=0;c<channels;++c){const auto x=data[n*channels+c];if(std::isfinite(x))energy_+=std::min(double(x)*x,256.)/channels;}
        if(++count_==hop_){envelope_.push_back(std::sqrt(energy_/count_));energy_=0;count_=0;}
    }
}
DjTempoAnalysis DjTempoAnalyzer::finish() const
{
    DjTempoAnalysis result;result.analyzedSeconds=rate_?double(received_)/rate_:0;
    const auto& envelope=envelope_;if(envelope.size()<300)return result;
    const double mean=std::accumulate(envelope.begin(),envelope.end(),0.)/envelope.size();
    double variation=0;for(auto x:envelope)variation+=(x-mean)*(x-mean);
    variation=std::sqrt(variation/envelope.size())/std::max(1e-9,mean);
    if(mean<1e-5 || variation<.06)return result;
    std::vector<double> onset(envelope.size());
    double total=0;
    for(std::size_t i=0;i<envelope.size();++i){onset[i]=std::max(0.,envelope[i]-(i?envelope[i-1]*1.10:0));total+=onset[i]*onset[i];}
    if(total<1e-8)return result;
    const double hz=double(rate_)/hop_;
    const int first=std::max(2,int(60*hz/240)),last=std::min(int(envelope.size()/3),int(60*hz/40));
    std::vector<double> score(std::size_t(last+2));double best=-1;int bestLag=0;
    for(int lag=first;lag<=last;++lag)
    {
        double dot=0,a=0,b=0;for(std::size_t n=std::size_t(lag);n<onset.size();++n){dot+=onset[n]*onset[n-lag];a+=onset[n]*onset[n];b+=onset[n-lag]*onset[n-lag];}
        score[lag]=dot/std::sqrt(std::max(1e-20,a*b));
        const auto bpm=60*hz/lag;const double prior=bpm>=80 && bpm<=160?1.08:1;
        if(score[lag]*prior>best){best=score[lag]*prior;bestLag=lag;}
    }
    if(!bestLag || score[bestLag]<.12)return result;
    double lag=bestLag;
    if(bestLag>first && bestLag<last)
    {const auto den=score[bestLag-1]-2*score[bestLag]+score[bestLag+1];if(std::abs(den)>1e-10)lag+=std::clamp(.5*(score[bestLag-1]-score[bestLag+1])/den,-.5,.5);}
    double period=lag/hz;
    struct Event{double time{},weight{};};std::vector<Event> events;
    const double max=*std::max_element(onset.begin(),onset.end());
    for(std::size_t n=0;n<onset.size();++n)
        if(onset[n]>=max*.15 && (!n || onset[n]>=onset[n-1]) && (n+1==onset.size() || onset[n]>onset[n+1]))
            events.push_back({(n+.5)/hz,onset[n]});
    if(events.size()<4)return result;
    std::array<double,100> phases{};
    for(const auto& e:events){const auto phase=e.time/period-std::floor(e.time/period);phases[std::min(std::size_t(99),std::size_t(phase*100))]+=e.weight;}
    const auto bestPhase=std::size_t(std::max_element(phases.begin(),phases.end())-phases.begin());
    const auto target=(bestPhase+.5)/100;
    std::vector<Event> selected;
    for(const auto& e:events){auto error=e.time/period-std::floor(e.time/period)-target;error-=std::round(error);if(std::abs(error)<.15)selected.push_back(e);}
    double intercept=selected.empty()?events.front().time:selected.front().time;
    double phaseError=0;
    if(selected.size()>=4)
    {
        const auto anchor=selected.front().time;double sw=0,sx=0,sy=0,sxx=0,sxy=0;
        for(const auto& e:selected){const auto x=std::round((e.time-anchor)/period),w=e.weight;sw+=w;sx+=w*x;sy+=w*e.time;sxx+=w*x*x;sxy+=w*x*e.time;}
        const auto den=sw*sxx-sx*sx;
        if(den>1e-12)
        {
            const auto refined=(sw*sxy-sx*sy)/den;
            if(refined>period*.95 && refined<period*1.05){period=refined;intercept=(sy-period*sx)/sw;}
        }
        for(const auto& e:selected){const auto beats=(e.time-intercept)/period;phaseError+=std::pow(beats-std::round(beats),2);}
        phaseError=std::sqrt(phaseError/selected.size());
    }
    result.bpm=60/period;result.firstBeatSeconds=intercept;
    result.candidates={result.bpm,result.bpm*.5,result.bpm*2};
    for(auto& bpm:result.candidates)if(bpm<20 || bpm>400)bpm=0;
    const auto nearbyScore=[&](double lag){double peak=0;for(int k=int(std::floor(lag))-1;k<=int(std::ceil(lag))+1;++k)if(k>=first && k<=last)peak=std::max(peak,score[k]);return peak;};
    result.halfDoubleAmbiguous=nearbyScore(bestLag*.5)>score[bestLag]*.5 || nearbyScore(bestLag*2)>score[bestLag]*.5;
    result.confidence=std::clamp(score[bestLag]*std::min(1.,result.analyzedSeconds/12)*std::max(0.,1-phaseError*4),0.,result.halfDoubleAmbiguous?.88:1.);
    result.uncertain=result.confidence<.55;
    return result;
}
}
