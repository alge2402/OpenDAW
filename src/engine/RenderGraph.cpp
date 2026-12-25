#include <opendaw/engine/RenderGraph.h>
#include <algorithm>
#include <unordered_set>
#include <set>
#include <tuple>
#include "GraphMidi.h"
#include "GraphInstruments.h"
#include "GraphSamplers.h"
#include "GraphSession.h"
#include <opendaw/model/PatternPlayback.h>
#include <opendaw/model/MidiPitch.h>

namespace opendaw::engine
{
std::array<float,2> panGains(double volume,double pan) noexcept
{
    return {static_cast<float>(volume*(pan>0?1-pan:1)),static_cast<float>(volume*(pan<0?1+pan:1))};
}
GraphResult buildRenderGraph(const model::ProjectState& original,std::uint64_t revision,AssetCache& cache,std::stop_token stop,PreparedAsset prepared)
{
    try
    {
        if(prepared.resetProjectAssets)
        {
            cache.entries.clear();cache.fonts.clear();cache.runtimes.clear();cache.samplers.clear();prepared.reloadFonts=true;
        }
        if(prepared.reloadFonts){cache.fonts.clear();cache.runtimes.clear();}
        if(prepared.resetSamplerTrack)cache.samplers.erase(prepared.resetSamplerTrack);
        model::PatternExpansion expanded;
        if(!original.patterns.empty() || model::instanceCount(original)){expanded=model::expandPatterns(original);if(!expanded.project)return {nullptr,expanded.error};}
        const auto& source=expanded.project?*expanded.project:original;
        if(!model::validProject(source))
        {
            const bool missingFont=std::any_of(source.tracks.begin(),source.tracks.end(),[&](const auto& t){return t.instrument.kind==model::InstrumentKind::soundFont && std::none_of(source.soundFonts.begin(),source.soundFonts.end(),[&](const auto& f){return f.id==t.instrument.soundFontId;});});
            return {nullptr,"Ungültiger Song für Audio-Graph",missingFont?"fontReferenceMissing":"graphBuild"};
        }
        std::optional<model::ProjectState> clusterProjection;
        if(std::any_of(source.tracks.begin(),source.tracks.end(),[](const auto& t){return t.kind==model::TrackKind::clusterHost || t.clusterPlayback.rendered.has_value();}))
        {
            clusterProjection=source;std::set<model::ObjectId> external;
            for(auto& t:clusterProjection->tracks)
            {
                const auto root=std::find_if(source.tracks.begin(),source.tracks.end(),[&](const auto& r){return r.id==t.clusterHostId && r.kind==model::TrackKind::clusterHost;});
                // External audio/DSP is removed from this projection, while
                // user mixer values and curves still drive the published UI.
                // clusterExternal gates local mixing independently below.
                if(root!=source.tracks.end()){external.insert(t.id);t.clips.clear();t.audioClips.clear();t.instances.clear();t.instrument={};t.effects.clear();}
                if(t.clusterPlayback.rendered)
                {
                    const auto& r=*t.clusterPlayback.rendered;model::AudioClip clip;clip.id=r.id;clip.name="Cluster render";clip.sourcePath=r.path;clip.sourceFrames=r.frames;clip.sourceSampleRate=r.sampleRate;clip.sourceChannels=r.channels;clip.enabled=t.kind==model::TrackKind::clusterHost && t.clusterPlayback.mode==model::ClusterPlaybackMode::render && !r.stale;
                    const auto ticks=model::audioDurationTicks(source,{},r.frames,r.sampleRate);if(ticks){clip.lengthTicks=*ticks;t.audioClips.push_back(std::move(clip));}
                }
            }
            std::erase_if(clusterProjection->plugins,[&](const auto& p){return external.contains(p.channel);});
        }
        const auto& project=clusterProjection?*clusterProjection:source;
        auto graph=std::make_unique<RenderGraph>();graph->revision=revision;graph->tempo=project.tempoBpm;graph->songRegion=model::effectiveSongRegion(project);graph->keyboard=project.keyboard;graph->arranger=project.arranger;
        // The transport displays the content end as OUT when no region was saved.
        graph->hasOutMarker=graph->songRegion.out>graph->songRegion.in;
        std::uint64_t arrangerHash=1469598103934665603ull;auto mixArranger=[&](std::uint64_t n){arrangerHash^=n;arrangerHash*=1099511628211ull;};
        for(auto c:project.arranger.style.id)mixArranger(static_cast<unsigned char>(c));
        for(const auto& part:project.arranger.style.parts){mixArranger(unsigned(part.role));mixArranger(part.channel);mixArranger(part.registerRoot);mixArranger(part.low);mixArranger(part.high);}
        for(const auto& section:project.arranger.style.sections){mixArranger(section.bars);for(const auto& e:section.events){mixArranger(e.part);mixArranger(e.tick);mixArranger(e.length);mixArranger(e.degree);mixArranger(e.octave);mixArranger(e.velocity);}}
        for(const auto& part:project.arranger.style.parts)for(auto n:part.drumMap)mixArranger(std::uint64_t(n+1));
        for(const auto& section:project.arranger.style.sections){mixArranger(section.quantization);mixArranger(section.transition);mixArranger(section.next+1);for(const auto& p:section.parts){mixArranger(p.enabled);mixArranger(p.target+1);mixArranger(p.velocityPercent);mixArranger(p.channel);}for(const auto& e:section.events)mixArranger(e.chromatic);}
        graph->arrangerFingerprint=arrangerHash;
        arrangerHash=1469598103934665603ull;mixArranger(project.arranger.style.parts.size());
        for(std::size_t n=0;n<project.arranger.style.parts.size();++n){mixArranger(project.arranger.parts[n].trackId);mixArranger(unsigned(project.arranger.style.parts[n].role));}
        graph->arrangerRoutingFingerprint=arrangerHash;
        graph->masterMode=project.master.automationMode;graph->masterVolume=project.master.volume;graph->masterPan=project.master.pan;graph->automation=project.master.automation;
        // Only this mixer selects its local strips and whole returned buses.
        // Old projects can contain Solo on a shadow of a worker-owned strip.
        const auto selected=[](const auto& track){return !track.clusterHostId && track.mixer.solo;};
        const auto solo=std::any_of(project.tracks.begin(),project.tracks.end(),selected);
        // Explicit reloads invalidate the shared WAV entry before any clip or
        // sampler acquires it, so all users still share one prepared resource.
        for(const auto& t:project.tracks)if(t.instrument.kind==model::InstrumentKind::sampler)
        {
            const auto old=cache.samplers.find(t.id);if(old==cache.samplers.end())continue;
            const auto& s=t.instrument.sampler;if(old->second.state.loadSerial!=s.loadSerial)cache.entries.erase(waveResourceKey(s.path));
            for(const auto& z:s.zones){const auto& previous=old->second.state.zones;const auto at=std::find_if(previous.begin(),previous.end(),[&](const auto& x){return x.id==z.id;});if(at!=previous.end() && at->loadSerial!=z.loadSerial)cache.entries.erase(waveResourceKey(z.path));}
        }
        std::unordered_set<const WaveData*> used;std::unordered_set<std::string> paths;std::size_t bytes=0;
        for(const auto& t:project.tracks){for(const auto& c:t.audioClips)paths.insert(waveResourceKey(c.sourcePath));if(t.instrument.kind==model::InstrumentKind::sampler && !model::samplerHasMapping(t.instrument.sampler) && !t.instrument.sampler.path.empty())paths.insert(waveResourceKey(t.instrument.sampler.path));if(t.instrument.kind==model::InstrumentKind::sampler)for(const auto& z:t.instrument.sampler.zones)if(z.enabled && !z.path.empty())paths.insert(waveResourceKey(z.path));}
        std::erase_if(cache.entries,[&](const auto& e){return !paths.contains(e.first);});
        for(std::size_t t=0;t<project.tracks.size();++t)
        {
            if(stop.stop_requested())return {nullptr,"Audio-Graph-Aufbau abgebrochen"};
            const auto& track=project.tracks[t];bool audible=selected(track);
            std::vector<std::size_t> soloPeers;
            for(std::size_t n=0;n<project.tracks.size();++n)if(model::trackDescendsFrom(project,track.id,project.tracks[n].id) || model::trackDescendsFrom(project,project.tracks[n].id,track.id)){soloPeers.push_back(n);audible|=selected(project.tracks[n]);}
            const bool soloMuted=solo && !audible;const auto gains=panGains(track.mixer.mute || soloMuted?0:track.mixer.volume,track.mixer.pan);
            graph->tracks.push_back({gains[0],gains[1],track.id,{},track.instrument});
            graph->tracks.back().midiTranspose=model::effectiveMidiTranspose(project,track);
            graph->tracks.back().submix=track.kind==model::TrackKind::submix;graph->tracks.back().soloPeers=std::move(soloPeers);
            graph->tracks.back().clusterGain=track.clusterMaster.worker && !track.clusterMaster.id.empty();
            graph->tracks.back().workerReturn=graph->tracks.back().clusterGain && track.clusterPlayback.mode!=model::ClusterPlaybackMode::disabled;
            graph->tracks.back().clusterProxy=track.kind==model::TrackKind::clusterHost;
            graph->tracks.back().clusterLive=track.kind==model::TrackKind::clusterHost && track.clusterPlayback.mode==model::ClusterPlaybackMode::live;
            graph->tracks.back().clusterExternal=clusterProjection && std::any_of(source.tracks.begin(),source.tracks.end(),[&](const auto& root){return root.id==track.clusterHostId && root.kind==model::TrackKind::clusterHost;});
            if(graph->tracks.back().clusterLive)graph->clusterLiveTracks.push_back(track.id);
            if(track.submixId)graph->tracks.back().output=static_cast<std::size_t>(std::find_if(project.tracks.begin(),project.tracks.end(),[&](const auto& g){return g.id==track.submixId;})-project.tracks.begin());
            graph->tracks.back().midiInput=track.kind==model::TrackKind::midi;
            for(const auto& root:source.tracks)if(root.clusterPlayback.mode==model::ClusterPlaybackMode::live && (track.clusterHostId==root.id || root.clusterMaster.worker && !root.clusterMaster.id.empty() && model::trackDescendsFrom(source,track.id,root.id)))graph->tracks.back().clusterOwner=root.id;
            graph->tracks.back().base=track.mixer;graph->tracks.back().base.solo=selected(track);graph->tracks.back().automation=track.automation;graph->tracks.back().mode=track.automationMode;graph->tracks.back().soloMuted=soloMuted;
            for(const auto& stored:track.clips)
            {
                const auto window=(stored.sourceOffsetTicks || stored.contentLengthTicks)?std::optional<model::MidiClip>(model::visibleMidiClip(stored)):std::nullopt;const auto& clip=window?*window:stored;
                const auto start=*model::toTicks(clip.position,project.timeSignature);
                for(const auto& note:clip.notes)
                {
                    const auto pitch=model::transposedMidiPitch(note.pitch,graph->tracks.back().midiTranspose);
                    if(pitch>=0)graph->notes.push_back({note.id,start+note.startTick,start+note.startTick+note.lengthTicks,static_cast<std::uint16_t>(t),
                        static_cast<std::uint8_t>(pitch),static_cast<std::uint8_t>(note.velocity),static_cast<std::uint8_t>(note.channel),note.onOrder,note.offOrder,static_cast<std::uint8_t>(note.releaseVelocity),note.zeroVelocityOff});
                }
            }
            for(const auto& clip:track.audioClips)
            {
                AudioClipInfo info;info.clipId=clip.id;const char* category="audioInvalid";
                const auto path=std::filesystem::u8path(clip.sourcePath);std::error_code ec;
                const auto modified=std::filesystem::last_write_time(path,ec);const auto fileSize=ec?0:std::filesystem::file_size(path,ec);
                std::shared_ptr<const WaveData> data;
                if(ec){category="audioUnavailable";info.error="Audioquelle fehlt oder ist nicht lesbar: "+clip.sourcePath;}
                else
                {
                    auto found=cache.entries.find(waveResourceKey(clip.sourcePath));
                    if(found!=cache.entries.end() && found->second.modified==modified && found->second.size==fileSize)data=found->second.audio;
                    if(waveResourceKey(prepared.path)==waveResourceKey(clip.sourcePath) && prepared.audio)data=prepared.audio;
                    if(data && !data->stream && data->samples.size()!=data->frames*data->channels)data.reset();
                    if(data && data->stream && data->stream->failed())data.reset();
                    if(!data)
                    {
                        data=waveResourceKey(prepared.path)==waveResourceKey(clip.sourcePath)?prepared.audio:nullptr;
                        if(data && !data->stream && data->samples.size()!=data->frames*data->channels)data.reset();
                        if(!data)
                        {
                            if(!cache.streaming)cache.streaming=std::make_shared<StreamingCache>();
                            auto decoded=readSamplerFile(path,cache.streaming,stop,maxGraphDecodedBytes-bytes);data=std::move(decoded.audio);if(decoded.error==MediaError::tooLarge)category="resourceLimit";else if(decoded.error==MediaError::io)category="audioUnavailable";info.error=std::move(decoded.message);
                        }
                    }
                    if(data && (data->frames!=clip.sourceFrames || data->sampleRate!=clip.sourceSampleRate || data->channels!=clip.sourceChannels))
                    {data.reset();info.error="Audioquelle wurde geändert; passende Datei neu zuordnen: "+clip.sourcePath;}
                    if(data && !used.contains(data.get()) && data->samples.size()*sizeof(float)>maxGraphDecodedBytes-bytes)
                    {category="resourceLimit";data.reset();info.error="PCM-Speicherbudget erschöpft";}
                    if(data)cache.entries.insert_or_assign(waveResourceKey(clip.sourcePath),AssetCache::Entry{modified,fileSize,data});
                }
                if(data)
                {
                    if(used.insert(data.get()).second)bytes+=data->samples.size()*sizeof(float);
                    info.format=data->format;info.streaming=static_cast<bool>(data->stream);info.streamResource=data->stream;
                    for(std::size_t n=0;n<512;++n)info.peaks[512+n]=data->preview[n];
                    for(std::size_t n=512;n-->1;)info.peaks[n]={std::min(info.peaks[n*2][0],info.peaks[n*2+1][0]),std::max(info.peaks[n*2][1],info.peaks[n*2+1][1])};
                    if(clip.enabled)
                    {
                        const auto start=*model::toTicks(clip.position,project.timeSignature);
                        graph->audio.push_back({clip.id,start,start+clip.lengthTicks,static_cast<std::uint16_t>(t),data,clip.sourceOffsetFrames,model::audioClipFrames(clip),static_cast<float>(clip.gain)});
                        if(data->stream && cache.streaming)cache.streaming->warm(*data->stream,clip.sourceOffsetFrames,stop);
                    }
                }
                else
                {
                    graph->readiness.add(track.id,clip.id,"audio",clip.sourcePath,category,true);
                    // Do not retain uncounted PCM for missing/invalid sources.
                    // Another healthy clip sharing this entry may already use it.
                    const auto cached=cache.entries.find(waveResourceKey(clip.sourcePath));
                    if(cached!=cache.entries.end() && !used.contains(cached->second.audio.get()))cache.entries.erase(cached);
                    if(!info.error.empty() && graph->warnings.size()<32)graph->warnings.push_back(track.name+": "+info.error);
                }
                graph->audioClips.push_back(std::move(info));
            }
        }
        std::vector<std::pair<std::size_t,std::size_t>> depths;
        for(std::size_t i=0;i<project.tracks.size();++i)
        {
            std::size_t depth{};auto parent=project.tracks[i].submixId;
            while(parent){++depth;const auto at=std::find_if(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return t.id==parent;});parent=at->submixId;}
            depths.emplace_back(depth,i);
        }
        std::stable_sort(depths.begin(),depths.end(),[](const auto& a,const auto& b){return a.first>b.first;});
        for(const auto& d:depths)graph->mixerOrder.push_back(d.second);
        compileInstruments(*graph,project,cache,prepared.reloadFonts);
        compileSamplers(*graph,project,cache,used,bytes,stop,prepared);
        std::erase_if(cache.entries,[&](const auto& e){return !paths.contains(e.first);});
        std::sort(graph->notes.begin(),graph->notes.end(),[](const auto& a,const auto& b){return std::tie(a.start,a.id)<std::tie(b.start,b.id);});
        graph->notesById.reserve(graph->notes.size());
        for(std::size_t i=0;i<graph->notes.size();++i)graph->notesById.push_back(static_cast<std::uint32_t>(i));
        std::sort(graph->notesById.begin(),graph->notesById.end(),[&](auto a,auto b){return graph->notes[a].id<graph->notes[b].id;});
        graph->events.reserve(graph->notes.size()*2);
        compileMidiGraph(*graph,project);
        while(graph->treeLeaves<graph->notes.size())graph->treeLeaves*=2;
        graph->maxEnds.assign(graph->treeLeaves*2,0);
        for(std::size_t i=0;i<graph->notes.size();++i)graph->maxEnds[graph->treeLeaves+i]=graph->notes[i].chaseEnd;
        for(std::size_t i=graph->treeLeaves;i-->1;)graph->maxEnds[i]=std::max(graph->maxEnds[i*2],graph->maxEnds[i*2+1]);
        if(graph->songRegion.loop)for(auto& region:graph->audio)if(region.audio->stream && graph->songRegion.in>=region.start && graph->songRegion.in<region.end)
        {
            const auto frame=region.offsetFrames+static_cast<std::uint64_t>(std::max(0.0,(graphTickSeconds(*graph,double(graph->songRegion.in))-graphTickSeconds(*graph,double(region.start)))*region.audio->sampleRate));
            region.loopStartFrames=frame;region.loopEndFrames=region.offsetFrames+static_cast<std::uint64_t>(std::max(0.0,(graphTickSeconds(*graph,double(graph->songRegion.out))-graphTickSeconds(*graph,double(region.start)))*region.audio->sampleRate));
            if(!region.audio->stream->warmRange(frame,std::min(region.offsetFrames+region.lengthFrames-1,frame+2*streamBlockFrames),stop))return {nullptr,"Loop-IN konnte nicht vorgeladen werden"};
        }
        compileSession(*graph,original);
        return {std::move(graph),{}};
    }
    catch(const std::bad_alloc&){return {nullptr,"Nicht genug Speicher für Audio-Graph","resourceLimit"};}
    catch(const std::exception& e){return {nullptr,e.what()};}
    catch(...){return {nullptr,"Audio-Graph konnte nicht vorbereitet werden"};}
}
}
