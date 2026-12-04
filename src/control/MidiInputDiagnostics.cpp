#include <opendaw/control/MidiInputDiagnostics.h>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace opendaw::control
{
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
MidiInputDiagnostics::MidiInputDiagnostics(){current_.generation=1;published_.store(std::make_shared<const MidiInputDiagnosticSnapshot>(current_));}
void MidiInputDiagnostics::setEnabled(bool enabled){enabled_.store(enabled,std::memory_order_release);(void)poll();}
void MidiInputDiagnostics::configure(std::string name,std::string identifier,bool connected,bool diagnosticOnly)
{
    current_.deviceName=std::move(name);current_.identifier=std::move(identifier);current_.connected=connected;current_.diagnosticOnly=diagnosticOnly;
    current_.generation=generation_.fetch_add(1,std::memory_order_acq_rel)+1;current_.events.clear();(void)poll();
}
void MidiInputDiagnostics::clear(){current_.generation=generation_.fetch_add(1,std::memory_order_acq_rel)+1;current_.events.clear();(void)poll();}
void MidiInputDiagnostics::observe(std::span<const std::uint8_t> bytes,double timestamp,MidiDiagnosticRoute route,std::uint64_t generation) noexcept
{
    if(!enabled_.load(std::memory_order_relaxed))return;
    received_.fetch_add(1,std::memory_order_relaxed);
    if(route==MidiDiagnosticRoute::forwarded)forwarded_.fetch_add(1,std::memory_order_relaxed);
    if(route==MidiDiagnosticRoute::rejected)rejected_.fetch_add(1,std::memory_order_relaxed);
    if(producer_.test_and_set(std::memory_order_acquire)){contention_.fetch_add(1,std::memory_order_relaxed);return;}
    MidiDiagnosticEvent event;event.sequence=++sequence_;event.generation=generation;event.route=route;
    event.arrivalUs=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    event.inputTimestamp=std::isfinite(timestamp) && timestamp>=0?timestamp:0;
    event.messageBytes=static_cast<std::uint32_t>(std::min<std::size_t>(bytes.size(),0xffffffffu));
    if(!bytes.empty())event.status=bytes.front();
    if(event.status>=0xf0)
        event.kind=event.status==0xf0 || event.status==0xf7?MidiDiagnosticKind::sysEx:MidiDiagnosticKind::system;
    else if(event.status>=0x80)
    {
        const auto type=event.status&0xf0;const std::size_t length=type==0xc0 || type==0xd0?2:3;
        if(bytes.size()==length && bytes[1]<128 && (length==2 || bytes[2]<128))
        {
            event.channel=(event.status&15)+1;event.number=bytes[1];event.value=length==3?bytes[2]:bytes[1];
            switch(type)
            {
                case 0x80:event.kind=MidiDiagnosticKind::noteOff;break;
                case 0x90:event.kind=event.value?MidiDiagnosticKind::noteOn:MidiDiagnosticKind::noteOff;break;
                case 0xa0:event.kind=MidiDiagnosticKind::polyPressure;break;
                case 0xb0:event.kind=MidiDiagnosticKind::cc;break;
                case 0xc0:event.kind=MidiDiagnosticKind::programChange;event.number=0;break;
                case 0xd0:event.kind=MidiDiagnosticKind::channelPressure;event.number=0;break;
                case 0xe0:event.kind=MidiDiagnosticKind::pitchBend;event.value=bytes[1]+(bytes[2]<<7);event.number=0;break;
            }
        }
    }
    // For SysEx and all system messages, only status/length/time are retained.
    // No manufacturer payload, identity response, text or license bytes are copied.
    if(!queue_.push(event))overflows_.fetch_add(1,std::memory_order_relaxed);
    producer_.clear(std::memory_order_release);
}
bool MidiInputDiagnostics::poll()
{
    bool changed=false;MidiDiagnosticEvent event;std::size_t budget=queueCapacity;
    while(budget-- && queue_.pop(event))
    {
        changed=true;if(event.generation!=current_.generation){++stale_;continue;}
        if(current_.events.size()==historyCapacity)current_.events.erase(current_.events.begin());
        current_.events.push_back(event);
    }
    current_.enabled=enabled_.load(std::memory_order_relaxed);current_.queueOverflows=overflows_.load(std::memory_order_relaxed);
    current_.producerContention=contention_.load(std::memory_order_relaxed);current_.forwarded=forwarded_.load(std::memory_order_relaxed);current_.rejected=rejected_.load(std::memory_order_relaxed);
    current_.staleEvents=stale_;current_.received=received_.load(std::memory_order_acquire);
    const auto previous=published_.load();
    changed|=previous->enabled!=current_.enabled || previous->generation!=current_.generation || previous->received!=current_.received || previous->forwarded!=current_.forwarded || previous->rejected!=current_.rejected || previous->staleEvents!=current_.staleEvents || previous->queueOverflows!=current_.queueOverflows || previous->producerContention!=current_.producerContention;
    if(changed)published_.store(std::make_shared<const MidiInputDiagnosticSnapshot>(current_));
    return changed;
}
const char* midiDiagnosticKindName(MidiDiagnosticKind kind) noexcept
{
    switch(kind){case MidiDiagnosticKind::noteOn:return "Note On";case MidiDiagnosticKind::noteOff:return "Note Off";case MidiDiagnosticKind::cc:return "CC";case MidiDiagnosticKind::pitchBend:return "Pitch Bend";case MidiDiagnosticKind::channelPressure:return "Channel Pressure";case MidiDiagnosticKind::polyPressure:return "Poly Pressure";case MidiDiagnosticKind::programChange:return "Program Change";case MidiDiagnosticKind::system:return "System (Metadaten)";case MidiDiagnosticKind::sysEx:return "SysEx (nur Länge)";case MidiDiagnosticKind::invalid:return "Ungültig";}return "Ungültig";
}
const char* midiDiagnosticRouteName(MidiDiagnosticRoute route) noexcept
{switch(route){case MidiDiagnosticRoute::controllerConsumed:return "Explizite Controllerzuordnung; Instrument ausgespart";case MidiDiagnosticRoute::forwarded:return "Engine-Queue akzeptiert";case MidiDiagnosticRoute::rejected:return "Musikrouting abgewiesen";case MidiDiagnosticRoute::unsupported:return "Live-Pfad nicht unterstützt";case MidiDiagnosticRoute::diagnosticOnly:return "Nur Diagnose; nicht geroutet";}return "Unbekannt";}
}
