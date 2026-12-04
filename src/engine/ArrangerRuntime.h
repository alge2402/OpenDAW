#pragma once
#include <opendaw/engine/AudioEngine.h>
#include <cmath>
namespace opendaw::engine
{
struct AudioEngine::ArrangerRuntime
{
    SpscRing<ArrangerRequest,64> requests;
    SpscRing<ArrangerRecord,65536> take;
    std::array<std::uint8_t,4096> keys{},velocities{};std::array<bool,32> pedal{};
    std::array<std::uint64_t,4096> inputIds{};std::array<std::uint8_t,4096> inputGroups{};
    struct Part {model::ArrangerRole role{};model::ObjectId track{};int channel{},root{},low{},high{};bool enabled{};int velocityPercent{100};std::array<int,128> drumMap{};};
    std::array<Part,model::maxArrangerParts> parts{};std::array<model::StyleEvent,512> events{};std::size_t eventCount{},cursor{};
    struct Active {RenderNote note;model::ObjectId track{};model::StyleEvent event;double end{};bool active{};};
    std::array<Active,128> active{};
    std::uint64_t inputSequence{},syncSequence{};
    bool running{},sync{},recording{},takeReady{},failed{},held{},dirty{true},chase{},ownsTransport{};
    model::Chord recognized,applied,pendingChord;double chordAt{};
    int section{1},pending{-1},variation{},seenVariation{-1},error{},bars{1},transition{},nextSection{-1};
    double origin{},pendingAt{},lastTick{-1};std::uint64_t nextId{},fingerprint{},liveGeneration{};
    std::atomic<bool> capturePending{};
    std::atomic<std::uint64_t> bits{},chordBits{},recorded{},activity[model::maxArrangerParts]{};
    std::atomic<double> publishedOrigin{},publishedTick{};
    void record(ArrangerRecord e) noexcept
    {
        if(!recording)return;
        if(!take.push(e)){failed=true;recording=false;takeReady=true;running=false;error=3;}
        else recorded.fetch_add(1,std::memory_order_relaxed);
    }
};
}
