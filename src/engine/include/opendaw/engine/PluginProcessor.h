#pragma once
#include <opendaw/model/ProjectState.h>
#include <memory>
#include <span>
#include <stop_token>
#include <optional>
namespace opendaw::engine
{
struct DjEffectParameter
{
    std::string id,name;double value{};std::optional<double> defaultValue;bool discrete{};int steps{};
};
struct PluginContext {double tick{},tempo{120},sampleRate{48000};model::TimeSignature meter;std::uint64_t frame{};bool playing{};double songSeconds{};std::uint64_t revision{};bool looping{};double loopStartTick{},loopEndTick{};};
// Factory/metadata/state calls are NON-RT. Only midi/parameter/process/stop are RT.
class PluginProcessor
{
public:
    virtual ~PluginProcessor()=default;
    virtual int parameterIndex(const std::string&) const=0;
    virtual bool parameterIsDiscrete(int) const noexcept{return false;}
    virtual void resetParameters() noexcept {} // Restore state-derived defaults when adopting a new plan.
    virtual void resetMidi() noexcept {} // Baseline program before chasing historical MIDI events.
    virtual void parameter(int,double) noexcept=0;
    virtual void midi(std::uint8_t,std::span<const std::uint8_t>) noexcept=0;
    virtual void note(std::uint64_t,std::uint8_t status,std::span<const std::uint8_t> data) noexcept {midi(status,data);}
    virtual void process(float&,float&,const PluginContext&) noexcept=0;
    virtual void stop() noexcept=0;
    virtual void transportStop(const PluginContext&) noexcept {stop();}
    virtual bool runtimeUnavailable() const noexcept{return false;}
    virtual bool exportHealthy() const noexcept{return true;}
    virtual int latency() const noexcept=0;
    virtual bool needsReconfiguration() const noexcept{return false;}
    // Optional owner-thread metadata/state for independent DJ FX. Rendering
    // never calls these methods or constructs their returned containers.
    virtual std::vector<DjEffectParameter> effectParameters(std::size_t,std::size_t) const{return {};}
    virtual bool captureEffectState(std::vector<std::uint8_t>& state,std::string& error){state.clear();error.clear();return true;}
};
class PluginFactory
{
public:
    virtual ~PluginFactory()=default;
    virtual std::shared_ptr<PluginProcessor> create(const model::PluginSlot&,double,std::string&,std::stop_token)=0;
    // A prepared live node can be shared by successive immutable render plans.
    virtual std::shared_ptr<PluginProcessor> existingLive(const model::PluginSlot&,double){return {};}
    virtual std::shared_ptr<PluginProcessor> retryLive(const model::PluginSlot& slot,double rate,std::string& error,std::stop_token stop)
    {return create(slot,rate,error,stop);}
    // Same host/registry, fresh FX processor outside the DAW node namespace.
    virtual std::shared_ptr<PluginProcessor> createIndependentEffect(const model::PluginSlot&,double,std::string& error,std::stop_token)
    {error="Independent FX instances are not supported by this factory";return {};}
    // Called on the owner thread. Must create an independent processor namespace.
    virtual std::shared_ptr<PluginFactory> offlineFactory(bool realtimePacing=true){return {};}
    // Verified preset preparation must fail closed unless the factory supports it.
    virtual std::shared_ptr<PluginProcessor> createVerified(const model::PluginSlot&,double,std::string& error,std::stop_token,const std::string&)
    {error="VST3-Klassenprüfung wird vom Host nicht unterstützt";return {}; }
};
struct StereoDelay
{
    mutable std::vector<std::array<float,2>> data;
    mutable std::size_t position{},valid{};
    void prepare(std::size_t n){data.resize(n);position=valid=0;}
    std::array<float,2> process(float l,float r) const noexcept
    {
        if(data.empty())return {l,r};auto& cell=const_cast<std::array<float,2>&>(data[position]);const auto out=valid<data.size()?std::array<float,2>{}:cell;cell={l,r};position=(position+1)%data.size();if(valid<data.size())++valid;return out;
    }
    void reset() const noexcept{position=valid=0;}
    void inherit(const StereoDelay& old) const noexcept{if(data.size()==old.data.size()){data.swap(old.data);std::swap(position,old.position);std::swap(valid,old.valid);}}
};
struct RenderPluginParameter {int index{-1};double base{};model::AutomationCurve curve;};
struct RenderPlugin
{
    model::ObjectId id{};
    struct ControlParameter {int index{};double value{};};
    mutable std::array<ControlParameter,64> controlParameters{};
    mutable std::size_t controlCount{};
    mutable int controlEnabled{-1};
    std::shared_ptr<PluginProcessor> processor;
    std::vector<RenderPluginParameter> parameters;
    int inputLatency{};
    bool enabled{true},bypassed{},instrument{};
    model::AutomationMode mode{model::AutomationMode::read};
    mutable double wet{1};
    mutable bool waitingForInput{},hasNoteInput{};
    StereoDelay dry;
    void process(float&,float&,const PluginContext&) const noexcept;
    void note(std::uint64_t id,std::uint8_t status,std::span<const std::uint8_t> data) const noexcept;
    void stopTransport(const PluginContext&) const noexcept;
};
}
