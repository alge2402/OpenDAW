#include <opendaw/model/Diagnostics.h>
#include <opendaw/model/InputDiagnostics.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <mutex>
#include <thread>
#include <algorithm>
#include <sstream>
#include <cstdlib>
#include <array>
#include <csignal>
#if defined(__APPLE__)
#include <pthread.h>
#include <time.h>
#include <libproc.h>
#endif
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#else
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#include <time.h>
#endif
#endif

namespace opendaw::diagnostics
{
namespace
{
using Clock=std::chrono::steady_clock;
thread_local bool realtime{};std::atomic<std::uint64_t> rtViolations{};
std::int64_t mono(){return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();}
std::uint64_t threadCpu(std::uint64_t id=0) noexcept
{
#if defined(_WIN32)
    const auto handle=id?OpenThread(THREAD_QUERY_LIMITED_INFORMATION,FALSE,static_cast<DWORD>(id)):GetCurrentThread();
    FILETIME created{},ended{},kernel{},user{};std::uint64_t result{};
    if(handle && GetThreadTimes(handle,&created,&ended,&kernel,&user))
        result=(((std::uint64_t)kernel.dwHighDateTime<<32)|kernel.dwLowDateTime)+(((std::uint64_t)user.dwHighDateTime<<32)|user.dwLowDateTime);
    if(id && handle)CloseHandle(handle);return result/10;
#elif defined(__linux__) || defined(__APPLE__)
    // Current-thread CPU is available without sampling or suspending a thread.
    // An external thread clock is not inferred from a reused numeric TID.
#if defined(__APPLE__)
    std::uint64_t current{};if(pthread_threadid_np(nullptr,&current)!=0)return 0;
    if(id && id!=current)return 0;
#else
    if(id && id!=static_cast<std::uint64_t>(syscall(SYS_gettid)))return 0;
#endif
    timespec time{};
    if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&time)==0)
        return static_cast<std::uint64_t>(time.tv_sec)*1000000+static_cast<std::uint64_t>(time.tv_nsec)/1000;
    return 0;
#else
    (void)id;return 0;
#endif
}
struct GuiHangRecord
{
    std::uint64_t thread{},heartbeatAge{},queueUs{},executionUs{},cpuUs{};
    std::string lastCompleted,processState{"unavailable"},stackStatus{"unavailable_without_thread_suspension"};
    std::vector<std::string> entryStack;
};
std::uint32_t processId(){
#if defined(_WIN32)
return GetCurrentProcessId();
#else
return static_cast<std::uint32_t>(getpid());
#endif
}
std::uint64_t threadId(){
#if defined(_WIN32)
return GetCurrentThreadId();
#elif defined(__linux__)
return static_cast<std::uint64_t>(syscall(SYS_gettid));
#elif defined(__APPLE__)
std::uint64_t id{};return pthread_threadid_np(nullptr,&id)==0?id:0;
#else
return std::hash<std::thread::id>{}(std::this_thread::get_id());
#endif
}
// Structured fields are always bounded; callers pass codes and basenames, never
// opaque plugin states, exception strings supplied by plugins or credentials.
std::string quote(std::string_view input)
{
    std::string out="\"";auto length=std::min<std::size_t>(input.size(),512);
    if(length<input.size())while(length>0 && (static_cast<unsigned char>(input[length])&0xc0)==0x80)--length;
    for(const unsigned char c:input.substr(0,length))
    {
        if(c=='"' || c=='\\'){out+='\\';out+=static_cast<char>(c);}
        else if(c<32){const char hex[]="0123456789abcdef";out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
        else out+=static_cast<char>(c);
    }
    return out+'"';
}
std::string systemLine(std::string_view code,std::string_view detail={},std::uint64_t loss=0,Level level=Level::warn)
{
    return std::string("{\"schema\":2,\"time_ms\":")+std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count())
        +",\"monotonic_ms\":"+std::to_string(mono())+",\"level\":"+quote(level==Level::debug?"DEBUG":"WARN")+",\"process_id\":"+std::to_string(processId())+",\"native_thread_id\":"+std::to_string(threadId())
        +",\"component\":\"diagnostics\",\"code\":"+quote(code)+",\"operation_id\":\"\",\"parent_operation_id\":\"\",\"phase\":\"\",\"last_successful_phase\":\"\",\"duration_ms\":0,\"phase_duration_ms\":0,\"error_code\":\"\",\"error_description\":\"\",\"detail\":"+quote(detail)+",\"dropped_total\":"+std::to_string(loss)+"}";
}
struct Line {std::string json;bool durable{};std::uint64_t sequence{};std::string reportId;};
struct Sink
{
    std::mutex mutex;std::condition_variable wake,drained;
    std::filesystem::path path;Options options;
    std::deque<Line> queue;std::deque<std::string> history;
    std::atomic<std::uint64_t> lost{},ioErrors{};std::uint64_t submitted{},written{};
    bool stopping{},enabled{};std::thread writer;
#if defined(_WIN32)
    HANDLE fileMutex{};
#endif
    ~Sink(){if(writer.joinable()){ {std::lock_guard lock(mutex);stopping=true;}wake.notify_one();writer.join();}}
};
// Detached scanner cleanup may log during CRT teardown. Keep the bounded sink
// alive for process lifetime; atexit and explicit shutdown drain its worker.
Sink& sink(){static auto* value=[] {auto* result=new Sink;std::atexit(shutdown);return result;}();return *value;}
struct Origin {std::string id,parent;std::int64_t started;};
struct Tracker
{
    std::mutex mutex;std::vector<std::weak_ptr<Operation::State>> active;std::deque<Origin> origins;
    std::shared_ptr<Operation::State> lastGui;
};
Tracker& tracker(){static auto* value=new Tracker;return *value;}
thread_local std::shared_ptr<Operation::State> context;
std::filesystem::path archivePath(std::filesystem::path path,std::size_t n){path+="."+std::to_string(n);return path;}
void writeLine(Sink& s,const Line& line)
{
#if defined(_WIN32)
    const auto wait=s.fileMutex?WaitForSingleObject(s.fileMutex,200):WAIT_FAILED;
    if(wait!=WAIT_OBJECT_0 && wait!=WAIT_ABANDONED){s.ioErrors++;return;}
    struct Unlock{HANDLE handle;~Unlock(){ReleaseMutex(handle);}} unlock{s.fileMutex};
#endif
    std::error_code ec;const auto size=std::filesystem::file_size(s.path,ec);
    if(!ec && size+line.json.size()+1>s.options.maxBytes)
    {
        for(std::size_t i=s.options.archives;i>0;--i)
        {
            const auto source=i==1?s.path:archivePath(s.path,i-1);
            const auto target=archivePath(s.path,i);
            std::filesystem::remove(target,ec);ec.clear();
            if(std::filesystem::exists(source,ec)){ec.clear();std::filesystem::rename(source,target,ec);if(ec){s.ioErrors++;return;}}
        }
    }
    const auto text=line.json+"\n";
#if defined(_WIN32)
    const auto file=CreateFileW(s.path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE){s.ioErrors++;return;}
    OVERLAPPED append{};append.Offset=append.OffsetHigh=MAXDWORD;
    DWORD bytes{};if(!WriteFile(file,text.data(),static_cast<DWORD>(text.size()),&bytes,&append) || bytes!=text.size())s.ioErrors++;
    if(line.durable && !FlushFileBuffers(file))s.ioErrors++;
    CloseHandle(file);
#else
    std::ofstream file(s.path,std::ios::app|std::ios::binary);file<<text;file.flush();if(!file)s.ioErrors++;
#endif
}
void writeReport(Sink& s,const Line& line)
{
    if(line.reportId.empty())return;
    std::error_code ec;const auto directory=s.path.parent_path()/"reports";
    std::filesystem::create_directories(directory,ec);if(ec){s.ioErrors++;return;}
    const auto target=directory/(line.reportId+".json");auto temporary=target;temporary+=".tmp";
    {std::ofstream out(temporary,std::ios::binary|std::ios::trunc);out<<line.json<<'\n';out.flush();if(!out){s.ioErrors++;return;}}
#if defined(_WIN32)
    if(!MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){s.ioErrors++;std::filesystem::remove(temporary,ec);return;}
#else
    std::filesystem::rename(temporary,target,ec);if(ec){s.ioErrors++;return;}
#endif
    std::vector<std::filesystem::directory_entry> reports;
    for(std::filesystem::directory_iterator it(directory,ec),end;!ec && it!=end;it.increment(ec))
        if(!it->is_symlink(ec) && it->is_regular_file(ec) && it->path().extension()==".json")reports.push_back(*it);
    std::sort(reports.begin(),reports.end(),[](const auto& a,const auto& b){std::error_code x,y;return a.last_write_time(x)>b.last_write_time(y);});
    for(std::size_t i=s.options.reportCount;i<reports.size();++i){std::filesystem::remove(reports[i].path(),ec);auto dump=reports[i].path();dump.replace_extension(".dmp");std::filesystem::remove(dump,ec);}
    // Bound orphan dumps and interrupted temporary writes as well as reports.
    // Up to four helper processes can currently be producing temporary dumps.
    for(const auto temporary:{false,true})
    {
        std::vector<std::filesystem::directory_entry> artifacts;ec.clear();
        for(std::filesystem::directory_iterator it(directory,ec),end;!ec && it!=end;it.increment(ec))
            if(!it->is_symlink(ec) && it->is_regular_file(ec) && it->path().extension()==(temporary?".tmp":".dmp"))artifacts.push_back(*it);
        std::sort(artifacts.begin(),artifacts.end(),[](const auto& a,const auto& b){std::error_code x,y;return a.last_write_time(x)>b.last_write_time(y);});
        const auto limit=temporary?std::size_t(8):s.options.reportCount;
        for(std::size_t i=limit;i<artifacts.size();++i)std::filesystem::remove(artifacts[i].path(),ec);
    }
}
void work(Sink& s)
{
    std::uint64_t reportedLoss{};
    for(;;)
    {
#if defined(__APPLE__)
        constexpr std::size_t batchCapacity=32;
#else
        constexpr std::size_t batchCapacity=1;
#endif
        std::array<Line,batchCapacity> batch;
        std::size_t count=0,bytes=0;
        {std::unique_lock lock(s.mutex);s.wake.wait(lock,[&]{return s.stopping || !s.queue.empty();});
         if(s.queue.empty() && s.stopping)break;
         const auto take=[&]
         {
             bytes+=s.queue.front().json.size()+1;
             batch[count++]=std::move(s.queue.front());
             s.queue.pop_front();
         };
         take();
         // Keep report writes and flush barriers in sequence. Coalesce adjacent
         // ordinary phases to avoid one stat/open/close round trip per event.
         if(!batch[0].durable && batch[0].reportId.empty())
         {
             const auto budget=std::min(s.options.maxBytes,std::size_t(64*1024));
             while(count<batch.size() && !s.queue.empty())
             {
                 const auto& next=s.queue.front();
                 if(next.durable || !next.reportId.empty() || bytes+next.json.size()+1>budget)break;
                 take();
             }
         }
        }
        if(count==1){writeLine(s,batch[0]);writeReport(s,batch[0]);}
        else
        {
            std::string encoded;encoded.reserve(bytes-1);
            for(std::size_t i=0;i<count;++i){if(i)encoded+='\n';encoded+=batch[i].json;}
            writeLine(s,{std::move(encoded),false,batch[count-1].sequence});
        }
        {std::lock_guard lock(s.mutex);s.written=batch[count-1].sequence;
         for(std::size_t i=0;i<count;++i){s.history.push_back(std::move(batch[i].json));if(s.history.size()>1024)s.history.pop_front();}}
        s.drained.notify_all();
        const auto loss=s.lost.load();
        bool empty=false;{std::lock_guard lock(s.mutex);empty=s.queue.empty();}
        if(loss!=reportedLoss && empty)
        {
            reportedLoss=loss;
            const auto summary=systemLine("LOG_ENTRIES_DROPPED","bounded queue overloaded",loss);
            writeLine(s,{summary,true,0});
            std::lock_guard lock(s.mutex);s.history.push_back(summary);if(s.history.size()>1024)s.history.pop_front();
        }
    }
}
}
struct Operation::State
{
    std::mutex mutex;std::string component,id,parent,phase,lastCompleted;
    std::int64_t started{mono()},phaseStarted{started};std::uint64_t thread{threadId()};
    bool gui{},completed{};std::uint64_t executionStartedUs{},queueUs{},cpuStartUs{};
    std::array<void*,24> entryStack{};unsigned frames{};
};
void configure(const std::filesystem::path& directory,Options options)
{
    shutdown();auto& s=sink();std::error_code ec;std::filesystem::create_directories(directory,ec);
    std::lock_guard lock(s.mutex);s.options=options;s.options.maxBytes=std::clamp<std::size_t>(options.maxBytes,4096,16*1024*1024);
    s.options.reportCount=std::clamp<std::size_t>(options.reportCount,1,128);
    s.options.archives=std::clamp<std::size_t>(options.archives,1,5);s.options.queueCapacity=std::clamp<std::size_t>(options.queueCapacity,8,8192);
    s.path=ec?std::filesystem::path{}:directory/(options.childProcess?"scanner-"+std::to_string(processId())+".jsonl":"diagnostics.jsonl");
    // Helpers have independent writers. Retain at most eight previous helper
    // streams, each with the same bounded rotation policy. Never touch live logs.
#if defined(_WIN32)
    if(options.childProcess && !ec)
    {
        std::vector<std::filesystem::directory_entry> old;
        for(std::filesystem::directory_iterator it(directory,ec),end;!ec && it!=end;it.increment(ec))
        {
            const auto name=it->path().filename().string();if(!name.starts_with("scanner-") || !name.ends_with(".jsonl"))continue;
            try{const auto pid=static_cast<DWORD>(std::stoul(name.substr(8)));auto handle=OpenProcess(SYNCHRONIZE,FALSE,pid);
                if(handle){const bool live=WaitForSingleObject(handle,0)==WAIT_TIMEOUT;CloseHandle(handle);if(live)continue;}
                else if(GetLastError()==ERROR_ACCESS_DENIED)continue;
            }catch(...){continue;}old.push_back(*it);
        }
        std::sort(old.begin(),old.end(),[](const auto& a,const auto& b){std::error_code ea,eb;return a.last_write_time(ea)>b.last_write_time(eb);});
        for(std::size_t i=7;i<old.size();++i){std::filesystem::remove(old[i].path(),ec);for(int n=1;n<=5;++n)std::filesystem::remove(archivePath(old[i].path(),n),ec);}
    }
#endif
#if defined(_WIN32)
    std::uint64_t hash=14695981039346656037ull;for(auto c:s.path.lexically_normal().u16string()){hash^=c;hash*=1099511628211ull;}
    const auto mutexName=L"Local\\OpenDAW.Diagnostics."+std::to_wstring(hash);s.fileMutex=CreateMutexW(nullptr,FALSE,mutexName.c_str());
#endif
    s.stopping=false;s.enabled=!s.path.empty();s.submitted=s.written=0;s.queue.clear();s.history.clear();s.lost=0;s.ioErrors=0;
    if(s.enabled)s.writer=std::thread([&s]{try{work(s);}catch(...){s.ioErrors++;{std::lock_guard lock(s.mutex);s.enabled=false;s.stopping=true;}s.drained.notify_all();}});
}
std::string assetName(const std::filesystem::path& path){const auto text=path.filename().u8string();return {reinterpret_cast<const char*>(text.data()),text.size()};}
void emit(Level level,std::string_view component,std::string_view code,std::string_view detail,std::string_view errorCode,const FailureReport* report=nullptr,std::string reportId={},const GuiHangRecord* hang=nullptr,const InputSnapshot* input=nullptr) noexcept
{
    if(realtime){rtViolations.fetch_add(1,std::memory_order_relaxed);return;}
    try
    {
        const auto now=mono();std::string id,parent,phase,completed;std::int64_t duration{},phaseDuration{};
        bool gui{};std::uint64_t queueUs{},executionUs{},cpuUs{};
        if(context){std::lock_guard lock(context->mutex);id=context->id;parent=context->parent;phase=context->phase;completed=context->lastCompleted;duration=now-context->started;phaseDuration=now-context->phaseStarted;
            gui=context->gui;if(gui){queueUs=context->queueUs;executionUs=monotonicMicroseconds()-context->executionStartedUs;if(context->thread==threadId())cpuUs=threadCpu()-context->cpuStartUs;}}
        const char* names[]{"DEBUG","INFO","WARN","ERROR"};
        auto& s=sink();
        std::ostringstream out;out<<"{\"schema\":2,\"time_ms\":"<<std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count()
            <<",\"monotonic_ms\":"<<now<<",\"level\":"<<quote(names[static_cast<int>(level)])<<",\"process_id\":"<<processId()<<",\"native_thread_id\":"<<threadId()
            <<",\"component\":"<<quote(component)<<",\"code\":"<<quote(code)<<",\"operation_id\":"<<quote(id)<<",\"parent_operation_id\":"<<quote(parent)
            <<",\"phase\":"<<quote(phase)<<",\"last_successful_phase\":"<<quote(completed)<<",\"duration_ms\":"<<duration<<",\"phase_duration_ms\":"<<phaseDuration
            <<",\"error_code\":"<<quote(errorCode)<<",\"error_description\":"<<quote(errorCode.empty()?std::string_view{}:detail)<<",\"detail\":"<<quote(detail)<<",\"dropped_total\":"<<s.lost.load()<<",\"io_errors_total\":"<<s.ioErrors.load()<<"}";
        if(gui)
        {
            auto json=out.str();json.pop_back();out.str("");out.clear();out<<json
                <<",\"queue_wait_us\":"<<queueUs<<",\"execution_us\":"<<executionUs<<",\"thread_cpu_us\":"<<cpuUs<<"}";
        }
        if(hang)
        {
            auto json=out.str();json.pop_back();out.str("");out.clear();out<<json
                <<",\"report_id\":"<<quote(reportId)<<",\"failure_kind\":\"GUI_HANG\",\"operation\":\"gui\""
                <<",\"gui_thread_id\":"<<hang->thread<<",\"heartbeat_age_ms\":"<<hang->heartbeatAge
                <<",\"active_execution_us\":"<<hang->executionUs<<",\"active_queue_wait_us\":"<<hang->queueUs<<",\"active_thread_cpu_us\":"<<hang->cpuUs
                <<",\"last_completed_gui_phase\":"<<quote(hang->lastCompleted)<<",\"process_state\":"<<quote(hang->processState)
                <<",\"stack_status\":"<<quote(hang->stackStatus)<<",\"live_stack_reason\":\"GET_CONTEXT_REQUIRES_THREAD_SUSPENSION\",\"entry_stack\":[";
            for(std::size_t i=0;i<hang->entryStack.size();++i){if(i)out<<',';out<<quote(hang->entryStack[i]);}out<<"]}";
        }
        if(input)
        {
            const auto& s=*input;auto json=out.str();json.pop_back();out.str("");out.clear();out<<json
                <<",\"input\":{\"cursor_query_ok\":"<<s.cursorQuery<<",\"cursor_showing\":"<<s.visible<<",\"cursor_suppressed\":"<<s.suppressed
                <<",\"cursor_null\":"<<s.nullCursor<<",\"cursor_wait\":"<<s.waitCursor<<",\"cursor_handle\":"<<s.cursor
                <<",\"show_cursor_count\":null,\"count_observation\":\"not_available_read_only\""
                <<",\"point_owned\":"<<s.pointOwned<<",\"window_role\":"<<quote(inputWindowRoleName(s.role))
                <<",\"hwnd\":"<<s.underPointer<<",\"parent\":"<<s.parent<<",\"owner\":"<<s.owner
                <<",\"foreground_owned\":"<<s.foregroundOwned<<",\"foreground\":"<<s.foreground<<",\"focus\":"<<s.focus<<",\"active\":"<<s.active
                <<",\"capture\":"<<s.capture<<",\"capture_owned\":"<<s.captureOwned<<",\"clip_query_ok\":"<<s.clipQuery<<",\"clip_restricted\":"<<s.clipRestricted
                <<",\"gui_query_ok\":"<<s.guiQuery<<",\"gui_thread\":"<<s.guiThread<<",\"pointer_thread\":"<<s.pointerThread
                <<",\"heartbeat_age_ms\":"<<s.heartbeatAgeMs<<"}}";
        }
        if(report)
        {
            auto json=out.str();json.pop_back();out.str("");out.clear();out<<json
                <<",\"report_id\":"<<quote(reportId)<<",\"failure_kind\":"<<quote(failureCode(report->kind))
                <<",\"plugin_name\":"<<quote(report->pluginName)<<",\"vendor\":"<<quote(report->vendor)
                <<",\"plugin_version\":"<<quote(report->pluginVersion)<<",\"vst3_class_id\":"<<quote(report->classId)
                <<",\"host_version\":"<<quote(report->hostVersion)<<",\"os\":"<<quote(report->os)<<",\"operation\":"<<quote(report->operation)
                <<",\"helper_phase\":"<<quote(report->phase)<<",\"helper_last_successful_phase\":"<<quote(report->lastSuccessfulPhase)
                <<",\"helper_process_id\":"<<report->processId<<",\"exit_code\":"<<report->exitCode
                <<",\"elapsed_ms\":"<<report->durationMs<<",\"cpu_100ns\":"<<report->cpu100ns<<",\"peak_memory_bytes\":"<<report->peakMemoryBytes
                <<",\"proven_cause\":"<<quote(report->proven)<<",\"suspected_cause\":"<<quote(report->suspected)
                <<",\"dump_status\":"<<quote(report->dumpStatus)<<",\"thread_ids\":[";
            for(std::size_t i=0;i<report->threadIds.size() && i<128;++i){if(i)out<<',';out<<report->threadIds[i];}out<<"]}";
        }
        std::unique_lock lock(s.mutex);if(!s.enabled || s.stopping)return;
        // Reserve capacity for warning/error records; never wait for disk or space.
        const auto limit=level>=Level::warn?s.options.queueCapacity:s.options.queueCapacity*3/4;
        if(s.queue.size()>=limit){s.lost++;return;}
        auto json=out.str();if(json.size()+1>s.options.maxBytes){s.lost++;return;}
        s.queue.push_back({std::move(json),level>=Level::warn,++s.submitted,std::move(reportId)});lock.unlock();s.wake.notify_one();
    }catch(...){sink().lost++;}
}
void event(Level level,std::string_view component,std::string_view code,std::string_view detail,std::string_view errorCode) noexcept
{emit(level,component,code,detail,errorCode);}
void recordInputSnapshot(std::string_view code,const InputSnapshot& s,std::string_view boundary) noexcept
{
    try{emit(s.cursorQuery && s.pointOwned && (!s.visible || s.nullCursor)?Level::warn:Level::info,
        "windows_input",code,"heartbeat_ms="+std::to_string(s.heartbeatAgeMs)+" boundary="+std::string(boundary),{},nullptr,{},nullptr,&s);}catch(...){}
}
const char* failureCode(FailureKind kind) noexcept
{
    switch(kind){case FailureKind::timeout:return "TIMEOUT";case FailureKind::crash:return "CRASH";case FailureKind::cancelled:return "CANCELLED";
        case FailureKind::invalidData:return "INVALID_DATA";case FailureKind::initialization:return "INITIALIZATION_FAILED";
        case FailureKind::unexpectedExit:return "UNEXPECTED_EXIT";default:return "HOST_ERROR";}
}
FailureKind classifyFailure(bool timeout,bool cancelled,bool startFailed,std::uint32_t exit,bool invalid) noexcept
{
    if(cancelled)return FailureKind::cancelled;if(startFailed)return FailureKind::hostError;if(timeout)return FailureKind::timeout;
#if defined(__linux__) || defined(__APPLE__)
    // PosixScanProcess tags wait4 signal evidence; exit(128 + signal) alone
    // remains an ordinary application exit and never proves a native crash.
    if((exit&0xffffff00u)==0x80000000u)
        switch(exit&0xffu){case SIGSEGV:case SIGABRT:case SIGILL:case SIGFPE:case SIGBUS:return FailureKind::crash;}
#endif
    // Known Windows exception termination codes only. A nonzero application exit
    // (including QA _Exit(77)) is not evidence of an exception or plugin blame.
    switch(exit){case 0xc0000005:case 0xc000001d:case 0xc0000094:case 0xc00000fd:case 0xc0000374:case 0xc0000409:case 0xe06d7363:return FailureKind::crash;}
    if(exit==6 || exit==11)return FailureKind::initialization;
    if(exit==3 || exit==4 || exit==7 || exit==10 || exit==13 || invalid)return FailureKind::invalidData;
    if(exit==2 || exit==5 || exit==9 || exit==12 || exit==93)return FailureKind::hostError;
    return FailureKind::unexpectedExit;
}
std::string reportFailure(const FailureReport& report) noexcept
{
    try{auto id=Operation::currentId();if(id.empty() || id.size()>128 || id.find_first_not_of("0123456789-")!=id.npos)id=newOperationId();emit(report.kind==FailureKind::cancelled?Level::warn:Level::error,"scanner_report","PLUGIN_FAILURE_REPORT",failureCode(report.kind),failureCode(report.kind),&report,id);return id;}catch(...){return {};}
}
std::vector<std::filesystem::path> reportFiles()
{
    const auto directory=logPath().parent_path()/"reports";std::error_code ec;std::vector<std::filesystem::path> files;
    unsigned visited=0;for(std::filesystem::directory_iterator it(directory,ec),end;!ec && it!=end && ++visited<1024;it.increment(ec))
        if(!it->is_symlink(ec) && it->is_regular_file(ec) && it->path().extension()==".json")files.push_back(it->path());
    std::sort(files.begin(),files.end(),[](const auto& a,const auto& b){std::error_code x,y;return std::filesystem::last_write_time(a,x)>std::filesystem::last_write_time(b,y);});
    if(files.size()>128)files.resize(128);return files;
}
std::string readReport(std::string_view id)
{
    if(id.empty() || id.size()>128 || id.find_first_not_of("0123456789-")!=id.npos)return {};
    const auto file=logPath().parent_path()/"reports"/(std::string(id)+".json");std::error_code ec;
    if(std::filesystem::is_symlink(file,ec) || std::filesystem::file_size(file,ec)>16384 || ec)return {};
    std::ifstream in(file,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};
}
void record(std::string_view component,std::string_view code,std::string_view detail,std::string_view identity) noexcept
{
    if(realtime){rtViolations.fetch_add(1,std::memory_order_relaxed);return;}
    const auto level=code.find("FAILED")!=code.npos || code.find("EXCEPTION")!=code.npos || code.find("ERROR")!=code.npos || code.find("ASSERTION")!=code.npos || code.find("VIOLATION")!=code.npos?Level::error:
        code.find("INVALID")!=code.npos || code.find("FAULT")!=code.npos || code.find("LOST")!=code.npos || code.find("LIMIT")!=code.npos || code.find("TOO_LARGE")!=code.npos || code.find("TIMEOUT")!=code.npos || code.find("REJECTED")!=code.npos || code.find("CANCELLED")!=code.npos || code.find("QUARANTINED")!=code.npos?Level::warn:Level::info;
    try{event(level,component,code,identity.empty()?std::string(detail):std::string(detail)+" | "+std::string(identity),level>=Level::warn?code:std::string_view{});}catch(...){}
}
bool flush(std::chrono::milliseconds timeout) noexcept
{
    try{auto& s=sink();std::unique_lock lock(s.mutex);if(!s.enabled)return false;
        const auto target=s.submitted;const auto initialErrors=s.ioErrors.load();const auto deadline=Clock::now()+timeout;
        if(!s.drained.wait_until(lock,deadline,[&]{return (s.written>=target && s.queue.size()<s.options.queueCapacity) || !s.enabled;}))return false;
        if(!s.enabled)return false;
        // Explicit barriers are for worker/test/shutdown callers only. Queue is
        // drained first, so this bounded durable marker cannot overflow it.
        const auto marker=++s.submitted;s.queue.push_back({systemLine("FLUSH_BARRIER",{},0,Level::debug),true,marker});
        s.wake.notify_one();return s.drained.wait_until(lock,deadline,[&]{return s.written>=marker || !s.enabled;}) && s.written>=marker && s.ioErrors.load()==initialErrors;
    }catch(...){return false;}
}
void shutdown() noexcept
{
    try{auto& s=sink();{std::lock_guard lock(s.mutex);s.stopping=true;s.enabled=false;}s.wake.notify_one();if(s.writer.joinable())s.writer.join();
#if defined(_WIN32)
        if(s.fileMutex){CloseHandle(s.fileMutex);s.fileMutex=nullptr;}
#endif
    }catch(...){}
}
std::filesystem::path logPath(){auto& s=sink();std::lock_guard lock(s.mutex);return s.path;}
std::vector<std::string> recent(){auto& s=sink();std::lock_guard lock(s.mutex);return {s.history.begin(),s.history.end()};}
std::uint64_t dropped() noexcept{return sink().lost.load();}
std::uint64_t ioErrors() noexcept{return sink().ioErrors.load();}
std::uint64_t realtimeViolations() noexcept{return rtViolations.load();}
bool isRealtimeThread() noexcept{return realtime;}
RealtimeScope::RealtimeScope() noexcept:previous_(realtime){realtime=true;}
RealtimeScope::~RealtimeScope(){realtime=previous_;}
std::string newOperationId(){static std::atomic<std::uint64_t> sequence{};return std::to_string(processId())+"-"+std::to_string(mono())+"-"+std::to_string(++sequence);}
std::uint64_t monotonicMicroseconds() noexcept{return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count());}
Operation::Operation(std::string_view component,std::string id,std::string parent):state_(std::make_shared<State>()),previous_(context)
{
    state_->component=component;state_->id=id.empty()?newOperationId():std::move(id);
    state_->parent=parent.empty() && previous_?(previous_->id==state_->id?previous_->parent:previous_->id):std::move(parent);
    auto& tracking=tracker();std::lock_guard lock(tracking.mutex);std::erase_if(tracking.active,[](const auto& w){return w.expired();});
    const auto origin=std::find_if(tracking.origins.begin(),tracking.origins.end(),[&](const auto& o){return o.id==state_->id;});
    if(origin!=tracking.origins.end()){state_->started=origin->started;state_->parent=origin->parent;}
    for(const auto& w:tracking.active)if(auto other=w.lock();other && other->id==state_->id)
    {
        std::lock_guard stateLock(other->mutex);state_->started=other->started;state_->parent=other->parent;
        state_->phase=other->phase;state_->lastCompleted=other->lastCompleted;state_->phaseStarted=other->phaseStarted;
    }
    if(origin==tracking.origins.end()){tracking.origins.push_back({state_->id,state_->parent,state_->started});if(tracking.origins.size()>256)tracking.origins.pop_front();}
    context=state_;if(tracking.active.size()<128)tracking.active.push_back(state_);
}
Operation::~Operation(){context=previous_;}
const std::string& Operation::id() const noexcept{return state_->id;}
std::string Operation::currentId(){return context?context->id:std::string{};}
void Operation::phase(std::string_view code,std::string_view detail,std::string_view lastSuccessful)
{
    {std::lock_guard lock(state_->mutex);if(state_->phase!=code){state_->lastCompleted=lastSuccessful.empty()?state_->phase:std::string(lastSuccessful);state_->phase=code;state_->phaseStarted=mono();}}
    event(Level::info,state_->component,code,detail);
}
void Operation::currentPhase(std::string_view phase,std::string_view lastSuccessful)
{
    if(!context)return;
    {std::lock_guard lock(context->mutex);if(context->phase!=phase){context->lastCompleted=lastSuccessful.empty()?context->phase:std::string(lastSuccessful);context->phase=phase;context->phaseStarted=mono();}}
    event(Level::info,context->component,phase);
}
void Operation::observe(std::string_view phase)
{
    std::lock_guard lock(state_->mutex);state_->lastCompleted=state_->phase;state_->phase=phase;state_->phaseStarted=mono();
}
void Operation::failure(std::string_view code,std::string_view description){event(Level::error,state_->component,code,description,code);}
GuiOperation::GuiOperation(std::string_view phase,std::uint64_t queuedAt,std::string parent,bool fast)
    :operation_("gui",{},std::move(parent)),recordFast_(fast)
{
    const auto now=monotonicMicroseconds();auto& state=*operation_.state_;
    {std::lock_guard lock(state.mutex);state.gui=true;state.executionStartedUs=now;state.queueUs=queuedAt && now>=queuedAt?now-queuedAt:0;state.cpuStartUs=threadCpu();}
    this->phase(phase);
}
void GuiOperation::phase(std::string_view phase)
{
    auto& state=*operation_.state_;
    {std::lock_guard lock(state.mutex);state.phase=phase;state.phaseStarted=mono();state.frames=0;
        if(phase.ends_with("_OK") || phase.ends_with("_COMPLETED"))state.lastCompleted=phase;}
#if defined(_WIN32)
    // No diagnostic lock is held while the OS unwinder runs. The watchdog can
    // still report an unavailable entry stack if capture itself is delayed.
    std::array<void*,24> frames{};const auto count=CaptureStackBackTrace(1,static_cast<DWORD>(frames.size()),frames.data(),nullptr);
    {std::lock_guard lock(state.mutex);state.entryStack=frames;state.frames=count;}
#endif
    // The 5-ms device poll is an observation, not a native operation boundary.
    // Sampling it here floods the bounded log and adds GUI work on every tick.
    if(phase.starts_with("NATIVE_") || phase=="AUDIO_DEVICE_REQUEST" || phase.starts_with("AUDIO_DEVICE_SERVICE_CREATE") || phase.starts_with("EDITOR_"))inputCheckpoint(phase);
}
GuiOperation::~GuiOperation()
{
    try
    {
        auto state=operation_.state_;std::uint64_t elapsed{},queued{};std::string phase;
        {std::lock_guard lock(state->mutex);elapsed=monotonicMicroseconds()-state->executionStartedUs;queued=state->queueUs;phase=state->phase;}
        if(phase.starts_with("NATIVE_"))inputCheckpoint("SCOPE_END:"+phase);
        if(recordFast_ || elapsed>=20000 || queued>=20000)event(Level::info,"gui","GUI_OPERATION_TIMING");
        {std::lock_guard lock(state->mutex);state->completed=true;}
        auto& tracking=tracker();std::lock_guard lock(tracking.mutex);tracking.lastGui=std::move(state);
    }catch(...){}
}
void captureGuiHang(std::uint64_t guiThread,std::uint64_t age)
{
    std::shared_ptr<Operation::State> selected,last;
    {auto& tracking=tracker();std::lock_guard lock(tracking.mutex);last=tracking.lastGui;
        for(const auto& weak:tracking.active)if(auto state=weak.lock())
        {std::lock_guard stateLock(state->mutex);if(state->gui && !state->completed && state->thread==guiThread && (!selected || state->executionStartedUs>=selected->executionStartedUs))selected=state;}}
    GuiHangRecord report;report.thread=guiThread;report.heartbeatAge=age;
    if(last){std::lock_guard lock(last->mutex);report.lastCompleted=last->phase;}
    const auto previous=context;Operation fallback("gui_watchdog");fallback.observe("UNINSTRUMENTED_MESSAGE_DISPATCH");
    if(selected)
    {
        context=selected;std::lock_guard lock(selected->mutex);report.queueUs=selected->queueUs;
        report.executionUs=monotonicMicroseconds()-selected->executionStartedUs;const auto cpu=threadCpu(guiThread);report.cpuUs=cpu>=selected->cpuStartUs?cpu-selected->cpuStartUs:0;
#if defined(_WIN32)
        for(unsigned i=0;i<selected->frames;++i)
        {
            // Module/symbol lookup may take the loader lock held by a hung GUI.
            // Keep code addresses local and symbolize offline, after recovery.
            std::ostringstream text;text<<"0x"<<std::hex<<reinterpret_cast<std::uintptr_t>(selected->entryStack[i]);report.entryStack.push_back(text.str());
        }
#endif
        if(!report.entryStack.empty())report.stackStatus="entry_snapshot_only_live_unavailable";
#if defined(__linux__) || defined(__APPLE__)
        else report.stackStatus="entry_unavailable_live_unavailable_without_thread_suspension";
#endif
    }
#if defined(_WIN32)
    report.processState=WaitForSingleObject(GetCurrentProcess(),0)==WAIT_TIMEOUT?"running":"exited";
#elif defined(__linux__) || defined(__APPLE__)
    report.processState="running"; // This watchdog is executing in the reported process.
#endif
    emit(Level::error,"gui_watchdog","GUI_HANG_REPORT","JUCE message heartbeat exceeded its unchanged threshold","GUI_HEARTBEAT_TIMEOUT",nullptr,newOperationId(),&report);
    captureHang("JUCE message heartbeat missing age_ms="+std::to_string(age));context=previous;
}
void captureHang(std::string_view reason,std::uint32_t pid) noexcept
{
    try
    {
        event(Level::error,"watchdog","HANG_DETECTED",reason,"HEARTBEAT_OR_PROCESS_TIMEOUT");
        std::vector<std::shared_ptr<Operation::State>> states;
        {auto& tracking=tracker();std::lock_guard lock(tracking.mutex);for(const auto& w:tracking.active)if(auto p=w.lock())states.push_back(p);}
        for(const auto& state:states)
        {
            {std::lock_guard lock(state->mutex);if(state->gui && state->completed)continue;}
            auto previous=context;context=state;
            event(Level::warn,"watchdog","ACTIVE_OPERATION","thread="+std::to_string(state->thread));context=previous;
        }
#if defined(_WIN32)
        if(!pid)pid=processId();
        auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
        DWORD exitCode{};if(process){GetExitCodeProcess(process,&exitCode);FILETIME created{},ended{},kernel{},user{};GetProcessTimes(process,&created,&ended,&kernel,&user);
            ULARGE_INTEGER k{},u{};k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;
            event(Level::warn,"watchdog","PROCESS_SNAPSHOT","pid="+std::to_string(pid)+" exit="+std::to_string(exitCode)+" running="+std::to_string(WaitForSingleObject(process,0)==WAIT_TIMEOUT)+" kernel_100ns="+std::to_string(k.QuadPart)+" user_100ns="+std::to_string(u.QuadPart));CloseHandle(process);}
        else event(Level::warn,"watchdog","PROCESS_QUERY_FAILED","pid="+std::to_string(pid),std::to_string(GetLastError()));
        const auto snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
        if(snapshot!=INVALID_HANDLE_VALUE){THREADENTRY32 entry{};entry.dwSize=sizeof(entry);unsigned count=0;
            if(Thread32First(snapshot,&entry))do{if(entry.th32OwnerProcessID!=pid)continue;
                std::string state="query_unavailable";DWORD threadExit{};std::uint64_t cpu{};
                if(auto handle=OpenThread(THREAD_QUERY_LIMITED_INFORMATION,FALSE,entry.th32ThreadID))
                {
                    if(GetExitCodeThread(handle,&threadExit))state=threadExit==STILL_ACTIVE?"active":"exited";
                    FILETIME created{},ended{},kernel{},user{};if(GetThreadTimes(handle,&created,&ended,&kernel,&user))
                    {ULARGE_INTEGER k{},u{};k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;cpu=k.QuadPart+u.QuadPart;}
                    CloseHandle(handle);
                }
                event(Level::warn,"watchdog","THREAD_SNAPSHOT","pid="+std::to_string(pid)+" tid="+std::to_string(entry.th32ThreadID)+" base_priority="+std::to_string(entry.tpBasePri)+" state="+state+" cpu_100ns="+std::to_string(cpu)+" wait_reason=unavailable stack=not_captured");
            }while(++count<65536 && Thread32Next(snapshot,&entry));CloseHandle(snapshot);}
#elif defined(__linux__)
        if(!pid)pid=processId();
        const auto root=std::filesystem::path("/proc")/std::to_string(pid);
        auto state=[](const std::filesystem::path& path)
        {
            std::ifstream file(path/"stat");std::string text;std::getline(file,text);
            const auto end=text.rfind(')');
            return end!=text.npos && end+2<text.size()?std::string(1,text[end+2]):std::string("unavailable");
        };
        event(Level::warn,"watchdog","PROCESS_SNAPSHOT","pid="+std::to_string(pid)+" state="+state(root));
        std::error_code ec;unsigned count{};
        for(std::filesystem::directory_iterator it(root/"task",ec),end;!ec && it!=end && count<128;it.increment(ec),++count)
            event(Level::warn,"watchdog","THREAD_SNAPSHOT","pid="+std::to_string(pid)+" tid="+it->path().filename().string()+" state="+state(it->path())+" wait_reason=unavailable stack=not_captured");
#elif defined(__APPLE__)
        if(!pid)pid=processId();
        proc_taskinfo info{};
        if(proc_pidinfo(static_cast<int>(pid),PROC_PIDTASKINFO,0,&info,sizeof info)==sizeof info)
            event(Level::warn,"watchdog","PROCESS_SNAPSHOT","pid="+std::to_string(pid)+" state=running user_ns="+std::to_string(info.pti_total_user)+" system_ns="+std::to_string(info.pti_total_system)+" resident_bytes="+std::to_string(info.pti_resident_size)+" threads="+std::to_string(info.pti_threadnum));
        else event(Level::warn,"watchdog","PROCESS_QUERY_FAILED","pid="+std::to_string(pid));
        event(Level::warn,"watchdog","THREAD_SNAPSHOT","native scheduler state unavailable without additional task rights; active operations recorded");
#else
        (void)pid;event(Level::warn,"watchdog","THREAD_SNAPSHOT","native scheduler state unavailable; active operations recorded");
#endif
    }catch(...){}
}
struct Heartbeat::Impl
{
    std::atomic<std::int64_t> last{mono()},maxGap{};std::atomic<std::uint64_t> samples{};std::uint64_t thread{threadId()};std::atomic<bool> stop{};std::thread worker;
};
Heartbeat::Heartbeat(std::chrono::milliseconds threshold):impl_(std::make_unique<Impl>())
{
    const auto ms=std::max<std::int64_t>(100,threshold.count());auto* p=impl_.get();
    p->worker=std::thread([p,ms]{bool hung=false;while(!p->stop.load()){
        const auto age=mono()-p->last.load();if(age>=ms && !hung){hung=true;try{captureGuiHang(p->thread,static_cast<std::uint64_t>(age));}catch(...){event(Level::error,"gui_watchdog","GUI_HANG_REPORT_UNAVAILABLE","Diagnostic capture failed; no thread was suspended");}}
        else if(age<ms && hung){hung=false;event(Level::info,"watchdog","GUI_RECOVERED","Heartbeat resumed; no forced recovery");}
        std::this_thread::sleep_for(std::chrono::milliseconds(25));}});
}
Heartbeat::~Heartbeat(){impl_->stop=true;if(impl_->worker.joinable())impl_->worker.join();}
void Heartbeat::pulse() noexcept{const auto now=mono();const auto gap=now-impl_->last.exchange(now);if(gap>impl_->maxGap.load())impl_->maxGap.store(gap);impl_->samples.fetch_add(1,std::memory_order_relaxed);}
}
