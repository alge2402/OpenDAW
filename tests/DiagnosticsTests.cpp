#include <opendaw/model/Diagnostics.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>
#include <stdexcept>
#if defined(_WIN32)
#include <windows.h>
#endif
using namespace opendaw::diagnostics;
void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
std::string read(const std::filesystem::path& p){std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
bool contains(const char* text){for(const auto& line:recent())if(line.find(text)!=line.npos)return true;return false;}
int main(int argc,char** argv)
{
    try
    {
        check(argc>=2,"data directory required");const auto root=std::filesystem::u8path(argv[1]);
        if(argc>2)
        {
            configure(root);event(Level::error,"test","BEFORE_PROCESS_CRASH","critical marker");check(flush(),"crash barrier");
#if defined(_WIN32)
            TerminateProcess(GetCurrentProcess(),77);
#else
            std::_Exit(77);
#endif
        }
        configure(root/"structured");
        const auto violations=realtimeViolations();
        {RealtimeScope audio;record("test","FORBIDDEN_AUDIO_LOG");event(Level::error,"test","FORBIDDEN_AUDIO_EVENT");}
        check(realtimeViolations()==violations+2 && !contains("FORBIDDEN_AUDIO"),"realtime calls rejected before allocation or I/O");
        std::string id;
        {Operation scan("test");id=scan.id();scan.phase("SCAN_STARTED");scan.phase("DLL_LOAD_BEGIN");{Operation callback("test",id);callback.phase("CALLBACK_ENTERED");}
         scan.failure("LOAD_FAILED","bounded failure");
         captureHang("test metadata");}
        check(flush(),"flush structured");
        const auto text=read(logPath());
        check(text.find("\"operation_id\":\""+id+"\"")!=text.npos,"operation correlation");
        check(text.find("\"last_successful_phase\":\"SCAN_STARTED\"")!=text.npos,"last successful phase");
        check(text.find("\"parent_operation_id\":\""+id+"\"")==text.npos,"same operation must not parent itself");
        check(text.find("\"monotonic_ms\":")!=text.npos && text.find("\"error_code\":\"LOAD_FAILED\"")!=text.npos,"schema fields");
        check(contains("ACTIVE_OPERATION"),"hang active operation");
        configure(root/"heartbeat");
        {
            Heartbeat heartbeat(std::chrono::milliseconds(120));
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            check(flush() && contains("HANG_DETECTED"),"independent heartbeat detection");
            for(int i=0;i<10;++i){heartbeat.pulse();std::this_thread::sleep_for(std::chrono::milliseconds(20));}
            check(flush() && contains("GUI_RECOVERED"),"separate recovery event");
        }
        check(classifyFailure(true,false,false,0xc0000005)==FailureKind::timeout,"Timeout is not a crash even if termination status resembles one");
        check(classifyFailure(false,true,false,92)==FailureKind::cancelled,"Cancellation is not a plugin failure");
        check(classifyFailure(false,false,true,93)==FailureKind::hostError,"Launch error classification");
        check(classifyFailure(false,false,false,77)==FailureKind::unexpectedExit,"_Exit is not exception proof");
        check(classifyFailure(false,false,false,0xc0000005)==FailureKind::crash,"Native exception classification");
#if defined(__linux__) || defined(__APPLE__)
        check(classifyFailure(false,false,false,0x80000000u|11u)==FailureKind::crash,"wait4 signal evidence is a native crash");
        check(classifyFailure(false,false,false,139)==FailureKind::unexpectedExit,"Application exit 139 alone does not prove SIGSEGV");
        check(classifyFailure(true,false,false,0x80000000u|11u)==FailureKind::timeout,"Deadline remains a timeout even after signal termination");
#endif
        check(classifyFailure(false,false,false,6)==FailureKind::initialization,"Initialization classification");
        check(classifyFailure(false,false,false,0,true)==FailureKind::invalidData,"Protocol validation classification");
        Options reportOptions;reportOptions.reportCount=3;configure(root/"reports",reportOptions);
        std::string latest;
        for(int i=0;i<8;++i){Operation operation("report_test");FailureReport report;report.kind=FailureKind::timeout;report.pluginName="QA";report.processId=123;report.exitCode=92;report.proven="Deadline exceeded";report.suspected="Cause unknown";report.threadIds={1,2};latest=reportFailure(report);check(flush(),"Report flush");}
        check(reportFiles().size()==3,"Report retention bound");
        const auto report=readReport(latest);check(report.find("\"failure_kind\":\"TIMEOUT\"")!=report.npos && report.find("\"thread_ids\":[1,2]")!=report.npos,"Atomic report contents");
        check(read(logPath()).find(report.substr(0,report.size()-1))!=std::string::npos,"Report and JSONL use identical structured record");
        check(readReport("../diagnostics").empty(),"Report ID traversal rejected");
        for(const auto& file:std::filesystem::directory_iterator(logPath().parent_path()/"reports"))check(file.path().extension()==".json","No partial report published");
        shutdown();configure(root/"reports",reportOptions);check(!readReport(latest).empty(),"Reports survive restart");
        configure(root/"rotation",{4096,2,64});
        for(int batch=0;batch<12;++batch){for(int i=0;i<12;++i)record("test","ROTATE",std::string(300,'x'));check(flush(),"rotation flush");}
        const auto current=logPath();shutdown();std::size_t files=0;
        for(const auto& item:std::filesystem::directory_iterator(current.parent_path()))
        {if(item.path().filename().string().starts_with("diagnostics.jsonl")){++files;check(item.file_size()<=4096,"rotation byte bound");}}
        check(files==3,"archive retention bound");
        configure(root/"overload",{4096,2,8});
        std::vector<std::thread> threads;for(int n=0;n<8;++n)threads.emplace_back([]{for(int i=0;i<10000;++i)record("test","OVERLOAD");});
        for(auto& t:threads)t.join();const auto loss=dropped();check(loss>0,"bounded overload drops");check(flush(),"overload flush");shutdown();
        check(contains("LOG_ENTRIES_DROPPED"),"lost entries summary");
        configure(root/"shutdown");{Operation active("test");active.phase("SHUTDOWN_WITH_OPERATION");shutdown();}
        check(read(logPath()).find("SHUTDOWN_WITH_OPERATION")!=std::string::npos,"shutdown drains operations");
#if defined(_WIN32)
        const auto crashRoot=root/"crash";wchar_t executable[32768]{};GetModuleFileNameW(nullptr,executable,32768);
        auto command=std::wstring(L"\"")+executable+L"\" \""+crashRoot.wstring()+L"\" crash";
        STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION child{};
        check(CreateProcessW(executable,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&child),"start crash fixture");
        const auto result=WaitForSingleObject(child.hProcess,10000);DWORD exit{};GetExitCodeProcess(child.hProcess,&exit);CloseHandle(child.hThread);CloseHandle(child.hProcess);
        check(result==WAIT_OBJECT_0 && exit==77,"fixture process crash");
        check(read(crashRoot/"diagnostics.jsonl").find("BEFORE_PROCESS_CRASH")!=std::string::npos,"critical log survives process crash");
#endif
        std::cout<<"PASS diagnostics schema, correlation, heartbeat, recovery, rotation, overload, crash, shutdown\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL diagnostics: "<<e.what()<<'\n';shutdown();return 1;}
}
