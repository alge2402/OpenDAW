#include "GraphSamplers.h"
#include <opendaw/engine/SamplerSynth.h>
#include <algorithm>
namespace opendaw::engine
{
void compileSamplers(RenderGraph& graph,const model::ProjectState& project,AssetCache& cache,std::unordered_set<const WaveData*>& used,std::size_t& bytes,std::stop_token stop,const PreparedAsset& prepared)
{
    for(std::size_t t=0;t<project.tracks.size();++t)
    {
        if(stop.stop_requested())return;
        const auto& track=project.tracks[t];if(track.instrument.kind!=model::InstrumentKind::sampler)continue;
        const auto& settings=track.instrument.sampler;SamplerInfo info;info.trackId=track.id;
        auto zones=settings.zones;if(!model::samplerHasMapping(settings))zones.push_back(model::legacySamplerZone(settings));
        std::vector<PreparedSamplerZone> sources;std::vector<const WaveData*> identities;std::unordered_set<const WaveData*> instrumentUsed;
        for(const auto& s:zones)
        {
        SamplerZoneInfo zoneInfo;zoneInfo.zoneId=s.id;const char* category="sampleInvalid";std::shared_ptr<const WaveData> data;
        if(!s.enabled){sources.push_back({s,{}});identities.push_back(nullptr);info.zones.push_back(std::move(zoneInfo));continue;}
        if(s.path.empty())zoneInfo.error="Keine WAV-Datei geladen. Bitte Audiodatei auswählen.";
        else
        {
            const auto path=std::filesystem::u8path(s.path);std::error_code ec;const auto stamp=std::filesystem::last_write_time(path,ec);const auto size=ec?0:std::filesystem::file_size(path,ec);
            if(ec){category="sampleUnavailable";zoneInfo.error="Sample fehlt oder ist nicht lesbar: "+s.path;}
            else
            {
                auto found=cache.entries.find(waveResourceKey(s.path));
                if(found!=cache.entries.end() && found->second.modified==stamp && found->second.size==size)data=found->second.audio;
                if(data && data->stream && data->stream->failed()){data.reset();cache.entries.erase(waveResourceKey(s.path));}
                {
                    if(!data)
                    {
                        data=waveResourceKey(prepared.path)==waveResourceKey(s.path)?prepared.audio:nullptr;
                        if(!data){if(!cache.streaming)cache.streaming=std::make_shared<StreamingCache>();auto result=readSamplerFile(path,cache.streaming,stop,maxGraphDecodedBytes-bytes);data=std::move(result.audio);if(result.error==MediaError::tooLarge)category="resourceLimit";else if(result.error==MediaError::io)category="sampleUnavailable";zoneInfo.error=std::move(result.message);}
                    }
                    if(data && (data->samples.size()>maxWaveDecodedBytes/sizeof(float) || data->frames!=s.frames || data->sampleRate!=s.sampleRate || data->channels!=s.channels || (!data->stream && data->samples.size()!=data->frames*data->channels)))
                    {zoneInfo.error="Sample wurde geändert. Audiodatei erneut auswählen: "+s.path;data.reset();}
                    if(data && !data->stream && !used.contains(data.get()) && data->samples.size()*sizeof(float)>maxGraphDecodedBytes-bytes)
                    {if(!cache.streaming)cache.streaming=std::make_shared<StreamingCache>();auto alternative=readSamplerFile(path,cache.streaming,stop,maxGraphDecodedBytes-bytes);data=std::move(alternative.audio);zoneInfo.error=std::move(alternative.message);}
                    if(data)
                    {
                        if(!used.contains(data.get()) && data->samples.size()*sizeof(float)>maxGraphDecodedBytes-bytes){category="resourceLimit";zoneInfo.error="Audio-Graph überschreitet 256 MiB PCM";data.reset();}
                        else {cache.entries.insert_or_assign(waveResourceKey(s.path),AssetCache::Entry{stamp,size,data});if(used.insert(data.get()).second)bytes+=data->samples.size()*sizeof(float);}
                    }
                }
            }
        }
        if(!zoneInfo.error.empty())
        {
            graph.readiness.add(track.id,s.id,"sampler",s.path,category,true);
            data.reset();const auto cached=cache.entries.find(waveResourceKey(s.path));
            // Invalid metadata in one zone must not evict a healthy resource
            // already admitted for another zone/clip in this same graph.
            if(cached==cache.entries.end() || !used.contains(cached->second.audio.get()))cache.entries.erase(waveResourceKey(s.path));
        }
        if(data)
        {
            zoneInfo.format=data->format;zoneInfo.sourceBytes=data->sourceBytes;zoneInfo.pcmBytes=data->frames*data->channels*sizeof(float);zoneInfo.streaming=static_cast<bool>(data->stream);zoneInfo.streamResource=data->stream;
            if(data->stream){zoneInfo.peaks=data->preview;if(s.loop && cache.streaming){cache.streaming->warm(*data->stream,s.loopStart,stop);cache.streaming->warm(*data->stream,s.loopEnd-1,stop);}}
            // One pass off the message/audio threads; fixed overview size.
            for(std::uint64_t frame=0;!data->stream && frame<data->frames;++frame)
            {if((frame&4095)==0 && stop.stop_requested())return;auto& peak=zoneInfo.peaks[static_cast<std::size_t>(frame*zoneInfo.peaks.size()/data->frames)];for(std::uint32_t ch=0;ch<data->channels;++ch){const auto x=data->samples[frame*data->channels+ch];peak[0]=std::min(peak[0],x);peak[1]=std::max(peak[1],x);}}
        }
        if(!zoneInfo.error.empty() && graph.warnings.size()<32)graph.warnings.push_back(track.name+": "+zoneInfo.error);
        if(data && instrumentUsed.insert(data.get()).second)info.decodedBytes+=data->samples.size()*sizeof(float);
        identities.push_back(data.get());sources.push_back({s,data});
        if(info.peaks==decltype(info.peaks){})info.peaks=zoneInfo.peaks;
        if(!zoneInfo.error.empty() && info.error.empty())info.error=zoneInfo.error;
        info.zones.push_back(std::move(zoneInfo));
        }
        auto& old=cache.samplers[track.id];auto runtime=old.sources==identities && old.state==settings?old.runtime.lock():nullptr;
        if(!runtime){runtime=std::make_shared<SamplerSynth>(std::move(sources),settings);old={settings,std::move(identities),runtime};}
        graph.tracks[t].instrument=std::move(runtime);graph.samplers.push_back(std::move(info));
    }
    std::erase_if(cache.samplers,[&](const auto& r){return std::none_of(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return t.id==r.first && t.instrument.kind==model::InstrumentKind::sampler;});});
}
}
