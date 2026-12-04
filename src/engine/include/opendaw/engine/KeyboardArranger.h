#pragma once
#include <opendaw/model/Arranger.h>
#include <cstdint>
namespace opendaw::engine
{
enum class ArrangerOperation {start,stop,syncStart,intro,fill,breakSection,ending,captureStart,captureStop,discardTake,deviceLost,previewChord,previewSection,clearPreviewChord};
struct ArrangerRequest {ArrangerOperation operation{};int value{};};
struct ArrangerStatus
{
    bool running{},syncArmed{},recording{},takeReady{},captureFailed{},chordHeld{};
    model::Chord chord;model::ArrangerSection section{model::ArrangerSection::mainA};int variation{},pending{-1},error{};
    double originTick{},tick{};std::uint64_t recordedEvents{};std::array<unsigned,model::maxArrangerParts> activity{};
};
struct ArrangerRecord
{
    std::int64_t tick{};std::uint64_t id{},track{};
    std::uint8_t group{},part{},status{},first{},second{}; // group 0 chord input, 1 melody input, 2 generated.
};
}
