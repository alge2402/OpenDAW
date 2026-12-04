#pragma once
#include <cstddef>
#include <atomic>
#include <stdexcept>
namespace opendaw::plugins
{
// Independent of the 128-item command page and 256 persisted automation targets.
inline constexpr std::size_t maxNativePluginParameters=262144;
inline constexpr std::size_t maxParameterMemory=64*1024*1024;
inline constexpr std::size_t maxTotalParameterMemory=256*1024*1024;
// Conservative bound for immutable IDs/names (128 UTF-8 bytes each), lookup nodes,
// maps, atomic UI values and preallocated realtime change lists.
inline constexpr std::size_t parameterMemory(std::size_t count){return 65536+count*512;}
inline bool parameterResourcesAllowed(std::size_t count)
{return count<=maxNativePluginParameters && parameterMemory(count)<=maxParameterMemory;}
class ParameterReservation
{
public:
    explicit ParameterReservation(std::size_t count):bytes_(parameterMemory(count))
    {
        if(!parameterResourcesAllowed(count))throw std::runtime_error("Plugin-Parametertabelle überschreitet das Ressourcenbudget (64 MiB)");
        auto used=total_.load();do{if(used>maxTotalParameterMemory-bytes_)throw std::runtime_error("Gesamtes Plugin-Parameterbudget (256 MiB) erschöpft");}while(!total_.compare_exchange_weak(used,used+bytes_));
    }
    ~ParameterReservation(){total_.fetch_sub(bytes_);}
    ParameterReservation(const ParameterReservation&)=delete;
private:
    std::size_t bytes_;inline static std::atomic<std::size_t> total_{};
};
}
