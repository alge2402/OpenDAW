#pragma once
#include <opendaw/model/ProjectState.h>
#include <span>
namespace opendaw::engine
{
struct MidiOutput
{
    std::uint64_t sampleFrame{};model::ObjectId id{},trackId{};std::uint8_t status{};bool chased{};
    std::span<const std::uint8_t> data; // Borrow valid ONLY during processMidi. F0/F7 bodies retain SMF framing.
};
class MidiSink
{
public:
    virtual ~MidiSink()=default;
    // Synchronous RT callback: no allocation, locks, I/O, logging or retention of the borrowed span.
    virtual void processMidi(const MidiOutput&) noexcept=0;
};
struct MidiEventRecord
{
    std::uint64_t sampleFrame{};model::ObjectId id{},trackId{};model::MidiEventKind kind{};
    int channel{},number{},value{};std::uint32_t payloadBytes{};bool handledBySynth{},chased{};
};
}
