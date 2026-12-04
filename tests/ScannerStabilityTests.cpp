#include "ScannerStabilityTests.h"
#include "IncrementalScannerTests.h"
#include "FailureReportTests.h"
#include "MulticoreScannerTests.h"
#include "../src/plugins/PluginScanner.h"
#include "../src/plugins/ScanActivity.h"
#include "../src/plugins/RegistryFile.h"
#if JUCE_MAC
#include "../src/plugins/ModuleSignature.h"
#endif
#include <opendaw/model/Diagnostics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#elif JUCE_LINUX || JUCE_MAC
#include <csignal>
#include <cerrno>
#endif
namespace
{
using opendaw::plugins::Scanner;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> bool until(F condition,int ms=15000)
{
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
    do{if(condition())return true;juce::MessageManager::getInstance()->runDispatchLoopUntil(2);}while(std::chrono::steady_clock::now()<end);
    return condition();
}
struct Heartbeat:juce::Timer {Heartbeat(){startTimer(5);}~Heartbeat() override{stopTimer();}int ticks{};void timerCallback() override{++ticks;}};
bool alive(std::uint32_t pid)
{
#if JUCE_WINDOWS
    auto process=OpenProcess(SYNCHRONIZE,FALSE,pid);if(!process)return false;
    const auto running=WaitForSingleObject(process,0)==WAIT_TIMEOUT;CloseHandle(process);return running;
#elif JUCE_LINUX || JUCE_MAC
    return pid!=0 && (::kill(static_cast<pid_t>(pid),0)==0 || errno==EPERM);
#else
    (void)pid;return false;
#endif
}
#if JUCE_MAC
void nativeSignatureDigestTest()
{
    auto digest=[](const void* bytes,std::size_t size)
    {
        juce::MemoryInputStream input(bytes,size,false);
        const auto value=opendaw::plugins::signatureContentDigest(input,size,{});
        check(value.has_value() && input.getPosition()==static_cast<juce::int64>(size),"Native SHA-256 did not consume the complete input");
        return *value;
    };
    check(digest("",0)=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","Native SHA-256 empty vector");
    check(digest("abc",3)=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","Native SHA-256 abc vector");
    std::vector<unsigned char> bytes(2*1024*1024+17);
    for(std::size_t i=0;i<bytes.size();++i)bytes[i]=static_cast<unsigned char>(i*31+17);
    for(const auto size:{std::size_t(63),std::size_t(64),std::size_t(65),std::size_t(65535),std::size_t(65536),std::size_t(65537),bytes.size()})
        check(digest(bytes.data(),size)==juce::SHA256(bytes.data(),size).toHexString().toStdString(),"Native SHA-256 differs from independent JUCE digest");
    juce::MemoryInputStream prefix("abc-tail",8,false);
    check(opendaw::plugins::signatureContentDigest(prefix,3,{})==digest("abc",3) && prefix.getPosition()==3,"Native SHA-256 read beyond the requested range");
    juce::MemoryInputStream shortInput("abc",3,false);
    check(!opendaw::plugins::signatureContentDigest(shortInput,4,{}),"Native SHA-256 accepted truncated input");
    std::stop_source cancelled;cancelled.request_stop();juce::MemoryInputStream stopped("abc",3,false);
    check(!opendaw::plugins::signatureContentDigest(stopped,3,cancelled.get_token()) && stopped.getPosition()==0,"Native SHA-256 ignored cancellation");
}
#endif
#if JUCE_WINDOWS
void registrySharingTest(const std::filesystem::path& directory)
{
    const auto target=directory/"sharing-retry.xml";
    {std::ofstream file(target,std::ios::binary|std::ios::trunc);file<<"before";check(file.good(),"Create registry sharing fixture");}
    auto lock=[&]{return CreateFileW(target.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);};
    auto handle=lock();check(handle!=INVALID_HANDLE_VALUE,"Lock registry against replacement");
    std::jthread release([handle]{std::this_thread::sleep_for(std::chrono::milliseconds(30));CloseHandle(handle);});
    auto started=std::chrono::steady_clock::now();
    check(opendaw::plugins::writeRegistry(target,"after transient lock"),"Registry replacement did not recover from a transient sharing lock");
    check(std::chrono::steady_clock::now()-started<std::chrono::milliseconds(500),"Transient registry retry exceeded its bound");release.join();
    struct Close{HANDLE value;~Close(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}} held{lock()};
    check(held.value!=INVALID_HANDLE_VALUE,"Hold registry replacement lock");started=std::chrono::steady_clock::now();
    check(!opendaw::plugins::writeRegistry(target,"must not replace"),"Permanent registry sharing failure was hidden");
    check(std::chrono::steady_clock::now()-started<std::chrono::milliseconds(500),"Permanent registry failure was not bounded");
    {std::ifstream file(target,std::ios::binary);const std::string text{std::istreambuf_iterator<char>(file),{}};check(text=="after transient lock","Failed replacement changed the old registry");}
    for(const auto& entry:std::filesystem::directory_iterator(directory))
        check(!entry.path().filename().string().starts_with("sharing-retry.xml.tmp."),"Failed registry replacement leaked a temporary file");
    CloseHandle(held.value);held.value=INVALID_HANDLE_VALUE;
    check(opendaw::plugins::writeRegistry(target,"after release"),"Registry replacement failed after releasing the lock");
}
#endif
}
bool runScannerStabilityTests(const juce::StringArray& args)
{
    try
    {
        check(args.size()>=7,"Expected gain/crash/hang/modal/data/mode arguments");
        const auto base=std::filesystem::u8path(args[5].unquoted().toStdString());
        // A rebuild can relocate the same fixture from VST3/ to Release/VST3/.
        // Old failed entries must remain on disk as evidence, but cannot be
        // mistaken for results of the candidate scanned in this invocation.
        const auto directory=base/opendaw::diagnostics::newOperationId();
        std::filesystem::create_directories(directory);opendaw::diagnostics::configure(directory/"diagnostics");
        std::ofstream(base/"latest.txt")<<directory.string();
        const auto executable=std::filesystem::u8path(juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile(
#if JUCE_WINDOWS
            "OpenDAWPluginScanner.exe"
#else
            "OpenDAWPluginScanner"
#endif
        ).getFullPathName().toStdString());
        const auto mode=args[6];Heartbeat heartbeat;
        if(mode.startsWith("reports_"))failureReportTest(args,directory,executable);
        else if(mode.startsWith("multicore_"))multicoreScannerTest(args,directory,executable);
        else if(mode.startsWith("incremental_"))
        {
#if JUCE_MAC
            if(mode=="incremental_cache_errors")nativeSignatureDigestTest();
#endif
#if JUCE_WINDOWS
            if(mode=="incremental_cache_errors")registrySharingTest(directory);
#endif
            incrementalScannerTest(args,directory,executable);
        }
        else if(mode=="metadata_exit")
        {
#if JUCE_WINDOWS
            SetEnvironmentVariableA("OPENDAW_QA_SCANNER_LATE_EXIT","1");
#else
            setenv("OPENDAW_QA_SCANNER_LATE_EXIT","1",1);
#endif
            struct Reset{~Reset(){
#if JUCE_WINDOWS
                SetEnvironmentVariableA("OPENDAW_QA_SCANNER_LATE_EXIT",nullptr);
#else
                unsetenv("OPENDAW_QA_SCANNER_LATE_EXIT");
#endif
            }} reset;
            Scanner scanner(directory,executable);check(scanner.start({args[1].unquoted().toStdString()},true).ok(),"late-exit scan request");check(until([&]{return !scanner.running();}),"late-exit helper did not finish");
            const auto entries=scanner.entries();check(!entries.empty(),"validated metadata discarded on late helper failure");
            check(std::all_of(entries.begin(),entries.end(),[](const auto& e){return e.metadataValidated && !e.processValidated && e.status!="OK" && opendaw::model::validPluginDescription(e.description);}),"late exit accepted as full validation");
            check(scanner.start({args[1].unquoted().toStdString()},false).ok() && until([&]{return !scanner.running();}),"repeat after failed helper");
            check(scanner.status().find("1 übersprungen")!=std::string::npos,"late failed candidate retried automatically");
        }
        else if(mode=="activity")
        {
#if JUCE_WINDOWS || JUCE_LINUX || JUCE_MAC
            // Shared-memory delivery and a live message pump are independent of
            // useful plugin progress. Heartbeats must never reset inactivity.
            const auto nonce=opendaw::diagnostics::newOperationId();
            opendaw::plugins::ScanActivity owner(nonce,true),helper(nonce,false);
            check(owner.connected() && helper.connected(),"activity IPC did not connect");
            opendaw::plugins::ActivityWatch watch(owner);helper.phase();watch.sample(100);
            std::this_thread::sleep_for(std::chrono::milliseconds(550));helper.pulse();watch.sample(100);
            check(owner.phases()==1 && owner.heartbeats()==1,"activity IPC counters not delivered");
            check(watch.idleFor()>=std::chrono::milliseconds(500) && !watch.active(),"idle GUI pulse was mistaken for native progress");
            check(watch.detail().find("message_heartbeat_age_ms=unseen")==std::string::npos,"observed GUI heartbeat not distinguished from missing heartbeat");
            helper.phase();watch.sample(100);check(watch.active(),"phase completion not detected as activity");
            opendaw::plugins::ScanActivity missing(nonce+"-absent",false);
            check(!missing.connected(),"missing IPC endpoint reported connected");
#endif
            Scanner scanner(directory,executable);scanner.setTimeout(std::chrono::milliseconds(1400));scanner.setInactivityTimeout(std::chrono::milliseconds(450));
            const auto before=std::chrono::steady_clock::now();check(scanner.start({args[3].unquoted().toStdString()},true).ok(),"idle scan request");
            check(until([&]{return !scanner.running();},4000),"idle helper not stopped");check(std::chrono::steady_clock::now()-before<std::chrono::milliseconds(1300),"inactivity deadline was not independent");
            check(scanner.start({args[4].unquoted().toStdString()},true).ok() && until([&]{return !scanner.running();},4000),"busy helper did not reach bounded total deadline");
            check(opendaw::diagnostics::flush(),"activity diagnostic flush");bool idle=false,busy=false;
            for(const auto& line:opendaw::diagnostics::recent()){idle|=line.find("SCAN_STALLED")!=line.npos;busy|=line.find("SCAN_DEADLINE_WITH_ACTIVITY")!=line.npos;}
            check(idle && busy,"CPU activity and inactivity were not distinguished");
        }
        else if(mode=="gui_after_scan")
        {
            Scanner scanner(directory,executable);check(scanner.start({args[1].unquoted().toStdString()},true).ok(),"Start scan before GUI stall");
            check(until([&]{return !scanner.running();}),"Healthy scan before GUI stall failed");scanner.acknowledgeUi();
            {opendaw::diagnostics::Operation operation("gui_test");operation.phase("POSTSCAN_GUI_BLOCK");std::this_thread::sleep_for(std::chrono::milliseconds(2600));operation.phase("POSTSCAN_GUI_RETURNED");}
            check(until([&]{opendaw::diagnostics::flush();for(const auto& line:opendaw::diagnostics::recent())if(line.find("GUI_RECOVERED")!=line.npos)return true;return false;},3000),"No GUI recovery after successful scan");
            bool completed=false,blocked=false;
            for(const auto& line:opendaw::diagnostics::recent())
            {completed|=line.find("SCAN_FINISHED")!=line.npos;blocked|=line.find("ACTIVE_OPERATION")!=line.npos && line.find("POSTSCAN_GUI_BLOCK")!=line.npos;}
            check(completed && blocked && scanner.activeProcessId()==0,"GUI stall not distinguished from scanner timeout");
        }
        else if(mode=="installed" || mode=="installed_tree")
        {
            check(args.size()==8,"Expected installed plugin");Scanner scanner(directory,executable);scanner.setTimeout(std::chrono::seconds(mode=="installed_tree"?8:20));
            check(scanner.start({args[7].unquoted().toStdString()},true).ok(),"Installed scan request");
            check(until([&]{return !scanner.running();},mode=="installed_tree"?180000:25000),"Installed scan timeout");
            const auto entries=scanner.entries();check(std::any_of(entries.begin(),entries.end(),[](const auto& e){return e.status=="OK";}),"Installed plugin did not scan successfully");
            for(const auto& e:entries)std::cout<<e.description.name<<" | "<<e.description.key<<" | "<<e.status<<'\n';
        }
        else if(mode=="shutdown")
        {
            auto scanner=std::make_unique<Scanner>(directory,executable);scanner->setTimeout(std::chrono::seconds(120));
            check(scanner->start({args[3].unquoted().toStdString()},true).ok(),"Start hung child before shutdown");
            check(until([&]{return scanner->activeProcessId()!=0;}),"No active helper");const auto pid=scanner->activeProcessId();
            const auto before=std::chrono::steady_clock::now();scanner.reset();
            check(std::chrono::steady_clock::now()-before<std::chrono::milliseconds(200),"Scanner destructor blocked GUI");
            check(until([&]{return !alive(pid);},5000),"Scanner helper survived owner shutdown");
        }
        else
        {
            Scanner scanner(directory,executable);scanner.setTimeout(std::chrono::milliseconds(1500));
            std::vector<std::string> paths;for(int n=1;n<=4;++n)paths.push_back(args[n].unquoted().toStdString());
            const auto malformed=directory/"broken.vst3";std::ofstream(malformed)<<"broken plugin";
            const auto u8=malformed.u8string();paths.emplace_back(reinterpret_cast<const char*>(u8.data()),u8.size());
            check(scanner.start(paths,true).ok(),"Start watchdog scan");
            check(scanner.start(paths).error==opendaw::control::Error::busy,"Concurrent scan accepted");
            check(until([&]
            {
                const auto before=std::chrono::steady_clock::now();(void)scanner.entries();(void)scanner.status();
                check(std::chrono::steady_clock::now()-before<std::chrono::milliseconds(200),"Catalog/status blocked GUI");
                return !scanner.running();
            }),"Watchdog scan did not finish");
            const auto entries=scanner.entries();
            check(std::count_if(entries.begin(),entries.end(),[](const auto& e){return e.status=="OK";})>=1,"Valid plugin not discovered");
            check(std::count_if(entries.begin(),entries.end(),[](const auto& e){return e.status.find("Timeout")!=std::string::npos;})==2,"Hung and modal plugins were not timed out");
            check(heartbeat.ticks>30,"Message loop did not remain responsive");
            scanner.acknowledgeUi();check(opendaw::diagnostics::flush(),"Diagnostic flush");
            bool hang=false,phase=false,process=false,ack=false;
            for(const auto& line:opendaw::diagnostics::recent())
            {
                const auto entry=juce::JSON::parse(juce::String::fromUTF8(line.c_str()));const auto code=entry["code"].toString();
                hang|=code=="HANG_DETECTED" && entry["operation_id"].toString().isNotEmpty();
                phase|=code=="DLL_LOAD_BEGIN";process|=code=="PROCESS_SNAPSHOT";ack|=code=="UI_ACKNOWLEDGED";
            }
            check(hang && phase && process && ack,"Scanner hang phase/process/UI correlation missing");
            check(scanner.start(paths,false).ok() && until([&]{return !scanner.running();}),"Repeated scan did not finish");
            check(scanner.status().find("4 übersprungen")!=std::string::npos,"Failed plugins not skipped on later scan");
            scanner.setTimeout(std::chrono::seconds(120));
            check(scanner.start({args[3].unquoted().toStdString()},true).ok(),"Start cancellable helper");
            check(until([&]{return scanner.activeProcessId()!=0;}),"No cancellable helper");const auto pid=scanner.activeProcessId();
            const auto before=std::chrono::steady_clock::now();scanner.cancel();
            check(std::chrono::steady_clock::now()-before<std::chrono::milliseconds(200),"Cancellation blocked GUI");
            check(until([&]{return !scanner.running();},5000) && !alive(pid),"Cancelled process survived");
            check(scanner.status().find("abgebrochen")!=std::string::npos,"Cancellation status missing");
            const auto saved=juce::XmlDocument::parse(juce::File(juce::String((directory/"registry.xml").u8string().c_str())));
            check(saved && saved->hasTagName("OPENDAW_PLUGINS"),"Registry not atomically saved");
            const auto beforeReload=scanner.generation();scanner.favourite(entries.front().description.key,true);
            check(until([&]{return scanner.generation()!=beforeReload;}),"Favourite not asynchronously published");
#if JUCE_WINDOWS
            // A sharing violation must preserve the last good registry and report
            // the save error while the UI and scanning continue independently.
            const auto registry=directory/"registry.xml";
            auto handle=CreateFileW(registry.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
            check(handle!=INVALID_HANDLE_VALUE,"Lock registry fixture");
            const bool started=scanner.start({args[1].unquoted().toStdString()},true).ok();
            const bool finished=started && until([&]{return !scanner.running();});CloseHandle(handle);
            check(finished && scanner.status().find("nicht gespeichert")!=std::string::npos,"Registry write failure not reported");
            const auto retained=juce::XmlDocument::parse(juce::File(juce::String(registry.u8string().c_str())));
            check(retained && retained->hasTagName("OPENDAW_PLUGINS"),"Save failure damaged the last registry");
#endif
        }
        std::cout<<"PASS scanner."<<mode<<'\n';return true;
    }
    catch(const std::exception& e){std::cerr<<"FAIL scanner: "<<e.what()<<'\n';return false;}
}
