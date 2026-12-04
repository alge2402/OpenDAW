#pragma once
#include <opendaw/model/ProjectState.h>
#include <array>
#include <stop_token>
namespace opendaw::instruments
{
// The same fixed MIDI/render contract for all internal instruments. Ownership
// and resource preparation remain in the render-graph worker.
class InternalInstrument
{
public:
    virtual ~InternalInstrument()=default;
    virtual void sampleRate(double) noexcept=0;
    virtual bool noteOn(model::ObjectId,int,int,int) noexcept=0;
    virtual void noteOff(model::ObjectId) noexcept=0;
    virtual void midi(model::MidiEventKind,int,int,int) noexcept=0;
    virtual void silence(int channel=0) noexcept=0;
    virtual void defaults() noexcept=0;
    virtual void select(int,int,int) noexcept {}
    virtual void restorePressure(int,int,const std::array<std::uint8_t,128>&) noexcept {}
    virtual void releaseAll() noexcept=0;
    // Offline worker only, strictly outside AudioEngine::render/RealtimeScope.
    virtual bool warmOffline(int,std::stop_token){return true;}
    virtual std::array<float,2> render() noexcept=0;
    virtual bool handles(model::MidiEventKind,int) const noexcept=0;
};
}
