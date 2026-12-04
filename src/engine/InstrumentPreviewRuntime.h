#pragma once
#include <opendaw/engine/AudioEngine.h>
namespace opendaw::engine
{
struct AudioEngine::InstrumentPreviewRuntime
{
    struct Node{std::shared_ptr<instruments::SoundFontSynth> synth;std::uint64_t serial{};};
    struct Message{std::uint64_t serial{},cancel{};std::uint8_t status{},first{},second{},source{};};
    std::atomic<Node*> pending{};
    Node* current{};
    SpscRing<Node*,32> retired;
    std::mutex producer;
    SpscRing<Message,128> messages;
    std::atomic<std::uint64_t> serial{},cancel{};
    std::uint64_t seenCancel{},nextNote{};
    std::atomic<bool> capture{},ready{};
    std::array<model::ObjectId,4096> held{};
    unsigned heldCount{};
    std::array<float,2> last{},tail{};
    unsigned tailRemaining{};
    ~InstrumentPreviewRuntime()
    {delete pending.exchange(nullptr);delete current;Node* node{};while(retired.pop(node))delete node;}
};
}
