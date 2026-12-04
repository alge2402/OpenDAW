#include <opendaw/AtomicSharedPtr.h>
#include "PluginTestFixtures.h"
#if JUCE_LINUX
#include <opendaw/plugins/LinuxFdCallbacks.h>
#include <unistd.h>
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "GuiHangTests.h"
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/SystemDiagnostics.h>
#include <opendaw/ui/DiagnosticReports.h>
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/model/Diagnostics.h>
#include "../src/plugins/PluginScanner.h"
#include "../src/plugins/PluginDescription.h"
#include "../src/plugins/PreflightProtocol.h"
#include <opendaw/plugins/Vst3Host.h>
#include "PluginLoadStabilityTests.h"
#include <algorithm>
#include <atomic>
#include <fstream>
#include <iostream>
#include <thread>
#include <future>
#include <cmath>

namespace
{
std::vector<juce::Component*> scrollDescendants(juce::Component& root){std::vector<juce::Component*> out;for(auto* c:root.getChildren()){out.push_back(c);auto nested=scrollDescendants(*c);out.insert(out.end(),nested.begin(),nested.end());}return out;}

using namespace opendaw;
void require(bool value,const char* text){if(!value)throw std::runtime_error(text);}
struct Catalog final:control::PluginController
{
    struct Published{std::shared_ptr<const std::vector<control::PluginEntry>> entries;std::uint64_t generation{};};
    opendaw::AtomicSharedPtr<const Published> data;
    mutable std::atomic<unsigned> fullCopies{},views{};
    opendaw::plugins::Scanner* scanner{};
    Catalog()
    {
        auto entries=std::make_shared<std::vector<control::PluginEntry>>();
        for(int i=0;i<4096;++i)
        {
            model::PluginDescription d{"vst3:qa:"+std::to_string(i),"QA instrument "+std::to_string(i),"QA vendor "+std::to_string(i%32),
                "QA/"+std::to_string(i)+".vst3","Instrument",i+1,true,0,2};
            entries->push_back({std::move(d),"OK",false,true,true});
        }
        data.store(std::make_shared<Published>(Published{entries,1}));
    }
    std::vector<control::PluginEntry> catalog() const override
    {
        ++fullCopies;
        // Controlled QA backend latency makes repeated full reads observable.
        std::this_thread::sleep_for(std::chrono::milliseconds(16));return scanner?scanner->entries():*data.load()->entries;
    }
    // This method also compiles against the pre-fix interface. The regression
    // records whether the production API actually uses the immutable view.
    std::shared_ptr<const std::vector<control::PluginEntry>> catalogSnapshot() const override {++views;return scanner?scanner->entriesView():data.load()->entries;}
    std::uint64_t generation() const noexcept override{return scanner?scanner->generation():data.load()->generation;}
    std::uint64_t catalogGeneration() const noexcept override{return scanner?scanner->catalogGeneration():data.load()->generation;}
    std::string scanStatus() const override{return scanner?scanner->status():"QA scan complete";}
    control::Result action(const control::PluginAction&,std::uint64_t) override{return {};}
    std::vector<control::PluginStatus> statuses() const override{return {};}
    std::size_t parameterCount(model::ObjectId) const override{return 0;}
    std::vector<control::PluginParameterInfo> parameters(model::ObjectId,std::size_t,std::size_t) const override{return {};}
    std::optional<control::PluginParameterInfo> parameterInfo(model::ObjectId,const std::string&) const override{return {};}
    control::Result capture(model::ObjectId,std::vector<std::uint8_t>&) override{return {control::Error::pluginUnavailable};}
    std::vector<control::PluginWriteResult> pollWrites() override{return {};}
};
struct Pulse:juce::Timer
{
    std::vector<double> gaps;double last=juce::Time::getMillisecondCounterHiRes();
    Pulse(){startTimer(5);}~Pulse(){stopTimer();}
    void timerCallback() override{const auto now=juce::Time::getMillisecondCounterHiRes();gaps.push_back(now-last);last=now;}
};
template<class F> void until(F condition,int ms=10000)
{
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
    while(!condition() && std::chrono::steady_clock::now()<end)juce::MessageManager::getInstance()->runDispatchLoopUntil(3);
    require(condition(),"GUI regression operation did not finish in budget");
}
void metrics(const std::filesystem::path& directory,Pulse& pulse)
{
    std::sort(pulse.gaps.begin(),pulse.gaps.end());
    auto percentile=[&](double p){return pulse.gaps.empty()?0:pulse.gaps[std::min(pulse.gaps.size()-1,static_cast<std::size_t>(p*pulse.gaps.size()))];};
    std::ofstream out(directory/"heartbeat.json");out<<"{\"samples\":"<<pulse.gaps.size()<<",\"p50_ms\":"<<percentile(.5)<<",\"p95_ms\":"<<percentile(.95)<<",\"p99_ms\":"<<percentile(.99)<<",\"max_ms\":"<<percentile(1)<<"}\n";
    require(!pulse.gaps.empty() && percentile(1)<2000,"QA GUI heartbeat exceeded the production hang threshold");
}
}
bool runGuiHangTests(const juce::StringArray& args)
{
    using namespace opendaw;
    try
    {
        require(args.size()>=3,"Expected GUI regression case and project-local output directory");
        const auto directory=std::filesystem::u8path(args[2].unquoted().toStdString());std::filesystem::create_directories(directory);
        diagnostics::configure(directory/"diagnostics");
#if JUCE_LINUX
        if(args[1]=="fd_lifetime")
        {
            struct Pipe
            {
                int descriptors[2]{-1,-1};bool registered{};
                Pipe(){require(::pipe(descriptors)==0,"Create FD lifecycle fixture");}
                ~Pipe(){if(registered)juce::LinuxEventLoop::unregisterFdCallback(descriptors[0]);for(auto fd:descriptors)if(fd>=0)::close(fd);}
                void unregister(){registered=false;juce::LinuxEventLoop::unregisterFdCallback(descriptors[0]);}
            } first,second;
            int firstCalls{},retiredCalls{},replacementCalls{};
            const auto dropped=plugins::staleLinuxFdCallbacksDropped();
            juce::LinuxEventLoop::registerFdCallback(second.descriptors[0],[&](int){++retiredCalls;});second.registered=true;
            juce::LinuxEventLoop::registerFdCallback(first.descriptors[0],[&](int fd)
            {
                char byte{};require(::read(fd,&byte,1)==1,"Read first FD");++firstCalls;first.unregister();
                // Both FDs were ready in the same poll snapshot. Revoke the
                // second callback and reuse its descriptor before dispatch.
                second.unregister();
                juce::LinuxEventLoop::registerFdCallback(second.descriptors[0],[&](int next)
                {char value{};require(::read(next,&value,1)==1,"Read replacement FD");++replacementCalls;second.unregister();});
                second.registered=true;
            });first.registered=true;
            require(::write(first.descriptors[1],"a",1)==1 && ::write(second.descriptors[1],"b",1)==1,"Queue FD fixture events");
            until([&]{return replacementCalls==1;});
            require(firstCalls==1 && retiredCalls==0 && replacementCalls==1,"Retired FD generation dispatched after unregistration");
            require(plugins::staleLinuxFdCallbacksDropped()>dropped,"FD lifetime test did not exercise a queued retired callback");
            return true;
        }
#endif
        if(args[1]=="timing")
        {
            const auto enqueued=diagnostics::monotonicMicroseconds();auto done=std::make_shared<std::atomic<bool>>();
            juce::MessageManager::callAsync([done,enqueued]{diagnostics::GuiOperation operation("QA_QUEUED",enqueued,{},true);std::this_thread::sleep_for(std::chrono::milliseconds(35));done->store(true);});
            std::this_thread::sleep_for(std::chrono::milliseconds(120));until([&]{return done->load();});
            {diagnostics::GuiOperation operation("QA_FAST",0,{},true);}
            diagnostics::flush();juce::var queued,fast;
            for(const auto& line:diagnostics::recent()){const auto event=juce::JSON::parse(line);if(event["code"].toString()!="GUI_OPERATION_TIMING")continue;if(event["phase"].toString()=="QA_QUEUED")queued=event;if(event["phase"].toString()=="QA_FAST")fast=event;}
            require(queued.isObject() && fast.isObject(),"Missing structured GUI timing");
            require(static_cast<juce::int64>(queued["queue_wait_us"])>=100000 && static_cast<juce::int64>(queued["execution_us"])>=30000,"Queue and execution were not measured independently");
            require(queued["operation_id"].toString()!=fast["operation_id"].toString() && static_cast<juce::int64>(fast["execution_us"])<100000,"Invocation identity reused an earlier operation age");
            require(static_cast<juce::int64>(queued["thread_cpu_us"])<static_cast<juce::int64>(queued["execution_us"]),"CPU/wait distinction missing");return true;
        }
        if(args[1]=="watchdog")
        {
            diagnostics::Heartbeat heartbeat(std::chrono::milliseconds(150));
            struct Pump:juce::Timer{diagnostics::Heartbeat& heartbeat;explicit Pump(diagnostics::Heartbeat& h):heartbeat(h){startTimer(5);}void timerCallback() override{heartbeat.pulse();}}pump(heartbeat);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(25);std::string id;
            {diagnostics::GuiOperation operation("QA_BLOCKED_GUI",0,{},true);id=operation.id();operation.phase("QA_FOREIGN_CALL_BEGIN");std::this_thread::sleep_for(std::chrono::milliseconds(260));}
            juce::MessageManager::getInstance()->runDispatchLoopUntil(80);diagnostics::flush();bool found=false;
            for(const auto& path:diagnostics::reportFiles())
            {
                const auto report=juce::JSON::parse(juce::File(plugins::fileString(path)).loadFileAsString());
                if(report["code"].toString()!="GUI_HANG_REPORT" || report["operation_id"].toString()!=juce::String(id))continue;
                require(report["phase"].toString()=="QA_FOREIGN_CALL_BEGIN" && static_cast<juce::int64>(report["heartbeat_age_ms"])>=150,"Hang attribution/age missing");
                require(static_cast<juce::int64>(report["gui_thread_id"])!=0 && report["process_state"].toString()=="running","Hang thread/process missing");
                require(report["stack_status"].toString().contains("live_unavailable"),"Entry stack misrepresented as live hang stack");
                const auto safe=ui::sanitizedDiagnosticJson(juce::JSON::toString(report).toStdString());
                require(safe.find("entry_stack")==std::string::npos && safe.find("heartbeat_age_ms")!=std::string::npos,"GUI export allowlist leaked stacks or lost metrics");found=true;
            }
            require(found,"Confirmed GUI hang was not persisted with the active invocation ID");
            // Outside an instrumented GUI scope, report uncertainty rather than
            // attributing the hang to an already completed operation.
            const auto fallbackStart=diagnostics::monotonicMicroseconds()/1000;
            std::this_thread::sleep_for(std::chrono::milliseconds(260));
            juce::MessageManager::getInstance()->runDispatchLoopUntil(80);diagnostics::flush();bool uninstrumented=false;
            for(const auto& line:diagnostics::recent()){
                const auto report=juce::JSON::parse(line);
                if(static_cast<juce::int64>(report["monotonic_ms"])>=fallbackStart && report["code"].toString()=="ACTIVE_OPERATION")
                    require(report["operation_id"].toString()!=juce::String(id),"Completed GUI scope was still listed as active");
                if(report["code"].toString()=="GUI_HANG_REPORT" && report["phase"].toString()=="UNINSTRUMENTED_MESSAGE_DISPATCH"){
                    require(report["stack_status"].toString()=="unavailable_without_thread_suspension","Unavailable foreign stack was not explicit");
                    uninstrumented=true;
                }
            }
            require(uninstrumented,"Uninstrumented GUI hang was incorrectly attributed to a completed operation");return true;
        }
        if(args[1]=="files" || args[1]=="startup" || args[1]=="diagnostic_view")
        {
            auto engine=std::make_unique<engine::AudioEngine>();control::CommandService commands(*engine);Pulse pulse;
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
            if(args[1]=="diagnostic_view")
            {
                for(int i=0;i<1100;++i)diagnostics::record("qa","QA_VIEW_EVENT","row="+std::to_string(i));diagnostics::flush();
                {diagnostics::GuiOperation operation("DIAGNOSTICS_WINDOW_BUILD",0,{},true);ui::SystemDiagnostics view(commands);view.addToDesktop(0);view.setVisible(true);juce::MessageManager::getInstance()->runDispatchLoopUntil(1100);}
            }
            else
            {
                std::unique_ptr<ui::MainComponent> component;
                {diagnostics::GuiOperation operation("MAIN_COMPONENT_CONSTRUCTION",0,{},true);component=std::make_unique<ui::MainComponent>(commands);}
                component->addToDesktop(0);component->setVisible(true);
                if(args[1]=="files"){pulse.gaps.clear();pulse.last=juce::Time::getMillisecondCounterHiRes();require(component->runFileIoRegression(directory),"Asynchronous project I/O/error/cancel/stale completion regression");}
                juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
            }
            metrics(directory,pulse);return true;
        }
        if(args[1]=="lifecycle")
        {
            require(args.size()>=6,"QA lifecycle plugin paths missing");
            const auto scanner=fixtures::scannerExecutable();
            plugins::Vst3Host host(directory/"host",std::filesystem::u8path(scanner.getFullPathName().toStdString()));Pulse pulse;
            juce::StringArray request{"--plugin-load-stability-test","sine",args[5].unquoted(),juce::String((directory/"cycles").string())};
            const auto result=runPluginLoadStabilityTests(host,request);metrics(directory,pulse);return result;
        }
        if(args[1]=="graph_cancel")
        {
            require(args.size()>=6,"QA graph cancellation paths missing");
            const auto executable=fixtures::scannerExecutable();
            auto engine=std::make_unique<engine::AudioEngine>();control::CommandService commands(*engine);
            auto host=std::make_shared<plugins::Vst3Host>(directory/"host",std::filesystem::u8path(executable.getFullPathName().toStdString()));
            host->preflightTimeout(std::chrono::seconds(5));host->connect(&commands);commands.setPluginController(host.get());engine->setPluginFactory(host);
            const auto track=commands.execute(control::AddTrack{model::TrackKind::midi,"QA pending instrument"}).id;
            model::PluginDescription description{"vst3:qa:blocked","QA blocked module","OpenDAW QA",args[4].unquoted().toStdString(),"Instrument",1,true,0,2};
            // Establish the asynchronous timer before measuring the transaction.
            // Darwin may finish this short cancellation before its first tick.
            Pulse pulse;until([&]{return !pulse.gaps.empty();},2000);
            pulse.gaps.clear();pulse.last=juce::Time::getMillisecondCounterHiRes();
            const auto loaded=commands.execute(control::PluginTransaction{{control::LoadPlugin{track,0,true,description}}});require(loaded.ok(),"QA pending load request");
            until([&]{return host->activeLoadProcessId()!=0;});juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            const auto start=diagnostics::monotonicMicroseconds();require(commands.execute(control::PluginTransaction{{control::RemovePlugin{loaded.id}}}).ok(),"QA pending remove");
            const auto revision=commands.snapshot().revision;
            until([&]{const auto status=engine->buildStatus();return status->revision==revision && !status->building && !host->activeLoadProcessId();},2000);
            const auto elapsed=diagnostics::monotonicMicroseconds()-start;
            std::ofstream out(directory/"graph.json");out<<"{\"superseded_graph_cancellation_us\":"<<elapsed<<"}\n";
            metrics(directory,pulse);commands.setPluginController(nullptr);host->connect(nullptr);engine->setPluginFactory({});engine->shutdown();return true;
        }
        if(args[1]=="helpers")
        {
            require(args.size()>=6,"QA helper plugin paths missing");
            const auto executable=fixtures::scannerExecutable();
            plugins::Scanner scanner(directory/"scanner",std::filesystem::u8path(executable.getFullPathName().toStdString()),std::vector<std::string>{});
            scanner.setTimeout(std::chrono::milliseconds(1600));scanner.setInactivityTimeout(std::chrono::milliseconds(600));
            auto engine=std::make_unique<engine::AudioEngine>();control::CommandService commands(*engine);Catalog catalog;catalog.scanner=&scanner;commands.setPluginController(&catalog);
            const auto track=commands.execute(control::AddTrack{model::TrackKind::midi,"QA MIDI"}).id;
            const auto clip=commands.execute(control::AddMidiClip{track,{1,1,0},3840}).id;
            require(commands.execute(control::CreateNotes{clip,{{69,0,960,100,1}}}).ok(),"QA MIDI setup");engine->prepare(48000);
            require(engine->waitForGraph(commands.snapshot().revision),"QA audio graph preparation");engine->setPlaying(true);
            std::atomic<unsigned> blocks{},bad{},audible{},overruns{};std::atomic<std::uint64_t> maxRenderUs{};
            std::jthread audio([&](std::stop_token stop){std::array<float,128> l{},r{};while(!stop.stop_requested()){
                const auto before=diagnostics::monotonicMicroseconds();engine->seek(0);{diagnostics::RealtimeScope rt;engine->render(l.data(),r.data(),128);}
                const auto elapsed=diagnostics::monotonicMicroseconds()-before;maxRenderUs.store(std::max(maxRenderUs.load(),elapsed));if(elapsed>2666)++overruns;
                for(const auto sample:l){if(!std::isfinite(sample))++bad;if(std::abs(sample)>1e-6f)++audible;}++blocks;std::this_thread::sleep_for(std::chrono::milliseconds(2));}});
            Pulse pulse;ui::PluginBrowser browser(commands);browser.addToDesktop(0);browser.setVisible(true);
            require(scanner.start({args[3].unquoted().toStdString(),args[4].unquoted().toStdString()},true).ok(),"QA scanner start");unsigned updates=0;
            until([&]{if(++updates%8==0)(void)commands.execute(control::SetTempo{100.0+updates%30});return !scanner.running();},20000);
            const auto entries=scanner.entries();require(std::any_of(entries.begin(),entries.end(),[](const auto& e){return e.status=="OK";}),"Healthy helper lost beside blocked helper");
            require(std::any_of(entries.begin(),entries.end(),[](const auto& e){return e.status.find("Timeout")!=std::string::npos;}),"Blocked QA helper not bounded");
            require(scanner.start({args[4].unquoted().toStdString()},true).ok(),"QA cancellation start");until([&]{return scanner.activeProcessId()!=0;});scanner.cancel();until([&]{return !scanner.running();},5000);
            audio.request_stop();audio.join();engine->suspend();commands.setPluginController(nullptr);metrics(directory,pulse);
            std::ofstream out(directory/"audio.json");out<<"{\"blocks\":"<<blocks<<",\"audible_samples\":"<<audible<<",\"bad_samples\":"<<bad<<",\"offline_deadline_overruns\":"<<overruns<<",\"max_render_us\":"<<maxRenderUs<<",\"hardware_xruns\":null}\n";
            require(blocks>0 && audible>0 && bad==0 && diagnostics::realtimeViolations()==0,"Concurrent scan/graph update corrupted MIDI/audio or entered realtime logging");
            require(catalog.fullCopies==0,"Concurrent GUI polling copied full catalogs");return true;
        }
        if(args[1]=="catalog" || args[1]=="catalog_updates")
        {
            auto engine=std::make_unique<engine::AudioEngine>();control::CommandService commands(*engine);Catalog catalog;commands.setPluginController(&catalog);
            Pulse pulse;juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
            const auto before=juce::Time::getMillisecondCounterHiRes();
            auto browser=std::make_unique<ui::PluginBrowser>(commands);browser->addToDesktop(0);browser->setVisible(true);
            const auto construction=juce::Time::getMillisecondCounterHiRes()-before;
            std::jthread publisher;
            if(args[1]=="catalog_updates")publisher=std::jthread([&](std::stop_token stop){while(!stop.stop_requested()){
                const auto previous=catalog.data.load();auto entries=std::make_shared<std::vector<control::PluginEntry>>(*previous->entries);
                (*entries)[previous->generation%entries->size()].favourite=true;
                catalog.data.store(std::make_shared<Catalog::Published>(Catalog::Published{entries,previous->generation+1}));std::this_thread::sleep_for(std::chrono::milliseconds(75));}});
            juce::MessageManager::getInstance()->runDispatchLoopUntil(args[1]=="catalog_updates"?1600:750);
            if(publisher.joinable()){publisher.request_stop();publisher.join();}
            int items=0;for(auto* child:scrollDescendants(*browser))if(auto* combo=dynamic_cast<juce::ComboBox*>(child))items=std::max(items,combo->getNumItems());
            require(items==4096,"Concurrent snapshot transfer lost browser entries");
            const auto calls=catalog.fullCopies.load();browser.reset();commands.setPluginController(nullptr);
            std::sort(pulse.gaps.begin(),pulse.gaps.end());
            const auto peak=pulse.gaps.empty()?0:pulse.gaps.back();
            const auto typical=pulse.gaps.empty()?0:pulse.gaps[pulse.gaps.size()/2];
            std::ofstream out(directory/"result.json");out<<"{\"full_catalog_reads\":"<<calls<<",\"snapshot_reads\":"<<catalog.views.load()
                <<",\"construction_ms\":"<<construction<<",\"heartbeat_p50_ms\":"<<typical<<",\"heartbeat_max_ms\":"<<peak<<"}\n";out.close();
            std::cout<<"catalog full_reads="<<calls<<" construction_ms="<<construction<<" heartbeat_max_ms="<<peak<<std::endl;
            require(peak<2000,"QA catalog exceeded the production GUI hang threshold");
            require(calls<=1,"Catalog pagination/polling repeatedly copied the complete backend on the message thread");return true;
        }
        throw std::runtime_error("Unknown GUI regression case");
    }
    catch(const std::exception& error){std::cerr<<"FAIL GUI regression: "<<error.what()<<std::endl;return false;}
}
