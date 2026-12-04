#pragma once
#include <opendaw/engine/RenderGraph.h>
#include <algorithm>
#include <cmath>
#include <functional>
namespace opendaw::engine
{
struct SignalEnergy
{
    std::array<double,2> peak{},squares{};std::uint64_t frames{},nonFinite{};
    void add(double l,double r) noexcept
    {++frames;const double values[]{l,r};for(int i=0;i<2;++i)if(std::isfinite(values[i])){peak[i]=std::max(peak[i],std::abs(values[i]));squares[i]+=values[i]*values[i];}else ++nonFinite;}
    double rms(int channel) const noexcept{return frames?std::sqrt(squares[size_t(channel)]/double(frames)):0;}
    bool audible() const noexcept{return std::max(peak[0],peak[1])>1.e-9;}
};
struct ChannelSignal
{
    model::ObjectId id{};std::uint64_t notes{},acceptedNotes{},events{};
    SignalEnergy instrument,effects,mixer;
};
// Detached offline consumer only. The live device can never attach this pointer.
// All storage is prepared before rendering; callbacks only add fixed counters.
struct SignalProbe {std::vector<ChannelSignal> tracks;ChannelSignal master;};
struct SignalTrackReport
{
    model::ObjectId id{},soundFontId{},output{};std::string name,instrumentKind;
    std::size_t sourceNotes{},invalidNotes{},sourceEvents{};int bank{},program{};
    bool instrumentLoaded{},presetValid{},mute{},solo{};double gain{1};
    std::vector<int> channels;std::vector<std::string> issues;
};
struct SignalReport
{
    bool complete{},cancelled{},pluginsHealthy{};std::string error;
    double startTick{},seconds{};unsigned sampleRate{48000};std::uint64_t revision{},frames{};
    std::vector<SignalTrackReport> tracks;SignalProbe probe;
};
SignalReport diagnoseSignal(const model::ProjectState&,std::uint64_t revision,double startTick,double seconds,PluginFactory* =nullptr,std::stop_token={},std::function<void(double)> progress={});
}
