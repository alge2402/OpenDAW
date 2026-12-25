#include <opendaw/engine/AudioExport.h>
#include "AudioFileEncoder.h"
#include <set>
#include <iomanip>
#include <sstream>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif
namespace opendaw::engine
{
namespace
{
class ExportWriter final
{
public:
    ~ExportWriter(){encoder_.reset();if(file_)std::fclose(file_);if(!staging_.empty()){std::error_code ec;std::filesystem::remove(staging_,ec);}}
    bool open(const AudioExportOptions& options,const model::SongMetadata& metadata,std::uint64_t frames)
    {
        destination_=options.path;std::error_code ec;if(std::filesystem::exists(destination_,ec) || ec)return false;
        staging_=destination_.parent_path()/(".opendaw-export-"+diagnostics::newOperationId()+".tmp");
#ifdef _WIN32
        file_=_wfopen(staging_.c_str(),L"wbx");
#else
        file_=std::fopen(staging_.c_str(),"wbx");
#endif
        if(!file_){staging_.clear();return false;}
        output_=fileEncoderOutput(file_);encoder_=makeAudioFileEncoder(*output_,options,metadata,frames);return bool(encoder_);
    }
    bool write(const float* l,const float* r,int n,AudioExportResult& result){return encoder_->write(l,r,n,result);}
    bool finish(AudioExportResult& result)
    {
        if(!encoder_->finish(result))return false;encoder_.reset();
        const bool flushed=std::fflush(file_)==0;const bool closed=std::fclose(file_)==0;file_=nullptr;if(!flushed || !closed)return false;
#ifdef _WIN32
        if(!MoveFileExW(staging_.c_str(),destination_.c_str(),MOVEFILE_WRITE_THROUGH))return false;
#else
        if(::link(staging_.c_str(),destination_.c_str())!=0)return false;
        if(::unlink(staging_.c_str())!=0)return false;
#endif
        staging_.clear();return true;
    }
private:std::FILE* file_{};std::filesystem::path staging_,destination_;std::unique_ptr<EncoderOutput> output_;std::unique_ptr<AudioFileEncoder> encoder_;
};
bool validOptions(const AudioExportOptions& o)
{
    if((o.sampleRate!=44100 && o.sampleRate!=48000 && o.sampleRate!=96000) || o.channels<1 || o.channels>2 || o.flacCompression>8 || o.mp3VbrQuality>9)return false;
    if(o.encoding!=WaveEncoding::pcm16 && o.encoding!=WaveEncoding::pcm24 && o.encoding!=WaveEncoding::float32)return false;
    switch(o.format)
    {
        case AudioExportFormat::wave:return true;
        case AudioExportFormat::flac:return o.encoding!=WaveEncoding::float32;
        case AudioExportFormat::mp3:return o.channels==2 && o.sampleRate<=48000 && (o.mp3Bitrate==128 || o.mp3Bitrate==192 || o.mp3Bitrate==256 || o.mp3Bitrate==320);
    }
    return false;
}
void restrictPath(const AudioExportOptions& options)
{
    if(options.directoryAccess){if(!options.directoryAccess->allows(options.path))throw std::runtime_error("Ordnerfreigabe widerrufen oder Exportpfad unzulässig");return;}
    if(options.allowedDirectory.empty())return;
    std::error_code ec;const auto root=std::filesystem::canonical(options.allowedDirectory,ec);if(ec)throw std::runtime_error("Freigegebener Ordner nicht verfügbar");
    const auto path=std::filesystem::weakly_canonical(options.path,ec);if(ec)throw std::runtime_error("Exportpfad nicht auflösbar");
    const auto relative=path.lexically_relative(root);if(relative.empty() || relative=="." || *relative.begin()=="..")throw std::runtime_error("Exportpfad außerhalb des freigegebenen Ordners");
}
bool exportableStem(const model::ProjectState& project,const model::Track& track)
{
    if(track.kind==model::TrackKind::clusterHost)
        return track.clusterPlayback.mode==model::ClusterPlaybackMode::render &&
               track.clusterPlayback.rendered && !track.clusterPlayback.rendered->stale;
    return !track.clusterHostId || std::none_of(project.tracks.begin(),project.tracks.end(),[&](const auto& host)
    {return host.id==track.clusterHostId && !host.clusterMaster.id.empty();});
}
void isolateStem(model::ProjectState& project,model::ObjectId target,const AudioExportOptions& options)
{
    const auto soloed=[](const auto& t){return !t.clusterHostId && t.mixer.solo;};
    const bool solo=std::any_of(project.tracks.begin(),project.tracks.end(),soloed);
    const auto original=project.tracks;const auto originalProject=project;
    const auto selected=std::find_if(original.begin(),original.end(),[&](const auto& t){return t.id==target;});
    const bool group=selected!=original.end() && selected->kind==model::TrackKind::submix;
    const auto kept=[&](model::ObjectId id){for(const auto& t:original)if(t.id==id)return t.id==target || (group && model::trackDescendsFrom(originalProject,t.id,target));return false;};
    const auto audible=[&](const model::Track& t){bool result=soloed(t);for(const auto& peer:original)if(model::trackDescendsFrom(originalProject,t.id,peer.id) || model::trackDescendsFrom(originalProject,peer.id,t.id))result|=soloed(peer);return !solo || result;};
    for(auto& track:project.tracks)
    {
        if(track.kind==model::TrackKind::clusterHost && track.id!=target)
        {
            track.clusterPlayback={};
            track.mixer.solo=false;
            continue;
        }
        if(!kept(track.id)){track.clips.clear();track.audioClips.clear();track.instrument={};track.effects.clear();track.automation={};track.automationMode=model::AutomationMode::off;track.mixer={1,0,true,false};}
        else
        {
            const bool excluded=options.respectMuteSolo && !audible(track);
            track.mixer.solo=false;
            if(options.stemProcessing==StemProcessing::dry){const bool mute=options.respectMuteSolo && track.mixer.mute;track.mixer={1,0,mute,false};track.effects.clear();track.automation={};track.automationMode=model::AutomationMode::off;}
            if(!options.respectMuteSolo){track.mixer.mute=false;track.automation[2].enabled=false;}
            if(excluded){track.mixer.mute=true;track.automation[2].enabled=false;}
            // Individual stems are post-track/pre-group. Group stems contain their children and bus FX.
            if(!group || track.id==target)track.submixId=0;
        }
    }
    // Keep pattern carriers/instances: a group pattern can route another lane to
    // this stem. Strip only non-target lane events, never its carrier timeline.
    for(auto& pattern:project.patterns)for(auto& lane:pattern.lanes)if(!kept(lane.trackId)){lane.sequence.notes.clear();lane.sequence.events.clear();}
    const bool master=options.stemProcessing==StemProcessing::master;
    if(!master){project.master.volume=1;project.master.pan=0;project.master.effects.clear();project.master.automation={};project.master.automationMode=model::AutomationMode::off;}
    std::erase_if(project.plugins,[&](const auto& p){return p.channel==0?!master:!kept(p.channel) || (!p.instrument && options.stemProcessing==StemProcessing::dry);});
    std::erase_if(project.soundFonts,[&](const auto& font){return std::none_of(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return kept(t.id) && t.instrument.kind==model::InstrumentKind::soundFont && t.instrument.soundFontId==font.id;});});
}

}
model::ProjectState clusterProcessingProject(const model::ProjectState& source,model::ObjectId target,bool preBus)
{
    const bool hasSolo=std::any_of(source.tracks.begin(),source.tracks.end(),[](const auto& t){return t.mixer.solo;});
    const bool soloAudible=!hasSolo || std::any_of(source.tracks.begin(),source.tracks.end(),[&](const auto& t){return t.mixer.solo && (t.id==target || model::trackDescendsFrom(source,t.id,target) || model::trackDescendsFrom(source,target,t.id));});
    auto project=source;AudioExportOptions options;options.respectMuteSolo=true;isolateStem(project,target,options);
    // The worker master is a distinct gain/automation stage before the network
    // return. Native master plugin hosting retains the existing stem policy.
    project.master=source.master;
    project.keyboard={};project.arranger={};project.songRegion={};project.songMetadata={};project.name="Cluster";
    // This is a private DSP projection, not a mutation of the worker project.
    // Silent unrelated lanes still consume a complete per-sample mixer pass;
    // four cluster sessions must not each process the entire worker song.
    std::erase_if(project.tracks,[&](const auto& t){return t.id!=target && !model::trackDescendsFrom(source,t.id,target);});
    project.patterns.clear();project.groups.clear();project.scenes.clear();project.markers.clear();project.midiImports.clear();
    for(auto& t:project.tracks)
    {
        t.clusterPlayback={};t.instances.clear();
        if(t.id==target && preBus){t.mixer={};t.mixer.mute=!soloAudible;t.automation={};} // Bus curves are applied at master; worker Solo remains an owner-side DSP gate.
    }
    return project;
}
static AudioExportResult renderAudio(const model::ProjectState& source,const AudioExportOptions& options,PluginFactory* plugins,std::stop_token stop,std::function<void(std::uint64_t,std::uint64_t)> progress,StreamingConfig config,model::ObjectId stem=0,
                                     unsigned dspWorkers=0, AudioEngine::DspTestSources dspSources=AudioEngine::DspTestSources::residentAudio,
                                     const std::function<void(unsigned)>& dspReady={})
{
    AudioExportResult result;
    try
    {
        if(diagnostics::isRealtimeThread())throw std::runtime_error("Audioexport im Audiocallback abgewiesen");
        if(!model::validProject(source) || options.path.empty() || (options.sampleRate!=44100 && options.sampleRate!=48000 && options.sampleRate!=96000)
           || !std::isfinite(options.tailSeconds) || options.tailSeconds<0 || options.tailSeconds>60
           || (options.encoding!=WaveEncoding::pcm16 && options.encoding!=WaveEncoding::pcm24 && options.encoding!=WaveEncoding::float32))throw std::runtime_error("Ungültige Exportoptionen");
        if(!validOptions(options))throw std::runtime_error("Ungültige Format-, Kanal-, Bitraten- oder Kompressionsoptionen");
        result.failure="destination_denied";
        restrictPath(options);
        result.failure="empty_or_unsupported_range";
        const auto range=options.region?model::effectiveSongRegion(source):model::SongRegion{0,model::songContentEnd(source),false};
        if(range.out<=range.in)throw std::runtime_error("Exportbereich ist leer; zuerst Songinhalt oder IN/OUT festlegen");
        const auto startFrame=static_cast<std::uint64_t>(std::llround(model::tickToSeconds(source,double(range.in))*options.sampleRate));
        const auto endFrame=static_cast<std::uint64_t>(std::llround(model::tickToSeconds(source,double(range.out))*options.sampleRate));
        const auto selected=endFrame-startFrame;
        const auto tail=static_cast<std::uint64_t>(std::llround(options.tailSeconds*options.sampleRate));
        if(!selected || selected+tail>(std::numeric_limits<std::uint32_t>::max()-58)/8)throw std::runtime_error("WAV-Export zu lang (RIFF-Grenze 4 GiB)");
        if(stop.stop_requested()){result.cancelled=true;result.message="Export abgebrochen";return result;}
        result.failure="graph_preparation_failed";
        auto project=source;project.songRegion={};if(stem)isolateStem(project,stem,options);
        // Remove future starts outside OUT while allowing already active voices/effects to decay in explicit tail.
        // A bounded gate in AudioEngine ends source events at OUT (see setOfflineEnd).
        auto audio=std::make_unique<AudioEngine>(config);
        if(dspWorkers && !audio->configureDspTestWorkers(dspWorkers,dspSources))
            throw std::runtime_error("DSP-Testpool konnte nicht gestartet werden");
        if(!audio->prepare(options.sampleRate))throw std::runtime_error("Offline-Engine konnte nicht vorbereitet werden");
        AssetCache cache;cache.streaming=audio->streamingCache();
        auto built=[&]
        {
            model::DirectoryAccess::Scope sources(options.sourceDirectoryAccess?
                options.sourceDirectoryAccess:model::DirectoryAccess::current());
            return buildRenderGraph(project,1,cache,stop);
        }();
        if(!built.graph)throw std::runtime_error(built.error.empty()?"Rendergraph nicht verfügbar":built.error);
        compilePlugins(*built.graph,project,plugins,options.sampleRate,stop);
        // One typed readiness policy for live and export; UI text is not a contract.
        if(!built.graph->readiness.ready())
        {result.failure=built.graph->readiness.failure;throw std::runtime_error("Export abgewiesen: "+built.graph->readiness.failure);}
        std::string fontNotices;
        for(const auto& font:built.graph->fonts)if(!font.warnings.empty() && fontNotices.empty())fontNotices=font.name+": "+font.warnings.front();
        const auto latency=built.graph->pluginLatency;
        if(!audio->installOfflineGraph(std::move(built.graph)))throw std::runtime_error("Offline-Graph nicht installiert");
        if (!dspWorkers && options.offlineDsp.mode != DspMode::serial &&
            !audio->configureOfflineDsp(options.offlineDsp, options.dspCategories, offlineDspBlockFrames, stop))
        {
            result.failure="dsp_configuration_failed";
            throw std::runtime_error("DSP-Worker konnten für den Offline-Export nicht gestartet werden");
        }
        const auto effectiveWorkers=audio->dspStatus().effectiveWorkers;
        if (dspReady) dspReady(effectiveWorkers);
        if (options.offlineDsp.mode != DspMode::serial)
            diagnostics::record("audio","DSP_OFFLINE_APPLIED",std::to_string(effectiveWorkers));
        audio->setOfflineEnd(range.out);(void)audio->seek(0);audio->setPlaying(true);audio->render(nullptr,nullptr,0);
        result.failure="destination_exists_or_unwritable";
        ExportWriter writer;if(!writer.open(options,source.songMetadata,selected+tail))throw std::runtime_error("Zieldatei existiert oder kann nicht exklusiv geschrieben werden");
        std::array<float,256> l{},r{};std::uint64_t done=0,processed=0,skip=startFrame+static_cast<std::uint64_t>(latency);
        const auto started=std::chrono::steady_clock::now();const auto total=selected+tail,processingFrames=skip+total;
        result.failure="render_or_streaming_failed";
        while(done<total)
        {
            if(stop.stop_requested() || options.directoryAccess && !options.directoryAccess->active()){result.cancelled=true;result.message="Export abgebrochen; keine fertige Datei angelegt";return result;}
            const auto count=static_cast<int>(std::min<std::uint64_t>(offlineDspBlockFrames,skip?skip:total-done));
            if(!audio->warmOfflineBlock(count,stop)){if(stop.stop_requested()){result.cancelled=true;result.message="Export abgebrochen";return result;}throw std::runtime_error("Streaming-Seite konnte nicht vorbereitet werden");}
            const auto before=audio->samplerStreamingStats();audio->render(l.data(),r.data(),count);const auto after=audio->samplerStreamingStats();
            if (stop.stop_requested())
            {
                result.cancelled=true;
                result.message="Export abgebrochen";
                return result;
            }
            if (dspWorkers || options.offlineDsp.mode != DspMode::serial)
            {
                const auto dsp=audio->dspTestStats();
                if (dsp.misses || dsp.droppedFrames || dsp.blockedFrames)
                {
                    result.failure="dsp_deadline";
                    throw std::runtime_error("DSP-Deadline beim Offline-Export verfehlt");
                }
            }
            if(!audio->offlinePluginsHealthy() || audio->telemetry().fault!=RenderFault::none || after.underruns!=before.underruns || after.decodeErrors)throw std::runtime_error("Export gestoppt: Render-/Streamingfehler");
            if(skip)skip-=count;
            else{if(!writer.write(l.data(),r.data(),count,result)){result.failure="encoder_write_failed";throw std::runtime_error("Audioencoder-/Schreibfehler");}done+=count;}
            processed+=count;if(progress)progress(processed,processingFrames);
            if(options.realtimePacing)std::this_thread::sleep_until(started+std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(processed/double(options.sampleRate))));
        }
        if(stop.stop_requested()){result.cancelled=true;result.message="Export abgebrochen";return result;}
        if (done != total || processed != processingFrames)
            throw std::runtime_error("Offline-Export hat den vereinbarten Bereich nicht vollständig verarbeitet");
        result.failure="destination_publication_failed";
        restrictPath(options);auto publication=model::DirectoryAccess::publication(options.path);
        if(!writer.finish(result))throw std::runtime_error("Audiodatei konnte nicht abgeschlossen werden; Ziel wurde nicht überschrieben");
        result.ok=true;result.failure.clear();result.frames=total;result.message=std::string(options.format==AudioExportFormat::wave?"WAV":options.format==AudioExportFormat::flac?"FLAC":"MP3")+"-Export abgeschlossen"+(fontNotices.empty()?std::string{}:" | SoundFont-Hinweis: "+fontNotices);
        const auto basename=options.path.filename().u8string();result.files.emplace_back(basename.begin(),basename.end());
        if(options.format==AudioExportFormat::wave && (!source.songMetadata.albumArtist.empty() || !source.songMetadata.discNumber.empty() || !source.songMetadata.composer.empty() || !source.songMetadata.isrc.empty() || source.songMetadata.cover))result.message+=" | WAV: Albumkünstler, Disc, Komponist, ISRC und Cover bleiben im Projekt; keine RIFF-INFO-Zuordnung.";
    }
    catch(const std::exception& e){result.cancelled=stop.stop_requested() || options.directoryAccess && !options.directoryAccess->active();result.message=result.cancelled?"Export wegen Abbruch oder widerrufener Ordnerfreigabe beendet":e.what();}
    catch(...){result.cancelled=stop.stop_requested() || options.directoryAccess && !options.directoryAccess->active();result.message=result.cancelled?"Export wegen Abbruch oder widerrufener Ordnerfreigabe beendet":"Unbekannter Exportfehler";}
    return result;
}
AudioExportResult exportAudioDspTest(const model::ProjectState& source, const AudioExportOptions& options,
                                    PluginFactory* plugins, unsigned workers, AudioEngine::DspTestSources sources)
{
    model::DirectoryAccess::Scope access(options.directoryAccess);
    if(options.stems)
    {
        AudioExportResult result;
        result.failure="unsupported_dsp_test_export";
        result.message="DSP-Testexport unterstützt eine einzelne Ausgabedatei";
        return result;
    }
    return renderAudio(source,options,plugins,{}, {},defaultStreamingConfig(),0,workers,sources);
}
AudioExportResult exportAudio(const model::ProjectState& source,const AudioExportOptions& options,PluginFactory* plugins,std::stop_token stop,std::function<void(std::uint64_t,std::uint64_t)> progress,StreamingConfig config,std::function<void(unsigned)> dspReady)
{
    model::DirectoryAccess::Scope access(options.directoryAccess);
    if(!options.stems)return renderAudio(source,options,plugins,stop,std::move(progress),config,0,0,
        AudioEngine::DspTestSources::residentAudio,dspReady);
    AudioExportResult result;
    struct Staging {std::filesystem::path path;~Staging(){if(!path.empty()){if(auto access=model::DirectoryAccess::current())access->releaseOwnedDirectory(path);std::error_code ec;std::filesystem::remove_all(path,ec);}}} staging;
    try
    {
        if(diagnostics::isRealtimeThread() || !model::validProject(source) || !validOptions(options) || options.path.empty() || options.path.filename().empty())throw std::runtime_error("Ungültiger Stem-Export");
        if(options.stemProcessing!=StemProcessing::dry && options.stemProcessing!=StemProcessing::track && options.stemProcessing!=StemProcessing::master)throw std::runtime_error("Unbekannte Stem-Bearbeitung");
        result.failure="destination_denied";
        restrictPath(options);result.failure="invalid_stem_selection";std::set<model::ObjectId> ids;std::vector<const model::Track*> selected;
        if(options.tracks.empty())
        {
            for(const auto& track:source.tracks)
                if(exportableStem(source,track))selected.push_back(&track);
        }
        else for(auto id:options.tracks)
        {
            if(!ids.insert(id).second)throw std::runtime_error("Doppelte Stem-Spur");
            const auto it=std::find_if(source.tracks.begin(),source.tracks.end(),[&](const auto& track){return track.id==id;});
            if(it==source.tracks.end() || !exportableStem(source,*it))
                throw std::runtime_error("Stem unavailable. Worker audio is available as a rendered host-bus stem.");
            selected.push_back(&*it);
        }
        if(selected.empty() || selected.size()>model::maxTracks)throw std::runtime_error("Keine exportierbaren Spuren");
        result.failure="destination_exists_or_unwritable";
        std::error_code ec;if(std::filesystem::exists(options.path,ec) || ec)throw std::runtime_error("Stem-Zielordner existiert; neuen Ordnernamen wählen");
        auto directory=options.path;directory+=".stems-"+diagnostics::newOperationId()+".tmp";
        if(!std::filesystem::create_directory(directory,ec) || ec)throw std::runtime_error("Stem-Stagingordner konnte nicht exklusiv angelegt werden");staging.path=directory;
        std::vector<std::string> files;std::string notice;
        for(std::size_t i=0;i<selected.size();++i)
        {
            if(stop.stop_requested()){result.cancelled=true;result.message="Stem-Export abgebrochen; kein fertiger Ordner veröffentlicht";return result;}
            auto name=selected[i]->name;for(char& c:name)if(std::strchr("<>:\"/\\|?*",c))c='_';while(!name.empty() && (name.back()=='.' || name.back()==' '))name.pop_back();if(name.empty())name="Spur";
            std::ostringstream filename;filename<<std::setfill('0')<<std::setw(3)<<i+1<<" - "<<name<<" - "<<selected[i]->id<<exportExtension(options.format);
            const auto file=filename.str();auto single=options;single.stems=false;single.path=directory/std::filesystem::u8path(file);
            auto item=renderAudio(source,single,plugins,stop,[&](auto n,auto total){if(progress)progress(i*1000000+(total?std::min<std::uint64_t>(1000000,n*1000000/total):0),selected.size()*1000000);},config,selected[i]->id,0,AudioEngine::DspTestSources::residentAudio,dspReady);
            if(!item.ok){result.cancelled=item.cancelled;result.message=item.message;result.failure=std::move(item.failure);return result;}
            if(notice.empty()){const auto at=item.message.find(" | ");if(at!=item.message.npos)notice=item.message.substr(at);}
            if(i && item.frames!=result.frames){result.failure="inconsistent_stem_length";throw std::runtime_error("Uneinheitliche Stem-Länge; Batch verworfen");}
            result.frames=item.frames;result.peak=std::max(result.peak,item.peak);result.clippedSamples+=item.clippedSamples;result.encoderDelay=std::max(result.encoderDelay,item.encoderDelay);result.encoderPadding=std::max(result.encoderPadding,item.encoderPadding);files.push_back(file);
        }
        if(stop.stop_requested()){result.cancelled=true;result.message="Stem-Export abgebrochen";return result;}
        if(options.directoryAccess)options.directoryAccess->releaseOwnedDirectory(staging.path);
        result.failure="destination_publication_failed";
        auto publication=model::DirectoryAccess::publication(options.path);
#ifdef _WIN32
        if(!MoveFileExW(staging.path.c_str(),options.path.c_str(),MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Stem-Ordner konnte nicht exklusiv veröffentlicht werden");
#else
        if(std::filesystem::exists(options.path,ec) || ec)throw std::runtime_error("Stem-Zielordner existiert");std::filesystem::rename(staging.path,options.path);
#endif
        staging.path.clear();result.ok=true;result.failure.clear();result.files=std::move(files);result.message="Stem-Export vollständig abgeschlossen"+notice;
    }
    catch(const std::exception& e){result.cancelled=stop.stop_requested() || options.directoryAccess && !options.directoryAccess->active();result.message=result.cancelled?"Export wegen Abbruch oder widerrufener Ordnerfreigabe beendet":e.what();}catch(...){result.cancelled=stop.stop_requested() || options.directoryAccess && !options.directoryAccess->active();result.message=result.cancelled?"Stem-Export wegen widerrufener Freigabe beendet":"Unbekannter Stem-Exportfehler";}
    return result;
}
}
