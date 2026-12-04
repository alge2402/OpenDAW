#pragma once
#include <opendaw/control/CommandService.h>
#include <opendaw/engine/SpscRing.h>
#include <array>
#include <atomic>
#include <filesystem>
#include <span>
namespace opendaw::control
{
enum class MidiControlMode {absolute,relativeTwosComplement,relativeOffset,toggle};
struct MidiControlTarget
{
    ControlKind kind{};std::string pluginKey,parameter;bool instrument{true};
    bool operator==(const MidiControlTarget&) const=default;
};
struct MidiControlBinding
{
    std::uint8_t channel{1},cc{14};MidiControlMode mode{};bool consume{};
    MidiControlTarget target;
    bool operator==(const MidiControlBinding&) const=default;
};
struct MidiControllerProfile
{
    std::string identifier,name;std::vector<MidiControlBinding> bindings;
    bool operator==(const MidiControllerProfile&) const=default;
};
struct MidiControlPacket {std::uint64_t epoch{};std::uint8_t channel{},cc{},value{};};
struct MidiControllerStatus
{
    std::string name,identifier,message;bool eligible{},connected{},identityMatches{},learning{},candidate{},dirty{};
    MidiControlPacket last,learned;std::uint64_t received{},overflows{},contention{},stale{},applied{},rejected{};
    Result result;
};
std::filesystem::path defaultMidiControllerProfile();
bool validMidiBinding(const MidiControlBinding&) noexcept;
Result readMidiControllerProfile(const std::filesystem::path&,MidiControllerProfile&);
Result writeMidiControllerProfile(const std::filesystem::path&,const MidiControllerProfile&);
const char* midiControlModeName(MidiControlMode) noexcept;
const char* controlKindName(ControlKind) noexcept;
// GUI/control-thread owner. Only receive() is called by MIDI producers.
class MidiControllers final
{
public:
    static constexpr std::size_t maxBindings=64,queueCapacity=1024;
    MidiControllers(CommandService&,std::filesystem::path=defaultMidiControllerProfile());
    bool knownDevice(const std::string& name,const std::string& identifier) const;
    void configure(std::string name,std::string identifier,bool connected,bool diagnosticOnly);
    bool receive(std::span<const std::uint8_t>) noexcept; // Returns explicit musical consume policy, even on queue overflow.
    void poll(double monotonicSeconds);
    void beginLearn();void cancelLearn();
    Result assign(const MidiControlBinding&);Result remove(std::size_t);Result reset();
    Result save();Result reload();Result adoptDevice();
    const MidiControllerProfile& profile() const noexcept{return profile_;}
    const MidiControllerStatus& status() const noexcept{return status_;}
    ControlValue targetValue(const MidiControlTarget&) const;
    std::optional<ControlTarget> resolve(const MidiControlTarget&) const;
private:
    void updatePolicy();void newEpoch();
    CommandService& commands_;std::filesystem::path path_;MidiControllerProfile profile_;MidiControllerStatus status_;
    engine::SpscRing<MidiControlPacket,queueCapacity> queue_;
    std::atomic_flag producer_=ATOMIC_FLAG_INIT;
    std::atomic<bool> active_{};
    std::array<std::atomic<std::uint8_t>,16*128> consume_{};
    std::atomic<std::uint64_t> epoch_{1},received_{},overflows_{},contention_{};
    std::array<std::uint8_t,16*128> high_{};
    std::uint64_t projectGeneration_{};double lastChange_{};
    std::optional<model::ObjectId> selectedChannel_;
};
}
