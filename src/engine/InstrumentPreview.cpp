#include "InstrumentPreviewRuntime.h"
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
namespace opendaw::engine
{
bool AudioEngine::setInstrumentPreview(std::shared_ptr<instruments::SoundFontSynth> synth,bool preserveMidiCapture)
{
    if(diagnostics::isRealtimeThread())return false;collectInstrumentPreviewGarbage();
    if(synth && !synth->valid())return false;if(synth)synth->sampleRate(sampleRate_.load()>0?sampleRate_.load():48000);else if(!preserveMidiCapture)instrumentPreview_->capture.store(false);
    auto node=std::make_unique<InstrumentPreviewRuntime::Node>();node->synth=std::move(synth);node->serial=instrumentPreview_->serial.fetch_add(1)+1;
    stopInstrumentPreview();instrumentPreview_->ready.store(false);delete instrumentPreview_->pending.exchange(node.release(),std::memory_order_acq_rel);return true;
}
void AudioEngine::collectInstrumentPreviewGarbage()
{InstrumentPreviewRuntime::Node* node{};while(instrumentPreview_->retired.pop(node))delete node;}
void AudioEngine::stopInstrumentPreview() noexcept{instrumentPreview_->cancel.fetch_add(1,std::memory_order_release);}
bool AudioEngine::setInstrumentPreviewCapture(bool enabled) noexcept
{
    if(enabled && (djActive() || !instrumentPreview_->ready.load()))return false;
    const auto previous=instrumentPreview_->capture.exchange(enabled);if(previous!=enabled){stopInstrumentPreview();if(enabled)panicLiveMidi();}return true;
}
bool AudioEngine::instrumentPreviewCapture() const noexcept{return instrumentPreview_->capture.load();}
bool AudioEngine::instrumentPreviewReady() const noexcept{return instrumentPreview_->ready.load() && prepared_.load() && !djActive();}
bool AudioEngine::sendInstrumentPreviewMidi(std::uint8_t status,std::uint8_t first,std::uint8_t second,std::uint8_t source) noexcept
{
    if(!prepared_.load() || djActive() || status<0x80 || status>=0xf0 || first>127 || second>127 || source>1 || !instrumentPreview_->ready.load())return false;
    std::unique_lock lock(instrumentPreview_->producer,std::try_to_lock);if(!lock){stopInstrumentPreview();return false;}
    if(!instrumentPreview_->messages.push({instrumentPreview_->serial.load(),instrumentPreview_->cancel.load(),status,first,second,source})){stopInstrumentPreview();return false;}return true;
}
void AudioEngine::receiveInstrumentPreview() noexcept
{
    auto& p=*instrumentPreview_;
    const auto clear=[&]{if(p.current && p.current->synth){p.current->synth->releaseAll();p.current->synth->silence();}p.held={};p.heldCount=0;};
    if(p.retired.canPush())if(auto* node=p.pending.exchange(nullptr,std::memory_order_acq_rel))
    {
        clear();if(p.current)(void)p.retired.push(p.current);p.current=node;
        if(p.current->synth)p.current->synth->sampleRate(rate_>0?rate_:48000);
        p.tail=p.last;p.tailRemaining=static_cast<unsigned>(std::max(1.,rate_*.005));p.ready.store(bool(p.current->synth));
    }
    const auto cancel=p.cancel.load(std::memory_order_acquire);
    if(cancel!=p.seenCancel || djActive() || !prepared_.load()){clear();p.seenCancel=cancel;if(djActive())p.capture.store(false);}
    InstrumentPreviewRuntime::Message message;unsigned budget=0;
    while(budget++<128 && p.messages.pop(message))
    {
        if(!p.current || !p.current->synth || message.serial!=p.current->serial || message.cancel!=cancel || !prepared_.load() || djActive())continue;
        const auto kind=message.status&0xf0,channel=(message.status&15)+1;auto& synth=*p.current->synth;
        if(kind==0x80 || kind==0x90)
        {
            auto& id=p.held[message.source*2048+(channel-1)*128+message.first];if(id){synth.noteOff(id);id=0;if(p.heldCount)--p.heldCount;}
            if(kind==0x90 && message.second && p.heldCount<16){const auto next=0xe000000000000000ull|++p.nextNote;if(synth.noteOn(next,channel,message.first,message.second)){id=next;++p.heldCount;}}
        }
        else
        {
            using K=model::MidiEventKind;
            switch(kind)
            {
                case 0xa0:synth.midi(K::polyPressure,channel,message.first,message.second);break;
                case 0xb0:synth.midi(K::cc,channel,message.first,message.second);if(message.first==120 || message.first==123){for(unsigned source=0;source<2;++source)for(unsigned key=0;key<128;++key){auto& id=p.held[source*2048+(channel-1)*128+key];if(id){id=0;if(p.heldCount)--p.heldCount;}}}break;
                case 0xc0:synth.midi(K::programChange,channel,0,message.first);break;
                case 0xd0:synth.midi(K::channelPressure,channel,0,message.first);break;
                case 0xe0:synth.midi(K::pitchBend,channel,0,message.first+(message.second<<7));break;
                default:break;
            }
        }
    }
}
std::array<float,2> AudioEngine::renderInstrumentPreview() noexcept
{
    auto& p=*instrumentPreview_;std::array<float,2> out{};
    if(p.current && p.current->synth)out=p.current->synth->render();
    if(p.tailRemaining){out[0]+=p.tail[0];out[1]+=p.tail[1];p.tail[0]-=p.tail[0]/p.tailRemaining;p.tail[1]-=p.tail[1]/p.tailRemaining;--p.tailRemaining;}
    p.last=out;return out;
}
}
