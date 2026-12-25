#pragma once
#include <opendaw/engine/DspConfiguration.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace opendaw::engine
{
struct DeviceConfig {std::string backend,outputDevice;double sampleRate{};int bufferSize{},outputStart{};std::string inputDevice;int inputStart{},inputChannels{},outputChannels{2};};
enum class DspPreferenceState {unavailable,defaults,saved,invalid};
enum class DevicePhase {closed,starting,running,failed};
struct DeviceDescription {std::string backend,name;std::vector<std::string> outputs;std::vector<double> sampleRates;std::vector<int> bufferSizes;bool input{},separateInputsAndOutputs{};std::vector<std::string> inputs;};
struct DeviceState {DevicePhase phase{DevicePhase::closed};DeviceConfig config;std::string error;std::vector<DeviceDescription> devices;std::uint64_t requestId{};std::vector<std::string> activeInputs;int inputLatencySamples{},outputLatencySamples{};std::vector<std::string> activeOutputs;};
enum class DeviceAction {start,stop,configure,rescan};
class DeviceController
{
public:
    virtual ~DeviceController()=default;
    virtual bool request(DeviceAction,const DeviceConfig& config={})=0;
    virtual std::shared_ptr<const DeviceState> state() const=0;
    virtual bool saveDspConfiguration(DspConfiguration, bool) { return false; }
    virtual DspPreferenceState dspPreferenceState() const noexcept {return DspPreferenceState::unavailable;}
    virtual int deviceDropouts() const noexcept { return -1; }
};
}
