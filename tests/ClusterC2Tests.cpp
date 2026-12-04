#include <opendaw/bridge/ClusterAudio.h>
#include <opendaw/bridge/ClusterNetwork.h>
#include <opendaw/analyzer/Analyzer.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/engine/WaveFile.h>
#include "WaveFixtures.h"
#include "SoundFontFixtures.h"
#include <iostream>
#include <thread>
#include <cmath>
#include <fstream>
#if JUCE_WINDOWS
#include <windows.h>
#undef small
#endif
using namespace opendaw;using namespace bridge;using namespace bridge::cluster;
namespace
{
void check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
template<class F>void until(F condition,const char* reason,int seconds=30){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);while(std::chrono::steady_clock::now()<end){if(condition())return;std::this_thread::sleep_for(std::chrono::milliseconds(10));}throw std::runtime_error(reason);}
void write(const std::filesystem::path& path,const Json& data){std::ofstream file(path);file<<encode(data);check(bool(file),"Write evidence");}
std::filesystem::path computeExecutable()
{
    return std::filesystem::u8path(OPENDAW_C2_COMPUTE);
}
JobRequest analysis(const std::filesystem::path& file,const juce::String& worker)
{JobRequest r;r.worker=worker;r.type="analysis";r.parameters=object({{"pitch",false}});r.inputs={file};return r;}
Json renderOptions(const char* format="WAV"){return object({{"format",format},{"encoding",format==std::string("WAV")?"float32":"pcm24"},{"sampleRate",48000},{"channels",2},{"region",false},{"tailSeconds",0.0}});}
std::filesystem::path wave(const std::filesystem::path& root,double seconds=4,unsigned bits=32)
{
    std::vector<float> samples(std::size_t(seconds*48000)*2);for(std::size_t i=0;i<samples.size()/2;++i){samples[i*2]=float(.2*std::sin(i*6.283185307179586*997/48000));samples[i*2+1]=samples[i*2]*.75f;}
    const auto file=root/"signal.wav";fixtures::wave(file,48000,2,samples,bits,bits==32);return file;
}
std::filesystem::path project(const std::filesystem::path& root,const std::filesystem::path& font={})
{
    auto sf=font;if(sf.empty()){sf=root/"fixture.sf2";sfFixtures::write(sf,sfFixtures::font(false,{}));}
    model::ProjectState p;p.name="C2 isolated SoundFont piano";p.nextId=100;p.soundFonts.push_back({1,"Piano",fixtures::utf8(sf)});model::Track t;t.id=2;t.name="Piano";t.instrument.kind=model::InstrumentKind::soundFont;t.instrument.soundFontId=1;t.instrument.program=0;t.instrument.bank=0;model::MidiClip c;c.id=3;c.lengthTicks=7680;
    for(int i=0;i<8;++i){model::MidiNote n;n.id=10+i;n.pitch=60+i%3*4;n.startTick=i*960;n.lengthTicks=800;n.velocity=90;c.notes.push_back(n);}t.clips.push_back(c);p.tracks.push_back(t);
    const auto file=root/"piano.opendaw";check(control::writeProjectFile(file,p,p.nextId).ok(),"Write isolated SoundFont project");return file;
}
Json complete(Jobs& jobs,const juce::String& id,int seconds=60)
{
    check(id.isNotEmpty(),"Job accepted");Json row;until([&]{row=jobs.get(id);const auto s=row["state"].toString();return s=="Completed"||s=="Failed"||s=="Cancelled"||s=="WorkerLost";},"Job finishes within deadline",seconds);if(row["state"].toString()!="Completed")std::cerr<<encode(row)<<'\n';check(row["state"].toString()=="Completed","Real computation completes");return row;
}
void compareMetrics(const Json& a,const Json& b)
{
    for(const auto* field:{"sample_peak_dbfs","true_peak_dbtp","rms_dbfs","integrated_lufs","short_term_max_lufs","loudness_range_lu","correlation"}){check(a[field].isVoid()==b[field].isVoid(),"Optional measurement availability agrees");if(!a[field].isVoid())check(std::abs(double(a[field])-double(b[field]))<=1e-7,"Independent local/worker measurements agree within 1e-7");}
    check(a["spectrum"].size()==128&&b["spectrum"].size()==128,"All FFT bands measured");for(int i=0;i<128;++i)check(std::abs(double(a["spectrum"][i]["band_dbfs"])-double(b["spectrum"][i]["band_dbfs"]))<=1e-6,"FFT agrees within 1e-6 dB");
}
Json comparePcm(const std::filesystem::path& a,const std::filesystem::path& b)
{
    const auto left=engine::readWaveFile(a),right=engine::readWaveFile(b);check(left.ok()&&right.ok(),"Independent PCM decoding");check(left.audio->sampleRate==right.audio->sampleRate&&left.audio->channels==right.audio->channels&&left.audio->frames==right.audio->frames,"PCM dimensions agree");double peak{},squares{},reference{};const auto& x=left.audio->samples;const auto& y=right.audio->samples;for(std::size_t i=0;i<x.size();++i){const auto d=double(x[i])-y[i];peak=std::max(peak,std::abs(d));squares+=d*d;reference+=double(x[i])*x[i];}const auto rms=std::sqrt(squares/x.size());check(reference>0,"Real SoundFont render is audible PCM");check(peak<=1e-5&&rms<=1e-6,"PCM error within declared peak/RMS tolerance");return object({{"frames",id(left.audio->frames)},{"samples",id(x.size())},{"maxAbsoluteError",peak},{"rmsError",rms},{"bitIdenticalPcm",x==y},{"referenceRms",std::sqrt(reference/x.size())},{"peakTolerance",1e-5},{"rmsTolerance",1e-6}});
}
struct Pair
{
    struct Fault:Extension
    {
        std::shared_ptr<Jobs> jobs;std::string mode;bool changed{};std::optional<Json> replay;
        Fault(std::shared_ptr<Jobs> j,std::string m):jobs(std::move(j)),mode(std::move(m)){}
        Json capabilities()const override{auto caps=jobs->capabilities();if(mode=="engine_revision")caps.getDynamicObject()->setProperty("engineRevision",juce::String::repeatedString("0",64));return caps;}
        void connected(const juce::String& p,const Json& c)override{jobs->connected(p,c);}
        void disconnected(const juce::String& p)override{jobs->disconnected(p);}
        bool receive(const juce::String& p,const Json& m)override{return jobs->receive(p,m);}
        std::optional<Json> outgoing(const juce::String& p)override
        {
            if(replay){auto out=std::move(replay);replay.reset();return out;}auto out=jobs->outgoing(p);if(!out||changed)return out;
            if(mode=="duplicate"&&(*out)["op"].toString()=="offer"){replay=out->clone();changed=true;}
            if(mode=="version"&&(*out)["op"].toString()=="offer"){(*out)["spec"].getDynamicObject()->setProperty("version",99);changed=true;}
            if(mode=="checksum"&&(*out)["op"].toString()=="chunk"&&int((*out)["index"])==-1){auto text=(*out)["data"].toString();text=(text.startsWith("A")?"B":"A")+text.substring(1);out->getDynamicObject()->setProperty("data",text);changed=true;}
            return out;
        }
    };
    std::vector<std::jthread> publicationReaders;
    juce::String cid{juce::Uuid().toString()},wid{juce::Uuid().toString()};std::shared_ptr<Jobs> cj,wj;std::unique_ptr<Service> c,w;Configuration cc,wc;
    Pair(const std::filesystem::path& root,JobLimits limits={},const std::string& fault={})
    {
        ResultValidator controllerValidator=validateAudioJobResult;
       #if JUCE_WINDOWS
        if(fault=="publication_busy")controllerValidator=[this](const Json& spec,const std::filesystem::path& path){
            auto result=validateAudioJobResult(spec,path);
            // A scanner may retain a read handle without FILE_SHARE_DELETE after validation.
            // Hold that exact Windows sharing condition beyond the publication attempt.
            const auto reader=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            check(reader!=INVALID_HANDLE_VALUE,"Publication fixture holds validated result reader");
            publicationReaders.emplace_back([reader]{std::this_thread::sleep_for(std::chrono::milliseconds(120));CloseHandle(reader);});return result;
        };
       #endif
        cj=std::make_shared<Jobs>(root/"controller-jobs",cid,false,audioJobExecutor(computeExecutable(),limits),controllerValidator,limits);wj=std::make_shared<Jobs>(root/"worker-jobs",wid,true,audioJobExecutor(computeExecutable(),limits),validateAudioJobResult,limits);
        std::shared_ptr<Extension> ce=cj,we=wj;if(fault=="version"||fault=="duplicate")ce=std::make_shared<Fault>(cj,fault);if(fault=="checksum"||fault=="engine_revision")we=std::make_shared<Fault>(wj,fault);
        c=std::make_unique<Service>(root/"controller",cid,Role::controller,false,ce);w=std::make_unique<Service>(root/"worker",wid,Role::worker,false,we);until([&]{return bool(c->status()["initialized"])&&bool(w->status()["initialized"]);},"TLS identities initialized");
        juce::StreamingSocket reservation;check(reservation.createListener(0,"127.0.0.1"),"Reserve fixture port");const auto port=reservation.getBoundPort();reservation.close();
        auto config=[&](Service& other,Role role,const char* local,const char* remote){Configuration cfg;cfg.enabled=true;cfg.lanReviewed=true;cfg.interfaceName="loopback-fixture";cfg.bindAddress=local;cfg.port=port;cfg.allowedSubnets={juce::String(remote)+"/32"};const auto card=other.pairingCard();Peer p;juce::String error;check(confirmPeer(card,role,card["sha256"].toString(),remote,p,error),"Explicit TLS fixture pairing");cfg.peers={p};cfg.heartbeatMs=100;cfg.timeoutMs=2000;return cfg;};
       #if JUCE_MAC
        const auto* workerAddress="127.0.0.1"; // Existing lo0 address; distinct TLS UUIDs, no OS alias changes.
       #else
        const auto* workerAddress="127.0.0.2";
       #endif
        cc=config(*w,Role::worker,"127.0.0.1",workerAddress);wc=config(*c,Role::controller,workerAddress,"127.0.0.1");c->configure(cc);until([&]{return bool(c->status()["listening"]);},"Controller listener");w->configure(wc);until([&]{return cj->status()["workers"].size()==1&&wj->status()["workers"].size()==1;},"Real mutual TLS with C2 capabilities");
    }
    ~Pair(){w->stop();c->stop();wj->shutdown();cj->shutdown();}
};
#include "ClusterAudioCases.h"
void run(const std::string& mode,const std::filesystem::path& root)
{
    if(mode.starts_with("audio_")){clusterAudioCase(mode,root);return;}
    if(mode=="states")
    {check(canTransition(JobState::Queued,JobState::Preparing)&&canTransition(JobState::Running,JobState::WorkerLost),"Valid lifecycle");check(!canTransition(JobState::Completed,JobState::Running)&&!canTransition(JobState::Cancelled,JobState::Completed)&&!canTransition(JobState::Queued,JobState::Completed),"Late results cannot resurrect terminal jobs");return;}
    if(mode=="hashes")
    {const auto file=root/"abc";{std::ofstream out(file);out<<"abc";}check(contentHash(file,3)=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","SHA-256 independent known vector");bool failed=false;try{contentHash(file,2);}catch(...){failed=true;}check(failed,"Hash size bound");check(!validJobId("../../unsafe")&&!validContentHash("C:/output.wav"),"Paths rejected as IDs/digests");return;}
    if(mode=="unsupported_plugins"||mode=="submix_dependencies")
    {
        model::ProjectState p;p.nextId=100;check(renderCompatibility(p).isEmpty(),"Empty valid graph");p.master.effects.push_back({1,"Shared master effect","vst3",false});
        if(mode=="unsupported_plugins"){model::PluginSlot slot;slot.id=1;slot.channel=0;slot.description={"vst3:windows-only","Windows-only effect","QA","C:/Plugins/WindowsOnly.vst3","Fx",8,false,2,2};p.plugins.push_back(slot);}
        check(model::validProject(p),"Compatibility fixture is a structurally valid project");const auto reason=renderCompatibility(p);check(reason.isNotEmpty(),"Unverified plugin/shared graph rejected rather than split or replaced");return;
    }
    JobLimits limits;if(mode=="slots")limits.slots=1;Pair pair(root,limits,mode);const bool executionObservation=mode=="running_cancel"||mode=="auto_fallback";
    // Keep 20 seconds of DSP work. PCM16 halves transport-only startup time so
    // the unchanged 30-second assertion observes execution, including -O0 QA.
    const auto source=wave(root,executionObservation?20:4,executionObservation?16:32);
    if(mode=="publication_busy"){const auto job=pair.cj->submit(analysis(wave(root,.1),pair.wid));const auto row=complete(*pair.cj,job);check(std::filesystem::is_regular_file(pair.cj->resultFile(job)),"Validated result commits after a transient external reader releases it");write(root/"publication.json",row);return;}
    if(mode=="bounded_queue")
    {
        const auto small=wave(root,.1);for(std::size_t i=0;i<maxRetainedJobs;++i)check(pair.cj->submit(analysis(small,pair.wid)).isNotEmpty(),"Bounded queue admits exactly retained capacity");check(pair.cj->submit(analysis(small,pair.wid)).isEmpty(),"Excess job refused without unbounded growth");
        until([&]{unsigned done{},running{};const auto rows=pair.cj->status()["jobs"];if(rows.isArray())for(const auto& row:*rows.getArray()){const auto s=row["state"].toString();if(s=="Failed"||s=="WorkerLost"){write(root/"queue-failure.json",object({{"failedJob",row},{"controllerJobs",pair.cj->status()},{"workerJobs",pair.wj->status()},{"controllerNetwork",pair.c->status()},{"workerNetwork",pair.w->status()}}));std::cerr<<row["error"].toString()<<'\n';}check(s!="Failed"&&s!="WorkerLost", "Admitted queued jobs survive bounded transfer pressure");if(s=="Completed")++done;}const auto worker=pair.wj->status()["jobs"];if(worker.isArray())for(const auto& row:*worker.getArray())if(row["state"].toString()=="Running")++running;check(running<=limits.slots,"Worker compute concurrency never exceeds configured slots");return done==maxRetainedJobs;},"All admitted real computations complete",60);return;
    }
    if(mode=="checksum"||mode=="version"||mode=="engine_revision")
    {const auto id=pair.cj->submit(analysis(source,pair.wid));until([&]{return pair.cj->get(id)["state"].toString()=="Failed";},"Corrupted or incompatible actual TLS job fails closed");check(pair.cj->resultFile(id).empty(),"Invalid result never published");return;}
    if(mode=="cleanup_safety")
    {
        const auto before=std::filesystem::current_path();const auto sandbox=root/"unrelated";std::filesystem::create_directory(sandbox);std::filesystem::current_path(sandbox);struct Restore{std::filesystem::path p;~Restore(){std::filesystem::current_path(p);}} restore{before};
        for(const auto* name:{"result","input.part","result.part"}){std::ofstream f(sandbox/name);f<<"unrelated";}
        const auto id=pair.cj->submit(analysis(source,pair.wid));pair.cj->cancel(id);until([&]{return pair.cj->get(id)["state"].toString()=="Cancelled";},"Queued cancellation settles");std::this_thread::sleep_for(std::chrono::milliseconds(100));
        for(const auto* name:{"result","input.part","result.part"})check(std::filesystem::file_size(sandbox/name)==9,"Queued cleanup cannot touch unrelated working-directory files");return;
    }
    if(mode=="slots")
    {
        std::vector<juce::String> ids;for(int i=0;i<3;++i)ids.push_back(pair.cj->submit(analysis(source,pair.wid)));bool observed{};
        until([&]{unsigned running{},done{};const auto rows=pair.wj->status()["jobs"];if(rows.isArray())for(const auto& row:*rows.getArray())if(row["state"].toString()=="Running")++running;check(running<=1,"Configured single worker slot enforced");observed|=running>0;for(const auto& id:ids)if(pair.cj->get(id)["state"].toString()=="Completed")++done;return done==ids.size();},"Three real jobs finish under single-slot budget",60);check(observed,"Actual worker Running observed");return;
    }
    if(mode=="running_cancel"||mode=="auto_fallback")
    {
        auto r=analysis(source,pair.wid);r.localFallback=mode=="auto_fallback";const auto id=pair.cj->submit(r);until([&]{return pair.cj->get(id)["state"].toString()=="Running";},"Actual child process Running observed");
        if(mode=="running_cancel"){pair.cj->cancel(id);until([&]{return pair.cj->get(id)["state"].toString()=="Cancelled";},"Active child cancelled");std::this_thread::sleep_for(std::chrono::milliseconds(500));check(pair.cj->get(id)["state"].toString()=="Cancelled"&&pair.cj->resultFile(id).empty(),"Late output cannot publish after cancellation");}
        else{pair.w->stop();juce::String fallback;until([&]{fallback=pair.cj->get(id)["fallbackJobId"].toString();return fallback.isNotEmpty();},"Fresh automatic fallback ID");check(fallback!=id,"Fallback has distinct staging ID");complete(*pair.cj,fallback);check(pair.cj->get(id)["state"].toString()=="WorkerLost","Original outcome preserved");}return;
    }
    if(mode=="manual_reconnect"||mode=="reconnect_cooldown")
    {
        pair.wc.maxReconnects=0;pair.w->configure(pair.wc);until([&]{const auto nodes=pair.w->status()["nodes"];return nodes.size()==1&&bool(nodes[0]["online"])&&int(nodes[0]["reconnectAttempts"])==0;},"Success resets consecutive retry budget");const auto card=encode(pair.w->pairingCard());pair.c->stop();
        until([&]{const auto nodes=pair.w->status()["nodes"];return nodes.size()==1&&int(nodes[0]["reconnectAttempts"])==1&&nodes[0]["lastError"].toString().contains("60 seconds");},"Bounded cycle enters cooldown",10);
        pair.c=std::make_unique<Service>(root/"controller",pair.cid,Role::controller,false,pair.cj);until([&]{return bool(pair.c->status()["initialized"]);},"Existing identity reopens");pair.c->configure(pair.cc);until([&]{return bool(pair.c->status()["listening"]);},"Restarted controller listens before explicit reconnect");if(mode=="manual_reconnect")check(pair.w->reconnect(),"Manual reconnect always available");
        until([&]{const auto nodes=pair.w->status()["nodes"];return nodes.size()==1&&bool(nodes[0]["online"])&&int(nodes[0]["reconnectAttempts"])==0;},"Reconnect succeeds without replacing identity",mode=="manual_reconnect"?10:75);check(encode(pair.w->pairingCard())==card,"Node ID and certificate remain identical");until([&]{return pair.cj->status()["workers"].size()==1;},"Reconnected C2 capability snapshot published");complete(*pair.cj,pair.cj->submit(analysis(source,pair.wid)));return;
    }
    if(mode=="cancel"||mode=="timeout"||mode=="worker_loss"||mode=="local_fallback"||mode=="permissions")
    {
        auto r=analysis(source,pair.wid);if(mode=="timeout")r.timeoutSeconds=1;if(mode=="permissions")r.permitted=[]{return false;};const auto id=pair.cj->submit(r);check(id.isNotEmpty(),"Queue accepted");
        if(mode=="cancel")check(pair.cj->cancel(id),"Cancellation requested");
        if(mode=="worker_loss"||mode=="local_fallback"){until([&]{return pair.cj->get(id)["state"].toString()=="Transferring";},"Job transferring");pair.w->stop();}
        until([&]{const auto s=pair.cj->get(id)["state"].toString();return s=="Cancelled"||s=="Failed"||s=="WorkerLost";},"Failure/cancel reported",15);const auto row=pair.cj->get(id);if(mode=="local_fallback")complete(*pair.cj,pair.cj->retryLocal(id));write(root/"outcome.json",row);return;
    }
    if(mode=="resource_limits")
    {auto r=analysis(source,pair.wid);r.ramBytes=8ull<<30;check(pair.cj->submit(r).isEmpty(),"RAM budget rejected before dispatch");r=analysis(source,pair.wid);r.timeoutSeconds=1801;check(pair.cj->submit(r).isEmpty(),"Runtime budget rejected");return;}
    if(mode=="render"||mode=="flac"||mode=="sampler"||mode=="audio_track"||mode=="submix_render")
    {
        auto path=project(root);if(mode=="sampler"||mode=="audio_track"||mode=="submix_render")
        {
            model::ProjectState p;check(control::readProjectFile(path,p).ok(),"Read explicit fixture snapshot");auto& track=p.tracks[0];
            if(mode=="sampler"){track.instrument={};track.instrument.kind=model::InstrumentKind::sampler;auto& s=track.instrument.sampler;s.path=fixtures::utf8(source);s.sampleRate=48000;s.channels=2;s.frames=192000;s.loopEnd=s.frames;}
            if(mode=="audio_track"){track.kind=model::TrackKind::audio;track.clips.clear();track.instrument={};model::AudioClip clip;clip.id=40;clip.name="Independent audio";clip.sourcePath=fixtures::utf8(source);clip.lengthTicks=7680;clip.sourceSampleRate=48000;clip.sourceChannels=2;clip.sourceFrames=192000;track.audioClips.push_back(clip);}
            if(mode=="submix_render"){track.submixId=80;model::Track group;group.id=80;group.kind=model::TrackKind::submix;group.name="Independent complete bus";group.mixer.volume=.5;p.tracks.push_back(group);}
            check(model::validProject(p),"Variant fixture is valid before serialization");path=root/"variant.opendaw";check(control::writeProjectFile(path,p,p.nextId).ok(),"Write variant snapshot");
        }
        auto r=renderJobRequest(path,pair.wid,renderOptions(mode=="flac"?"FLAC":"WAV"));const auto id=pair.cj->submit(r);const auto remote=complete(*pair.cj,id);if(mode!="flac"){r.worker="local";r.jobId.clear();const auto local=pair.cj->submit(r);complete(*pair.cj,local);write(root/"pcm-comparison.json",comparePcm(pair.cj->resultFile(local),pair.cj->resultFile(id)));}write(root/"outcome.json",remote);return;
    }
    const auto id=pair.cj->submit(analysis(source,pair.wid));check(id.isNotEmpty(),"Submit real analysis");
    if(mode=="transfer_progress")until([&]{const auto row=pair.cj->get(id);return row["state"].toString()=="Transferring"&&double(row["progress"])>0&&double(row["progress"])<0.2;},"Actual input chunks produce visible bounded progress before execution");
    if(mode=="duplicate"){auto r=analysis(source,pair.wid);r.jobId=id;check(pair.cj->submit(r).isEmpty(),"Duplicate controller ID never executed twice");}
    if(mode=="parallel"){const auto second=pair.cj->submit(analysis(source,pair.wid));complete(*pair.cj,second);check(second!=id,"Independent result IDs");}
    const auto row=complete(*pair.cj,id);compareMetrics(row["result"]["metrics"],analyzer::metricsJson(analyzer::analyzeAudioFile(source,false)));
    if(mode=="restart_duplicate")
    {
        until([&]{return pair.wj->get(id)["state"].toString()=="Completed";},"Original worker result accepted");const auto original=root/"worker-jobs/jobs"/id.toStdString()/"result";const auto digest=contentHash(original,512ull<<20);
        pair.w->stop();pair.c->stop();pair.w.reset();pair.c.reset();pair.wj->shutdown();pair.cj->shutdown();pair.wj.reset();pair.cj.reset();
        pair.cj=std::make_shared<Jobs>(root/"controller-restarted-jobs",pair.cid,false,audioJobExecutor(computeExecutable()),validateAudioJobResult);pair.wj=std::make_shared<Jobs>(root/"worker-jobs",pair.wid,true,audioJobExecutor(computeExecutable()),validateAudioJobResult);
        pair.c=std::make_unique<Service>(root/"controller",pair.cid,Role::controller,false,pair.cj);pair.w=std::make_unique<Service>(root/"worker",pair.wid,Role::worker,false,pair.wj);until([&]{return bool(pair.c->status()["initialized"])&&bool(pair.w->status()["initialized"]);},"Restarted services retain local identity");pair.c->configure(pair.cc);until([&]{return bool(pair.c->status()["listening"]);},"Restarted controller listener");pair.w->configure(pair.wc);until([&]{return pair.cj->status()["workers"].size()==1;},"Fresh TLS registration after restart");auto repeat=analysis(source,pair.wid);repeat.jobId=id;check(pair.cj->submit(repeat)==id,"Fresh controller can retransmit consumed ID");until([&]{return pair.cj->get(id)["state"].toString()=="Failed";},"Worker persistent tombstone rejects replay execution");check(pair.wj->status()["jobs"].size()==0&&contentHash(original,512ull<<20)==digest,"Restart replay does not rerun or overwrite original result");return;
    }
    if(mode=="cleanup")
    {pair.cj->cleanup(id);until([&]{return bool(pair.cj->get(id)["artifactsCleaned"]);},"Explicit terminal cleanup completed");check(pair.cj->resultFile(id).empty()&&std::filesystem::is_regular_file(root/"controller-jobs/jobs"/id.toStdString()/"manifest.json"),"Cleanup keeps consumed-ID tombstone and removes result handle");}
    if(mode=="cache_delete")
    {until([&]{return pair.wj->get(id)["state"].toString()=="Completed";},"Result receipt accepted by worker");const auto hash=contentHash(source,512ull<<20);check(pair.wj->eraseCache(hash),"Explicit digest cleanup queued");until([&]{return !std::filesystem::exists(root/"worker-jobs/cache"/hash.toStdString());},"Targeted cache entry removed");complete(*pair.cj,pair.cj->submit(analysis(source,pair.wid)));}
    if(mode=="duplicate")check(pair.wj->status()["jobs"].size()==1,"Duplicate real TLS offers create exactly one worker job");
    if(mode=="cache_integrity")
    {const auto cached=root/"worker-jobs/cache"/contentHash(source,512ull<<20).toStdString();{std::ofstream out(cached,std::ios::binary|std::ios::trunc);out<<"corrupt";}const auto second=complete(*pair.cj,pair.cj->submit(analysis(source,pair.wid)));compareMetrics(second["result"]["metrics"],analyzer::metricsJson(analyzer::analyzeAudioFile(source,false)));check(contentHash(cached,512ull<<20)==contentHash(source,512ull<<20),"Corrupted cache detected and replenished by transfer");}
    if(mode=="cache"){const auto second=pair.cj->submit(analysis(source,pair.wid));complete(*pair.cj,second);std::uint64_t hits{};check(unsignedId(pair.wj->status()["cacheHits"],hits)&&hits>0,"Verified cache reused on actual second job");}
    write(root/"outcome.json",row);write(root/"worker.json",pair.wj->status());
}
}
int main(int argc,char** argv)
{
    try{check(argc>=3,"Mode and isolated QA root required");const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]))/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);juce::FileLogger diagnosticLog(juce::File(juce::String(fixtures::utf8(root/"diagnostic.log"))),"C2 QA");juce::Logger::setCurrentLogger(&diagnosticLog);struct ResetLogger{~ResetLogger(){juce::Logger::setCurrentLogger(nullptr);}} resetLogger;run(argv[1],root);std::cout<<"PASS C2 "<<argv[1]<<" evidence="<<root.string()<<'\n';return 0;}catch(const std::exception& e){std::cerr<<"FAIL C2 "<<e.what()<<'\n';return 1;}
}
