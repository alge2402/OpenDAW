#include <opendaw/analyzer/Analyzer.h>
#include "AudioFileDecoder.h"
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>
#include <numbers>
#include <deque>

namespace opendaw::analyzer
{
namespace
{
constexpr std::size_t fftSize=4096;
constexpr double pi=std::numbers::pi;
double db(double amplitude){return amplitude>1e-8?20*std::log10(amplitude):-160;}
double lufs(double power){return power>0?-.691+10*std::log10(power):-160;}
struct Biquad
{
    double b0{1},b1{},b2{},a1{},a2{},z1{},z2{};
    double process(double x){const auto y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}
};
std::array<Biquad,2> weighting(double rate)
{
    // Bilinear transform of the BS.1770 K-weighting stages, preserving the
    // specified 48 kHz response (including the RLB numerator's unity gain).
    const double k=std::tan(pi*1681.974450955533/rate),q=.7071752369554196;
    const double vh=std::pow(10.,3.999843853973347/20),vb=std::pow(vh,.4996667741545416),a0=1+k/q+k*k;
    Biquad shelf{(vh+vb*k/q+k*k)/a0,2*(k*k-vh)/a0,(vh-vb*k/q+k*k)/a0,2*(k*k-1)/a0,(1-k/q+k*k)/a0};
    const auto h=std::tan(pi*38.13547087602444/rate),hq=.5003270373238773,h0=1+h/hq+h*h;
    return {shelf,Biquad{1,-2,1,2*(h*h-1)/h0,(1-h/hq+h*h)/h0}};
}
// ITU-R BS.1770 Annex 2, 4-phase / 12-tap-per-phase interpolation.
constexpr double interpolation[12][4]{
 {.001708984375,-.0291748046875,-.0189208984375,-.00830078125},
 {.010986328125,.029296875,.0330810546875,.014892578125},
 {-.0196533203125,-.0517578125,-.0582275390625,-.026611328125},
 {.033203125,.089111328125,.1015625,.047607421875},
 {-.0594482421875,-.16650390625,-.2003173828125,-.102294921875},
 {.1373291015625,.465087890625,.77978515625,.97216796875},
 {.97216796875,.77978515625,.465087890625,.1373291015625},
 {-.102294921875,-.2003173828125,-.16650390625,-.0594482421875},
 {.047607421875,.1015625,.089111328125,.033203125},
 {-.026611328125,-.0582275390625,-.0517578125,-.0196533203125},
 {.014892578125,.0330810546875,.029296875,.010986328125},
 {-.00830078125,-.0189208984375,-.0291748046875,.001708984375}};
struct TruePeak
{
    std::array<double,12> history{};std::size_t index{};double peak{},peakFrame{};std::uint64_t frames{};
    void push(double x){history[index]=x;for(int phase=0;phase<4;++phase){double value=0;for(std::size_t j=0;j<12;++j)value+=history[(index+12-j)%12]*interpolation[j][phase];if(std::abs(value)>peak){peak=std::abs(value);peakFrame=std::max(0.,double(frames)-5.875+phase*.25);}}index=(index+1)%12;++frames;}
};
void fft(std::array<std::complex<double>,fftSize>& x)
{
    for(std::size_t i=1,j=0;i<fftSize;++i){auto bit=fftSize>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(x[i],x[j]);}
    for(std::size_t length=2;length<=fftSize;length*=2){const auto root=std::polar(1.,-2*pi/length);for(std::size_t at=0;at<fftSize;at+=length){std::complex<double> w=1;for(std::size_t k=0;k<length/2;++k){auto a=x[at+k],b=x[at+k+length/2]*w;x[at+k]=a+b;x[at+k+length/2]=a-b;w*=root;}}}
}
double percentile(const std::vector<double>& sorted,double p){const auto index=p*(sorted.size()-1);const auto lo=std::size_t(index);return sorted[lo]+(sorted[std::min(lo+1,sorted.size()-1)]-sorted[lo])*(index-lo);}
std::optional<double> gated(const std::vector<double>& powers,double relative)
{
    double sum=0;std::size_t count=0;for(auto p:powers)if(lufs(p)>=-70){sum+=p;++count;}if(!count)return {};
    const auto threshold=lufs(sum/count)+relative;sum=0;count=0;for(auto p:powers)if(lufs(p)>=std::max(-70.,threshold)){sum+=p;++count;}
    return count?std::optional<double>(lufs(sum/count)):std::nullopt;
}
std::optional<double> absoluteGated(const std::vector<double>& powers)
{
    double sum=0;std::size_t count=0;for(auto power:powers)if(lufs(power)>=-70){sum+=power;++count;}return count?std::optional<double>(lufs(sum/count)):std::nullopt;
}
void pitchEstimate(const std::array<std::array<float,fftSize>,2>& source,std::size_t count,unsigned channels,double rate,Window& out)
{
    const auto stride=std::max(1,int(rate/12000));const auto size=std::min<std::size_t>(1024,count/stride);if(size<128)return;
    std::array<double,1024> data{};double energy=0;
    const auto offset=(count-size*stride)/2;
    for(std::size_t i=0;i<size;++i){double x=0;for(unsigned c=0;c<channels;++c)for(int j=0;j<stride;++j)x+=source[c][offset+i*stride+j];data[i]=x/(channels*stride);energy+=data[i]*data[i];}
    if(energy/size<1e-8)return;
    const auto effectiveRate=rate/stride;const auto minimum=std::max(2,int(effectiveRate/1200)),maximum=std::min(int(size/2)-1,int(effectiveRate/45));
    std::array<double,513> normalized{};double cumulative=0;int selected=0;
    for(int lag=1;lag<=maximum;++lag){double difference=0;for(std::size_t i=0;i<size-maximum;++i){auto d=data[i]-data[i+lag];difference+=d*d;}cumulative+=difference;normalized[lag]=cumulative>0?difference*lag/cumulative:1;}
    for(int lag=minimum;lag<maximum;++lag)if(normalized[lag]<.15){while(lag+1<=maximum && normalized[lag+1]<normalized[lag])++lag;selected=lag;break;}
    if(!selected)return;
    double refined=selected;if(selected>1 && selected<maximum){auto a=normalized[selected-1],b=normalized[selected],c=normalized[selected+1];auto denominator=a-2*b+c;if(std::abs(denominator)>1e-12)refined+=.5*(a-c)/denominator;}
    out.frequency=effectiveRate/refined;out.midiPitch=69+12*std::log2(out.frequency/440);out.cents=100*(out.midiPitch-std::round(out.midiPitch));out.pitchConfidence=std::clamp(1-normalized[selected],0.,1.);
}
}
double spectrumFrequency(std::size_t index) noexcept{return 20*std::pow(1200.,double(index)/127);}
AudioMetrics analyzeAudioFile(const std::filesystem::path& path,bool pitch,std::stop_token stop,std::function<void(double)> progress)
{
    if(diagnostics::isRealtimeThread())throw std::runtime_error("Analyse im Audiocallback abgewiesen");
    auto opened=engine::openAudioFile(path,stop);if(!opened.decoder)throw AudioAnalysisError(stop.stop_requested()?"cancelled":opened.error==engine::MediaError::tooLarge?"memory_limit":opened.message.starts_with("Ogg/FLAC:")?"ogg_flac_unsupported":opened.error==engine::MediaError::unsupported?"unsupported_audio_format":"audio_decode_failed","decoding","Audioanalyse nicht zuverlässig messbar: "+opened.message);
    auto& reader=*opened.decoder;auto info=reader.info;
    if(info.channels<1 || info.channels>2 || info.sampleRate<8000 || info.sampleRate>192000 || !info.frames || info.frames/double(info.sampleRate)>maxDurationSeconds)throw AudioAnalysisError("audio_limits","decoding","Analyse: Mono/Stereo, 8–192 kHz und höchstens 30 Minuten erforderlich");
    if(pitch && info.frames/double(info.sampleRate)>300)throw AudioAnalysisError("audio_limits","decoding","Optionale Pitch-Analyse auf 5 Minuten begrenzt; kleineren Bereich wählen");
    AudioMetrics result;result.sampleRate=info.sampleRate;result.channels=info.channels;result.bits=info.bits;result.frames=info.frames;result.duration=info.frames/double(info.sampleRate);result.spectrumDb.fill(-160);
    std::array<std::array<Biquad,2>,2> filters{weighting(info.sampleRate),weighting(info.sampleRate)};
    std::array<TruePeak,2> tp;std::array<double,2> square{},peak{};double cross=0;
    std::vector<float> buffer(4096*info.channels);const auto hop=std::max(1u,info.sampleRate/10);
    std::array<std::array<float,fftSize>,2> spectral{};std::array<std::complex<double>,fftSize> transformed{};
    std::size_t spectralCount=0,hopCount=0,spectralFrames=0;
    std::array<double,128> spectrum{};std::array<double,8> pendingBands{};
    double hopSquare=0,hopPeak=0,hopWeighted=0;std::vector<double> powers,shortPowers,hopPowers;
    std::optional<Window> pendingPitch;
    auto setPitch=[](Window& target,const Window& estimate){target.frequency=estimate.frequency;target.midiPitch=estimate.midiPitch;target.cents=estimate.cents;target.pitchConfidence=estimate.pitchConfidence;};
    auto spectralBlock=[&](std::size_t count,std::uint64_t end)
    {
        // A one-/two-sample Hann window has zero energy. Ignore that terminal
        // fragment rather than introducing NaN into the complete-file spectrum.
        if(count<3)return;std::array<double,8> bands{};
        for(unsigned c=0;c<info.channels;++c){double windowPower=0;for(std::size_t i=0;i<fftSize;++i){const auto w=i<count?.5-.5*std::cos(2*pi*i/std::max<std::size_t>(2,count-1)):0.;transformed[i]=i<count?spectral[c][i]*w:0.;windowPower+=w*w;}
            fft(transformed);for(std::size_t i=1;i<fftSize/2;++i){auto frequency=i*double(info.sampleRate)/fftSize;auto energy=2*std::norm(transformed[i])/(fftSize*windowPower*info.channels);for(std::size_t b=0;b<8;++b)if(frequency>=bandEdges[b] && frequency<bandEdges[b+1])bands[b]+=energy;if(frequency>=20){auto bin=std::clamp(int(std::round(127*std::log(frequency/20)/std::log(1200.))),0,127);spectrum[bin]+=energy;}}
        }
        for(std::size_t b=0;b<8;++b){pendingBands[b]+=bands[b];result.bandEnergy[b]+=bands[b];}++spectralFrames;
        if(pitch){Window estimate;pitchEstimate(spectral,count,info.channels,info.sampleRate,estimate);estimate.seconds=(end-count*.5)/info.sampleRate;if(estimate.pitchConfidence>0){auto found=std::lower_bound(result.windows.begin(),result.windows.end(),estimate.seconds,[](const auto& w,double time){return w.seconds+w.duration<=time;});if(found!=result.windows.end()){if(estimate.pitchConfidence>found->pitchConfidence)setPitch(*found,estimate);}else pendingPitch=estimate;}}
    };
    auto finishHop=[&](std::uint64_t end,bool complete)
    {
        Window w;w.seconds=(end-hopCount)/double(info.sampleRate);w.duration=hopCount/double(info.sampleRate);w.peak=hopPeak;w.rms=std::sqrt(hopSquare/(std::max<std::size_t>(1,hopCount)*info.channels));w.bands=pendingBands;pendingBands={};
        if(complete){hopPowers.push_back(hopWeighted/hop);if(hopPowers.size()>=4){auto sum=std::accumulate(hopPowers.end()-4,hopPowers.end(),0.);powers.push_back(sum/4);w.momentary=lufs(sum/4);}if(hopPowers.size()>=30){auto sum=std::accumulate(hopPowers.end()-30,hopPowers.end(),0.);shortPowers.push_back(sum/30);w.shortTerm=lufs(sum/30);}}
        if(pendingPitch && pendingPitch->seconds>=w.seconds && pendingPitch->seconds<w.seconds+w.duration)setPitch(w,*pendingPitch);
        if(pendingPitch && pendingPitch->seconds<w.seconds+w.duration)pendingPitch.reset();
        result.windows.push_back(w);hopCount=0;hopSquare=hopPeak=hopWeighted=0;
    };
    for(std::uint64_t frame=0;frame<info.frames;){if(stop.stop_requested())throw AudioAnalysisError("cancelled","analysis","Analyse abgebrochen");const auto count=std::size_t(std::min<std::uint64_t>(4096,info.frames-frame));if(!reader.read(frame,count,buffer.data(),stop))throw AudioAnalysisError("audio_decode_failed","analysis","Audiodatei konnte nicht vollständig gelesen werden");
        for(std::size_t i=0;i<count;++i){std::array<double,2> x{};for(unsigned c=0;c<info.channels;++c){auto value=double(buffer[i*info.channels+c]);if(!std::isfinite(value)){++result.nonFiniteSamples;value=0;}x[c]=value;const auto magnitude=std::abs(value);if(magnitude>=1)++result.fullScaleSamples;square[c]+=value*value;peak[c]=std::max(peak[c],magnitude);hopSquare+=value*value;hopPeak=std::max(hopPeak,magnitude);tp[c].push(value);auto weighted=filters[c][1].process(filters[c][0].process(value));hopWeighted+=weighted*weighted;spectral[c][spectralCount]=float(value);}cross+=x[0]*x[1];++spectralCount;++hopCount;if(spectralCount==fftSize){spectralBlock(spectralCount,frame+i+1);spectralCount=0;}if(hopCount==hop)finishHop(frame+i+1,true);}
        frame+=count;if(progress)progress(frame/double(info.frames));
    }
    spectralBlock(spectralCount,info.frames);if(hopCount)finishHop(info.frames,false);
    for(unsigned c=0;c<info.channels;++c){for(int i=0;i<12;++i)tp[c].push(0);result.channelRmsDb[c]=db(std::sqrt(square[c]/info.frames));result.channelPeakDb[c]=db(peak[c]);}
    result.samplePeakDb=db(std::max(peak[0],peak[1]));result.truePeakDb=db(std::max({tp[0].peak,tp[1].peak,peak[0],peak[1]}));result.rmsDb=db(std::sqrt((square[0]+square[1])/(info.frames*info.channels)));result.crestDb=result.samplePeakDb-result.rmsDb;
    result.truePeakSeconds=std::min(result.duration,(tp[0].peak>=tp[1].peak?tp[0].peakFrame:tp[1].peakFrame)/info.sampleRate);
    if(info.channels==2 && square[0]>1e-12 && square[1]>1e-12)result.correlation=std::clamp(cross/std::sqrt(square[0]*square[1]),-1.,1.);
    result.integratedLufs=gated(powers,-10);result.loudnessReliable=result.integratedLufs.has_value() && result.duration>=3 && !result.nonFiniteSamples;
    if(!shortPowers.empty())result.shortTermMaxLufs=lufs(*std::max_element(shortPowers.begin(),shortPowers.end()));
    // End-padding applies only to LRA statistics, never to duration/RMS/I-LUFS.
    if(hopPowers.size()>=30){for(int i=0;i<15;++i){hopPowers.push_back(0);shortPowers.push_back(std::accumulate(hopPowers.end()-30,hopPowers.end(),0.)/30);}if(auto level=absoluteGated(shortPowers)){std::vector<double> surviving;for(auto p:shortPowers)if(lufs(p)>=std::max(-70.,*level-20))surviving.push_back(lufs(p));if(surviving.size()>=2){std::sort(surviving.begin(),surviving.end());result.loudnessRange=percentile(surviving,.95)-percentile(surviving,.10);}}}
    result.lraReliable=result.loudnessRange.has_value() && result.duration>=10 && !result.nonFiniteSamples;
    if(spectralFrames){for(std::size_t b=0;b<8;++b)result.bandEnergy[b]/=spectralFrames;for(std::size_t i=0;i<128;++i)result.spectrumDb[i]=db(std::sqrt(spectrum[i]/spectralFrames));}
    if(!result.loudnessReliable)result.limitations.emplace_back("Integrated Loudness: nicht zuverlässig messbar (Stille, ungültige Samples oder weniger als 3 Sekunden); unter 400 ms kein LUFS-Wert.");
    if(!result.lraReliable)result.limitations.emplace_back("Loudness Range: für dieses kurze/stille Material nicht zuverlässig messbar; mindestens 10 Sekunden empfohlen.");
    if(result.duration<.1)result.limitations.emplace_back("FFT und Pitch bei weniger als 100 ms nicht zuverlässig messbar.");
    if(info.sampleRate<48000)result.limitations.emplace_back("True Peak: 4-fache FIR-Interpolation; interpolierte Rate unter 192 kHz. Keine vollständige Konformitätszertifizierung.");
    if(pitch)result.limitations.emplace_back("Pitch: monophone YIN-Schätzung, 45–1200 Hz; keine Polyphonie-Transkription. Verzerrung, Vibrato und Percussion können Fehlwerte erzeugen.");
    return result;
}
}
