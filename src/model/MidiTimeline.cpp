#include <opendaw/model/ProjectState.h>
#include <algorithm>
#include <cmath>
namespace opendaw::model
{
bool validMidiNote(const MidiNote& n,Tick length) noexcept
{return validNote(n,length) && n.releaseVelocity>=0 && n.releaseVelocity<=127 && (!n.zeroVelocityOff || n.releaseVelocity==0);}
bool validMidiEvent(const MidiEventData& e,Tick length) noexcept
{
    if(e.tick<0 || e.tick>=length || length<1 || e.payload.size()>maxMidiPayload)return false;
    switch(e.kind)
    {
        case MidiEventKind::cc:case MidiEventKind::polyPressure:
            return e.channel>=1 && e.channel<=16 && e.number>=0 && e.number<=127 && e.value>=0 && e.value<=127 && e.payload.empty();
        case MidiEventKind::pitchBend:
            return e.channel>=1 && e.channel<=16 && e.number==0 && e.value>=0 && e.value<=16383 && e.payload.empty();
        case MidiEventKind::programChange:case MidiEventKind::channelPressure:
            return e.channel>=1 && e.channel<=16 && e.number==0 && e.value>=0 && e.value<=127 && e.payload.empty();
        case MidiEventKind::sysEx:return e.channel==0 && (e.number==0xf0 || e.number==0xf7) && e.value==0;
        case MidiEventKind::meta:return e.channel==0 && e.number>=0 && e.number<=127 && e.value==0 && e.number!=0x2f && e.number!=0x51
            && (e.number!=0x58 || (e.payload.size()==4 && e.payload[0]>0 && (e.payload[0]>32 || e.payload[1]>5))); // Tempo has a canonical map.
        case MidiEventKind::rawChannel:return e.channel>=1 && e.channel<=16 && (e.number==0x80 || e.number==0x90)
            && e.value==0 && e.payload.size()==2 && e.payload[0]<128 && e.payload[1]<128;
    }
    return false;
}
std::size_t midiEventCount(const ProjectState& p) noexcept{std::size_t count=0;forEachSequence(p,[&](const auto& c){count+=c.events.size();});return count;}
std::size_t midiPayloadBytes(const ProjectState& p) noexcept{std::size_t count=0;forEachSequence(p,[&](const auto& c){for(const auto& e:c.events)count+=e.payload.size();});return count;}
bool validMaps(const ProjectState& p) noexcept
{
    if(p.tempoMap.size()>maxMapPoints || p.meterMap.size()>maxMapPoints)return false;
    Tick last=-1;for(const auto& v:p.tempoMap){if(v.tick<=last || v.tick>maxTimelineTicks || v.microseconds<1 || v.microseconds>0xffffff)return false;last=v.tick;}
    last=-1;for(const auto& v:p.meterMap){if(v.tick<=last || v.tick>maxTimelineTicks || !validTimeSignature(v.meter) || v.clocks<0 || v.clocks>255 || v.thirtySeconds<0 || v.thirtySeconds>255)return false;last=v.tick;}
    return true;
}
double tempoAt(const ProjectState& p,double tick) noexcept
{auto bpm=p.tempoBpm;for(const auto& v:p.tempoMap){if(v.tick>tick)break;bpm=60000000.0/v.microseconds;}return bpm;}
double tickToSeconds(const ProjectState& p,double tick) noexcept
{
    double previous=0,seconds=0,bpm=p.tempoBpm;
    for(const auto& v:p.tempoMap){if(v.tick>tick)break;seconds+=(v.tick-previous)*60/(bpm*960);previous=double(v.tick);bpm=60000000.0/v.microseconds;}
    return seconds+(tick-previous)*60/(bpm*960);
}
double secondsToTick(const ProjectState& p,double seconds) noexcept
{
    double previous=0,elapsed=0,bpm=p.tempoBpm;
    for(const auto& v:p.tempoMap)
    {
        const auto next=elapsed+(v.tick-previous)*60/(bpm*960);
        if(next>seconds)break;elapsed=next;previous=double(v.tick);bpm=60000000.0/v.microseconds;
    }
    return previous+(seconds-elapsed)*bpm*16;
}
std::optional<Tick> audioDurationTicks(const ProjectState& p,MusicalPosition position,std::uint64_t frames,std::uint32_t rate) noexcept
{
    const auto start=toTicks(position,p.timeSignature);if(!start || !frames || rate<1 || rate>384000)return {};
    if(p.tempoMap.empty())return audioDurationTicks(frames,rate,p.tempoBpm);
    const auto end=secondsToTick(p,tickToSeconds(p,double(*start))+double(frames)/rate);
    const auto length=std::ceil(end-*start-1e-7);if(!std::isfinite(length) || length<1 || length>maxTimelineTicks-*start)return {};return static_cast<Tick>(length);
}
bool updateAudioLengths(ProjectState& p) noexcept
{for(auto& t:p.tracks)for(auto& c:t.audioClips){const auto n=audioDurationTicks(p,c.position,audioClipFrames(c),c.sourceSampleRate);if(!n || !validClipRange(c.position,*n,p.timeSignature))return false;c.lengthTicks=*n;}return true;}
TimeSignature meterAt(const ProjectState& p,Tick tick) noexcept
{auto meter=p.timeSignature;for(const auto& v:p.meterMap){if(v.tick>tick)break;meter=v.meter;}return meter;}
MusicalPosition mappedPosition(const ProjectState& p,Tick tick) noexcept
{
    if(tick<0 || tick>maxTimelineTicks)return {0,0,0};
    Tick start=0;std::int64_t bar=1;auto meter=p.timeSignature;
    for(const auto& v:p.meterMap)
    {
        if(v.tick>tick)break;const auto size=ticksPerBar(meter);bar+=(v.tick-start+size-1)/size;start=v.tick;meter=v.meter;
    }
    auto pos=fromTicks(tick-start,meter);pos.bar+=bar-1;return pos;
}
std::optional<Tick> mappedTick(const ProjectState& p,MusicalPosition position) noexcept
{
    Tick start=0;std::int64_t bar=1;auto meter=p.timeSignature;
    for(const auto& v:p.meterMap)
    {
        const auto size=ticksPerBar(meter);const auto nextBar=bar+(v.tick-start+size-1)/size;
        if(position.bar<nextBar)
        {
            auto relative=position;relative.bar-=bar-1;const auto tick=toTicks(relative,meter);
            if(!tick || *tick>=v.tick-start)return {};return start+*tick;
        }
        bar=nextBar;start=v.tick;meter=v.meter;
    }
    position.bar-=bar-1;const auto tick=toTicks(position,meter);if(!tick || *tick>maxTimelineTicks-start)return {};return start+*tick;
}
}
