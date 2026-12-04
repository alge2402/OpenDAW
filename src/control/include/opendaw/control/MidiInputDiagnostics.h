#pragma once
#include <opendaw/AtomicSharedPtr.h>
#include <opendaw/engine/SpscRing.h>
#include <atomic>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace opendaw::control
{
enum class MidiDiagnosticKind {noteOn,noteOff,cc,pitchBend,channelPressure,polyPressure,programChange,system,sysEx,invalid};
enum class MidiDiagnosticRoute {forwarded,rejected,unsupported,diagnosticOnly,controllerConsumed};
struct MidiDiagnosticEvent
{
    std::uint64_t sequence{},generation{},arrivalUs{};
    double inputTimestamp{};
    std::uint32_t messageBytes{};
    MidiDiagnosticKind kind{MidiDiagnosticKind::invalid};
    MidiDiagnosticRoute route{MidiDiagnosticRoute::unsupported};
    std::uint16_t value{};
    std::uint8_t status{},channel{},number{};
};
struct MidiInputDiagnosticSnapshot
{
    bool enabled{},connected{},diagnosticOnly{};
    std::string deviceName,identifier;
    std::uint64_t generation{},received{},queueOverflows{},producerContention{},staleEvents{},forwarded{},rejected{};
    std::vector<MidiDiagnosticEvent> events;
};
// Optional observer, independent of both musical queues. It never blocks the
// producer, allocates in observe(), logs payloads, or issues application commands.
class MidiInputDiagnostics final
{
public:
    static constexpr std::size_t queueCapacity=512,historyCapacity=128;
    MidiInputDiagnostics();
    void setEnabled(bool); // Control thread.
    bool enabled() const noexcept{return enabled_.load(std::memory_order_relaxed);}
    std::uint64_t generation() const noexcept{return generation_.load(std::memory_order_acquire);}
    void configure(std::string name,std::string identifier,bool connected,bool diagnosticOnly); // Control thread, new epoch.
    void clear(); // Control thread; lifetime counters remain monotone.
    void observe(std::span<const std::uint8_t>,double inputTimestamp,MidiDiagnosticRoute,std::uint64_t generation) noexcept;
    bool poll(); // Exactly one control-thread consumer, bounded to 512 events.
    std::shared_ptr<const MidiInputDiagnosticSnapshot> snapshot() const noexcept{return published_.load();}
private:
    engine::SpscRing<MidiDiagnosticEvent,queueCapacity> queue_;
    std::atomic_flag producer_=ATOMIC_FLAG_INIT;
    std::atomic<bool> enabled_{};
    std::atomic<std::uint64_t> generation_{1},received_{},overflows_{},contention_{},forwarded_{},rejected_{};
    std::uint64_t sequence_{}; // Protected by non-waiting producer gate.
    std::uint64_t stale_{}; // Consumer only.
    MidiInputDiagnosticSnapshot current_;
    opendaw::AtomicSharedPtr<const MidiInputDiagnosticSnapshot> published_;
};
const char* midiDiagnosticKindName(MidiDiagnosticKind) noexcept;
const char* midiDiagnosticRouteName(MidiDiagnosticRoute) noexcept;
}
