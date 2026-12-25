#include "GraphMidi.h"
#include <opendaw/model/MidiPitch.h>
#include <algorithm>
#include <map>
#include <set>
#include <unordered_set>
#include <stdexcept>
#include <tuple>
namespace opendaw::engine
{
bool synthHandles(model::MidiEventKind kind,int n) noexcept
{
    using K=model::MidiEventKind;
    if(kind==K::pitchBend || kind==K::channelPressure || kind==K::polyPressure)return true;
    return kind==K::cc && (n==7 || n==10 || n==11 || n==64 || n==120 || n==121 || n==123);
}
double graphTickSeconds(const RenderGraph& g,double tick) noexcept
{
    if(g.tempoSegments.empty() || tick<g.tempoSegments.front().tick)return tick*60/(g.tempo*960);
    const auto* begin=g.tempoSegments.data();
    const auto* found=std::upper_bound(begin,begin+g.tempoSegments.size(),tick,[](double v,const auto& s){return v<s.tick;});
    const auto& s=*(found-1);return s.seconds+(tick-s.tick)/s.ticksPerSecond;
}
double graphSecondsTick(const RenderGraph& g,double seconds) noexcept
{
    if(g.tempoSegments.empty() || seconds<g.tempoSegments.front().seconds)return seconds*g.tempo*16;
    const auto* begin=g.tempoSegments.data();
    const auto* found=std::upper_bound(begin,begin+g.tempoSegments.size(),seconds,[](double v,const auto& s){return v<s.seconds;});
    const auto& s=*(found-1);return s.tick+(seconds-s.seconds)*s.ticksPerSecond;
}
void applyPluginTempoAndMeter(const RenderGraph& graph,PluginContext& context) noexcept
{
    context.tempo=graph.tempo;
    context.meter=graph.baseMeter;
    if(!graph.tempoSegments.empty())
    {
        const auto* begin=graph.tempoSegments.data();
        const auto* segment=std::upper_bound(begin,begin+graph.tempoSegments.size(),context.tick,
            [](double tick,const auto& entry){return tick<entry.tick;});
        context.tempo=(segment==begin?segment:segment-1)->ticksPerSecond/16.0;
    }
    for(const auto& meter:graph.meters)
    {
        if(meter.tick>context.tick)break;
        context.meter=meter.meter;
    }
}
PluginContext compensatedPluginContext(const RenderGraph& graph,PluginContext context,int inputLatency) noexcept
{
    if(context.playing && inputLatency>0)
    {
        // Effects read the timeline position of the audio arriving at their input.
        context.songSeconds=std::max(0.0,context.songSeconds-inputLatency/context.sampleRate);
        context.tick=graphSecondsTick(graph,context.songSeconds);
        applyPluginTempoAndMeter(graph,context);
    }
    return context;
}
void compileMidiGraph(RenderGraph& g,const model::ProjectState& p)
{
    g.tempoSegments.push_back({0,0,p.tempoBpm*16});
    for(const auto& v:p.tempoMap)
    {
        const auto seconds=model::tickToSeconds(p,double(v.tick));TempoSegment s{double(v.tick),seconds,960000000.0/v.microseconds};
        if(v.tick==0)g.tempoSegments[0]=s;else g.tempoSegments.push_back(s);
    }
    std::set<std::pair<model::ObjectId,std::uint8_t>> channels;
    for(std::size_t t=0;t<p.tracks.size();++t)for(const auto& stored:p.tracks[t].clips)
    {
        const auto window=(stored.sourceOffsetTicks || stored.contentLengthTicks)?std::optional<model::MidiClip>(model::visibleMidiClip(stored)):std::nullopt;const auto& c=window?*window:stored;
        const auto start=*model::toTicks(c.position,p.timeSignature);
        for(const auto& source:c.events)
        {
            const auto transpose=model::effectiveMidiTranspose(p,p.tracks[t]);
            const auto pressurePitch=source.kind==model::MidiEventKind::polyPressure?model::transposedMidiPitch(source.number,transpose):source.number;
            if(pressurePitch<0)continue;
            auto payload=source.payload;
            if(source.kind==model::MidiEventKind::rawChannel && (source.number==0x80 || source.number==0x90) && payload.size()==2)
            {const auto pitch=model::transposedMidiPitch(payload[0],transpose);if(pitch<0)continue;payload[0]=static_cast<std::uint8_t>(pitch);}
            RenderMidiEvent event{source.id,start+source.tick,source.kind,static_cast<std::uint16_t>(t),static_cast<std::uint8_t>(source.channel),static_cast<std::uint8_t>(source.number),static_cast<std::uint16_t>(source.value),source.order,static_cast<std::uint32_t>(g.midiBytes.size()),static_cast<std::uint32_t>(source.payload.size())};
            if(source.kind==model::MidiEventKind::polyPressure)event.number=static_cast<std::uint8_t>(pressurePitch);
            g.midiBytes.insert(g.midiBytes.end(),payload.begin(),payload.end());g.midi.push_back(event);
            if(!((t<g.tracks.size() && g.tracks[t].instrument?g.tracks[t].instrument->handles(event.kind,event.number):synthHandles(event.kind,event.number))))++g.unsupportedBySynth;
            if(event.channel)channels.emplace(p.tracks[t].id,event.channel);
        }
    }
    for(std::size_t i=0;i<g.notes.size();++i)
    {
        auto& n=g.notes[i];n.chaseEnd=n.gateEnd=n.end;channels.emplace(p.tracks[n.track].id,n.channel);
        g.events.push_back({n.start,static_cast<std::uint32_t>(i),true,false,n.onOrder,2});
        g.events.push_back({n.end,static_cast<std::uint32_t>(i),false,false,n.offOrder,0});
    }
    for(std::size_t i=0;i<g.midi.size();++i)g.events.push_back({g.midi[i].tick,static_cast<std::uint32_t>(i),false,true,g.midi[i].order,1});
    std::sort(g.events.begin(),g.events.end(),[](const auto& a,const auto& b){return std::tie(a.tick,a.order,a.priority,a.noteIndex)<std::tie(b.tick,b.order,b.priority,b.noteIndex);});
    g.channels.assign(channels.begin(),channels.end());
    std::array<int,model::maxTracks*16> bank{};
    for(std::size_t t=0;t<p.tracks.size();++t)for(int ch=0;ch<16;++ch)bank[t*16+ch]=ch==9 && p.tracks[t].instrument.kind==model::InstrumentKind::soundFont?128:p.tracks[t].instrument.bank;
    for(const auto& e:g.events)if(e.control)
    {auto& event=g.midi[e.noteIndex];if(!event.channel)continue;auto& value=bank[event.track*16+event.channel-1];if(event.kind==model::MidiEventKind::cc && event.number==0)value=event.value*128+value%128;else if(event.kind==model::MidiEventKind::cc && event.number==32)value=value/128*128+event.value;else if(event.kind==model::MidiEventKind::programChange)event.presetBank=event.channel==10 && value==0?128:value;}

    std::map<std::tuple<unsigned,unsigned,unsigned,unsigned>,std::vector<std::uint32_t>> lanes;
    std::array<bool,model::maxTracks*16> pedal{};
    std::vector<std::unordered_set<std::uint32_t>> held(model::maxTracks*16),sustained(model::maxTracks*16);
    std::vector<bool> gated(g.notes.size());
    for(const auto& scheduled:g.events)
    {
        if(!scheduled.control)
        {
            auto& n=g.notes[scheduled.noteIndex];const auto channel=static_cast<std::size_t>(n.track*16+n.channel-1);
            if(scheduled.on){held[channel].insert(scheduled.noteIndex);gated[scheduled.noteIndex]=true;}
            else if(gated[scheduled.noteIndex])
            {held[channel].erase(scheduled.noteIndex);gated[scheduled.noteIndex]=false;if(pedal[channel]){n.chaseEnd=model::maxTimelineTicks;sustained[channel].insert(scheduled.noteIndex);}}
            continue;
        }
        const auto& e=g.midi[scheduled.noteIndex];
        if(e.channel && e.kind!=model::MidiEventKind::rawChannel && !(e.kind==model::MidiEventKind::cc && (e.number==120 || e.number==123)))
        {
            auto key=std::tuple{unsigned(e.track),unsigned(e.channel),unsigned(e.kind),unsigned(e.number)};
            lanes[key].push_back(scheduled.noteIndex);if(lanes.size()>maxControllerLanes)throw std::runtime_error("Mehr als 8192 Controller-Lanes im Rendergraph");
        }
        if(e.kind!=model::MidiEventKind::cc)continue;
        const auto channel=static_cast<std::size_t>(e.track*16+e.channel-1);
        if(e.number==64 || e.number==121 || e.number==120)
        {
            const auto down=e.number==64 && e.value>=64;
            if(!down){for(auto i:sustained[channel])g.notes[i].chaseEnd=e.tick;sustained[channel].clear();}
            if(e.number!=120)pedal[channel]=down;
        }
        if(e.number==120 || e.number==123)
        {
            for(auto i:held[channel])
            {g.notes[i].gateEnd=e.tick;gated[i]=false;if(e.number!=120 && pedal[channel]){g.notes[i].chaseEnd=model::maxTimelineTicks;sustained[channel].insert(i);}else g.notes[i].chaseEnd=e.tick;}
            held[channel].clear();
        }
    }
    for(auto& [key,indices]:lanes)g.controllerLanes.push_back({std::move(indices)});
}
}
