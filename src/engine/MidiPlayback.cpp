#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/SignalDiagnosis.h>
#include "LiveMidi.h"
#include <algorithm>
namespace opendaw::engine
{
std::size_t AudioEngine::drainMidiEvents(std::span<MidiEventRecord> out) noexcept
{std::size_t n=0;while(n<out.size() && eventRecords_->pop(out[n]))++n;return n;}
void AudioEngine::resetSink(bool plugins) noexcept
{
    if(!graph_)return;
    if(plugins)for(const auto& t:graph_->tracks)if(t.pluginInstrument.processor)t.pluginInstrument.processor->stop();
    if(!sink_)return;
    const std::array<std::uint8_t,2> silence{120,0};
    for(auto [id,channel]:graph_->channels)sink_->processMidi({deviceFrame_,0,id,static_cast<std::uint8_t>(0xb0+channel-1),true,silence});
}
void AudioEngine::emitNote(const RenderNote& note,bool on,bool chased) noexcept
{
    // A song/hardware retrigger owns a shared MIDI key. Cancel preview first so
    // its later mouse-up cannot cut that independently playing note.
    if(on && live_->auditionActive && note.id!=live_->audition.id && note.track==live_->audition.track && note.channel==live_->audition.channel && note.pitch==live_->audition.pitch)releaseAudition();
    if(chased && (!actualPlaying_ || !playing_.load(std::memory_order_relaxed)))return;
    if(!sink_ && !graph_->tracks[note.track].pluginInstrument.processor)return;
    const std::array<std::uint8_t,2> data{note.pitch,static_cast<std::uint8_t>(on?note.velocity:note.zeroVelocityOff?0:note.releaseVelocity)};
    const auto status=static_cast<std::uint8_t>((on || note.zeroVelocityOff?0x90:0x80)+note.channel-1);
    if(const auto& p=graph_->tracks[note.track].pluginInstrument.processor;p && !(chased && skipPluginChase_[note.track]))p->midi(status,data);
    if(sink_ && (graph_->tracks[note.track].left!=0 || graph_->tracks[note.track].right!=0))sink_->processMidi({deviceFrame_,note.id,graph_->tracks[note.track].id,static_cast<std::uint8_t>((on || note.zeroVelocityOff?0x90:0x80)+note.channel-1),chased,data});
}
void AudioEngine::updateVoiceMidi(Voice& voice) noexcept
{
    const auto track=std::find(channelTrackIds_.begin(),channelTrackIds_.end(),voice.trackId);
    if(track==channelTrackIds_.end())return;
    const auto& state=(*channelStates_)[static_cast<std::size_t>(track-channelTrackIds_.begin())*16+voice.channel-1];
    voice.bend=(*bendRatios_)[state.bend];
    const auto pressure=std::max(state.pressure,state.poly[voice.pitch]);
    const auto gain=(state.cc[7]/127.0)*(state.cc[11]/127.0)*(1+0.25*pressure/127.0);
    const auto pan=state.cc[10]<64?(state.cc[10]-64)/64.0:(state.cc[10]-64)/63.0;
    const auto gains=panGains(gain,pan);voice.midiLeft=gains[0];voice.midiRight=gains[1];
}
void AudioEngine::applyMidi(const RenderMidiEvent& e,bool chased,const RenderGraph* source) noexcept
{
    if(signalProbe_ && e.track<signalProbe_->tracks.size())++signalProbe_->tracks[e.track].events;
    if(live_->auditionActive && e.track==live_->audition.track && e.channel==live_->audition.channel
       && (e.kind==model::MidiEventKind::programChange || (e.kind==model::MidiEventKind::cc && (e.number==64 || e.number==120 || e.number==121 || e.number==123))))releaseAudition();
    using K=model::MidiEventKind;const auto handled=(graph_->tracks[e.track].instrument?graph_->tracks[e.track].instrument->handles(e.kind,e.number):synthHandles(e.kind,e.number)) || (graph_->tracks[e.track].pluginInstrument.processor && e.kind!=K::meta && e.kind!=K::rawChannel && !(e.kind==K::sysEx && e.number==0xf7));
    const auto id=graph_->tracks[e.track].id;
    const auto deliver=!chased || (actualPlaying_ && playing_.load(std::memory_order_relaxed));
    if(deliver)
    {
        if(!eventRecords_->push({deviceFrame_,e.id,id,e.kind,e.channel,e.number,e.value,e.length,handled,chased}))droppedEventRecords_.fetch_add(1,std::memory_order_relaxed);
        if(!handled)unhandledMidi_.fetch_add(1,std::memory_order_relaxed);
    }
    std::array<std::uint8_t,2> shortData{};std::span<const std::uint8_t> data;std::uint8_t status=0;
    const auto ch=static_cast<std::uint8_t>(e.channel?e.channel-1:0);
    switch(e.kind)
    {
        case K::cc:status=0xb0|ch;shortData={e.number,static_cast<std::uint8_t>(e.value)};data=shortData;break;
        case K::pitchBend:status=0xe0|ch;shortData={static_cast<std::uint8_t>(e.value&127),static_cast<std::uint8_t>(e.value>>7)};data=shortData;break;
        case K::programChange:status=0xc0|ch;shortData[0]=static_cast<std::uint8_t>(e.value);data={shortData.data(),1};break;
        case K::channelPressure:status=0xd0|ch;shortData[0]=static_cast<std::uint8_t>(e.value);data={shortData.data(),1};break;
        case K::polyPressure:status=0xa0|ch;shortData={e.number,static_cast<std::uint8_t>(e.value)};data=shortData;break;
        case K::sysEx:case K::rawChannel:status=e.kind==K::sysEx?e.number:static_cast<std::uint8_t>(e.number|ch);data=std::span<const std::uint8_t>(source?source->midiBytes:graph_->midiBytes).subspan(e.offset,e.length);break;
        case K::meta:break; // File metadata is never sent as MIDI reset/status FF.
    }
    if(deliver && status && !(chased && skipPluginChase_[e.track]))if(const auto& p=graph_->tracks[e.track].pluginInstrument.processor)p->midi(status,data);
    if(deliver && sink_ && status && (graph_->tracks[e.track].left!=0 || graph_->tracks[e.track].right!=0))sink_->processMidi({deviceFrame_,e.id,id,status,chased,data});
    if(!restoring_ && graph_->tracks[e.track].instrument)graph_->tracks[e.track].instrument->midi(e.kind,e.channel,e.number,e.value);
    if(!e.channel || e.kind==K::rawChannel)return;
    auto& state=(*channelStates_)[e.track*16+e.channel-1];
    if(e.kind==K::cc)
    {
        state.cc[e.number]=static_cast<std::uint8_t>(e.value);
        if(e.number==121)
        {
            const auto volume=state.cc[7],pan=state.cc[10],bankMsb=state.cc[0],bankLsb=state.cc[32],volumeFine=state.cc[39],panFine=state.cc[42];
            state.cc={};state.cc[7]=volume;state.cc[10]=pan;state.cc[0]=bankMsb;state.cc[32]=bankLsb;state.cc[11]=state.cc[43]=127;state.cc[39]=volumeFine;state.cc[42]=panFine;
            state.bend=8192;state.pressure=0;state.poly={};
        }
        if(!restoring_)
        {
            if((e.number==64 && e.value<64) || e.number==121)
                for(auto& v:voices_)if(v.active && v.trackId==id && v.channel==e.channel && v.sustained)releaseVoice(v);
            if(e.number==123)
                for(auto& v:voices_)if(v.active && !v.releasing && !v.sustained && v.trackId==id && v.channel==e.channel)noteOff(v.id);
            if(e.number==120)
            {
                for(auto& v:voices_)if(v.active && v.trackId==id && v.channel==e.channel){if(!v.releasing && !v.sustained)record(v,false);v.active=false;}
                for(auto& v:tails_)if(v.active && v.trackId==id && v.channel==e.channel)v.active=false;
                residuals_={}; // Only the bounded approximation tails; actual unrelated voices remain intact.
            }
        }
    }
    else if(e.kind==K::pitchBend)state.bend=e.value;
    else if(e.kind==K::programChange){state.program=static_cast<std::uint8_t>(e.value);state.programSet=true;state.selectedBank=restoring_ && e.presetBank>=0?e.presetBank:state.cc[0]*128+state.cc[32];if(e.channel==10 && !state.selectedBank)state.selectedBank=128;}
    else if(e.kind==K::channelPressure)state.pressure=static_cast<std::uint8_t>(e.value);
    else if(e.kind==K::polyPressure)state.poly[e.number]=static_cast<std::uint8_t>(e.value);
    if(!restoring_)
    {
        for(auto& v:voices_)if(v.active && v.trackId==id && v.channel==e.channel)updateVoiceMidi(v);
        for(auto& v:tails_)if(v.active && v.trackId==id && v.channel==e.channel)updateVoiceMidi(v);
    }
}
void AudioEngine::restoreControllers(bool notifyDefaults) noexcept
{
    channelTrackIds_={};
    for(std::size_t t=0;t<graph_->tracks.size();++t)
    {
        channelTrackIds_[t]=graph_->tracks[t].id;
        if(const auto& plugin=graph_->tracks[t].pluginInstrument.processor;plugin && !skipPluginChase_[t])plugin->resetMidi();
        for(std::size_t ch=0;ch<16;++ch){if(preserveLiveControllers_&&live_->touchedChannels[t*16+ch])continue;auto& state=(*channelStates_)[t*16+ch];state=ChannelState{};const auto bank=ch==9 && graph_->tracks[t].baseInstrument.kind==model::InstrumentKind::soundFont?128:graph_->tracks[t].baseInstrument.bank;state.cc[0]=static_cast<std::uint8_t>(bank/128);state.cc[32]=static_cast<std::uint8_t>(bank%128);}
    }
    if(actualPlaying_)for(std::size_t t=0;t<graph_->tracks.size();++t)if(const auto& plugin=graph_->tracks[t].pluginInstrument.processor;plugin && !skipPluginChase_[t])for(int ch=0;ch<16;++ch)
    {
        for(const auto [cc,value]:std::array<std::pair<std::uint8_t,std::uint8_t>,5>{{{121,0},{7,127},{10,64},{11,127},{64,0}}}){const std::array<std::uint8_t,2> data{cc,value};plugin->midi(static_cast<std::uint8_t>(0xb0+ch),data);}
        const std::array<std::uint8_t,2> bend{0,64};plugin->midi(static_cast<std::uint8_t>(0xe0+ch),bend);
    }
    if(notifyDefaults && sink_ && actualPlaying_ && playing_.load(std::memory_order_relaxed))
    {
        for(auto [id,channel]:graph_->channels)
        {
            for(const auto [cc,value]:std::array<std::pair<std::uint8_t,std::uint8_t>,5>{{{121,0},{7,127},{10,64},{11,127},{64,0}}})
            {const std::array<std::uint8_t,2> data{cc,value};sink_->processMidi({deviceFrame_,0,id,static_cast<std::uint8_t>(0xb0+channel-1),true,data});}
            const std::array<std::uint8_t,2> bend{0,64};sink_->processMidi({deviceFrame_,0,id,static_cast<std::uint8_t>(0xe0+channel-1),true,bend});
        }
    }
    std::size_t count=0;
    for(const auto& lane:graph_->controllerLanes)
    {
        const auto found=std::lower_bound(lane.indices.begin(),lane.indices.end(),tick_,[&](auto i,double tick){return graph_->midi[i].tick<tick;});
        if(found!=lane.indices.begin())restoreIndices_[count++]=*(found-1);
    }
    std::sort(restoreIndices_.begin(),restoreIndices_.begin()+static_cast<std::ptrdiff_t>(count),[&](auto a,auto b)
    {const auto& x=graph_->midi[a];const auto& y=graph_->midi[b];if(x.tick!=y.tick)return x.tick<y.tick;if(x.order!=y.order)return x.order<y.order;return a<b;});
    restoring_=true;for(std::size_t i=0;i<count;++i)applyMidi(graph_->midi[restoreIndices_[i]],true);restoring_=false;
    for(auto& v:voices_)if(v.active)
    {
        updateVoiceMidi(v);
        if(v.sustained)
        {const auto t=std::find(channelTrackIds_.begin(),channelTrackIds_.end(),v.trackId);if(t==channelTrackIds_.end() || (*channelStates_)[static_cast<std::size_t>(t-channelTrackIds_.begin())*16+v.channel-1].cc[64]<64)releaseVoice(v);}
    }
    for(auto& v:tails_)if(v.active)updateVoiceMidi(v);
    restoreInstruments();
}
void AudioEngine::restoreInstruments() noexcept
{
    for(std::size_t t=0;t<graph_->tracks.size();++t)if(auto* host=graph_->tracks[t].instrument.get())
        for(int ch=1;ch<=16;++ch)
        {
            const auto& state=(*channelStates_)[t*16+ch-1];using K=model::MidiEventKind;
            for(int cc:{1,7,39,10,42,11,43,64})host->midi(K::cc,ch,cc,state.cc[cc]);
            host->midi(K::pitchBend,ch,0,state.bend);host->restorePressure(ch,state.pressure,state.poly);
            if(state.programSet)host->select(ch,state.selectedBank,state.program);
            else {const auto& base=graph_->tracks[t].baseInstrument;host->select(ch,ch==10?128:base.bank,ch==10 && base.bank!=128?0:base.program);}
            host->midi(K::cc,ch,0,state.cc[0]);host->midi(K::cc,ch,32,state.cc[32]);

        }
}

}
