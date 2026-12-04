#include "ArrangerRuntime.h"
#include "LiveMidi.h"
#include <opendaw/model/MidiPitch.h>
#include <algorithm>
#include <cmath>
namespace opendaw::engine
{
namespace {double barAfter(double tick){return (std::floor(tick/3840.0)+1)*3840.0;}}
bool AudioEngine::requestArranger(ArrangerRequest r) noexcept
{
    const bool capture=r.operation==ArrangerOperation::captureStart;
    if(capture&&arranger_->capturePending.exchange(true))return false;
    if(arranger_->requests.push(r))return true;if(capture)arranger_->capturePending.store(false);return false;
}
std::size_t AudioEngine::drainArrangerTake(std::span<ArrangerRecord> out) noexcept
{std::size_t n=0;while(n<out.size()&&arranger_->take.pop(out[n]))++n;return n;}
ArrangerStatus AudioEngine::arrangerStatus() const noexcept
{
    const auto& a=*arranger_;
    // Read pending first: its acknowledgement is released only after bits is
    // published. Reading bits first could briefly miss both pending and recording.
    const bool capturePending=a.capturePending.load(std::memory_order_acquire);
    const auto b=a.bits.load(std::memory_order_acquire),c=a.chordBits.load(std::memory_order_acquire);ArrangerStatus s;
    s.running=b&1;s.syncArmed=b&2;s.recording=(b&4)||capturePending;s.takeReady=b&8;s.captureFailed=b&16;s.chordHeld=b&32;s.section=static_cast<model::ArrangerSection>((b>>8)&15);s.pending=int((b>>12)&15)-1;s.variation=int((b>>16)&3);s.error=int((b>>24)&255);
    s.chord={int(c&15),int((c>>4)&15),static_cast<model::ChordType>((c>>8)&15),std::uint16_t((c>>16)&4095),bool(c&(1ull<<12)),bool(c&(1ull<<13))};
    s.originTick=a.publishedOrigin.load();s.tick=a.publishedTick.load();s.recordedEvents=a.recorded.load();for(std::size_t i=0;i<model::maxArrangerParts;++i)s.activity[i]=unsigned(a.activity[i].load());return s;
}
void AudioEngine::publishArranger() noexcept
{
    auto& a=*arranger_;auto c=a.recognized;
    a.chordBits.store(unsigned(c.root)|(std::uint64_t(c.bass)<<4)|(std::uint64_t(c.type)<<8)|(std::uint64_t(c.valid)<<12)|(std::uint64_t(c.ambiguous)<<13)|(std::uint64_t(c.mask)<<16),std::memory_order_release);
    a.publishedOrigin.store(a.origin);a.publishedTick.store(tick_);
    a.bits.store(std::uint64_t(a.running)|(std::uint64_t(a.sync)<<1)|(std::uint64_t(a.recording)<<2)|(std::uint64_t(a.takeReady)<<3)|(std::uint64_t(a.failed)<<4)|(std::uint64_t(a.held)<<5)|(std::uint64_t(a.section)<<8)|(std::uint64_t(a.pending+1)<<12)|(std::uint64_t(a.variation)<<16)|(std::uint64_t(a.error)<<24),std::memory_order_release);
}
void AudioEngine::observeArrangerMidi(std::uint8_t status,std::uint8_t first,std::uint8_t second,std::uint8_t source) noexcept
{
    if(!graph_||!graph_->arranger.enabled)return;auto& a=*arranger_;const auto& cfg=graph_->arranger;int ch=status&15,kind=status&0xf0,index=(source*16+ch)*128+first;const int control=source*16+ch;
    const bool chord=(!cfg.inputChannel || cfg.inputChannel==ch+1)&&first>=cfg.low&&first<=cfg.high;
    if(kind==0x80 || kind==0x90)
    {
        const bool on=kind==0x90&&second;if(on){a.velocities[index]=second;if(chord)++a.inputSequence;}
        if(a.recording)
        {
            if(on&&a.inputIds[index])a.record({std::int64_t(std::llround(tick_)),a.inputIds[index],0,a.inputGroups[index],0,std::uint8_t(0x80|ch),first,0});
            if(on){a.inputIds[index]=++a.nextId;a.inputGroups[index]=chord?0:1;}
            if(on||a.inputIds[index])a.record({std::int64_t(std::llround(tick_)),a.inputIds[index],0,a.inputGroups[index],0,status,first,second});
            if(!on)a.inputIds[index]=0;
        }
        a.keys[index]=on?1:(a.keys[index]&&a.pedal[control]?2:0);a.dirty=true;
    }
    else
    {
        if(kind==0xb0)
        {
            if(first==64){a.pedal[control]=second>=64;if(second<64)for(int n=0;n<128;++n)if(a.keys[control*128+n]==2)a.keys[control*128+n]=0;}
            if(first==120||first==123){for(int n=0;n<128;++n)a.keys[control*128+n]=0;}
            if(first==121){a.pedal[control]=false;for(int n=0;n<128;++n)if(a.keys[control*128+n]==2)a.keys[control*128+n]=0;}
            a.dirty=true;
        }
        if(a.recording)for(unsigned group=0;group<2;++group)a.record({std::int64_t(std::llround(tick_)),0,0,std::uint8_t(group),0,status,first,second});
    }
}
void AudioEngine::flushArrangerNotes() noexcept
{
    if(!arranger_)return;auto& a=*arranger_;
    for(auto& n:a.active)if(n.active)
    {
        if(graph_ && n.note.track<graph_->tracks.size()&&graph_->tracks[n.note.track].id==n.track){emitNote(n.note,false);noteOff(n.note.id);}
        a.record({std::int64_t(std::llround(tick_)),n.note.id,n.track,2,std::uint8_t(n.event.part),std::uint8_t(0x80|((n.note.channel-1)&15)),n.note.pitch,0});n.active=false;
    }
}
void AudioEngine::finishArrangerTake() noexcept
{
    auto& a=*arranger_;flushArrangerNotes();
    for(std::size_t i=0;i<a.inputIds.size();++i)if(a.inputIds[i]){a.record({std::int64_t(std::llround(tick_)),a.inputIds[i],0,a.inputGroups[i],0,std::uint8_t(0x80|((i/128)%16)),std::uint8_t(i%128),0});a.inputIds[i]=0;}
    if(a.recording)for(int c=0;c<32;++c)if(a.pedal[c])for(unsigned group=0;group<2;++group)a.record({std::int64_t(std::llround(tick_)),0,0,std::uint8_t(group),0,std::uint8_t(0xb0|(c%16)),64,0});
    if(a.recording || a.failed)a.takeReady=true;a.recording=false;a.running=false;a.sync=false;a.pending=-1;a.lastTick=-1;
}
void AudioEngine::panicArranger() noexcept
{
    if(!arranger_)return;auto& a=*arranger_;flushArrangerNotes();
    if(!playing_.load()){finishArrangerTake();a.running=false;a.sync=false;}
    else if(a.running&&a.lastTick>=0&&graph_&&!graph_->arranger.style.id.empty()){beginArrangerSection(a.variation+1,std::floor(tick_/3840.0)*3840.0);a.chase=true;a.lastTick=tick_;}
    else a.chase=a.running;
}
void AudioEngine::arrangerGraph(const RenderGraph* next) noexcept
{
    auto& a=*arranger_;
    if(!next->arranger.enabled){finishArrangerTake();a.keys={};a.pedal={};a.recognized={};a.applied={};a.dirty=true;a.seenVariation=-1;return;}
    if((!graph_||!graph_->arranger.enabled)&&next->arranger.syncStart){a.sync=true;a.syncSequence=a.inputSequence;}
    const bool changedRouting=a.running && graph_ && graph_->arrangerRoutingFingerprint!=next->arrangerRoutingFingerprint;
    if(changedRouting)
    {
        // Cached event indices belong to the preceding part order. Release on
        // the old graph, then wait for the existing bar-quantized handoff.
        flushArrangerNotes();a.eventCount=a.cursor=0;a.parts={};
        a.pending=next->arranger.variation+1;a.pendingAt=barAfter(tick_);
    }
    for(auto& note:a.active)if(note.active && (note.event.part>=int(next->arranger.style.parts.size()) || !next->arranger.parts[note.event.part].enabled || !next->arranger.style.sections[a.section].parts[note.event.part].enabled))
    {
        emitNote(note.note,false);noteOff(note.note.id);
        a.record({std::int64_t(std::llround(tick_)),note.note.id,note.track,2,std::uint8_t(note.event.part),std::uint8_t(0x80|(note.note.channel-1)),note.note.pitch,0});note.active=false;
    }
    bool same=graph_!=nullptr;
    if(same)for(const auto& active:a.active)if(active.active)
    {
        const auto found=std::find_if(next->tracks.begin(),next->tracks.end(),[&](const auto& t){return t.id==active.track;});
        if(found==next->tracks.end() || active.note.track>=graph_->tracks.size())same=false;
        else {const auto& old=graph_->tracks[active.note.track];if(found-next->tracks.begin()!=active.note.track||found->instrument!=old.instrument||found->pluginInstrument.processor!=old.pluginInstrument.processor||found->midiTranspose!=old.midiTranspose)same=false;}
    }
    if(!same){flushArrangerNotes();a.chase=a.running;}
    if(a.running && a.fingerprint!=next->arrangerFingerprint){a.pending=next->arranger.variation+1;a.pendingAt=barAfter(tick_);}
    a.dirty=true;
}
void AudioEngine::beginArrangerSection(int section,double at) noexcept
{
    auto& a=*arranger_;flushArrangerNotes();a.section=section;a.origin=at;a.cursor=0;a.chase=false;a.running=true;a.pending=-1;a.fingerprint=graph_->arrangerFingerprint;
    const auto& cfg=graph_->arranger;const auto& source=cfg.style.sections[section];a.bars=source.bars;a.transition=source.transition;a.nextSection=source.next;a.eventCount=source.events.size();std::copy(source.events.begin(),source.events.end(),a.events.begin());
    a.parts={};for(std::size_t i=0;i<cfg.style.parts.size();++i){const auto& p=cfg.style.parts[i];const auto& sp=source.parts[i];const auto target=sp.target<0?i:std::size_t(sp.target);a.parts[i]={p.role,cfg.parts[target].trackId,sp.channel?sp.channel:p.channel,p.registerRoot,p.low,p.high,cfg.parts[i].enabled&&sp.enabled,sp.velocityPercent,p.drumMap};}
    publishArranger();
}
void AudioEngine::emitArrangerNote(const model::StyleEvent& e,double end,double at) noexcept
{
    auto& a=*arranger_;const auto& p=a.parts[e.part];if(!p.enabled)return;
    if(!graph_->arranger.parts[e.part].enabled)return;
    const auto track=std::find_if(graph_->tracks.begin(),graph_->tracks.end(),[&](const auto& t){return t.id==p.track;});if(track==graph_->tracks.end())return;
    int pitch=p.role==model::ArrangerRole::drums?p.drumMap[e.degree]:model::harmonizeArrangerPitch(a.applied,p.role,e.degree,e.chromatic,p.root+e.octave*12,p.low,p.high);if(pitch<0)return;
    pitch=model::transposedMidiPitch(pitch,track->midiTranspose);if(pitch<0)return;
    const auto free=std::find_if(a.active.begin(),a.active.end(),[](const auto& n){return !n.active;});if(free==a.active.end()){a.error=3;a.failed=true;finishArrangerTake();return;}
    RenderNote note;note.id=0x4000000000000000ull|++a.nextId;note.track=std::uint16_t(track-graph_->tracks.begin());note.pitch=std::uint8_t(pitch);note.velocity=std::uint8_t(std::clamp(e.velocity*p.velocityPercent/100,1,127));note.channel=std::uint8_t(p.channel);
    *free={note,p.track,e,end,true};emitNote(note,true);noteOn(note);for(auto& voice:voices_)if(voice.active&&voice.id==note.id)voice.arranger=true;
    a.record({std::int64_t(std::llround(at)),note.id,p.track,2,std::uint8_t(e.part),std::uint8_t(0x90|(p.channel-1)),note.pitch,note.velocity});a.activity[e.part].fetch_add(1,std::memory_order_relaxed);
}
void AudioEngine::arrangerBlock() noexcept
{
    auto& a=*arranger_;if(!graph_)return;const auto& cfg=graph_->arranger;
    if(a.liveGeneration!=livePanic_.load()){a.liveGeneration=livePanic_.load();if(a.running||a.recording)finishArrangerTake();a.keys={};a.pedal={};a.dirty=true;}
    if(cfg.enabled&&(a.running||a.sync)&&(graph_->baseMeter.numerator!=4||graph_->baseMeter.denominator!=4||std::any_of(graph_->meters.begin(),graph_->meters.end(),[](const auto& p){return p.meter!=model::TimeSignature{4,4};}))){a.error=1;finishArrangerTake();}
    if(cfg.enabled && a.dirty)
    {
        std::array<bool,128> keys{};int count=0;
        for(int source=0;source<2;++source)for(int ch=0;ch<16;++ch)if(!cfg.inputChannel||ch+1==cfg.inputChannel)for(int n=cfg.low;n<=cfg.high;++n)keys[n]=keys[n]||a.keys[(source*16+ch)*128+n]!=0;
        for(int n=cfg.low;n<=cfg.high;++n)count+=keys[n];
        const auto chord=model::recognizeChord(keys,cfg.low,cfg.high,a.recognized);a.held=!chord.valid&&a.recognized.valid;
        if(chord.valid){a.recognized=chord;if(chord.root!=a.applied.root||chord.type!=a.applied.type||!a.applied.valid){a.pendingChord=chord;a.chordAt=a.applied.valid?std::ceil(tick_/960.0)*960.0:tick_;}else a.pendingChord={};}
        else if(!cfg.holdLast){a.recognized={};a.pendingChord={};a.applied={};for(auto& n:a.active)if(n.active&&a.parts[n.event.part].role!=model::ArrangerRole::drums){emitNote(n.note,false);noteOff(n.note.id);a.record({std::int64_t(std::llround(tick_)),n.note.id,n.track,2,std::uint8_t(n.event.part),std::uint8_t(0x80|(n.note.channel-1)),n.note.pitch,0});n.active=false;}}
        if(!count&&cfg.stopOnRelease&&a.running)finishArrangerTake();a.dirty=false;
    }
    if(cfg.enabled&&cfg.variation!=a.seenVariation){a.seenVariation=cfg.variation;a.variation=cfg.variation;if(a.running&&a.section!=7){a.pending=a.variation+1;a.pendingAt=barAfter(tick_);}}
    ArrangerRequest request;bool acknowledgeCapture=false;
    while(a.requests.pop(request))
    {
        const auto op=request.operation;if(op==ArrangerOperation::captureStart)acknowledgeCapture=true;
        if(op==ArrangerOperation::discardTake){a.takeReady=false;a.failed=false;a.error=0;a.recorded.store(0);continue;}
        if(op==ArrangerOperation::deviceLost){a.error=6;if(request.value)a.failed=true;finishArrangerTake();continue;}
        if(op==ArrangerOperation::stop||op==ArrangerOperation::captureStop){const bool owned=a.ownsTransport;finishArrangerTake();if(owned||op==ArrangerOperation::captureStop)setPlaying(false);continue;}
        if(op==ArrangerOperation::clearPreviewChord){a.recognized={};a.applied={};a.pendingChord={};a.dirty=true;continue;}
        if(op==ArrangerOperation::previewChord){const int root=request.value&15,type=request.value>>4;if(root<12&&type<10){std::array<bool,128> keys{};model::Chord chord{root,root,static_cast<model::ChordType>(type),0,true};for(int degree=0;degree<4;++degree){const int n=model::harmonizePitch(chord,degree,36,24,71);if(n>=0)keys[n]=true;}const auto recognized=model::recognizeChord(keys,0,127,chord);a.recognized=recognized.valid?recognized:chord;a.pendingChord=a.recognized;a.chordAt=tick_;}continue;}
        if(op==ArrangerOperation::previewSection){const int section=request.value&7,root=(request.value>>3)&15,type=(request.value>>7)&15;if(cfg.enabled&&root<12&&type<10){a.running=true;a.ownsTransport=true;a.pending=section;a.pendingAt=std::ceil(tick_);a.origin=a.pendingAt;a.eventCount=a.cursor=0;a.lastTick=-1;a.recognized={root,root,static_cast<model::ChordType>(type),0,true};a.pendingChord=a.recognized;a.chordAt=tick_;if(section>=1&&section<=4)a.variation=section-1;}continue;}
        if(!cfg.enabled||cfg.style.id.empty()){a.error=2;continue;}
        if(graph_->baseMeter.numerator!=4||graph_->baseMeter.denominator!=4||std::any_of(graph_->meters.begin(),graph_->meters.end(),[](const auto& m){return m.meter.numerator!=4||m.meter.denominator!=4;})){a.error=1;finishArrangerTake();continue;}
        bool clips=false;for(const auto& p:cfg.parts)for(const auto& n:graph_->notes)if(n.track<graph_->tracks.size()&&graph_->tracks[n.track].id==p.trackId)clips=true;
        for(const auto& z:graph_->keyboard.zones)if(z.enabled)for(const auto& n:graph_->notes)if(n.track<graph_->tracks.size()&&graph_->tracks[n.track].id==z.trackId)clips=true;
        if(clips){a.error=5;continue;}a.error=0;
        if(op==ArrangerOperation::captureStart)
        {
            if(a.takeReady||a.recording){a.error=7;continue;}a.failed=false;a.recorded.store(0);a.recording=true;a.inputIds={};
            for(int c=0;c<32;++c)if(a.pedal[c])for(unsigned group=0;group<2;++group)a.record({std::int64_t(std::llround(tick_)),0,0,std::uint8_t(group),0,std::uint8_t(0xb0|(c%16)),64,127});
            for(std::size_t i=0;i<a.keys.size();++i)if(a.keys[i]){const int n=int(i%128),ch=int(i/128)%16;const auto group=std::uint8_t(n>=cfg.low&&n<=cfg.high&&(!cfg.inputChannel||cfg.inputChannel==ch+1)?0:1);const auto id=++a.nextId;a.inputGroups[i]=group;a.record({std::int64_t(std::llround(tick_)),id,0,group,0,std::uint8_t(0x90|ch),std::uint8_t(n),a.velocities[i]});if(a.keys[i]==1)a.inputIds[i]=id;else a.record({std::int64_t(std::llround(tick_)),id,0,group,0,std::uint8_t(0x80|ch),std::uint8_t(n),0});}
            for(const auto& n:a.active)if(n.active)a.record({std::int64_t(std::llround(tick_)),n.note.id,n.track,2,std::uint8_t(n.event.part),std::uint8_t(0x90|(n.note.channel-1)),n.note.pitch,n.note.velocity});
            if(live_)for(int c=0;c<32;++c)for(unsigned group=0;group<2;++group)
            {
                const auto& state=live_->inputControllers[c];
                if(state.bend!=8192)a.record({std::int64_t(std::llround(tick_)),0,0,std::uint8_t(group),0,std::uint8_t(0xe0|(c%16)),std::uint8_t(state.bend&127),std::uint8_t(state.bend>>7)});
                if(state.modulation)a.record({std::int64_t(std::llround(tick_)),0,0,std::uint8_t(group),0,std::uint8_t(0xb0|(c%16)),1,std::uint8_t(state.modulation)});
            }
            if(a.running)continue;
        }
        if(op==ArrangerOperation::syncStart || (op==ArrangerOperation::captureStart&&cfg.syncStart)){a.sync=true;a.syncSequence=a.inputSequence;continue;}
        if(op==ArrangerOperation::start || op==ArrangerOperation::captureStart)
        {
            a.ownsTransport=request.value!=0;a.variation=cfg.variation;a.running=true;a.pending=cfg.startWithIntro?0:a.variation+1;a.pendingAt=request.value?std::ceil(tick_):barAfter(tick_);a.origin=a.pendingAt;a.eventCount=a.cursor=0;a.section=a.pending;continue;
        }
        if(a.running&&a.section==7)continue;
        const int section=op==ArrangerOperation::intro?0:op==ArrangerOperation::fill?5:op==ArrangerOperation::breakSection?6:7;
        if(!a.running){a.ownsTransport=request.value!=0;a.running=true;a.eventCount=a.cursor=0;}
        a.pending=section;const double quantum=cfg.style.sections[section].quantization;a.pendingAt=request.value?std::ceil(tick_):(std::floor(tick_/quantum)+1)*quantum;
    }
    if(a.sync&&a.recognized.valid&&!a.held&&a.inputSequence>a.syncSequence){a.sync=false;a.ownsTransport=!playing_.load();setPlaying(true);a.pending=cfg.startWithIntro?0:cfg.variation+1;a.pendingAt=a.ownsTransport?std::ceil(tick_):std::ceil(tick_/960.0)*960.0;a.origin=a.pendingAt;a.running=true;a.eventCount=a.cursor=0;}
    if(a.failed)flushArrangerNotes();publishArranger();if(acknowledgeCapture)a.capturePending.store(false,std::memory_order_release);
}
void AudioEngine::applyArrangerChord() noexcept
{
    auto& a=*arranger_;
        const bool first=!a.applied.valid;a.applied=a.pendingChord;a.pendingChord={};if(first)a.chase=true;
        // Revoice remaining durations, rather than applying a blind semitone shift.
        std::array<ArrangerRuntime::Active,128> revoice{};std::size_t count=0;
        for(auto& n:a.active)if(n.active&&a.parts[n.event.part].role!=model::ArrangerRole::drums){revoice[count++]=n;emitNote(n.note,false);noteOff(n.note.id);a.record({std::int64_t(std::llround(tick_)),n.note.id,n.track,2,std::uint8_t(n.event.part),std::uint8_t(0x80|(n.note.channel-1)),n.note.pitch,0});n.active=false;}
        for(std::size_t i=0;i<count;++i)emitArrangerNote(revoice[i].event,revoice[i].end,tick_);
    }
void AudioEngine::arrangerStep() noexcept
{
    auto& a=*arranger_;if(!a.running||!graph_->arranger.enabled)return;
    if(graph_->baseMeter.numerator!=4||graph_->baseMeter.denominator!=4){a.error=1;finishArrangerTake();return;}

    if(a.lastTick>=0&&(tick_<a.lastTick-1||tick_-a.lastTick>960)){if(a.recording){a.failed=true;a.error=8;finishArrangerTake();publishArranger();return;}flushArrangerNotes();a.origin=std::floor(tick_/3840.0)*3840.0;a.cursor=0;a.chase=true;}
    a.lastTick=tick_;
    for(auto& n:a.active)if(n.active&&n.end<=tick_+1e-7){emitNote(n.note,false);noteOff(n.note.id);a.record({std::int64_t(std::llround(n.end)),n.note.id,n.track,2,std::uint8_t(n.event.part),std::uint8_t(0x80|(n.note.channel-1)),n.note.pitch,0});n.active=false;}
    if(a.pending>=0&&tick_+1e-7>=a.pendingAt)beginArrangerSection(a.pending,a.pendingAt);
    else if(tick_+1e-7>=a.origin+a.bars*3840.0){if(a.transition==2||(a.section==7&&a.transition==0)){finishArrangerTake();publishArranger();return;}const auto next=a.transition==1?a.section:a.transition==3?a.nextSection:a.variation+1;beginArrangerSection(next,a.origin+a.bars*3840.0);}
    if(a.pendingChord.valid&&tick_+1e-7>=a.chordAt)applyArrangerChord();
    if(tick_<a.origin-1e-7)return;
    const auto phase=tick_-a.origin;
    if(a.chase){for(std::size_t i=0;i<a.eventCount;++i){const auto& e=a.events[i];if(e.tick<phase-1e-7&&e.tick+e.length>phase&&a.parts[e.part].role!=model::ArrangerRole::drums)emitArrangerNote(e,a.origin+e.tick+e.length,tick_);}while(a.cursor<a.eventCount&&a.events[a.cursor].tick<phase-1e-7)++a.cursor;a.chase=false;}
    unsigned budget=0;
    while(a.running&&a.cursor<a.eventCount&&a.events[a.cursor].tick<=phase+1e-7)
    {
        const auto& e=a.events[a.cursor++];
        if(a.origin+e.tick+e.length>tick_)emitArrangerNote(e,a.origin+e.tick+e.length,a.origin+e.tick);
        if(++budget>64){a.error=3;a.failed=true;finishArrangerTake();break;}
    }
}
}
