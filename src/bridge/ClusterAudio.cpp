#include <opendaw/bridge/ClusterAudio.h>
#include <opendaw/analyzer/Analyzer.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/engine/AudioExport.h>
#include <opendaw/engine/WaveFile.h>
#include "../engine/AudioFileDecoder.h"
#include <fstream>
#include <set>
#include <thread>
#include <cmath>
#if JUCE_WINDOWS
#include <windows.h>
#else
#include <unistd.h>
#if JUCE_LINUX || JUCE_MAC
#include <spawn.h>
#include <sys/wait.h>
#include <signal.h>
#include <fcntl.h>
#include <cerrno>
#if JUCE_MAC
#include <crt_externs.h>
#include <libproc.h>
#else
extern char** environ;
#endif
#endif
#endif

namespace opendaw::bridge::cluster
{
namespace
{
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
juce::String utf8(const std::filesystem::path& p){const auto s=p.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(s.c_str()));}
Json readJson(const std::filesystem::path& path,std::uint64_t limit=65536)
{
    require(std::filesystem::is_regular_file(path)&&std::filesystem::file_size(path)<=limit,"Missing or oversized job JSON");Json j;require(decode(juce::File(utf8(path)).loadFileAsString(),j),"Invalid job JSON");return j;
}
void writeJson(const std::filesystem::path& path,const Json& json)
{
    require(!std::filesystem::exists(path),"Result already exists");std::ofstream file(path,std::ios::binary);const auto text=encode(json).toStdString();file.write(text.data(),std::streamsize(text.size()));file.close();require(bool(file),"Result write failed");
}
// JUCE's POSIX ChildProcess drops WTERMSIG and returns zero after a signalled
// child was reaped. Retain the real wait status here rather than misreporting
// a killed/crashed computation as a successful process with a missing result.
class IsolatedAudioProcess
{
public:
    bool start(const juce::StringArray& args)
    {
       #if JUCE_LINUX || JUCE_MAC
        std::vector<std::string> values;for(const auto& arg:args)values.push_back(arg.toStdString());
        std::vector<char*> argv;for(auto& value:values)argv.push_back(value.data());argv.push_back(nullptr);
       #if JUCE_MAC
        const auto index=args.indexOf("--cpu");if(index<0)return false;
        cpuCores_=double(juce::SystemStats::getNumCpus())*args[index+1].getDoubleValue()/100.0;started_=std::chrono::steady_clock::now();
       #endif
        posix_spawn_file_actions_t actions;if(posix_spawn_file_actions_init(&actions))return false;
        struct Release{posix_spawn_file_actions_t& a;~Release(){posix_spawn_file_actions_destroy(&a);}} release{actions};
        if(posix_spawn_file_actions_addopen(&actions,STDIN_FILENO,"/dev/null",O_RDONLY,0)||posix_spawn_file_actions_addopen(&actions,STDOUT_FILENO,"/dev/null",O_WRONLY,0)||posix_spawn_file_actions_addopen(&actions,STDERR_FILENO,"/dev/null",O_WRONLY,0))return false;
       #if JUCE_MAC
        posix_spawnattr_t attributes;if(posix_spawnattr_init(&attributes))return false;
        struct Attributes{posix_spawnattr_t& value;~Attributes(){posix_spawnattr_destroy(&value);}} attributesCleanup{attributes};
        if(posix_spawnattr_setflags(&attributes,POSIX_SPAWN_CLOEXEC_DEFAULT))return false;
       #endif
        return posix_spawn(&pid_,argv.front(),&actions,
           #if JUCE_MAC
            &attributes,
           #else
            nullptr,
           #endif
            argv.data(),
           #if JUCE_MAC
            *_NSGetEnviron()
           #else
            ::environ
           #endif
            )==0;
       #else
        return child_.start(args,0);
       #endif
    }
    bool isRunning()
    {
       #if JUCE_LINUX || JUCE_MAC
        if(pid_<=0||exit_)return false;int status{};pid_t result;
        do{result=waitpid(pid_,&status,WNOHANG);}while(result<0&&errno==EINTR);
        if(result==0)
        {
           #if JUCE_MAC
            rusage_info_v2 usage{};
            if(proc_pid_rusage(pid_,RUSAGE_INFO_V2,reinterpret_cast<rusage_info_t*>(&usage))!=0){::kill(pid_,SIGKILL);return true;}
            const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started_).count();
            const bool pause=double(usage.ri_user_time+usage.ri_system_time)/1e9>(elapsed+0.02)*cpuCores_;
            if(pause!=suspended_){if(::kill(pid_,pause?SIGSTOP:SIGCONT)==0)suspended_=pause;}
           #endif
            return true;
        }
        if(result<0){exit_=-1;return false;}
        if(WIFEXITED(status))exit_=WEXITSTATUS(status);
        else if(WIFSIGNALED(status)){signal_=WTERMSIG(status);exit_=128+signal_;}
        else return true;return false;
       #else
        return child_.isRunning();
       #endif
    }
    void kill()
    {
       #if JUCE_LINUX || JUCE_MAC
        if(pid_>0&&!exit_)::kill(pid_,SIGKILL);
       #else
        child_.kill();
       #endif
    }
    void waitForProcessToFinish(int milliseconds)
    {
        const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);
        while(isRunning()&&std::chrono::steady_clock::now()<until)std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    int getExitCode()
    {
       #if JUCE_LINUX || JUCE_MAC
        (void)isRunning();return exit_.value_or(-1);
       #else
        return int(child_.getExitCode());
       #endif
    }
    int terminationSignal() const
    {
       #if JUCE_LINUX || JUCE_MAC
        return signal_;
       #else
        return 0;
       #endif
    }
private:
   #if JUCE_LINUX || JUCE_MAC
    pid_t pid_{};std::optional<int> exit_;int signal_{};
   #if JUCE_MAC
    double cpuCores_{};bool suspended_{};std::chrono::steady_clock::time_point started_;
   #endif
   #else
    juce::ChildProcess child_;
   #endif
};
void resourcePaths(model::ProjectState& project,const std::function<void(std::string&)>& each)
{
    for(auto& font:project.soundFonts)each(font.path);
    for(auto& track:project.tracks)
    {
        for(auto& clip:track.audioClips)each(clip.sourcePath);
        auto& s=track.instrument.sampler;if(!s.path.empty())each(s.path);for(auto& z:s.zones)each(z.path);
    }
}
engine::AudioExportOptions exportOptions(const Json& params)
{
    engine::AudioExportOptions o;
    require(params["sampleRate"].isInt()&&params["channels"].isInt()&&params["encoding"].isString()&&params["format"].isString(),"Explicit audio format required");
    o.sampleRate=unsigned(int(params["sampleRate"]));o.channels=unsigned(int(params["channels"]));const auto encoding=params["encoding"].toString(),format=params["format"].toString();
    require(o.sampleRate==44100||o.sampleRate==48000||o.sampleRate==96000,"Unsupported sample rate");require(o.channels==1||o.channels==2,"Unsupported channel count");
    require(encoding=="pcm16"||encoding=="pcm24"||encoding=="float32","Unsupported encoding");o.encoding=encoding=="pcm16"?engine::WaveEncoding::pcm16:encoding=="pcm24"?engine::WaveEncoding::pcm24:engine::WaveEncoding::float32;
    require(format=="WAV"||format=="FLAC","Unsupported offline format");require(format!="FLAC"||encoding!="float32","FLAC requires integer PCM");o.format=format=="WAV"?engine::AudioExportFormat::wave:engine::AudioExportFormat::flac;
    require(params["region"].isBool()&&(params["tailSeconds"].isDouble()||params["tailSeconds"].isInt()),"Explicit render range and tail required");o.region=bool(params["region"]);o.tailSeconds=double(params["tailSeconds"]);require(std::isfinite(o.tailSeconds)&&o.tailSeconds>=0&&o.tailSeconds<=60,"Invalid tail");
    // Only a complete connected graph is dispatched. No per-track isolation can
    // sever a submix/master/sidechain dependency. Separate independent projects
    // may be submitted concurrently as stems.
    require(!params.hasProperty("tracks")&&!params.hasProperty("stems"),"Use a complete independent render graph");return o;
}
}
juce::String renderCompatibility(const model::ProjectState& project)
{
    if(!model::validProject(project))return "Invalid project snapshot";
    if(!project.plugins.empty())return "External plugins require verified Linux identity/version/state support; use local rendering";
    if(!project.master.effects.empty())return "Master effects require explicit worker support; use local rendering";
    for(const auto& track:project.tracks)if(!track.effects.empty())return "Track/group effects require explicit worker support; use local rendering";
    return {};
}
JobRequest renderJobRequest(const std::filesystem::path& path,juce::String worker,Json options,std::function<bool()> permitted)
{
    (void)exportOptions(options);if(permitted)require(permitted(),"Directory grant revoked");
    model::ProjectState project;require(control::readProjectFile(path,project).ok(),"Invalid render project");const auto issue=renderCompatibility(project);if(issue.isNotEmpty())throw std::runtime_error(issue.toStdString());
    JobRequest request;request.type="render";request.worker=std::move(worker);request.inputs={path};request.permitted=std::move(permitted);auto dependencies=array();std::set<std::string> seen;
    resourcePaths(project,[&](std::string& source){if(source.empty()||!seen.insert(source).second)return;require(request.inputs.size()<16,"Too many render dependencies");const auto file=std::filesystem::u8path(source);require(file.is_absolute()&&std::filesystem::is_regular_file(file),"Missing SoundFont/sample dependency");dependencies.append(object({{"source",juce::String::fromUTF8(source.c_str())},{"index",int(request.inputs.size())}}));request.inputs.push_back(file);});
    const auto o=exportOptions(options);const auto range=o.region?model::effectiveSongRegion(project):model::SongRegion{0,model::songContentEnd(project),false};
    require(range.out>range.in&&model::tickToSeconds(project,double(range.out))+o.tailSeconds<=analyzer::maxDurationSeconds,"Render range exceeds limit");
    const auto frames=std::llround(model::tickToSeconds(project,double(range.out))*o.sampleRate)-std::llround(model::tickToSeconds(project,double(range.in))*o.sampleRate)+std::llround(o.tailSeconds*o.sampleRate);
    options.getDynamicObject()->setProperty("expectedFrames",id(std::uint64_t(frames)));options.getDynamicObject()->setProperty("dependencies",dependencies);request.parameters=std::move(options);return request;
}
JobExecutor audioJobExecutor(std::filesystem::path executable,JobLimits limits)
{
    return [executable=std::move(executable),limits](const Json& spec,const std::vector<std::filesystem::path>&,const std::filesystem::path& result,std::stop_token stop,std::function<void(double)> progress)
    {
        if(!std::filesystem::is_regular_file(executable))throw JobFailure("compute_unavailable","process_start");
        const auto parentId=
           #if JUCE_WINDOWS
            GetCurrentProcessId();
           #else
            getpid();
           #endif
        juce::StringArray args{utf8(executable),"--job",utf8(result.parent_path()),"--ram",spec["ramBytes"].toString(),"--cpu",juce::String(std::max(1u,limits.cpuPercent/limits.slots)),"--seconds",spec["timeoutSeconds"].toString(),"--bytes",id(limits.transferBytes).toString(),"--parent",juce::String(std::uint64_t(parentId))};
        IsolatedAudioProcess child;if(!child.start(args))throw JobFailure("process_start","process_start");
        // Every exit path, including progress I/O/callback exceptions, reaps the
        // child before the coordinator can release its slot/resource reservation.
        struct Reap {IsolatedAudioProcess& p;~Reap(){if(p.isRunning()){p.kill();p.waitForProcessToFinish(2000);}}} reap{child};
        const auto started=std::chrono::steady_clock::now();auto lastSample=started-std::chrono::seconds(1);
        while(child.isRunning())
        {
            if(stop.stop_requested()||std::chrono::steady_clock::now()-started>std::chrono::seconds(int(spec["timeoutSeconds"]))){const bool cancelled=stop.stop_requested();child.kill();child.waitForProcessToFinish(2000);throw JobFailure(cancelled?"cancelled":"timeout",spec["jobType"].toString()=="analysis"?"analysis":"rendering",int(child.getExitCode()));}
            const auto now=std::chrono::steady_clock::now();if(now-lastSample>=std::chrono::milliseconds(100)){lastSample=now;const auto file=result.parent_path()/"progress";if(std::filesystem::is_regular_file(file)&&std::filesystem::file_size(file)<64){const auto p=juce::File(utf8(file)).loadFileAsString().getDoubleValue();if(std::isfinite(p))progress(p);}}
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        const auto exitCode=int(child.getExitCode());
        if(exitCode!=0)
        {
            Json diagnostic;try{diagnostic=safeJobDiagnostic(readJson(result.parent_path()/"diagnostic.json",4096));}catch(...){}
            if(!diagnostic.isObject())diagnostic=jobDiagnostic(exitCode==3?"timeout":exitCode==4||std::uint32_t(exitCode)==0xc0000017u?"memory_limit":"compute_failed",spec["jobType"].toString()=="analysis"?"analysis":"rendering",exitCode);
            diagnostic.getDynamicObject()->setProperty("exitCode",exitCode);if(child.terminationSignal()>0)diagnostic.getDynamicObject()->setProperty("signal",child.terminationSignal());throw JobFailure(diagnostic);
        }
        if(!std::filesystem::is_regular_file(result))throw JobFailure("missing_result","result_validation",exitCode);progress(1);
    };
}
Json validateAnalysisInput(const std::filesystem::path& path,bool pitch,std::stop_token stop)
{
    auto opened=engine::openAudioFile(path,stop);
    if(!opened.decoder)
    {
        const auto code=stop.stop_requested()?"cancelled":opened.error==engine::MediaError::tooLarge?"memory_limit":opened.message.starts_with("Ogg/FLAC:")?"ogg_flac_unsupported":opened.error==engine::MediaError::unsupported?"unsupported_audio_format":"audio_decode_failed";
        throw JobFailure(code,"decoding");
    }
    const auto& info=opened.decoder->info;
    if(info.channels<1||info.channels>2||info.sampleRate<8000||info.sampleRate>192000||info.frames<2||info.frames/double(info.sampleRate)>analyzer::maxDurationSeconds||(pitch&&info.frames/double(info.sampleRate)>300))throw JobFailure("audio_limits","decoding");
    return object({{"format",juce::String(info.format)},{"sampleRate",int(info.sampleRate)},{"channels",int(info.channels)},{"frames",id(info.frames)},{"bits",int(info.bits)}});
}
Json validateAudioJobResult(const Json& spec,const std::filesystem::path& path)
{
    if(spec["jobType"].toString()=="analysis")
    {
        const auto result=readJson(path);require(int(result["version"])==jobVersion&&result["jobId"].toString()==spec["jobId"].toString()&&result["inputHash"].toString()==spec["assets"][0]["sha256"].toString(),"Analyzer result identity mismatch");
        const auto metrics=result["metrics"];require(metrics.isObject()&&metrics["sample_rate"].isInt()&&metrics["channels"].isInt()&&metrics["spectrum"].isArray()&&metrics["spectrum"].size()==128,"Invalid analyzer metrics");
        for(const auto* field:{"sample_peak_dbfs","true_peak_dbtp","rms_dbfs","duration_seconds"})require((metrics[field].isDouble()||metrics[field].isInt())&&std::isfinite(double(metrics[field])),"Missing/non-finite analyzer measurement");
        for(const auto* field:{"integrated_lufs","short_term_max_lufs","loudness_range_lu","correlation"})require(metrics[field].isVoid()||((metrics[field].isDouble()||metrics[field].isInt())&&std::isfinite(double(metrics[field]))),"Invalid optional measurement");
        for(const auto& bin:*metrics["spectrum"].getArray())require(std::isfinite(double(bin["frequency_hz"]))&&std::isfinite(double(bin["band_dbfs"]))&&bin["band_dbfs"].isDouble(),"Invalid FFT measurement");
        std::uint64_t frames{};require(unsignedId(metrics["frames"],frames)&&frames>=2&&int(metrics["sample_rate"])>=8000&&int(metrics["sample_rate"])<=192000&&int(metrics["channels"])>=1&&int(metrics["channels"])<=2,"Invalid analyzer dimensions");
        require(double(metrics["duration_seconds"])>0&&double(metrics["duration_seconds"])<=analyzer::maxDurationSeconds&&std::abs(double(metrics["duration_seconds"])-frames/double(int(metrics["sample_rate"])))<=1e-9,"Invalid analyzer duration");
        const auto expected=spec["parameters"]["expectedAudio"];
        if(expected.isObject())require(metrics["sample_rate"]==expected["sampleRate"]&&metrics["channels"]==expected["channels"]&&metrics["frames"]==expected["frames"]&&metrics["source_bits"]==expected["bits"],"Analyzer result differs from staged input metadata");return result;
    }
    require(spec["jobType"].toString()=="render","Unsupported result type");const auto options=exportOptions(spec["parameters"]);auto decoded=engine::openAudioFile(path,{});require(bool(decoded.decoder),"Invalid returned audio file");const auto& a=decoded.decoder->info;
    std::uint64_t expected{};require(unsignedId(spec["parameters"]["expectedFrames"],expected)&&expected>0&&a.frames==expected&&a.sampleRate==options.sampleRate&&a.channels==options.channels,"Returned PCM format or frame count mismatch");require(a.format.starts_with(options.format==engine::AudioExportFormat::wave?"WAV":"FLAC"),"Returned container mismatch");
    require(a.bits==(options.encoding==engine::WaveEncoding::pcm16?16u:options.encoding==engine::WaveEncoding::pcm24?24u:32u),"Returned PCM depth mismatch");
    std::array<float,8192> block{};for(std::uint64_t at=0;at<a.frames;){const auto count=std::size_t(std::min<std::uint64_t>(4096,a.frames-at));require(decoded.decoder->read(at,count,block.data(),{}),"Truncated result PCM");for(std::size_t i=0;i<count*a.channels;++i)require(std::isfinite(block[i]),"Non-finite rendered PCM");at+=count;}
    return object({{"version",jobVersion},{"jobId",spec["jobId"]},{"sampleRate",int(a.sampleRate)},{"channels",int(a.channels)},{"frames",id(a.frames)},{"format",juce::String(a.format)},{"sha256",contentHash(path,512ull<<20)}});
}
void computeAudioJob(const std::filesystem::path& dir)
{
    const auto spec=readJson(dir/"manifest.json");require(int(spec["version"])==jobVersion&&spec["engineRevision"].toString()==jobEngineRevision()&&validJobId(spec["jobId"].toString()),"Invalid computation manifest or engine revision");const auto assets=spec["assets"];require(assets.isArray()&&assets.size()>0&&assets.size()<=16,"Invalid dependency manifest");
    std::vector<std::filesystem::path> inputs;for(int i=0;i<assets.size();++i){const auto path=dir/("input-"+std::to_string(i));require(contentHash(path,512ull<<20)==assets[i]["sha256"].toString(),"Computation dependency hash mismatch");inputs.push_back(path);}
    const auto output=dir/"result";auto lastProgress=std::chrono::steady_clock::now()-std::chrono::seconds(1);
    auto progress=[&](double p){const auto now=std::chrono::steady_clock::now();if(p<1&&now-lastProgress<std::chrono::milliseconds(100))return;lastProgress=now;std::ofstream file(dir/"progress",std::ios::trunc);file<<p;};
    if(spec["jobType"].toString()=="analysis")
    {
        require(inputs.size()==1,"Audio analysis accepts one resource");
        analyzer::AudioMetrics metrics;
        try{metrics=analyzer::analyzeAudioFile(inputs[0],bool(spec["parameters"]["pitch"]),{},progress);}
        catch(const analyzer::AudioAnalysisError& error){throw JobFailure(error.code,error.phase);}
        catch(const std::bad_alloc&){throw;}catch(const std::exception&){throw JobFailure("audio_decode_failed","analysis");}
        writeJson(output,object({{"version",jobVersion},{"jobId",spec["jobId"]},{"inputHash",assets[0]["sha256"]},{"metrics",analyzer::metricsJson(metrics)}}));return;
    }
    require(spec["jobType"].toString()=="render","Unsupported computation");model::ProjectState project;require(control::readProjectFile(inputs[0],project).ok(),"Invalid render project");require(renderCompatibility(project).isEmpty(),"Render graph requires unsupported dependency");const auto params=spec["parameters"];const auto dependencies=params["dependencies"];require(dependencies.isArray()&&dependencies.size()==int(inputs.size())-1,"Incomplete dependency mapping");
    resourcePaths(project,[&](std::string& source){if(source.empty())return;bool found=false;for(const auto& d:*dependencies.getArray())if(d["source"].toString().toStdString()==source){require(d["index"].isInt()&&int(d["index"])>=1&&int(d["index"])<int(inputs.size()),"Invalid dependency index");source=utf8(inputs[std::size_t(int(d["index"]))]).toStdString();found=true;break;}require(found,"Unmapped resource; arbitrary worker paths are prohibited");});
    auto options=exportOptions(params);options.path=output;options.allowedDirectory=dir;
    const auto range=options.region?model::effectiveSongRegion(project):model::SongRegion{0,model::songContentEnd(project),false};require(range.out>range.in&&model::tickToSeconds(project,double(range.out))+options.tailSeconds<=analyzer::maxDurationSeconds,"Render range exceeds offline budget");
    const auto result=engine::exportAudio(project,options,nullptr,{},[&](auto done,auto total){progress(total?double(done)/double(total):0);});if(!result.ok)throw JobFailure("render_failed","rendering");
}
}
