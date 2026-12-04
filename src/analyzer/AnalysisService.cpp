#include <opendaw/analyzer/Analyzer.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <set>

namespace opendaw::analyzer
{
void addFinding(Report& r,Finding f)
{
    if(r.findings.size()>=maxFindings){r.truncated=true;return;}
    f.id=r.findings.size()+1;f.confidence=std::clamp(f.confidence,0.,1.);r.findings.push_back(std::move(f));
}
namespace
{
Finding at(const model::ProjectState& p,const AudioMetrics& metric,const Window& w)
{
    Finding f;f.track=metric.track;f.seconds=metric.startSeconds+w.seconds;f.endSeconds=f.seconds+w.duration;
    f.tick=static_cast<model::Tick>(std::llround(model::secondsToTick(p,f.seconds)));f.endTick=static_cast<model::Tick>(std::llround(model::secondsToTick(p,f.endSeconds)));f.position=model::mappedPosition(p,f.tick);return f;
}
void audioFindings(const model::ProjectState& p,Report& r,const AudioMetrics& m)
{
    bool over=false;for(const auto& w:m.windows)if(w.peak>=1 && !over){auto f=at(p,m,w);f.category="clipping";f.code="full_scale";f.message="Samples erreichen oder überschreiten 0 dBFS";f.reason="Gemessener Sample-Peak; bei Festkommaausgabe besteht Clipping-Gefahr. Float-Pegel beweist keine bereits erfolgte Verzerrung.";f.suggestion="Headroom und die betroffene Signalkette prüfen; Änderungen nur nach eigener Entscheidung.";f.objective=true;f.confidence=1;f.value=m.samplePeakDb;addFinding(r,f);over=true;}
    if(m.truePeakDb>0 && !over){Window w;w.seconds=m.truePeakSeconds;w.duration=1./m.sampleRate;auto f=at(p,m,w);f.category="clipping";f.code="intersample_peak";f.message="Rekonstruierter True Peak über 0 dBTP";f.reason="4-fach FIR-interpolierter Spitzenpegel; möglicher Überlauf bei Rekonstruktion oder Konvertierung.";f.value=m.truePeakDb;f.objective=true;f.confidence=.95;addFinding(r,f);}
    if(m.nonFiniteSamples){Window w;auto f=at(p,m,w);f.category="level";f.code="non_finite";f.message="Nicht endliche Audiosamples gefunden";f.reason="NaN/Infinity wurden für die Statistiken durch Null ersetzt; Messung eingeschränkt.";f.objective=true;f.confidence=1;f.value=double(m.nonFiniteSamples);addFinding(r,f);}
    if(m.correlation && *m.correlation<-.5){Window w;auto f=at(p,m,w);f.category="level";f.code="negative_correlation";f.message="Stark negative Stereokorrelation";f.reason="Gemessene L/R-Korrelation; mögliche Mono-Auslöschung. Breite oder Raumeffekte können beabsichtigt sein.";f.confidence=.8;f.value=*m.correlation;addFinding(r,f);}
}
void compact(AudioMetrics& m)
{
    if(m.windows.size()<=2048)return;const auto stride=(m.windows.size()+2047)/2048;std::vector<Window> compacted;
    for(std::size_t at=0;at<m.windows.size();at+=stride){auto merged=m.windows[at];double energy=0,duration=0;merged.peak=0;merged.bands={};for(std::size_t i=at;i<std::min(at+stride,m.windows.size());++i){const auto& w=m.windows[i];duration+=w.duration;energy+=w.rms*w.rms*w.duration;merged.peak=std::max(merged.peak,w.peak);merged.momentary=std::max(merged.momentary,w.momentary);merged.shortTerm=std::max(merged.shortTerm,w.shortTerm);for(std::size_t b=0;b<8;++b)merged.bands[b]+=w.bands[b];}merged.duration=duration;merged.rms=std::sqrt(energy/std::max(1e-12,duration));compacted.push_back(merged);}m.windows=std::move(compacted);m.seriesReduced=true;
}
}
void compareAudio(const model::ProjectState& p,Report& r,std::stop_token stop)
{
    for(std::size_t a=0;a<r.audio.size();++a)for(std::size_t b=a+1;b<r.audio.size();++b){if(stop.stop_requested())return;const auto& x=r.audio[a];const auto& y=r.audio[b];if(!x.track || !y.track)continue;
        std::array<double,8> lastEnd{};lastEnd.fill(-1);
        for(std::size_t i=0;i<std::min(x.windows.size(),y.windows.size());++i){const auto& u=x.windows[i];const auto& v=y.windows[i];if(u.rms<1e-4 || v.rms<1e-4 || std::abs(u.seconds-v.seconds)>.001)continue;
            const auto sumX=std::accumulate(u.bands.begin(),u.bands.end(),0.),sumY=std::accumulate(v.bands.begin(),v.bands.end(),0.);if(sumX<1e-10 || sumY<1e-10)continue;
            for(std::size_t band=0;band<8;++band){const auto shareX=u.bands[band]/sumX,shareY=v.bands[band]/sumY;const auto overlap=std::min(shareX,shareY);if(overlap<.25 || u.bands[band]<1e-8 || v.bands[band]<1e-8)continue;
                if(u.seconds<lastEnd[band]+.5)continue;lastEnd[band]=u.seconds+u.duration;
                auto f=at(p,x,u);f.otherTrack=y.track;f.category="frequency";f.code="spectral_overlap";f.message="Potenzieller Mischkonflikt: gleichzeitig dominante Frequenzenergie";f.reason="Beide Spuren sind im selben 100-ms-Fenster aktiv und enthalten mindestens 25 Prozent ihrer gemessenen Bandenergie im bezeichneten Band. Überlagerung beweist kein hörbares Masking.";f.suggestion="Die betroffenen Stellen zusammen und einzeln anhören; Klangfunktion und Arrangement prüfen, bevor EQ geändert wird.";f.value=overlap;f.frequencyLow=bandEdges[band];f.frequencyHigh=std::min(bandEdges[band+1],double(x.sampleRate)/2);f.confidence=.6;addFinding(r,f);
            }
        }
    }
    std::vector<double> levels;for(const auto& m:r.audio)if(m.track && m.integratedLufs)levels.push_back(*m.integratedLufs);
    if(levels.size()>=3){std::sort(levels.begin(),levels.end());auto median=levels[levels.size()/2];for(const auto& m:r.audio)if(m.track && m.integratedLufs && *m.integratedLufs>median+9){Window w;auto f=at(p,m,w);f.category="level";f.code="relative_loudness";f.message="Spur ist deutlich lauter gemessen als der Median der analysierten Spuren";f.reason="LUFS-Abstand über 9 LU. Solo, Lead, Bass, Drums oder Sounddesign können diesen Unterschied beabsichtigen; daraus folgt keine automatische Fehlbewertung.";f.suggestion="Musikalische Rolle und hörbare Balance im Kontext prüfen.";f.value=*m.integratedLufs-median;f.confidence=.55;addFinding(r,f);}}
}
void combineMidiAudio(const model::ProjectState& p,Report& r,std::stop_token stop)
{
    for(const auto& t:p.tracks){if(stop.stop_requested())return;auto metric=std::find_if(r.audio.begin(),r.audio.end(),[&](const auto& m){return m.track==t.id;});if(metric==r.audio.end())continue;
        struct NoteWindow{const model::MidiClip* clip;const model::MidiNote* note;model::Tick tick;double rms;};std::vector<NoteWindow> windows;
        for(const auto& c:t.clips){const auto start=*model::toTicks(c.position,p.timeSignature);for(const auto& n:c.notes){auto local=n.startTick-c.sourceOffsetTicks;if(local+n.lengthTicks<=0 || local>=c.lengthTicks)continue;const auto tick=start+std::max<model::Tick>(0,local);if(tick<r.inTick || tick>=r.outTick)continue;const auto seconds=model::tickToSeconds(p,double(tick))-metric->startSeconds;double energy=0;std::size_t count=0;auto first=std::lower_bound(metric->windows.begin(),metric->windows.end(),seconds,[](const auto& w,double time){return w.seconds+w.duration<=time;});for(auto w=first;w!=metric->windows.end() && w->seconds<seconds+.25;++w){energy+=w->rms*w->rms;++count;}windows.push_back({&c,&n,tick,count?std::sqrt(energy/count):0});}}
        for(std::size_t i=0;i<windows.size();++i){const auto& n=windows[i];bool missing=n.rms<1e-5;bool quiet=i>0 && std::abs(n.note->velocity-windows[i-1].note->velocity)<=8 && n.rms>1e-5 && n.rms<windows[i-1].rms*.25;
            if(!missing && !quiet)continue;Finding f;f.track=t.id;f.clip=n.clip->id;f.note=n.note->id;f.tick=n.tick;f.position=model::mappedPosition(p,n.tick);f.pitch=n.note->pitch;f.seconds=model::tickToSeconds(p,double(n.tick));f.endSeconds=f.seconds+.25;f.category="instrument";f.code=missing?"midi_without_level":"note_level_difference";f.message=missing?"MIDI-Note vorhanden, im zugeordneten Stem kaum Pegel messbar":"Ähnliche Velocity, deutlich geringerer gemessener Pegel";f.reason="Vergleich mit 100-ms-Pegelfenstern des tatsächlich gerenderten Stems. Mute/Solo, Automation, Attack, Effekte, andere gleichzeitig klingende Noten und Instrumentenzonen beeinflussen den Wert.";f.suggestion="Instrument, Routing, Zonen und Automation an dieser Stelle prüfen; keine automatische Velocity- oder Gain-Änderung.";f.value=n.rms;f.confidence=missing?.65:.45;addFinding(r,f);
        }
    }
}
struct Service::Job
{
    std::uint64_t id{},revision{},generation{};std::atomic<bool> done{};std::atomic<double> progress{};
    bool cancelled{};std::string error;std::shared_ptr<const Report> report;
    std::shared_ptr<const model::ProjectState> project;std::shared_ptr<engine::PluginFactory> factory;Options options;std::jthread worker;
};
Service::~Service(){shutdown();}
std::uint64_t Service::start(std::shared_ptr<const model::ProjectState> project,std::uint64_t revision,std::uint64_t generation,Options options,std::shared_ptr<engine::PluginFactory> factory)
{
    if(diagnostics::isRealtimeThread() || !project)throw std::runtime_error("Kein sicherer Analysesnapshot");
    if(std::any_of(jobs_.begin(),jobs_.end(),[](const auto& j){return !j->done.load(std::memory_order_acquire);}))throw std::runtime_error("Es läuft bereits ein Analysejob");
    if(int(options.mode)<0 || int(options.mode)>2 || options.keyRoot< -1 || options.keyRoot>11 || int(options.timing)<0 || int(options.timing)>3 || options.gridTicks<1 || options.gridTicks>3840 || options.toleranceTicks<0 || options.toleranceTicks>960 || options.rangeLow< -1 || options.rangeLow>127 || options.rangeHigh< -1 || options.rangeHigh>127 || ((options.rangeLow>=0)!=(options.rangeHigh>=0)) || (options.rangeLow>=0 && options.rangeHigh<options.rangeLow))throw std::runtime_error("Ungültige Analyseoptionen");
    if(options.tracks.size()>maxAnalysisTracks)throw std::runtime_error("Höchstens 16 Analysespuren pro Job");
    std::set<model::ObjectId> selected;for(auto id:options.tracks)if(!id || !selected.insert(id).second || std::none_of(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.id==id;}))throw std::runtime_error("Unbekannte oder doppelte Analysespur");
    if(options.externalFile.empty() && options.includeTracks && options.tracks.empty()){if(project->tracks.size()>maxAnalysisTracks)throw std::runtime_error("Mehr als 16 Spuren: Auswahl für diesen Job eingrenzen");for(const auto& t:project->tracks)options.tracks.push_back(t.id);}
    if(options.externalFile.empty() && options.mode!=Mode::midi && !options.master && (!options.includeTracks || options.tracks.empty()))throw std::runtime_error("Keine Audioquelle ausgewählt");
    while(jobs_.size()>=4)jobs_.erase(jobs_.begin());
    auto job=std::make_shared<Job>();job->id=nextId_++;job->revision=revision;job->generation=generation;job->project=std::move(project);job->options=std::move(options);job->factory=std::move(factory);
    auto* raw=job.get();raw->worker=std::jthread([raw](std::stop_token stop)
    {
        struct Temporary{std::filesystem::path path;~Temporary(){std::error_code ec;if(!path.empty())std::filesystem::remove_all(path,ec);}} temporary;
        try
        {
            auto r=std::make_shared<Report>();r->id=raw->id;r->revision=raw->revision;r->songGeneration=raw->generation;r->options=raw->options;r->external=!raw->options.externalFile.empty();const auto& p=*raw->project;
            auto range=raw->options.region?model::effectiveSongRegion(p):model::SongRegion{0,model::songContentEnd(p),false};r->inTick=range.in;r->outTick=range.out;r->startSeconds=model::tickToSeconds(p,double(range.in));r->endSeconds=model::tickToSeconds(p,double(range.out));
            if(raw->options.signalDiagnosis)
            {
                r->signal=std::make_shared<engine::SignalReport>(engine::diagnoseSignal(p,raw->revision,raw->options.signalStartTick,raw->options.signalSeconds,raw->factory.get(),stop,[&](double p){raw->progress=p;}));
                raw->error=r->signal->error;raw->report=r;raw->cancelled=r->signal->cancelled;raw->project.reset();raw->done.store(true,std::memory_order_release);return;
            }
            if(!r->external && (range.out<=range.in || r->endSeconds-r->startSeconds>maxDurationSeconds))throw std::runtime_error("Analysebereich leer oder länger als 30 Minuten");
            if(raw->options.mode!=Mode::audio && !r->external){analyzeMidi(p,*r,stop);raw->progress=.1;}
            if(r->external){model::DirectoryAccess::Scope scope(raw->options.directoryAccess);const auto pin=model::DirectoryAccess::pinRead(raw->options.externalFile);if(raw->options.directoryAccess && !raw->options.directoryAccess->allows(raw->options.externalFile))throw std::runtime_error("External directory grant revoked");auto m=analyzeAudioFile(raw->options.externalFile,raw->options.pitch,stop,[&](double x){raw->progress=x;});m.name="Externe Audiodatei";m.processing="external_read_only";r->audio.push_back(std::move(m));r->startSeconds=0;r->endSeconds=r->audio.front().duration;r->limitations.emplace_back("Externe Audiodatei: Sekunden beziehen sich auf die Datei; keine Zuordnung zu Projektspuren oder MIDI-Noten.");}
            else if(raw->options.mode!=Mode::midi)
            {
                auto workDirectory=std::filesystem::temp_directory_path()/std::filesystem::u8path("OpenDAW-analyzer-"+juce::Uuid().toString().toStdString());if(!std::filesystem::create_directory(workDirectory))throw std::runtime_error("Analyse-Arbeitsordner nicht verfügbar");temporary.path=std::move(workDirectory);
                std::vector<model::ObjectId> targets;if(raw->options.includeTracks)targets=raw->options.tracks;if(raw->options.master)targets.push_back(0);
                for(std::size_t i=0;i<targets.size();++i){if(stop.stop_requested())break;auto target=targets[i];engine::AudioExportOptions o;o.path=temporary.path/("signal-"+std::to_string(i));o.region=raw->options.region;o.encoding=engine::WaveEncoding::float32;o.channels=2;o.sampleRate=48000;o.respectMuteSolo=raw->options.respectMuteSolo;o.stems=target!=0;o.tracks={target};o.stemProcessing=raw->options.masterEffectsOnStems?engine::StemProcessing::master:engine::StemProcessing::track;if(!o.stems)o.path+=".wav";
                    auto exported=engine::exportAudio(p,o,raw->factory.get(),stop,[&](auto done,auto total){raw->progress=.1+.8*(i+.8*(total?double(done)/total:0))/targets.size();});
                    auto name=target?std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==target;})->name:"Mastermix";
                    if(!exported.ok){if(stop.stop_requested())break;Finding f;f.category="instrument";f.code="render_failed";f.track=target;f.tick=range.in;f.position=model::mappedPosition(p,range.in);f.seconds=r->startSeconds;f.message="Signal konnte nicht gerendert werden: "+name;f.reason=exported.message;f.objective=true;f.confidence=1;addFinding(*r,f);r->limitations.push_back(f.message+": "+f.reason);continue;}
                    auto file=o.stems?o.path/std::filesystem::u8path(exported.files.front()):o.path;auto m=analyzeAudioFile(file,raw->options.pitch && target!=0,stop,[&](double x){raw->progress=.1+.8*(i+.8+.2*x)/targets.size();});m.track=target;m.name=name;m.startSeconds=r->startSeconds;m.processing=target?(raw->options.masterEffectsOnStems?"track_plus_master":"track_pre_master"):"master_mix";audioFindings(p,*r,m);r->audio.push_back(std::move(m));std::error_code ec;if(o.stems)std::filesystem::remove_all(o.path,ec);else std::filesystem::remove(o.path,ec);
                }
            }
            if(stop.stop_requested())raw->cancelled=true;
            else{if(r->external)audioFindings(p,*r,r->audio.front());else{compareAudio(p,*r,stop);if(raw->options.mode==Mode::combined)combineMidiAudio(p,*r,stop);}for(auto& m:r->audio)compact(m);std::stable_sort(r->findings.begin(),r->findings.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});for(std::size_t i=0;i<r->findings.size();++i)r->findings[i].id=i+1;if(stop.stop_requested())raw->cancelled=true;else{raw->report=std::move(r);raw->progress=1;}}
        }
        catch(const std::exception& e){raw->cancelled=stop.stop_requested();if(!raw->cancelled)raw->error=e.what();}catch(...){raw->error="Analyse fehlgeschlagen";}
        // Native offline factories own VST3 instances whose teardown belongs
        // to the control/message thread. Publish completion before releasing
        // that owner in status() (or Service destruction), never on this worker.
        raw->project.reset();raw->done.store(true,std::memory_order_release);
    });jobs_.push_back(job);return job->id;
}
Status Service::status(std::uint64_t id) const
{
    Status s;auto found=id?std::find_if(jobs_.begin(),jobs_.end(),[&](const auto& j){return j->id==id;}):jobs_.empty()?jobs_.end():std::prev(jobs_.end());if(found==jobs_.end())return s;auto& j=**found;s.id=j.id;s.revision=j.revision;s.songGeneration=j.generation;s.done=j.done.load(std::memory_order_acquire);s.running=!s.done;s.progress=j.progress.load();if(s.done){s.error=j.error;s.cancelled=j.cancelled;s.report=j.report;j.factory.reset();}return s;
}
bool Service::cancel(std::uint64_t id){for(auto& j:jobs_)if((!id || j->id==id) && !j->done.load(std::memory_order_acquire)){j->worker.request_stop();return true;}return false;}
void Service::shutdown(){for(auto& j:jobs_)j->worker.request_stop();jobs_.clear();}
}
