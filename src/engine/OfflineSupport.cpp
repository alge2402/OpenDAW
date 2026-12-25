#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/SignalDiagnosis.h>
#include <opendaw/model/Diagnostics.h>
#include "DspAudioRuntime.h"
#include <algorithm>
#include <cmath>
namespace opendaw::engine
{
bool AudioEngine::attachOfflineSignalProbe(SignalProbe* probe) noexcept
{if(!offlineOutput_ || !graph_ || probe && probe->tracks.size()!=graph_->tracks.size())return false;signalProbe_=probe;return true;}
bool AudioEngine::installOfflineGraph(std::unique_ptr<RenderGraph> graph)
{
    if(!graph || diagnostics::isRealtimeThread() || request_.load() || graph_ || isPlaying() || pending_.load())return false;
    if(!graph->dsp)graph->dsp=makeDspExecution(*graph);
    offlineOutput_=true;pending_.store(graph.release());render(nullptr,nullptr,0);return graph_!=nullptr;
}
bool AudioEngine::seekOffline(double tick) noexcept
{
    if(!offlineOutput_ || !std::isfinite(tick) || tick<0 || tick>model::maxTimelineTicks)return false;
    if((dspRuntime_ && dspRuntime_->quarantineNative) || (graph_ && graph_->dsp && !graph_->dsp->quiescent()))return false;
    tick_=tick;resetEvents(true);position_.store(tick);return true;
}
bool AudioEngine::offlinePluginsHealthy() const noexcept
{
    if(!graph_)return false;
    auto good=[](const RenderPlugin& p){return !p.processor || p.processor->exportHealthy();};
    for(const auto& t:graph_->tracks){if(!good(t.pluginInstrument))return false;for(const auto& p:t.plugins)if(!good(p))return false;}
    for(const auto& p:graph_->masterPlugins)if(!good(p))return false;return true;
}
bool AudioEngine::warmOfflineBlock(int samples,std::stop_token stop)
{
    if(diagnostics::isRealtimeThread() || !graph_ || !rate_)return false;
    if((dspRuntime_ && dspRuntime_->quarantineNative) || (graph_->dsp && !graph_->dsp->quiescent()))return false;
    const auto seconds=graphTickSeconds(*graph_,tick_);
    for(const auto& r:graph_->audio)if(r.audio->stream)
    {
        const auto begin=graphTickSeconds(*graph_,double(r.start)),end=graphTickSeconds(*graph_,double(r.end));
        if(seconds+double(samples)/rate_<begin || seconds>=end)continue;
        const auto first=r.offsetFrames+static_cast<std::uint64_t>(std::max(0.0,(seconds-begin)*r.audio->sampleRate));
        const auto last=std::min(r.offsetFrames+r.lengthFrames-1,first+static_cast<std::uint64_t>(std::ceil(samples*r.audio->sampleRate/rate_))+2);
        if(!r.audio->stream->warmRange(first,last,stop))return false;
    }
    for(const auto& t:graph_->tracks)if(t.instrument && !t.instrument->warmOffline(samples,stop))return false;
    return true;
}
}
