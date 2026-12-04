#pragma once
#include <opendaw/engine/AudioEngine.h>
#include <mutex>

namespace opendaw::engine
{
struct AudioEngine::LiveRuntime
{
    std::mutex producerMutex;
    SpscRing<LiveMessage,1024> messages;
    struct AuditionMessage {model::ObjectId track{};std::uint64_t generation{},panicGeneration{},revision{};int pitch{},velocity{},channel{};};
    SpscRing<AuditionMessage,64> auditionMessages;
    std::atomic<std::uint64_t> auditionGeneration{};
    std::atomic<AuditionState> auditionState{AuditionState::idle};
    RenderNote audition;
    std::uint64_t auditionSeen{},auditionEnd{};
    bool auditionActive{};
    std::array<LiveNote,256> notes{};
    std::array<bool,model::maxTracks*16> touchedChannels{};
    SpscRing<MidiInputRecord,8192> capture;
    std::atomic<model::ObjectId> captureTrack{}; // Guarded by producerMutex.
    std::atomic<std::uint8_t> captureSource{};
    std::atomic<bool> keyboardMode{};
    std::atomic<int> lastInputNote{-1};
    std::atomic<unsigned> inputSerial{};
    std::array<std::atomic<bool>,128> keys{};
    std::array<std::atomic<unsigned>,model::maxKeyboardZones> activity{};
    struct Target {model::ObjectId track{};std::uint8_t pitch{},channel{};};
    struct Held {std::array<Target,model::maxKeyboardZones> targets{};std::uint8_t input{},channel{},source{},count{};bool active{};};
    std::array<Held,512> held{};
    struct ControllerRoute {Target target;std::uint8_t inputChannel{},source{};bool active{};};
    std::array<ControllerRoute,512> controllerRoutes{};
    struct InputControllers {unsigned bend{8192},modulation{},sustain{};};
    std::array<InputControllers,32> inputControllers{};
    std::atomic<bool> captureFailed{};
    std::atomic<std::uint64_t> clockSequence{};
    std::atomic<double> clockTick{},clockTime{};
    std::atomic<bool> clockPlaying{};
};
}
