#include <opendaw/engine/SamplerSynth.h>
#include <algorithm>
#include <cmath>
namespace opendaw::engine
{
namespace
{
std::array<std::atomic<std::uint64_t>,2> streamLeases{};
int acquireStreamLease() noexcept
{for(int word=0;word<2;++word)for(int bit=0;bit<64;++bit){const auto mask=std::uint64_t{1}<<bit;const auto before=streamLeases[word].fetch_or(mask,std::memory_order_relaxed);if(!(before&mask))return word*64+bit;}return -1;}
}
SamplerSynth::~SamplerSynth(){if(streamLease_>=0)streamLeases[streamLease_/64].fetch_and(~(std::uint64_t{1}<<(streamLease_%64)),std::memory_order_relaxed);}

SamplerSynth::SamplerSynth(std::shared_ptr<const WaveData> audio,const model::SamplerSettings& settings)
    :SamplerSynth(model::samplerHasMapping(settings)?std::vector<PreparedSamplerZone>{}:std::vector<PreparedSamplerZone>{{model::legacySamplerZone(settings),std::move(audio)}},settings) {}
SamplerSynth::SamplerSynth(std::vector<PreparedSamplerZone> zones,const model::SamplerSettings& settings)
    :zones_(std::move(zones)),voiceLimit_(settings.voices),overlap_(settings.overlap)
{
    if(!model::validSampler(settings) || zones_.size()>model::maxSamplerZones){zones_.clear();voiceLimit_=16;}
    for(auto& entry:zones_)
    {
        const auto& z=entry.zone;const auto& a=entry.audio;
        if(!model::validSamplerZone(z) || !a || a->frames!=z.frames || a->sampleRate!=z.sampleRate || a->channels!=z.channels
            || (!a->stream && (a->samples.size()!=a->frames*a->channels || a->samples.size()>maxWaveDecodedBytes/sizeof(float))))entry.audio.reset();
    }
    if(std::any_of(zones_.begin(),zones_.end(),[](const auto& zone){return zone.audio && zone.audio->stream;})){streamLease_=acquireStreamLease();consumerBase_=streamLease_>=0?static_cast<std::uint32_t>(streamLease_)*model::maxSamplerVoices:samplerStreamConsumerSlots-model::maxSamplerVoices;}
    // Stable priority order makes excessive simultaneous layers deterministic.
    std::sort(zones_.begin(),zones_.end(),[](const auto& a,const auto& b){return a.zone.priority!=b.zone.priority?a.zone.priority>b.zone.priority:a.zone.id<b.zone.id;});
    for(std::size_t i=0;i<zones_.size();++i)if(const auto group=zones_[i].zone.roundRobinGroup;group>0 && group<=static_cast<int>(model::maxSamplerRoundRobinGroups))groupMembers_[group-1][groupSizes_[group-1]++]=static_cast<std::uint8_t>(i);
    for(std::size_t group=0;group<model::maxSamplerRoundRobinGroups;++group)
        std::sort(groupMembers_[group].begin(),groupMembers_[group].begin()+groupSizes_[group],[this](auto a,auto b){const auto& x=zones_[a].zone;const auto& y=zones_[b].zone;return x.variant!=y.variant?x.variant<y.variant:x.id<y.id;});
    sampleRate(48000);
}
void SamplerSynth::speed(Voice& v) noexcept
{
    const auto& e=zones_[v.zone];const auto& z=e.zone;
    v.step=e.audio->sampleRate/rate_*std::exp2((v.pitch-z.rootKey+z.semitones+z.fineTune/100)/12.0)*channels_[v.channel-1].bend;
}
void SamplerSynth::sampleRate(double rate) noexcept
{
    if(!std::isfinite(rate) || rate<1 || rate>768000)return;
    rate_=rate;attack_=static_cast<float>(1/(rate*.005));releaseFrames_=static_cast<float>(std::max(1.0,rate*.020));tailDecay_=static_cast<float>(std::exp(-1/(rate*.001)));
    for(auto& v:voices_)if(v.active){speed(v);if(v.releasing)v.releaseStep=v.envelope/releaseFrames_;}
}
void SamplerSynth::start(model::ObjectId id,int channel,int pitch,int velocity,std::size_t zone) noexcept
{
    auto end=voices_.begin()+voiceLimit_;auto at=std::find_if(voices_.begin(),end,[](const auto& v){return !v.active;});
    if(at==end)at=std::min_element(voices_.begin(),end,[](const auto& a,const auto& b){return a.age<b.age;});
    const auto tail=at->last;*at={};at->tail=tail;at->id=id;at->age=++age_;at->zone=zone;at->channel=channel;at->pitch=pitch;at->velocity=velocity/127.0f;at->active=at->keyDown=true;speed(*at);
}
bool SamplerSynth::noteOn(model::ObjectId id,int channel,int pitch,int velocity) noexcept
{
    if(channel<1 || channel>16 || pitch<0 || pitch>127 || velocity<0 || velocity>127)return true;
    if(velocity==0){noteOff(id);return true;}
    for(const auto& v:voices_)if(v.active && !v.releasing && v.id==id)return true;
    std::array<std::size_t,model::maxSamplerZones> candidates{},selected{};std::size_t count=0,chosen=0;
    for(std::size_t i=0;i<zones_.size();++i)
    {
        const auto& e=zones_[i];const auto& z=e.zone;
        if(e.audio && z.enabled && pitch>=z.keyLow && pitch<=z.keyHigh && velocity>=z.velocityLow && velocity<=z.velocityHigh)candidates[count++]=i;
    }
    if(!count)return true;
    if(overlap_==model::SamplerOverlap::exclusive)selected[chosen++]=candidates[0];
    else if(overlap_==model::SamplerOverlap::layer){selected=candidates;chosen=count;}
    else
    {
        std::array<bool,model::maxSamplerZones> matches{},take{};
        for(std::size_t i=0;i<count;++i){matches[candidates[i]]=true;if(!zones_[candidates[i]].zone.roundRobinGroup)take[candidates[i]]=true;}
        for(std::size_t group=0;group<model::maxSamplerRoundRobinGroups;++group)
        {
            std::size_t n=0;for(std::size_t j=0;j<groupSizes_[group];++j)if(matches[groupMembers_[group][j]])++n;
            if(!n)continue;
            auto& counter=roundRobin_[channel-1][pitch][group];auto choice=counter++%n;
            for(std::size_t j=0;j<groupSizes_[group];++j){const auto index=groupMembers_[group][j];if(matches[index]){if(choice==0){take[index]=true;break;}--choice;}}
        }
        for(std::size_t i=0;i<count;++i)if(take[candidates[i]])selected[chosen++]=candidates[i];
    }
    std::array<std::size_t,model::maxSamplerVoices> started{};std::size_t startedCount=0;
    std::array<bool,128> groups{};
    for(std::size_t i=0;i<chosen;++i)groups[zones_[selected[i]].zone.chokeGroup]=true;
    groups[0]=false;
    for(auto& voice:voices_)if(voice.active && voice.channel==channel && groups[zones_[voice.zone].zone.chokeGroup])
    {
        voice.active=false;voice.keyDown=false;voice.tail=voice.last;voice.cursor.reset();
    }
    for(std::size_t i=0;i<chosen && startedCount<static_cast<std::size_t>(voiceLimit_);++i)
    {
        const auto at=selected[i];const auto& e=zones_[at];const auto& z=e.zone;bool duplicate=false;
        for(std::size_t j=0;j<startedCount;++j)
        {
            const auto& old=zones_[started[j]];const auto& x=old.zone;
            if(e.audio.get()==old.audio.get() && z.rootKey==x.rootKey && z.semitones==x.semitones && z.fineTune==x.fineTune && z.gain==x.gain && z.pan==x.pan
                && z.mode==x.mode && z.loop==x.loop && z.loopStart==x.loopStart && z.loopEnd==x.loopEnd
                && z.chokeGroup==x.chokeGroup){duplicate=true;break;}
        }
        if(!duplicate){start(id,channel,pitch,velocity,at);started[startedCount++]=at;}
    }
    return true;
}
model::ObjectId SamplerSynth::voiceZone(model::ObjectId id) const noexcept
{for(const auto& v:voices_)if(v.active && v.id==id)return zones_[v.zone].zone.id;return 0;}
void SamplerSynth::release(Voice& v) noexcept
{if(!v.releasing){v.releasing=true;v.sustained=false;v.releaseStep=std::max(v.envelope/releaseFrames_,1.0e-8f);}}
void SamplerSynth::noteOff(model::ObjectId id) noexcept
{
    for(auto& v:voices_)if(v.active && v.id==id && v.keyDown)
    {v.keyDown=false;if(zones_[v.zone].zone.mode==model::SamplerMode::oneShot)continue;if(channels_[v.channel-1].sustain)v.sustained=true;else release(v);}
}
void SamplerSynth::silence(int channel) noexcept
{for(auto& v:voices_)if(!channel || v.channel==channel)v={};if(!channel)roundRobin_={};else if(channel>=1 && channel<=16)roundRobin_[channel-1]={};}
void SamplerSynth::defaults() noexcept
{channels_={};roundRobin_={};for(auto& v:voices_)if(v.active){if(v.sustained)release(v);speed(v);}}
void SamplerSynth::releaseAll() noexcept {for(auto& v:voices_)if(v.active)release(v);}
bool SamplerSynth::handles(model::MidiEventKind k,int n) const noexcept
{using K=model::MidiEventKind;return k==K::pitchBend || (k==K::cc && (n==7 || n==10 || n==11 || n==64 || n==120 || n==121 || n==123));}
void SamplerSynth::midi(model::MidiEventKind kind,int channel,int number,int value) noexcept
{
    if(channel<1 || channel>16)return;auto& c=channels_[channel-1];using K=model::MidiEventKind;
    if(kind==K::pitchBend){c.bend=std::exp2((std::clamp(value,0,16383)-8192)*2.0/(8192*12));for(auto& v:voices_)if(v.active && v.channel==channel)speed(v);return;}
    if(kind!=K::cc)return;value=std::clamp(value,0,127);
    switch(number)
    {
        case 7:c.volume=value/127.0f;break;case 11:c.expression=value/127.0f;break;case 10:c.pan=std::clamp((value-64)/63.0f,-1.0f,1.0f);break;
        case 64:c.sustain=value>=64;if(!c.sustain)for(auto& v:voices_)if(v.active && v.channel==channel && v.sustained)release(v);break;
        case 120:silence(channel);break;
        case 121:{const auto volume=c.volume,pan=c.pan;c={};c.volume=volume;c.pan=pan;}for(auto& v:voices_)if(v.active && v.channel==channel){if(v.sustained)release(v);speed(v);}break;
        case 123:for(auto& v:voices_)if(v.active && v.channel==channel && v.keyDown)noteOff(v.id);break;
        default:break;
    }
}
std::size_t SamplerSynth::activeVoices() const noexcept
{return static_cast<std::size_t>(std::count_if(voices_.begin(),voices_.end(),[](const auto& v){return v.active;}));}
bool SamplerSynth::warmOffline(int samples,std::stop_token stop)
{
    for(const auto& e:zones_)if(e.audio && e.audio->stream)
    {
        // Any note beginning in this block starts at source frame zero.
        const auto maxStep=e.audio->sampleRate/rate_*std::exp2((127-e.zone.rootKey+e.zone.semitones+e.zone.fineTune/100+2)/12.0);
        if(!e.audio->stream->warmRange(0,static_cast<std::uint64_t>(std::ceil(samples*maxStep))+2,stop))return false;
        if(e.zone.loop && !e.audio->stream->warmRange(e.zone.loopStart,std::min(e.zone.loopEnd-1,e.zone.loopStart+static_cast<std::uint64_t>(samples*maxStep)+2),stop))return false;
    }
    for(const auto& v:voices_)if(v.active)
    {
        const auto& e=zones_[v.zone];if(e.audio && e.audio->stream && !e.audio->stream->warmRange(static_cast<std::uint64_t>(v.position),static_cast<std::uint64_t>(std::ceil(v.position+samples*v.step))+2,stop))return false;
    }
    return true;
}
std::array<float,2> SamplerSynth::render() noexcept
{
    std::array<float,2> out{};
    for(int i=0;i<voiceLimit_;++i)
    {
        auto& v=voices_[i];
        if(v.tail[0]!=0 || v.tail[1]!=0)
            for(int ch=0;ch<2;++ch){out[ch]+=v.tail[ch];v.tail[ch]*=tailDecay_;if(std::abs(v.tail[ch])<1.0e-12f)v.tail[ch]=0;}
        if(!v.active)continue;
        const auto& settings_=zones_[v.zone].zone;const auto& audio_=zones_[v.zone].audio;
        if(settings_.loop && v.position>=static_cast<double>(settings_.loopEnd))v.position=settings_.loopStart+std::fmod(v.position-settings_.loopStart,static_cast<double>(settings_.loopEnd-settings_.loopStart));
        if(v.position>=static_cast<double>(audio_->frames)){v.active=false;v.tail=v.last;v.cursor.reset();continue;}
        const auto a=static_cast<std::uint64_t>(v.position);auto b=std::min(a+1,audio_->frames-1);
        if(settings_.loop && b==settings_.loopEnd)b=settings_.loopStart;
        const float fraction=static_cast<float>(v.position-a);
        if(v.releasing)v.envelope=std::max(0.0f,v.envelope-v.releaseStep);else v.envelope=std::min(1.0f,v.envelope+attack_);
        const auto& c=channels_[v.channel-1];const float gain=static_cast<float>(settings_.gain)*v.velocity*v.envelope*c.volume*c.expression;const float pan=std::clamp(c.pan+static_cast<float>(settings_.pan),-1.0f,1.0f);
        std::array<float,2> x{},y{};bool ready=true;
        if(audio_->stream)ready=v.cursor.read(*audio_->stream,a,b,consumerBase_+static_cast<std::uint32_t>(i),x,y,settings_.loop?settings_.loopStart:0,settings_.loop?settings_.loopEnd:0);
        else
        {
            const auto channels=audio_->channels;
            const auto right=channels>1?1u:0u;
            const auto* samples=audio_->samples.data();
            const auto* first=samples+a*channels;
            const auto* second=samples+b*channels;
            x={first[0],first[right]};y={second[0],second[right]};
        }
        if(!ready){v.streamGain=0;for(int ch=0;ch<2;++ch){v.last[ch]*=tailDecay_;out[ch]+=v.last[ch];}}
        else
        {
            v.streamGain=audio_->stream?std::min(1.f,v.streamGain+attack_):1.f;
            for(int ch=0;ch<2;++ch){v.last[ch]=(x[ch]+(y[ch]-x[ch])*fraction)*gain*v.streamGain*(ch==0?(pan>0?1-pan:1):(pan<0?1+pan:1));out[ch]+=v.last[ch];}
        }
        v.position+=v.step;if(v.releasing && v.envelope==0){v.active=false;v.last={};v.cursor.reset();}
    }
    for(auto& x:out)x=std::isfinite(x)?std::clamp(x,-1.0f,1.0f):0;return out;
}
}
