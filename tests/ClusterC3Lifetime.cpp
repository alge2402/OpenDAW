#include <opendaw/bridge/ClusterAudio.h>
#include <opendaw/control/ProjectFile.h>
#include "SoundFontFixtures.h"
#include "WaveFixtures.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#include <tlhelp32.h>
#else
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#if JUCE_MAC
#include <libproc.h>
#include <sys/proc.h>
#endif
#endif
using namespace opendaw;using namespace bridge;using namespace bridge::cluster;
namespace
{
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::uint32_t ownPid()
{
   #if JUCE_WINDOWS
    return GetCurrentProcessId();
   #else
    return std::uint32_t(getpid());
   #endif
}
std::uint64_t birth(std::uint32_t pid)
{
   #if JUCE_WINDOWS
    const auto handle=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);if(!handle)return 0;
    FILETIME created{},exit{},kernel{},user{};const bool ok=WaitForSingleObject(handle,0)==WAIT_TIMEOUT&&GetProcessTimes(handle,&created,&exit,&kernel,&user);CloseHandle(handle);return ok?(std::uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime:0;
   #elif JUCE_MAC
    proc_bsdinfo info{};if(proc_pidinfo(int(pid),PROC_PIDTBSDINFO,0,&info,sizeof(info))!=sizeof(info)||info.pbi_status==SZOMB)return 0;return info.pbi_start_tvsec*1000000ull+info.pbi_start_tvusec;
   #else
    std::ifstream file("/proc/"+std::to_string(pid)+"/stat");std::string line;std::getline(file,line);const auto end=line.rfind(')');if(end==std::string::npos)return 0;std::istringstream fields(line.substr(end+2));char state{};fields>>state;if(state=='Z')return 0;std::string value;for(int field=4;field<=22;++field)if(!(fields>>value))return 0;return std::stoull(value);
   #endif
}
std::filesystem::path imagePath(std::uint32_t pid)
{
   #if JUCE_WINDOWS
    const auto handle=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!handle)return {};wchar_t path[32768]{};DWORD size=32768;const bool ok=QueryFullProcessImageNameW(handle,0,path,&size);CloseHandle(handle);return ok?std::filesystem::path(path):std::filesystem::path{};
   #elif JUCE_MAC
    char path[PROC_PIDPATHINFO_MAXSIZE]{};return proc_pidpath(int(pid),path,sizeof(path))>0?std::filesystem::path(path):std::filesystem::path{};
   #else
    std::error_code ec;return std::filesystem::read_symlink("/proc/"+std::to_string(pid)+"/exe",ec);
   #endif
}
std::vector<std::uint32_t> children(std::uint32_t parent)
{
    std::vector<std::uint32_t> result;
   #if JUCE_WINDOWS
    const auto snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snapshot==INVALID_HANDLE_VALUE)return result;PROCESSENTRY32W row{};row.dwSize=sizeof(row);if(Process32FirstW(snapshot,&row))do{if(row.th32ParentProcessID==parent)result.push_back(row.th32ProcessID);}while(Process32NextW(snapshot,&row));CloseHandle(snapshot);
   #elif JUCE_MAC
    int pids[32]{};const auto bytes=proc_listpids(PROC_PPID_ONLY,parent,pids,sizeof(pids));for(int i=0;i<bytes/int(sizeof(int));++i)if(pids[i]>0)result.push_back(std::uint32_t(pids[i]));
   #else
    // Linux records children on the thread that called posix_spawn. Jobs launches
    // compute on its executor thread, so inspecting only the main task misses it.
    std::error_code ec;const auto tasks="/proc/"+std::to_string(parent)+"/task";
    for(const auto& task:std::filesystem::directory_iterator(tasks,ec))
    {std::ifstream file(task.path()/"children");std::uint32_t pid{};while(file>>pid)if(std::find(result.begin(),result.end(),pid)==result.end())result.push_back(pid);}
   #endif
    return result;
}
struct Observed
{
    std::uint32_t pid{};std::uint64_t started{};
    bool alive()const
    {
       #if !JUCE_WINDOWS
        int status{};if(pid)(void)waitpid(pid_t(pid),&status,WNOHANG);
       #endif
        return pid&&started&&birth(pid)==started;
    }
    void cleanup()const
    {
        if(!alive())return;
       #if JUCE_WINDOWS
        const auto handle=OpenProcess(PROCESS_TERMINATE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(handle){FILETIME c{},e{},k{},u{};if(GetProcessTimes(handle,&c,&e,&k,&u)&&((std::uint64_t(c.dwHighDateTime)<<32)|c.dwLowDateTime)==started)TerminateProcess(handle,2);CloseHandle(handle);}
       #else
        if(birth(pid)==started)(void)::kill(pid_t(pid),SIGKILL);
       #endif
    }
};
std::filesystem::path compute()
{
    return std::filesystem::u8path(juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory().getFullPathName().toStdString())/
       #if JUCE_WINDOWS
        "OpenDAW-Cluster-Compute.exe";
       #else
        "OpenDAW-Cluster-Compute";
       #endif
}
int host(const std::filesystem::path& root)
{
    std::ofstream(root/"host-pid")<<ownPid();const auto font=root/"fixture.sf2";sfFixtures::write(font,sfFixtures::font(false,{}));model::ProjectState p;p.name="C3 process lifetime fixture";p.nextId=10000;p.soundFonts.push_back({1,"Fixture",fixtures::utf8(font)});model::Track track;track.id=2;track.name="Lifetime piano";track.instrument.kind=model::InstrumentKind::soundFont;track.instrument.soundFontId=1;model::MidiClip clip;clip.id=3;clip.lengthTicks=576000;
    for(int i=0;i<128;++i){model::MidiNote note;note.id=10+i;note.pitch=36+i%60;note.lengthTicks=575000;note.velocity=90;clip.notes.push_back(note);}track.clips.push_back(clip);p.tracks.push_back(track);const auto project=root/"fixture.opendaw";check(control::writeProjectFile(project,p,p.nextId).ok(),"Write bounded lifetime render fixture");
    Jobs jobs(root/"jobs",juce::Uuid().toString(),false,audioJobExecutor(compute()),validateAudioJobResult);const auto options=object({{"format","WAV"},{"encoding","float32"},{"sampleRate",48000},{"channels",2},{"region",false},{"tailSeconds",0.0}});const auto job=jobs.submit(renderJobRequest(project,"local",options));check(job.isNotEmpty(),"Queue actual native computation");
    for(int i=0;i<3000;++i){const auto row=jobs.get(job);if(row["state"].toString()=="Failed"){std::cerr<<encode(row)<<'\n';return 1;}std::this_thread::sleep_for(std::chrono::milliseconds(20));}return 1;
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"Mode and private root required");const auto requested=std::filesystem::absolute(std::filesystem::u8path(argv[2]));if(std::string(argv[1])=="host")return host(requested);
        const auto root=requested/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);const auto executable=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getFullPathName();juce::ChildProcess child;Observed computation,guardian;
        struct Cleanup{juce::ChildProcess& host;Observed& compute;Observed& guard;~Cleanup(){host.kill();host.waitForProcessToFinish(1000);compute.cleanup();guard.cleanup();}} cleanup{child,computation,guardian};
        check(child.start(juce::StringArray{executable,"host",juce::String(fixtures::utf8(root))},0),"Launch owned compute-parent fixture");std::uint32_t parent{};const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(std::chrono::steady_clock::now()<deadline)
        {
            {std::ifstream file(root/"host-pid");file>>parent;}
            {std::error_code ec;if(parent&&(!std::filesystem::equivalent(imagePath(parent),std::filesystem::u8path(executable.toStdString()),ec)||ec))parent=0;}
            if(parent)for(const auto pid:children(parent)){std::error_code ec;if(std::filesystem::equivalent(imagePath(pid),compute(),ec)&&!ec)computation={pid,birth(pid)};}
           #if JUCE_MAC
            if(computation.alive())for(const auto pid:children(computation.pid)){std::error_code ec;if(std::filesystem::equivalent(imagePath(pid),compute(),ec)&&!ec)guardian={pid,birth(pid)};}
            if(computation.alive()&&guardian.alive())break;
           #else
            if(computation.alive())break;
           #endif
            check(child.isRunning(),"Compute parent remains alive until explicit test kill");std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        check(computation.alive(),"Observe real computation PID and verified executable");
       #if JUCE_MAC
        check(guardian.alive(),"Observe independent native lifetime guardian");
        check(::kill(pid_t(parent),SIGSTOP)==0&&::kill(pid_t(computation.pid),SIGSTOP)==0,"Suspend owned parent and computation before parent death; guardian must still work");
       #endif
        check(child.kill()&&child.waitForProcessToFinish(1000),"Abruptly terminate only the owned parent process");const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while((computation.alive()||guardian.alive())&&std::chrono::steady_clock::now()<until)std::this_thread::sleep_for(std::chrono::milliseconds(10));
        check(!computation.alive()&&!guardian.alive(),"No running compute or guardian survives parent death");std::ofstream(root/"lifetime.json")<<encode(object({{"passed",true},{"parentPid",int(parent)},{"computePid",int(computation.pid)},{"guardianPid",int(guardian.pid)},{"parentKilled",true},{"computeExited",true},{"guardianExited",true}}));return 0;
    }
    catch(const std::exception& error){std::cerr<<"C3 lifetime: "<<error.what()<<'\n';return 1;}
}
