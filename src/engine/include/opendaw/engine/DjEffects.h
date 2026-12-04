#pragma once
#include <opendaw/engine/PluginProcessor.h>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace opendaw::engine
{
enum class DjEffectKind {filter,delay,reverb,vst3};
struct DjEffectSlot
{
    std::uint64_t id{};DjEffectKind kind{};bool bypassed{};
    model::PluginSlot plugin;
};
struct DjEffectInfo
{
    DjEffectSlot slot;bool available{};int latency{};
    std::vector<DjEffectParameter> parameters;
};
struct DjEffectsStatus
{
    std::array<std::vector<DjEffectInfo>,2> decks;
    bool preparing{},waitingForDevice{},fault{};
    int latency{};std::string error;
    std::uint64_t revision{},preparedRevision{},appliedRevision{};
};
// Prepared on a worker; raw graph handoff and off-RT retirement. One control
// owner and one render consumer, matching the existing RenderGraph model.
class DjEffects final
{
public:
    DjEffects();~DjEffects();
    void shutdown();
    void prepare(double sampleRate);
    void setFactory(std::shared_ptr<PluginFactory>);
    bool replace(unsigned deck,std::vector<DjEffectSlot>);
    bool setParameter(unsigned deck,std::uint64_t,const std::string&,double);
    bool setBypassed(unsigned deck,std::uint64_t,bool);
    DjEffectsStatus status() const;
    bool captureStates(std::array<std::vector<DjEffectSlot>,2>&,std::string& error); // Owner/native affinity; paused.
    bool ready() const noexcept;
    bool blockReady() const noexcept;
    void beginBlock(double sampleRate) noexcept;
    void process(unsigned,float&,float&,const PluginContext&) noexcept;
    static constexpr unsigned maxSlots=4,maxControls=64,maxLatency=8192;
    static constexpr std::size_t maxStateBytes=2*1024*1024,maxSessionStateBytes=8*1024*1024;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
std::shared_ptr<PluginProcessor> makeDjEffect(DjEffectKind,double sampleRate);
}
