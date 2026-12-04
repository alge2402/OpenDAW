#pragma once
#include <opendaw/engine/PluginProcessor.h>
// In-process QA effect for opaque checkpoint bytes, not an installed VST3.
// Its explicit identity and disabled state cannot substitute for a user plugin.
namespace opendaw::tests
{
struct CheckpointProcessor final:engine::PluginProcessor
{
    int parameterIndex(const std::string& name) const override{return name=="gain"?0:-1;}
    void parameter(int,double) noexcept override{}
    void midi(std::uint8_t,std::span<const std::uint8_t>) noexcept override{}
    void process(float&,float&,const engine::PluginContext&) noexcept override{}
    void stop() noexcept override{}
    int latency() const noexcept override{return 0;}
};
struct CheckpointFactory final:engine::PluginFactory
{
    std::shared_ptr<engine::PluginProcessor> create(const model::PluginSlot& slot,double,std::string& error,std::stop_token) override
    {
        if(slot.classId!="0123456789ABCDEF0123456789ABCDEF" || slot.enabled || slot.description.key!="c36-checkpoint-effect")
        {error="Only the explicit disabled QA checkpoint effect is supported";return {};}
        return std::make_shared<CheckpointProcessor>();
    }
};
}
