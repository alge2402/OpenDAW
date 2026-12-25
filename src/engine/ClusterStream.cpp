#include <opendaw/engine/ClusterStream.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <ostream>
namespace opendaw::engine
{
namespace {std::uint64_t streamTime()noexcept{return std::uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}}
void writeQaAudioTraceEntry(std::ostream& out,const QaAudioTraceEntry& entry)
{
    constexpr std::array stages{"reset","transport","midi","request","received","playout","mixer","device",
                                "worker_callback","worker_block","worker_send","dropped","fader","route","first_playout","first_signal","midi_panic","worker_midi",
                                "request_queued","receive_rejected"};
    out<<stages[static_cast<unsigned>(entry.stage)]<<','<<entry.atUs<<','<<entry.epoch<<','<<entry.frame
       <<','<<entry.channel<<','<<entry.frames<<','<<entry.elapsedUs<<','<<entry.budgetUs<<','
       <<entry.peak<<','<<entry.flags<<','<<entry.connection<<','<<entry.change<<','<<entry.graphRevision
       <<','<<entry.underruns<<','<<entry.tick<<','<<entry.gainBefore<<','<<entry.gainAfter<<','<<entry.bufferedFrames<<'\n';
}
struct ClusterStream::Impl
{
    struct Trace
    {
        using Queue=SpscRing<QaAudioTraceEntry,8192>;
        Queue audio,wire,control;
        std::atomic<unsigned> dropped{};
        float mixerPeak{};
        void push(Queue& queue,const QaAudioTraceEntry& entry) noexcept
        {if(!queue.push(entry))dropped.fetch_add(1,std::memory_order_relaxed);}
    };
    std::unique_ptr<Trace> trace;
    struct Slot
    {
        std::atomic<model::ObjectId> track{};SpscRing<ClusterAudioBlock,64> incoming;
        ClusterAudioBlock current{};bool hasCurrent{};float gain{};std::array<float,2> last{};
        std::uint64_t admittedEpoch{},admittedFrame{},admittedConnection{};bool admitted{}; // Owner/producer only.
        ClusterAudioRoute route{};
        ClusterAudioState state{ClusterAudioState::inactive};
        std::atomic<ClusterAudioState> publishedState{ClusterAudioState::inactive};
        std::atomic<std::uint64_t> connection{}, publishedEpoch{1};
        std::atomic<bool> playbackReady{};
        std::uint64_t epoch{1};
        bool recovering{}, awaitingSignal{true};
        std::array<float,2> output{};
        struct Stamp {std::uint64_t epoch{},frame{},time{};};
        std::array<Stamp,64> sent{}; // Network owner only, shared by request()/receive().
        std::uint64_t arrival{},arrivalFrame{},arrivalEpoch{},arrivalConnection{};double jitter{};
    };
    std::array<Slot,clusterStreamSlots> slots;SpscRing<ClusterAudioRequest,512> requests;
    struct PublishedRoute {std::atomic<model::ObjectId> track{};std::atomic<std::uint64_t> connection{};std::atomic<bool> online{};};
    std::array<PublishedRoute,clusterStreamSlots> publishedRoutes;
    std::array<ClusterAudioRoute,clusterStreamSlots> routes;
    std::atomic<std::uint64_t> routeSerial{};
    std::uint64_t seenRoutes{};
    SpscRing<ClusterMidiMessage,512> midi;std::atomic<bool> panic{};
    std::array<std::array<float,2>,19456> delay{};unsigned latency{},position{},valid{};
    double rate{};std::uint64_t epochCounter{1},epoch{1},frame{},loopFrame{};unsigned count{};bool wasPlaying{},enabled{};
    std::array<model::ObjectId,clusterStreamSlots> binding{};
    std::atomic<std::uint64_t> publishedEpoch{1},publishedFrame{},playoutThrough{},underruns{},late{},overflows{},received{};std::atomic<unsigned> publishedLatency{};
    std::atomic<std::uint64_t> discarded{},resets{};
    std::atomic<std::uint64_t> missing{},offlineBlocks{},bufferingBlocks{},disconnects{},reconnects{},recoveries{};
    std::atomic<unsigned> streams{};std::atomic<bool> playing{};
    std::atomic<double> sampleRate{},inputPeak{},inputRms{},outputPeak{},outputRms{},jitter{},roundTrip{},maxRoundTrip{};
    double windowPeak{},windowEnergy{};unsigned windowFrames{};
    std::uint64_t nextEpoch() noexcept
    {if(++epochCounter==0)++epochCounter;return epochCounter;}
};
ClusterStream::ClusterStream():impl_(std::make_unique<Impl>()){}
ClusterStream::~ClusterStream()=default;
void ClusterStream::enableQaTrace(){if(!impl_->trace)impl_->trace=std::make_unique<Impl::Trace>();}
bool ClusterStream::qaTraceEnabled() const noexcept{return bool(impl_->trace);}
void ClusterStream::traceFader(const QaAudioTraceEntry& entry) noexcept
{if(auto* trace=impl_->trace.get())trace->push(trace->control,entry);}
void ClusterStream::drainQaTrace(std::ostream& out)
{
    if(auto* trace=impl_->trace.get())
    {
        QaAudioTraceEntry entry;
        while(trace->audio.pop(entry))writeQaAudioTraceEntry(out,entry);
        while(trace->wire.pop(entry))writeQaAudioTraceEntry(out,entry);
        while(trace->control.pop(entry))writeQaAudioTraceEntry(out,entry);
        if(const auto count=trace->dropped.exchange(0))
            writeQaAudioTraceEntry(out,{QaAudioTraceEntry::Stage::dropped,streamTime(),0,0,0,count});
    }
}
void ClusterStream::traceCallback(QaAudioTraceEntry::Stage stage,std::uint64_t atUs,unsigned frames,
                                  unsigned elapsedUs,unsigned budgetUs,float peak,unsigned flags) noexcept
{
    if(auto* trace=impl_->trace.get())
    {
        const auto& s=*impl_;
        trace->push(trace->audio,{stage,atUs,s.epoch,s.frame,0,frames,elapsedUs,budgetUs,flags,peak});
    }
}
void ClusterStream::prepare(double rate) noexcept
{
    auto& s=*impl_;
    s.rate=rate;s.sampleRate=rate;
    s.latency=rate==44100 || rate==48000 || rate==96000?unsigned(std::ceil(rate*.2/clusterBlockFrames))*clusterBlockFrames:0;
    s.publishedLatency=s.latency;reset();
}
void ClusterStream::reset() noexcept
{
    auto& s=*impl_;
    // A new PCM epoch invalidates the queued blocks even when the TLS
    // connection stays open. Publish that loss of readiness before the epoch.
    for(auto& slot:s.slots)if(s.seenRoutes && slot.state==ClusterAudioState::ready)
    {
        slot.state=ClusterAudioState::buffering;
        slot.publishedState=slot.state;
    }
    s.epoch=s.nextEpoch();s.publishedEpoch=s.epoch;s.frame=0;s.publishedFrame=0;s.playoutThrough=0;s.position=s.valid=0;s.loopFrame=0;
    if(auto* trace=s.trace.get())
    {
        trace->mixerPeak=0;
        trace->push(trace->audio,{QaAudioTraceEntry::Stage::reset,streamTime(),s.epoch,0,0,0,0,0,unsigned(s.wasPlaying)});
    }
    ++s.resets;s.windowPeak=s.windowEnergy=0;s.windowFrames=0;s.outputPeak=0;s.outputRms=0;
    for(auto& slot:s.slots)
    {
        slot.playbackReady=false;slot.awaitingSignal=true;
        slot.epoch=s.epoch;slot.publishedEpoch=s.epoch;
        s.discarded.fetch_add(slot.incoming.size(),std::memory_order_relaxed);
        slot.incoming.discardPending();slot.hasCurrent=false;slot.gain=0;slot.last={};
    }
}
void ClusterStream::markLoopWrap() noexcept
{
    auto& s=*impl_;
    if(s.enabled)s.loopFrame=s.frame;
    if(auto* trace=s.trace.get())
        trace->push(trace->audio,{QaAudioTraceEntry::Stage::transport,streamTime(),s.epoch,s.frame,0,0,0,0,9});
}
bool ClusterStream::request(ClusterAudioRequest& value) noexcept
{
    auto& s=*impl_;if(!s.requests.pop(value))return false;
    const auto at=streamTime();
    for(auto& slot:s.slots)if(slot.track.load()==value.track){slot.sent[(value.frame/clusterBlockFrames)%64]={value.epoch,value.frame,at};break;}
    if(auto* trace=s.trace.get())
    {
        QaAudioTraceEntry row{QaAudioTraceEntry::Stage::request,at,value.epoch,value.frame,value.track,
            clusterBlockFrames,0,0,unsigned(value.playing)};
        row.connection=value.connection;row.tick=value.tick;row.change=value.loopFrame;
        trace->push(trace->wire,row);
    }
    return true;
}
bool ClusterStream::midi(ClusterMidiMessage& value) noexcept{return impl_->midi.pop(value);}
void ClusterStream::failMidi() noexcept{impl_->panic=true;}
bool ClusterStream::midiRouteAvailable(model::ObjectId owner) const noexcept
{
    const auto& s=*impl_;
    if(!s.seenRoutes)return true;
    return std::any_of(s.slots.begin(),s.slots.begin()+s.count,
        [owner](const auto& slot){return slot.route.track==owner && slot.route.connection;});
}
bool ClusterStream::forwardMidi(model::ObjectId owner,model::ObjectId track,std::uint8_t status,std::uint8_t first,std::uint8_t second,std::uint8_t source) noexcept
{
    auto& s=*impl_;
    std::uint64_t connection{},epoch=s.epoch;
    if(s.seenRoutes)
    {
        const auto slot=std::find_if(s.slots.begin(),s.slots.begin()+s.count,[&](const auto& item){return item.route.track==owner;});
        // A connected worker can process live input during prefill. The
        // mixer still waits for buffered PCM before opening that return.
        if(slot==s.slots.begin()+s.count || !slot->route.connection)return false;
        connection=slot->route.connection;epoch=slot->epoch;
    }
    if(s.midi.push({owner,track,epoch,s.frame,status,first,second,source,connection}))
    {
        if(auto* trace=s.trace.get())
        {
            QaAudioTraceEntry row{QaAudioTraceEntry::Stage::midi,streamTime(),epoch,s.frame,owner,0,0,0,status};
            row.connection=connection;
            trace->push(trace->audio,row);
        }
        return true;
    }
    ++s.overflows;s.panic=true;return false;
}
bool ClusterStream::receive(const ClusterAudioBlock& value) noexcept
{
    auto& s=*impl_;if(value.frame%clusterBlockFrames)return false;
    for(auto& slot:s.slots)if(slot.track.load()==value.track && value.track)
    {
        const auto rejected=[&](unsigned reason) noexcept
        {
            if(auto* trace=s.trace.get())
            {
                QaAudioTraceEntry row{QaAudioTraceEntry::Stage::receiveRejected,streamTime(),value.epoch,
                    value.frame,value.track,clusterBlockFrames,0,0,reason};
                row.connection=value.connection;
                row.change=s.playoutThrough.load(std::memory_order_relaxed);
                row.bufferedFrames=unsigned(slot.incoming.size())*clusterBlockFrames;
                trace->push(trace->wire,row);
            }
            return false;
        };
        if(slot.connection.load()!=value.connection || slot.publishedEpoch.load()!=value.epoch)return rejected(1);
        if(value.frame<s.playoutThrough.load(std::memory_order_acquire)){++s.late;return rejected(2);}
        const auto frame=s.publishedFrame.load();
        if(value.frame>frame && value.frame-frame>64*clusterBlockFrames){++s.overflows;return rejected(3);}
        if(slot.admitted && slot.admittedConnection==value.connection && slot.admittedEpoch==value.epoch && value.frame<=slot.admittedFrame){++s.late;return rejected(4);}
        if(slot.incoming.push(value))
        {
            const auto now=streamTime();const auto rate=s.sampleRate.load();
            if(rate>0 && slot.arrivalConnection==value.connection && slot.arrivalEpoch==value.epoch && value.frame>slot.arrivalFrame && slot.arrival)
            {const auto difference=std::abs(double(now-slot.arrival)-double(value.frame-slot.arrivalFrame)*1000000.0/rate);slot.jitter+=(difference-slot.jitter)/16.0;s.jitter=slot.jitter/1000.0;}
            else {slot.jitter=0;s.jitter=0;}
            slot.arrival=now;slot.arrivalEpoch=value.epoch;slot.arrivalFrame=value.frame;slot.arrivalConnection=value.connection;
            const auto& stamp=slot.sent[(value.frame/clusterBlockFrames)%64];
            if(stamp.time && stamp.epoch==value.epoch && stamp.frame==value.frame){const auto ms=double(now-stamp.time)/1000.0;s.roundTrip=ms;s.maxRoundTrip=std::max(s.maxRoundTrip.load(),ms);}
            double peak=0,energy=0;for(auto sample:value.pcm){peak=std::max(peak,std::abs(double(sample)));energy+=double(sample)*sample;}
            s.inputPeak=peak;s.inputRms=std::sqrt(energy/value.pcm.size());
            if(auto* trace=s.trace.get())
            {
                const auto queued=unsigned(slot.incoming.size());
                QaAudioTraceEntry row{QaAudioTraceEntry::Stage::received,now,value.epoch,value.frame,value.track,
                    clusterBlockFrames,0,0,queued,float(peak)};
                row.connection=value.connection;row.bufferedFrames=queued*clusterBlockFrames;
                trace->push(trace->wire,row);
            }
            slot.admitted=true;slot.admittedEpoch=value.epoch;slot.admittedFrame=value.frame;slot.admittedConnection=value.connection;++s.received;return true;
        }
        ++s.overflows;return rejected(5);
    }return false;
}
ClusterStreamStats ClusterStream::stats() const noexcept
{
    const auto& s=*impl_;ClusterStreamStats result{s.publishedEpoch.load(),s.underruns.load(),s.late.load(),s.overflows.load(),s.received.load(),s.publishedLatency.load()};
    result.discardedOnReset=s.discarded.load();result.resets=s.resets.load();result.activeStreams=s.streams.load();
    result.missing=s.missing.load();result.offlineBlocks=s.offlineBlocks.load();result.bufferingBlocks=s.bufferingBlocks.load();
    result.disconnects=s.disconnects.load();result.reconnects=s.reconnects.load();result.recoveries=s.recoveries.load();
    for(const auto& slot:s.slots)if(slot.track.load())result.bufferedFrames+=unsigned(slot.incoming.size())*clusterBlockFrames;
    result.bufferCapacityFrames=result.activeStreams*64*clusterBlockFrames;result.sampleRate=s.sampleRate.load();result.inputPeak=s.inputPeak.load();result.inputRms=s.inputRms.load();result.outputPeak=s.outputPeak.load();result.outputRms=s.outputRms.load();result.arrivalJitterMs=s.jitter.load();result.roundTripMs=s.roundTrip.load();result.maxRoundTripMs=s.maxRoundTrip.load();result.playing=s.playing.load();return result;
}
unsigned ClusterStream::latencyFrames() const noexcept{return impl_->publishedLatency.load();}
std::uint64_t ClusterStream::publishedFrame() const noexcept{return impl_->publishedFrame.load();}
std::array<float,2> ClusterStream::sample(model::ObjectId id) const noexcept
{const auto& s=*impl_;for(unsigned i=0;i<s.count;++i)if(s.binding[i]==id)return s.slots[i].output;return {};}
void ClusterStream::publishRoutes(std::span<const ClusterAudioRoute> routes) noexcept
{
    auto& s=*impl_;
    s.routeSerial.fetch_add(1);
    for(std::size_t i=0;i<s.publishedRoutes.size();++i)
    {
        const auto route=i<routes.size()?routes[i]:ClusterAudioRoute{};
        s.publishedRoutes[i].track=route.track;
        s.publishedRoutes[i].connection=route.connection;
        s.publishedRoutes[i].online=route.online;
    }
    s.routeSerial.fetch_add(1);
}
ClusterAudioState ClusterStream::state(model::ObjectId track) const noexcept
{
    const auto serial=impl_->routeSerial.load();
    if(track)for(const auto& slot:impl_->slots)if(slot.track.load()==track)
    {
        const auto published=slot.publishedState.load();
        if(!serial || published!=ClusterAudioState::ready)return published;
        for(const auto& route:impl_->publishedRoutes)if(route.track.load()==track)
        {
            const auto connection=route.connection.load();
            if(!(serial&1) && route.online.load() && connection && connection==slot.connection.load() &&
               impl_->routeSerial.load()==serial)return slot.publishedState.load();
            break;
        }
        return ClusterAudioState::buffering;
    }
    return ClusterAudioState::inactive;
}
std::uint64_t ClusterStream::routeEpoch(model::ObjectId track) const noexcept
{
    const auto& s=*impl_;
    for(const auto& slot:s.slots)if(track && slot.track.load()==track)return slot.publishedEpoch.load();
    return 0;
}
bool ClusterStream::playbackReady(model::ObjectId track) const noexcept
{
    const auto& s=*impl_;
    if(!s.playing.load() || state(track)!=ClusterAudioState::ready)return false;
    for(const auto& slot:s.slots)if(track && slot.track.load()==track)return slot.playbackReady.load();
    return false;
}
void ClusterStream::begin(const RenderGraph& graph,bool playing) noexcept
{
    auto& s=*impl_;std::array<model::ObjectId,clusterStreamSlots> binding{};unsigned count{};
    for(auto id:graph.clusterLiveTracks)if(count<binding.size())binding[count++]=id;
    s.count=count;s.streams=count;s.playing=playing;const bool enabled=count && s.latency;
    const auto panic=s.panic.exchange(false);
    const bool changed=binding!=s.binding;
    if(changed || playing!=s.wasPlaying || enabled!=s.enabled || panic)
    {s.binding=binding;s.wasPlaying=playing;s.enabled=enabled;reset();}
    const auto serial=s.routeSerial.load();
    const bool wasManaged=s.seenRoutes!=0;
    bool routesChanged=false;
    if(serial!=s.seenRoutes && !(serial&1))
    {
        decltype(s.routes) routes;
        for(std::size_t i=0;i<routes.size();++i)
            routes[i]={s.publishedRoutes[i].track.load(),s.publishedRoutes[i].connection.load(),s.publishedRoutes[i].online.load()};
        if(serial==s.routeSerial.load()){s.routes=routes;s.seenRoutes=serial;routesChanged=true;}
    }
    if(!changed && !routesChanged)return;
    for(std::size_t i=0;i<s.slots.size();++i)
    {
        auto& slot=s.slots[i];
        const bool sameTrack=slot.track.load()==binding[i];
        ClusterAudioRoute route{binding[i],0,false};
        if(s.seenRoutes && binding[i])
            for(const auto& item:s.routes)if(item.track==binding[i]){route=item;break;}
        if(sameTrack && slot.route==route && wasManaged==(s.seenRoutes!=0))continue;
        if(!sameTrack)slot.recovering=false;
        else if(slot.route.connection && slot.route.connection!=route.connection)
        {++s.disconnects;slot.recovering=true;}
        slot.connection=0;
        slot.playbackReady=false;slot.awaitingSignal=true;
        if(!sameTrack)slot.epoch=s.epoch;
        if(slot.recovering && route.connection && slot.route.connection!=route.connection)
        {
            ++s.reconnects;
            slot.epoch=s.nextEpoch();
        }
        slot.publishedEpoch=slot.epoch;
        s.discarded.fetch_add(slot.incoming.size(),std::memory_order_relaxed);
        slot.incoming.discardPending();
        slot.hasCurrent=false;
        slot.route=route;
        slot.state=!binding[i]?ClusterAudioState::inactive:!s.seenRoutes?ClusterAudioState::ready:
            route.online?ClusterAudioState::buffering:ClusterAudioState::offline;
        slot.publishedState=slot.state;
        slot.track=binding[i];
        slot.connection=route.connection;
        if(auto* trace=s.trace.get();trace && binding[i])
        {
            QaAudioTraceEntry row{QaAudioTraceEntry::Stage::route,streamTime(),slot.epoch,s.frame,binding[i]};
            row.connection=route.connection;row.flags=unsigned(slot.state);row.graphRevision=graph.revision;
            trace->push(trace->audio,row);
        }
    }
}
std::array<float,2> ClusterStream::mix(const RenderGraph& graph,double tick,bool playing,std::array<float,2> local,std::span<const double> solo) noexcept
{
    auto& s=*impl_;if(graph.clusterLiveTracks.empty() && !s.enabled)return local;const auto count=s.count;const auto& binding=s.binding;
    // begin() already binds this immutable graph once per callback, before MIDI.
    // Do not exchange cross-thread atomics or rebuild bindings for every sample.
    for(unsigned i=0;i<count;++i)s.slots[i].output={};if(!s.enabled)return local;
    if(s.frame%clusterBlockFrames==0)
    {
        for(unsigned i=0;i<count;++i)
        {
            const auto connection=s.slots[i].route.connection;
            if(s.seenRoutes && !connection)continue;
            const auto epoch=s.slots[i].epoch;
            const bool queued=s.requests.push({binding[i],epoch,s.frame,tick,s.rate,playing,connection,s.loopFrame});
            if(!queued)++s.overflows;
            if(auto* trace=s.trace.get())
            {
                QaAudioTraceEntry row{QaAudioTraceEntry::Stage::requestQueued,streamTime(),epoch,s.frame,binding[i],
                    clusterBlockFrames,0,0,unsigned(queued)};
                row.connection=connection;row.tick=tick;row.change=s.loopFrame;
                trace->push(trace->audio,row);
            }
        }
        s.loopFrame=0;
    }
    const auto out=s.valid<s.latency?std::array<float,2>{}:s.delay[s.position];s.delay[s.position]=local;s.position=(s.position+1)%s.latency;if(s.valid<s.latency)++s.valid;
    std::array<float,2> remote{};
    if(s.frame>=s.latency)
    {
        const auto target=s.frame-s.latency,blockFrame=target/clusterBlockFrames*clusterBlockFrames;const auto sample=unsigned(target%clusterBlockFrames);
        if(!sample)s.playoutThrough.store(blockFrame+clusterBlockFrames,std::memory_order_release);
        for(unsigned i=0;i<count;++i)
        {
            auto& slot=s.slots[i];
            if(!sample)
            {
                if(slot.hasCurrent && slot.current.frame<blockFrame)slot.hasCurrent=false;
                // Decide once per block. A PCM arrival in the middle cannot splice
                // a partially played block into the current playback interval.
                for(unsigned budget=0;budget<8 && !slot.hasCurrent;++budget)
                {
                    if(!slot.incoming.pop(slot.current))break;
                    if(slot.current.epoch!=slot.epoch || slot.current.connection!=slot.route.connection)continue;
                    if(slot.current.frame<blockFrame){++s.late;continue;}
                    slot.hasCurrent=true;
                }
            }
            const bool current=slot.hasCurrent && slot.current.frame==blockFrame;
            if(!sample && current && slot.state==ClusterAudioState::buffering)
            {
                // Require three consecutive blocks at this epoch and connection before opening the return.
                bool buffered=true;
                ClusterAudioBlock following;
                for(unsigned offset=0;offset<2;++offset)
                    buffered=buffered && slot.incoming.peek(following,offset) && following.epoch==slot.epoch &&
                        following.connection==slot.route.connection && following.frame==blockFrame+(offset+1)*clusterBlockFrames;
                if(buffered)
                {
                    slot.state=ClusterAudioState::ready;
                    slot.publishedState=slot.state;
                }
            }
            const bool ready=current && slot.state==ClusterAudioState::ready;
            if(!ready && !sample)
            {
                ++s.missing;
                if(slot.state==ClusterAudioState::offline)++s.offlineBlocks;
                else if(slot.state==ClusterAudioState::buffering)++s.bufferingBlocks;
                else ++s.underruns;
            }
            if(!sample)
            {
                const bool first=ready && !slot.playbackReady.load(std::memory_order_relaxed);
                if(slot.recovering && ready && playing){++s.recoveries;slot.recovering=false;}
                slot.playbackReady.store(playing && ready,std::memory_order_relaxed);
                if(auto* trace=s.trace.get())
                {
                    QaAudioTraceEntry row{QaAudioTraceEntry::Stage::playout,streamTime(),slot.epoch,blockFrame,binding[i],
                        clusterBlockFrames,0,0,unsigned(ready) | (unsigned(slot.state)<<1)};
                    row.connection=slot.route.connection;row.graphRevision=graph.revision;row.tick=tick;
                    row.bufferedFrames=unsigned(slot.incoming.size())*clusterBlockFrames;
                    row.underruns=s.underruns.load();
                    trace->push(trace->audio,row);
                    if(first && playing){row.stage=QaAudioTraceEntry::Stage::firstPlayout;trace->push(trace->audio,row);}
                }
            }
            const auto step=float(1/std::max(1.0,s.rate*.005));slot.gain+=std::clamp((ready?1.f:0.f)-slot.gain,-step,step);
            // Retain the last sample during a short fade, never loop an old block.
            for(unsigned ch=0;ch<2;++ch){if(ready)slot.last[ch]=slot.current.pcm[sample*2+ch];slot.output[ch]=float(slot.last[ch]*slot.gain*(i<solo.size()?solo[i]:1.));remote[ch]+=slot.output[ch];}
            if(playing && ready && slot.awaitingSignal)if(auto* trace=s.trace.get())
            {
                const auto peak=std::max(std::abs(slot.output[0]),std::abs(slot.output[1]));
                if(peak>1e-6f)
                {
                    slot.awaitingSignal=false;
                    QaAudioTraceEntry row{QaAudioTraceEntry::Stage::firstSignal,streamTime(),slot.epoch,target,binding[i]};
                    row.connection=slot.route.connection;row.graphRevision=graph.revision;row.tick=tick;row.peak=peak;
                    trace->push(trace->audio,row);
                }
            }
        }
    }
    const auto aligned=graph.clusterCompensation.process(remote[0],remote[1]);
    const std::array<float,2> combined{out[0]+aligned[0],out[1]+aligned[1]};
    if(auto* trace=s.trace.get())
    {
        trace->mixerPeak=std::max({trace->mixerPeak,std::abs(combined[0]),std::abs(combined[1])});
        if((s.frame+1)%clusterBlockFrames==0)
        {
            trace->push(trace->audio,{QaAudioTraceEntry::Stage::mixer,streamTime(),s.epoch,
                s.frame+1-clusterBlockFrames,0,clusterBlockFrames,0,0,unsigned(playing),trace->mixerPeak});
            trace->mixerPeak=0;
        }
    }
    s.windowPeak=std::max({s.windowPeak,std::abs(double(aligned[0])),std::abs(double(aligned[1]))});s.windowEnergy+=double(aligned[0])*aligned[0]+double(aligned[1])*aligned[1];
    if(++s.windowFrames==clusterBlockFrames){s.outputPeak=s.windowPeak;s.outputRms=std::sqrt(s.windowEnergy/(2*s.windowFrames));s.windowPeak=s.windowEnergy=0;s.windowFrames=0;}
    ++s.frame;if(s.frame%clusterBlockFrames==0)s.publishedFrame=s.frame;
    return combined;
}
}
