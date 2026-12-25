#include "PluginLoadStabilityTests.h"
#include "../src/plugins/PluginDescription.h"
#include <opendaw/model/Diagnostics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <future>
#include <thread>
#include <iostream>
#include <cmath>
#include <fstream>
#if JUCE_WINDOWS
#include <windows.h>
#endif
namespace opendaw::plugins
{
struct Vst3HostTestAccess
{
    static std::weak_ptr<void> lifetime(const Vst3Host& host){return host.impl_;}
};
}
namespace
{
void check(bool ok,const std::string& text){if(!ok)throw std::runtime_error(text);}
struct Heartbeat:juce::Timer
{
    Heartbeat(){startTimer(5);}~Heartbeat() override{stopTimer();}
    int ticks{};void timerCallback() override{++ticks;}
};
void testEnvironment(const char* key,const char* value)
{
#if JUCE_WINDOWS
    SetEnvironmentVariableA(key,value && *value?value:nullptr);
#else
    if(value && *value)setenv(key,value,1);else unsetenv(key);
#endif
}
void fault(const char* phase){testEnvironment("OPENDAW_QA_LIFECYCLE_FAULT",phase);}
template<class F> bool until(F done,int ms=30000)
{
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
    do{if(done())return true;juce::MessageManager::getInstance()->runDispatchLoopUntil(2);}while(std::chrono::steady_clock::now()<end);
    return done();
}
struct Outcome
{
    std::shared_ptr<opendaw::engine::PluginProcessor> node;std::string error;
    int heartbeat{};std::uint32_t cancelledPid{};std::chrono::milliseconds elapsed{};
};
Outcome create(opendaw::plugins::Vst3Host& host,const opendaw::model::PluginSlot& slot,bool cancel=false)
{
    Outcome result;Heartbeat heartbeat;const auto before=std::chrono::steady_clock::now();
    std::promise<std::shared_ptr<opendaw::engine::PluginProcessor>> promise;auto future=promise.get_future();
    std::jthread worker([&](std::stop_token stop){try{promise.set_value(host.create(slot,48000,result.error,stop));}catch(...){promise.set_exception(std::current_exception());}});
    const auto done=until([&]
    {
        if(cancel && !result.cancelledPid && host.activeLoadProcessId())
        {result.cancelledPid=host.activeLoadProcessId();worker.request_stop();}
        (void)host.statuses();
        return future.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;
    });
    if(!done){worker.request_stop();throw std::runtime_error("Host creation did not complete");}
    result.node=future.get();worker.join();result.heartbeat=heartbeat.ticks;
    result.elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-before);
    return result;
}
}
bool runPluginLoadStabilityTests(opendaw::plugins::Vst3Host& host,const juce::StringArray& args)
{
    try
    {
        check(args.size()==4,"Expected mode / plugin / data arguments");fault("");
        const auto directory=std::filesystem::u8path(args[3].unquoted().toStdString());
        opendaw::diagnostics::configure(directory/"diagnostics");
        const auto scanner=std::filesystem::u8path(juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile(
#if JUCE_WINDOWS
            "OpenDAWPluginScanner.exe"
#else
            "OpenDAWPluginScanner"
#endif
        ).getFullPathName().toStdString());
        if(args[1]=="queued_cancel" || args[1]=="queued_timeout")
        {
            juce::OwnedArray<juce::PluginDescription> descriptions;juce::VST3PluginFormat formats;
            formats.findAllTypesForFile(descriptions,args[2].unquoted());check(!descriptions.isEmpty(),"No queued-cancel descriptor");
            opendaw::model::PluginSlot slot;slot.id=1;slot.description=opendaw::plugins::description(*descriptions[0]);slot.inputs=2;slot.outputs=2;
            auto trial=std::make_unique<opendaw::plugins::Vst3Host>(directory/"queued",scanner);
            const auto lifetime=opendaw::plugins::Vst3HostTestAccess::lifetime(*trial);
            if(args[1]=="queued_timeout"){trial->preflightTimeout(std::chrono::seconds(4));trial->instanceTimeout(std::chrono::milliseconds(250));}
            std::promise<std::shared_ptr<opendaw::engine::PluginProcessor>> promise;auto future=promise.get_future();std::string error;
            std::jthread worker([&](std::stop_token stop){promise.set_value(trial->create(slot,48000,error,stop));});
            if(args[1]=="queued_timeout")
            {
                check(future.wait_for(std::chrono::seconds(6))==std::future_status::ready,"Independent host queue deadline did not expire");
                check(!future.get() && error.find("Gesamtzeitlimit")!=std::string::npos,"Queue timeout classified as a preflight failure");worker.join();
                trial.reset();
                check(lifetime.expired(),"Cancelled queued callback retained the destroyed host before GUI dispatch");
                juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
                std::cout<<"PASS independent preflight and host queue timeout, cancelled callback dispatched safely"<<std::endl;return true;
            }
            bool sawHelper=false;const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(25);
            // Deliberately do not dispatch the host UI: only the helper pumps its
            // own messages. Cancel the callback queued after its successful setup.
            while(std::chrono::steady_clock::now()<end)
            {const auto pid=trial->activeLoadProcessId();sawHelper=sawHelper || pid!=0;if(sawHelper && pid==0)break;std::this_thread::sleep_for(std::chrono::milliseconds(5));}
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            if(future.wait_for(std::chrono::milliseconds(0))==std::future_status::ready)
            {auto unexpected=future.get();worker.join();throw std::runtime_error("Expected a pending main-thread callback: "+error);}
            check(sawHelper,"Expected the helper before a pending main-thread callback");
            worker.request_stop();check(future.wait_for(std::chrono::seconds(3))==std::future_status::ready,"Queued cancellation waits for the UI thread");
            check(!future.get() && error.find("abgebrochen")!=std::string::npos,"Queued callback was not cancelled");worker.join();
            trial.reset();
            check(lifetime.expired(),"Cancelled queued callback retained the destroyed host before GUI dispatch");
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
            std::cout<<"PASS queued callback cancelled before host destruction and later dispatched safely"<<std::endl;return true;
        }
        juce::OwnedArray<juce::PluginDescription> found;
        const auto mode=args[1];const bool moduleFault=mode=="modulehang" || mode=="modal";
        juce::VST3PluginFormat format;
        if(moduleFault)
        {
            auto* d=new juce::PluginDescription;d->name="QA module fault";d->manufacturerName="OpenDAW QA";
            d->pluginFormatName="VST3";d->fileOrIdentifier=args[2].unquoted();d->uniqueId=1;d->numInputChannels=d->numOutputChannels=2;found.add(d);
        }
        else format.findAllTypesForFile(found,args[2].unquoted());
        check(!found.isEmpty(),"No VST3 classes found");
        if(mode=="isolated_prepare")
        {
            opendaw::plugins::Vst3Host trial(directory/"isolated",scanner);
            trial.isolatedModules({juce::File(found[0]->fileOrIdentifier).getFileName().toStdString()});
            trial.instanceTimeout(std::chrono::seconds(4));
            opendaw::model::PluginSlot slot;slot.id=1;slot.description=opendaw::plugins::description(*found[0]);
            slot.inputs=0;slot.outputs=2;slot.instrument=true;
            fault("prepare");
            const auto failed=create(trial,slot);fault("");
            check(!failed.node && failed.heartbeat>=10,"Isolated startup fault blocked the UI or returned a node");
            const auto progress=trial.loadProgress();
            check(!progress->empty() && !progress->front().reportId.empty(),"Isolated startup report missing");
            const auto report=juce::JSON::parse(juce::String::fromUTF8(opendaw::diagnostics::readReport(progress->front().reportId).c_str()));
            check(report["timeout_kind"].toString()=="startup" && report["execution_mode"].toString()=="local_isolated" &&
                report["cleanup_status"].toString()=="confirmed" && report["helper_phase"].toString().isNotEmpty(),
                "Isolated startup phase or cleanup was not recorded");
#if JUCE_WINDOWS
            const auto pid=static_cast<DWORD>(static_cast<juce::int64>(report["helper_process_id"]));
            check(pid!=0,"Missing isolated helper PID");
            if(auto process=OpenProcess(SYNCHRONIZE,FALSE,pid))
            {
                const auto dead=WaitForSingleObject(process,0)==WAIT_OBJECT_0;
                CloseHandle(process);
                check(dead,"Isolated helper survived its timeout");
            }
#endif
            testEnvironment("OPENDAW_QA_PARAMETER_COUNT","4200");
            const auto retry=create(trial,slot);
            testEnvironment("OPENDAW_QA_PARAMETER_COUNT","");
            check(retry.node!=nullptr,"Isolated retry failed: "+retry.error);
            check(trial.parameterCount(slot.id)>=4200 && trial.parameters(slot.id,4199,1).size()==1,
                "Isolated worker rejected or hid parameters above 4096");
            opendaw::engine::PluginContext context;context.sampleRate=48000;context.playing=true;
            const std::array<std::uint8_t,2> note{60,100};
            retry.node->midi(0x90,note);
            float peak=0.f;
            const auto start=std::chrono::steady_clock::now();
            for(int frame=0;frame<4800;++frame)
            {
                float left=0.f,right=0.f;context.frame=frame;
                retry.node->process(left,right,context);
                check(std::isfinite(left) && std::isfinite(right),"Non-finite audio after retry");
                peak=std::max(peak,std::abs(left));
                if(frame%256==255)std::this_thread::sleep_until(start+std::chrono::microseconds((frame+1)*1000000LL/48000));
            }
            check(peak>0.0001f,"Isolated retry did not produce audio");
            std::vector<std::uint8_t> state;
            check(trial.capture(slot.id,state).ok() && !state.empty(),"Isolated state capture after retry failed");
            std::cout<<"PASS isolated startup cleanup, retry, PCM peak="<<peak<<" state_bytes="<<state.size()<<std::endl;
            return true;
        }
        const bool malformed=mode=="invalid";
        const bool lifecycleFault=mode=="prepare" || mode=="state" || mode=="initialize" || mode=="release";
        const bool failing=lifecycleFault || moduleFault || malformed;
        const bool cancelling=mode=="cancel";
        bool allPassed=true;
        std::cout<<"Discovery completed before lifecycle test: "<<found.size()<<" classes"<<std::endl;
        for(auto* description:found)for(int cycle=0;cycle<(failing || cancelling?1:3);++cycle)
        {
            opendaw::plugins::Vst3Host trial(directory/(std::to_string(description->uniqueId)+"-"+std::to_string(cycle)),scanner);
            trial.loadTimeout(std::chrono::seconds(failing?2:20));
            opendaw::model::PluginSlot slot;slot.id=1;slot.description=opendaw::plugins::description(*description);
            slot.inputs=description->isInstrument?0:2;slot.outputs=2;slot.instrument=description->isInstrument;
            if(malformed){const auto bad=directory/"invalid.vst3";std::filesystem::create_directories(directory);std::ofstream(bad)<<"not a VST3 plugin";slot.description.path=bad.string();}
            if(mode=="state")
            {
                juce::AudioPluginFormatManager formats;formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
                juce::String error;auto prototype=formats.createPluginInstance(*description,48000,32,error);
                check(prototype!=nullptr,"State prototype failed");juce::MemoryBlock state;prototype->getStateInformation(state);
                check(state.getSize()>0,"No native state captured");const auto* begin=static_cast<const std::uint8_t*>(state.getData());slot.state.assign(begin,begin+state.getSize());
            }
            if(lifecycleFault || cancelling)fault(cancelling?"prepare":mode.toRawUTF8());
            auto result=create(trial,slot,cancelling);fault("");
            if(failing)
            {
                const auto expected=mode=="state"?"state_restore":mode=="initialize"?"COMPONENT_CREATE_BEGIN":moduleFault?"DLL_LOAD_BEGIN":malformed?"PLUGIN_CREATE_FAILED":mode=="release"?"release":"prepare";
                // VST3 prepareToPlay can enter the QA processor from SetActive.
                const bool expectedPhase=result.error.find(expected)!=std::string::npos ||
                    (mode=="prepare" && result.error.find("SET_ACTIVE_BEGIN")!=std::string::npos);
                check(!result.node && expectedPhase && (malformed || result.heartbeat>=10),"Unsafe lifecycle request not rejected while UI dispatches: "+result.error);
                std::cout<<"PASS rejected "<<mode<<" heartbeat="<<result.heartbeat<<" elapsed_ms="<<result.elapsed.count()<<" "<<result.error<<std::endl;
                check(trial.activeLoadProcessId()==0,"Failed helper still active");
                if(lifecycleFault)
                {
                    const auto failedProgress=trial.loadProgress();
                    const auto firstReport=failedProgress->front().reportId;
                    check(!firstReport.empty(),"Missing preflight failure report");
                    result=create(trial,slot);
                    check(result.node!=nullptr,"Healthy retry with the same configuration failed: "+result.error);
                    check(trial.activeLoadProcessId()==0,"Retry left a helper running");
                }
            }
            else if(cancelling)
            {
                check(!result.node && result.cancelledPid && result.error.find("bgebrochen")!=std::string::npos
                    && result.elapsed<std::chrono::seconds(3) && trial.activeLoadProcessId()==0,"Helper cancellation / owner shutdown did not complete");
#if JUCE_WINDOWS
                if(auto process=OpenProcess(SYNCHRONIZE,FALSE,result.cancelledPid))
                {const auto dead=WaitForSingleObject(process,0)==WAIT_OBJECT_0;CloseHandle(process);check(dead,"Cancelled helper survived");}
#endif
            }
            else if(!result.node && mode=="installed")
            {std::cerr<<"FAIL installed class "<<description->name<<": "<<result.error<<std::endl;allPassed=false;continue;}
            else check(result.node!=nullptr,"Plugin creation failed: "+result.error);
            if(result.node)
            {
                std::atomic<std::uint64_t> rendered{};
                std::jthread render([node=result.node,&rendered](std::stop_token stop)
                {
                    opendaw::engine::PluginContext context;context.playing=true;
                    while(!stop.stop_requested()){float l=.05f,r=.05f;node->process(l,r,context);++context.frame;context.tick+=.04;rendered.fetch_add(1,std::memory_order_relaxed);}
                });
                if(!failing)
                {auto second=slot;second.id=2;const auto concurrent=create(trial,second);check(concurrent.node!=nullptr,"Loading while DSP runs failed: "+concurrent.error);}
                for(int n=0;n<3;++n){check(trial.action({opendaw::control::PluginActionKind::editor,1},0).ok(),"Open native/generic editor failed");juce::MessageManager::getInstance()->runDispatchLoopUntil(10);trial.closeEditors();}
#if JUCE_WINDOWS
                if(mode=="sine")
                {
                    auto pending=std::make_shared<bool>(true),closed=std::make_shared<bool>(false);
                    juce::Timer::callAfterDelay(5,[owner=&trial,pending,closed]{if(*pending){*closed=true;owner->closeEditors();}});
                    SetEnvironmentVariableA("OPENDAW_QA_EDITOR_PUMP","1");
                    const auto opened=trial.action({opendaw::control::PluginActionKind::editor,1},0);
                    *pending=false;SetEnvironmentVariableA("OPENDAW_QA_EDITOR_PUMP",nullptr);
                    check(*closed && !opened.ok(),"Nested editor constructor resurrected a window after closeEditors");
                }
#endif
                render.request_stop();render.join();
                check(rendered.load()>0,"DSP did not progress during lifecycle operations");
                std::vector<std::uint8_t> state;check(trial.capture(1,state).ok(),"Native state capture failed");
                result.node.reset();trial.closeEditors();trial.drainDisposals();
            }
            std::cout<<"PASS plugin load "<<description->name<<" mode="<<mode<<" cycle="<<cycle<<" heartbeat="<<result.heartbeat<<std::endl;
        }
        return allPassed;
    }
    catch(const std::exception& e){fault("");testEnvironment("OPENDAW_QA_PARAMETER_COUNT","");std::cerr<<"FAIL plugin load: "<<e.what()<<std::endl;return false;}
}
