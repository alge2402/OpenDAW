#pragma once
#include <opendaw/bridge/ClusterAudio.h>
#include <opendaw/analyzer/Analyzer.h>
#include <opendaw/engine/WaveFile.h>
#include <fstream>

// Explicit real-LAN acceptance. Existing IDs/pins/allowlists are reused locally;
// no credentials, trust decisions or measurements are fabricated by this test.
inline bool runClusterC2LanAcceptance(const juce::StringArray& args)
{
    using namespace opendaw;using namespace bridge;using namespace bridge::cluster;using namespace model;using namespace control;
    const auto at=args.indexOf("--cluster-test");if(args.size()<at+5)throw std::runtime_error("lan_c2 requires QA root, existing settings and SoundFont");
    const auto parent=std::filesystem::absolute(std::filesystem::u8path(args[at+2].unquoted().toStdString()));const auto root=parent/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);
    const auto settings=std::filesystem::absolute(std::filesystem::u8path(args[at+3].unquoted().toStdString())),font=std::filesystem::absolute(std::filesystem::u8path(args[at+4].unquoted().toStdString()));const bool loss=args.size()>at+5&&args[at+5]=="loss";
    auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};auto write=[&](const char* name,const Json& json){std::ofstream file(root/name);file<<encode(json);check(bool(file),"Write LAN evidence");};
    {std::ofstream location(parent/"latest-c2-run.txt");location<<fixtures::utf8(root);}
    check(std::filesystem::is_regular_file(settings/"cluster-node-id")&&std::filesystem::is_regular_file(settings/"cluster-c1/configuration.json"),"Existing paired controller identity required");check(std::filesystem::is_regular_file(font),"Real SoundFont piano required");
    auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio,root/"instruments",root/"samplers");Bridge bridge(commands,settings/"cluster-node-id");auto& service=bridge.clusterService();auto& jobs=bridge.clusterJobs();juce::String worker;
    auto until=[&](auto condition,const char* why,int seconds=90){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);while(std::chrono::steady_clock::now()<end){juce::MessageManager::getInstance()->runDispatchLoopUntil(10);if(condition())return;}write("failure-cluster.json",service.status());write("failure-jobs.json",jobs.status());throw std::runtime_error(why);};
    until([&]{const auto rows=jobs.status()["workers"];if(rows.isArray())for(const auto& row:*rows.getArray())if(bool(row["capabilities"]["worker"])){worker=row["nodeId"].toString();return true;}return false;},"Existing LAN worker mutually authenticates and advertises C2",120);write("connected.json",service.status());
    std::vector<float> pcm(48000*4*2);for(std::size_t i=0;i<pcm.size()/2;++i){pcm[i*2]=float(.2*std::sin(double(i)*6.283185307179586*997/48000));pcm[i*2+1]=pcm[i*2]*.75f;}fixtures::wave(root/"signal.wav",48000,2,pcm);
    ProjectState piano;piano.name="C2 isolated piano LAN acceptance";piano.nextId=10000;piano.soundFonts.push_back({1,"SoundFont Piano",fixtures::utf8(font)});Track t;t.id=2;t.name="Piano";t.instrument.kind=InstrumentKind::soundFont;t.instrument.soundFontId=1;t.instrument.bank=0;t.instrument.program=0;MidiClip clip;clip.id=3;clip.lengthTicks=7680;
    for(int i=0;i<8;++i){MidiNote n;n.id=10+i;n.pitch=60+i%3*4;n.startTick=i*960;n.lengthTicks=800;n.velocity=90;clip.notes.push_back(n);}t.clips.push_back(clip);piano.tracks.push_back(t);check(writeProjectFile(root/"piano.opendaw",piano,piano.nextId).ok(),"Write isolated explicit piano project");
    auto send=[&](const Command& c){const auto result=commands.execute(c);if(!result.ok())throw std::runtime_error(errorMessage(result.error));};send(LoadProject{root/"piano.opendaw"});send(SetLoopRegion{0,7680});send(SetLoopEnabled{true});
    devices::JuceAudioService device(*audio);commands.setDeviceController(&device);struct Detach{CommandService& c;~Detach(){c.setDeviceController(nullptr);}} detach{commands};check(device.request(engine::DeviceAction::start),"Start actual Windows audio backend");until([&]{return device.state()->phase==engine::DevicePhase::running||device.state()->phase==engine::DevicePhase::failed;},"Audio device settles");check(device.state()->phase==engine::DevicePhase::running,"Actual device running");until([&]{return audio->telemetry().activeRevision==commands.snapshot().revision&&!audio->buildStatus()->building;},"Real callback installs isolated project");send(Play{});
    const auto violations=diagnostics::realtimeViolations();double masterPeak{};std::uint64_t samples{};auto trace=array();const auto started=std::chrono::steady_clock::now();
    auto observe=[&]{juce::MessageManager::getInstance()->runDispatchLoopUntil(20);const auto telemetry=audio->telemetry();check(telemetry.fault==engine::RenderFault::none,"Live audio has no render fault during C2");check(diagnostics::realtimeViolations()==violations,"No forbidden realtime operations during C2");masterPeak=std::max(masterPeak,double(std::max(telemetry.peakLeft,telemetry.peakRight)));++samples;if(samples%10==0){auto status=jobs.status();const auto rows=status["jobs"];if(rows.isArray())for(auto& row:*rows.getArray())row.getDynamicObject()->removeProperty("result");trace.append(object({{"utcMs",id(std::uint64_t(juce::Time::getCurrentTime().toMilliseconds()))},{"audioPeak",double(std::max(telemetry.peakLeft,telemetry.peakRight))},{"jobs",status}}));}};
    auto await=[&](const juce::String& id,int seconds=300){check(id.isNotEmpty(),"LAN job accepted");const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);while(std::chrono::steady_clock::now()<end){observe();const auto row=jobs.get(id);const auto state=row["state"].toString();if(state=="Completed")return row;if(state=="Failed"||state=="WorkerLost"||state=="Cancelled"){write("failed-job.json",row);throw std::runtime_error("Real LAN computation failed");}}throw std::runtime_error("Real LAN computation timeout");};
    auto analysis=[&](juce::String target){JobRequest r;r.type="analysis";r.worker=std::move(target);r.parameters=object({{"pitch",false}});r.inputs={root/"signal.wav"};return jobs.submit(std::move(r));};
    const auto options=object({{"format","WAV"},{"encoding","float32"},{"sampleRate",48000},{"channels",2},{"region",false},{"tailSeconds",0.0}});
    if(loss)
    {
        // Real, computationally substantial render to allow a controlled stop
        // AFTER Running is observed, without adding artificial engine sleeps.
        auto longPiano=piano;auto& notes=longPiano.tracks[0].clips[0];notes.lengthTicks=288000;notes.notes.clear();for(int i=0;i<300;++i)for(int chord=0;chord<12;++chord){MidiNote n;n.id=100+i*12+chord;n.pitch=36+chord*3;n.startTick=i*960;n.lengthTicks=950;n.velocity=90;notes.notes.push_back(n);}check(writeProjectFile(root/"loss-piano.opendaw",longPiano,longPiano.nextId).ok(),"Write isolated failure fixture");
        auto r=renderJobRequest(root/"loss-piano.opendaw",worker,options.clone());r.localFallback=true;const auto id=jobs.submit(std::move(r));until([&]{observe();return jobs.get(id)["state"].toString()=="Running";},"Real worker computation reaches Running",240);write("ready-for-worker-stop.json",jobs.get(id));
        until([&]{observe();return jobs.get(id)["state"].toString()=="WorkerLost";},"Controlled real worker loss detected",60);write("worker-lost.json",jobs.get(id));juce::String fallback;until([&]{fallback=jobs.get(id)["fallbackJobId"].toString();return fallback.isNotEmpty();},"Automatic local fallback receives fresh ID");const auto local=await(fallback);write("fallback-completed.json",local);
        until([&]{const auto rows=jobs.status()["workers"];return rows.size()>0;},"Worker restarts and reauthenticates",180);const auto resumed=analysis(worker);write("post-reconnect-job.json",await(resumed));
    }
    else
    {
        if(args.size()>at+6&&args[at+5]=="audiofix")
        {
            const auto fixturesRoot=std::filesystem::absolute(std::filesystem::u8path(args[at+6].unquoted().toStdString()));auto comparisons=array();
            auto submitFile=[&](const std::filesystem::path& path){JobRequest r;r.type="analysis";r.worker=worker;r.localFallback=true;r.parameters=object({{"pitch",false}});r.inputs={path};return jobs.submit(std::move(r));};
            auto rejected=[&](const std::filesystem::path& file,const char* expected)
            {
                const auto id=submitFile(file);until([&]{observe();return jobs.get(id)["state"].toString()=="Failed";},"LAN controller preflight reports terminal input error");const auto row=jobs.get(id);
                check(row["diagnostic"]["code"].toString()==expected&&double(row["progress"])==0&&row["fallbackJobId"].toString().isEmpty(),"Known input error is clear, before transfer, without fallback");
                for(const auto& state:*row["history"].getArray())check(state.toString()!="Transferring"&&state.toString()!="Running","Rejected file never offered to linux-worker");return row;
            };
            write("original-ogg-flac-rejected.json",rejected(fixturesRoot/"original-ogg-flac.oga","ogg_flac_unsupported"));
            write("corrupt-rejected.json",rejected(fixturesRoot/"corrupt.wav","audio_decode_failed"));
            std::vector<std::pair<std::filesystem::path,juce::String>> pending;
            for(const auto* name:{"pcm16.wav","pcm24.wav","float32.wav","native.flac","vorbis.ogg","layer3.mp3","pcm.aiff","original-192k.wav"})
            {
                const auto file=fixturesRoot/name;pending.emplace_back(file,submitFile(file));
                // Different formats are admitted together; sequential batches
                // also exercise fresh input/result exchange after completion.
                if(pending.size()<2)continue;
                for(const auto& [input,id]:pending)
                {
                    const auto row=await(id);const auto remote=row["result"]["metrics"],local=analyzer::metricsJson(analyzer::analyzeAudioFile(input,false));auto deltas=object({});
                    for(const auto* field:{"sample_peak_dbfs","true_peak_dbtp","rms_dbfs","integrated_lufs","short_term_max_lufs","loudness_range_lu","correlation","duration_seconds"})
                    {check(remote[field].isVoid()==local[field].isVoid(),"LAN optional measurement availability matches");if(!local[field].isVoid()){const auto delta=std::abs(double(remote[field])-double(local[field]));deltas.getDynamicObject()->setProperty(field,delta);check(delta<=1e-7,"LAN scalar tolerance remains 1e-7");}}
                    for(const auto* field:{"sample_rate","channels","frames","source_bits","loudness_reliable","lra_reliable"})check(remote[field]==local[field],"LAN source dimensions and reliability flags agree exactly");
                    double fft{};for(int i=0;i<128;++i)fft=std::max(fft,std::abs(double(remote["spectrum"][i]["band_dbfs"])-double(local["spectrum"][i]["band_dbfs"])));check(fft<=1e-6,"LAN FFT tolerance remains 1e-6 dB");deltas.getDynamicObject()->setProperty("fftMaxDbDifference",fft);
                    comparisons.append(object({{"file",juce::String(input.filename().string())},{"sourceSha256",contentHash(input,512ull<<20)},{"jobId",id},{"workerId",row["workerId"]},{"local",local},{"remote",remote},{"differences",deltas}}));
                }pending.clear();
            }
            write("audio-format-comparisons.json",comparisons);
        }
        const auto a=analysis(worker),b=analysis(worker);const auto remoteRender=jobs.submit(renderJobRequest(root/"piano.opendaw",worker,options.clone()));const auto localRender=jobs.submit(renderJobRequest(root/"piano.opendaw","local",options.clone()));
        const auto result=await(a);await(b);const auto remote=await(remoteRender);await(localRender);write("analysis-remote.json",result);const auto local=analyzer::metricsJson(analyzer::analyzeAudioFile(root/"signal.wav",false));write("analysis-local.json",local);
        auto differences=object({});for(const auto* field:{"sample_peak_dbfs","true_peak_dbtp","rms_dbfs","integrated_lufs","short_term_max_lufs","loudness_range_lu","correlation"}){const auto left=result["result"]["metrics"][field],right=local[field];check(left.isVoid()==right.isVoid(),"Optional analysis availability agrees");if(!left.isVoid()){const auto delta=std::abs(double(left)-double(right));differences.getDynamicObject()->setProperty(field,delta);check(delta<=1e-7,"Real Linux/Windows analysis delta <=1e-7");}}
        double fftDelta{};for(int i=0;i<128;++i)fftDelta=std::max(fftDelta,std::abs(double(result["result"]["metrics"]["spectrum"][i]["band_dbfs"])-double(local["spectrum"][i]["band_dbfs"])));check(fftDelta<=1e-6,"Real FFT agreement <=1e-6 dB");differences.getDynamicObject()->setProperty("fftMaxDbDifference",fftDelta);write("analysis-comparison.json",differences);
        const auto x=engine::readWaveFile(jobs.resultFile(localRender)),y=engine::readWaveFile(jobs.resultFile(remoteRender));check(x.ok()&&y.ok()&&x.audio->frames==y.audio->frames&&x.audio->samples.size()==y.audio->samples.size(),"Returned WAV independently decodes with matching PCM dimensions");double peak{},squares{},energy{};for(std::size_t i=0;i<x.audio->samples.size();++i){const auto value=double(x.audio->samples[i]),delta=value-y.audio->samples[i];peak=std::max(peak,std::abs(delta));squares+=delta*delta;energy+=value*value;}const auto rms=std::sqrt(squares/x.audio->samples.size());check(energy>0&&peak<=1e-5&&rms<=1e-6,"Real SoundFont PCM meets declared tolerances");write("render-comparison.json",object({{"localJobId",localRender},{"remoteJobId",remoteRender},{"frames",id(x.audio->frames)},{"maxAbsoluteError",peak},{"rmsError",rms},{"bitIdenticalPcm",x.audio->samples==y.audio->samples},{"localSha256",contentHash(jobs.resultFile(localRender),512ull<<20)},{"remoteSha256",contentHash(jobs.resultFile(remoteRender),512ull<<20)},{"fontSha256",contentHash(font,512ull<<20)}}));
        auto flac=options.clone();flac.getDynamicObject()->setProperty("format","FLAC");flac.getDynamicObject()->setProperty("encoding","pcm24");write("flac-remote.json",await(jobs.submit(renderJobRequest(root/"piano.opendaw",worker,flac))));
        const auto cancelled=analysis(worker);check(jobs.cancel(cancelled),"Cancel LAN job");until([&]{return jobs.get(cancelled)["state"].toString()=="Cancelled";},"Cancelled LAN job stays terminal");write("cancelled.json",jobs.get(cancelled));write("render-remote.json",remote);
    }
    check(masterPeak>1e-5&&samples>0,"Actual Windows output callback continues producing SoundFont PCM");write("trace.json",trace);const auto state=device.state();write("accepted.json",object({{"passed",true},{"mode",loss?"worker_loss":"analysis_render_parallel"},{"controller",service.status()},{"jobs",jobs.status()},{"liveAudio",object({{"backend",juce::String(state->config.backend)},{"device",juce::String(state->config.outputDevice)},{"sampleRate",state->config.sampleRate},{"bufferSize",state->config.bufferSize},{"peak",masterPeak},{"observations",id(samples)},{"realtimeViolationsBefore",id(violations)},{"realtimeViolationsAfter",id(diagnostics::realtimeViolations())},{"humanListening",false}})},{"seconds",std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()}}));
    send(Stop{});device.request(engine::DeviceAction::stop);until([&]{return device.state()->phase==engine::DevicePhase::closed;},"Close QA audio device");bridge.shutdown();return true;
}
