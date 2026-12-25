#pragma once

#include "../engine/DspProfiler.h"
#include "LocalVst3Ipc.h"
#include "PreflightProtocol.h"
#include "ScanFailureReport.h"
#include "ScanScratch.h"
#include <opendaw/control/PluginCommands.h>
#include <opendaw/model/Diagnostics.h>
#include <opendaw/plugins/ParameterDomain.h>
#include <opendaw/plugins/ParameterResources.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <limits>
#include <list>
#include <mutex>
#include <optional>
#include <set>
#include <thread>

namespace opendaw::plugins::localVst3
{
class Processor final : public engine::PluginProcessor
{
    struct Session
    {
        Session(const std::filesystem::path& directory,const std::string& n)
            : scratch(directory), token(n), mapping(n,true) {}

        ~Session()
        {
            if(metadataPath.empty())return;
            std::error_code ec;
            std::filesystem::remove(requestPath,ec);
            std::filesystem::remove(metadataPath,ec);
            auto phase=metadataPath;phase+=".phase";
            std::filesystem::remove(phase,ec);
        }

        void supervise()
        {
            using namespace std::chrono;
            diagnostics::Operation operation("local_vst3",token);
            auto& ipc=*mapping.get();
            auto guiAt=steady_clock::now(), audioAt=guiAt;
            constexpr auto watchdog=seconds(3);
            constexpr auto shutdownGrace=milliseconds(1500);
            std::uint64_t gui=0, audio=0;
            while(child.running() && !ipc.stop.load(std::memory_order_acquire))
            {
                const auto now=steady_clock::now();
                const auto heartbeat=ipc.heartbeat.load(std::memory_order_acquire);
                const auto finished=ipc.completed.load(std::memory_order_acquire);
                if(heartbeat!=gui){gui=heartbeat;guiAt=now;}
                if(finished!=audio || ipc.submitted.load(std::memory_order_acquire)==finished){audio=finished;audioAt=now;}
                const auto stage=ipc.stage.load(std::memory_order_acquire);
                if(stage==Stage::failed){failure=Failure::invalidAudio;break;}
                if(stage==Stage::prepared && now-guiAt>watchdog){failure=Failure::heartbeat;break;}
                if(stage==Stage::prepared && now-audioAt>watchdog){failure=Failure::processing;break;}
                std::this_thread::sleep_for(milliseconds(10));
            }
            if(!ipc.stop.load() && failure.load()==Failure::none)failure=Failure::exited;
            ipc.stop.store(true,std::memory_order_release);
            const auto until=steady_clock::now()+shutdownGrace;
            while(child.running() && steady_clock::now()<until)std::this_thread::sleep_for(milliseconds(10));
            const bool forced=child.running();
            const auto exit=child.exitCode();
            report.sample(child);
            const bool cleaned=child.kill();
            exited.store(cleaned,std::memory_order_release);
            auto phase=metadataPath;phase+=".phase";
            report.phaseFile(phase,juce::String(token));
            if(forced)
                diagnostics::record("local_vst3","ISOLATED_TERMINATE","pid="+std::to_string(pid)+" phase="+report.report.phase);
            if(!cleaned)diagnostics::record("local_vst3","ISOLATED_TERMINATION_UNCONFIRMED");
            const auto finalExit=forced?child.exitCode():exit;
            diagnostics::record("local_vst3","ISOLATED_EXIT","pid="+std::to_string(pid)+
                " exit="+std::to_string(finalExit)+" phase="+report.report.phase);
            const auto reason=failure.load();
            if(forced || !cleaned || reason!=Failure::none)
            {
                report.report.operation="isolated_runtime";
                report.cleanup(cleaned);
                if(reason==Failure::heartbeat)report.timeout("gui_heartbeat",watchdog);
                else if(reason==Failure::processing)report.timeout("audio_progress",watchdog);
                else if(forced && reason==Failure::none)report.timeout("process_exit",shutdownGrace);
                report.finish(report.report.timeoutKind.empty()?
                    diagnostics::classifyFailure(false,false,false,finalExit,reason==Failure::invalidAudio):
                    diagnostics::FailureKind::timeout,finalExit);
                if(cleaned)scratch.retainLog(pid,true);
            }
        }
        enum class Failure : unsigned{none,heartbeat,processing,invalidAudio,exited};
        ScanFailureReport report{{},"isolated_start"};
        static constexpr auto captureBudget=std::chrono::milliseconds(60);
        std::atomic<Failure> failure{Failure::none};
        std::atomic<bool> exited{};
        ScanScratch scratch;
        std::string token;
        Mapping mapping;
        ScanProcess child;
        std::filesystem::path requestPath,metadataPath;
        std::uint32_t pid{};
    };

public:
    class Supervisors
    {
    public:
        ~Supervisors()
        {
            for(const auto& item:active_)
                if(const auto session=item.session.lock())
                    session->mapping.get()->stop.store(true,std::memory_order_release);
            for(auto& item:active_)item.thread.join();
        }

    private:
        friend class Processor;
        struct Work
        {
            std::weak_ptr<Session> session;
            std::shared_ptr<std::atomic<bool>> finished;
            std::thread thread;
        };
        void track(const std::shared_ptr<Session>& session,const std::shared_ptr<std::atomic<bool>>& finished,
                   std::thread& worker)
        {
            std::lock_guard lock(mutex_);
            for(auto item=active_.begin();item!=active_.end();)
            {
                if(item->finished->load(std::memory_order_acquire))
                {
                    item->thread.join();
                    item=active_.erase(item);
                }
                else ++item;
            }
            auto& item=active_.emplace_back();
            item.session=session;
            item.finished=finished;
            item.thread=std::move(worker);
        }
        std::mutex mutex_;
        std::list<Work> active_;
    };

    static std::shared_ptr<Processor> create(Supervisors& supervisors,const std::filesystem::path& directory,const std::filesystem::path& executable,
        const model::PluginSlot& slot,double rate,bool offline,bool nonRealtime,std::string& error,std::stop_token stop,
        std::chrono::milliseconds startup,const std::string& classId,std::string& reportId,bool& terminationConfirmed)
    {
        std::error_code ec;
        std::filesystem::create_directories(directory,ec);
        auto session=std::make_shared<Session>(directory,juce::Uuid().toString().toStdString());
        auto& report=session->report;
        report.report.pluginName=slot.description.name;report.report.vendor=slot.description.vendor;
        report.report.executionMode="local_isolated";
        if(!classId.empty())report.report.classId=classId;
        auto& child=session->child;
        const auto fail=[&](diagnostics::FailureKind kind,std::string message) -> std::shared_ptr<Processor>
        {
            report.sample(child);
            const auto exit=child.exitCode();
            terminationConfirmed=child.kill();
            report.cleanup(terminationConfirmed);
            if(!session->metadataPath.empty())
            {
                auto phase=session->metadataPath;phase+=".phase";
                report.phaseFile(phase,juce::String(session->token));
            }
            if(terminationConfirmed)session->scratch.retainLog(child.id(),true);
            reportId=report.finish(kind,terminationConfirmed?child.exitCode():exit);
            error=std::move(message)+report.phaseSummary();
            if(!terminationConfirmed)error+=" / Prozessende nicht bestätigt";
            return {};
        };
        auto* ipc=session->mapping.get();
        if(!ipc)return fail(diagnostics::FailureKind::hostError,"Cannot map local VST3 transport");
        const auto& token=session->token;
        session->requestPath=session->scratch.path()/("isolated-"+token+"-request.xml");
        session->metadataPath=session->scratch.path()/("isolated-"+token+"-ready.xml");
        if(!writePreflightRequest(session->requestPath,slot,rate,juce::String(token),classId))
            return fail(diagnostics::FailureKind::hostError,"Cannot launch local VST3 process");
        auto arguments=std::make_unique<juce::StringArray>(std::initializer_list<juce::String>{
            fileString(executable),"--isolated-host",fileString(session->requestPath),fileString(session->metadataPath),
            juce::String(token),nonRealtime?"offline":"realtime",juce::String(static_cast<juce::int64>(currentPid()))});

        // Linux sends the helper's parent-death signal when its creating
        // thread exits. Launch and supervise on the same thread, and hand over
        // the child only after startup validation and metadata reads finish.
        struct Supervisor
        {
            std::promise<bool> validated;
            std::thread thread;
            ~Supervisor()
            {
                if(thread.joinable())
                {
                    validated.set_value(false);
                    thread.join();
                }
            }
        } supervisor;
        std::promise<bool> launched;
        auto finished=std::make_shared<std::atomic<bool>>(false);
        auto launchResult=launched.get_future();
        try
        {
            supervisor.thread=std::thread([session,arguments=std::move(arguments),launched=std::move(launched),
                                            finished,validated=supervisor.validated.get_future()]() mutable
            {
                bool started=false;
                try { started=session->child.start(*arguments,session->scratch.path()); }
                catch(...) {}
                arguments.reset();
                launched.set_value(started);
                if(!validated.get())return;
                try { session->supervise(); }
                catch(...)
                {
                    session->failure=Session::Failure::exited;
                    session->mapping.get()->stop.store(true);
                    session->exited.store(session->child.kill(),std::memory_order_release);
                }
                finished->store(true,std::memory_order_release);
            });
        }
        catch(const std::system_error&)
        {
            return fail(diagnostics::FailureKind::hostError,"Cannot supervise local VST3 process");
        }
        if(!launchResult.get())
            return fail(diagnostics::FailureKind::hostError,"Cannot launch local VST3 process");
        session->pid=child.id();
        const auto deadline=std::chrono::steady_clock::now()+startup;
        while(!stop.stop_requested() && std::chrono::steady_clock::now()<deadline && child.running() &&
            ipc->stage.load(std::memory_order_acquire)==Stage::starting)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if(stop.stop_requested())
            return fail(diagnostics::FailureKind::cancelled,"Local VST3 preparation cancelled");
        if(ipc->stage.load(std::memory_order_acquire)!=Stage::prepared || !child.running())
        {
            if(child.running() && std::chrono::steady_clock::now()>=deadline)
            {
                report.timeout("startup",startup);
                return fail(diagnostics::FailureKind::timeout,"Local VST3 preparation timed out");
            }
            return fail(diagnostics::classifyFailure(false,false,false,child.exitCode(),true),"Local VST3 preparation failed");
        }
        auto result=std::shared_ptr<Processor>(new Processor(session,slot,rate,offline));
        try
        {
            if(!result->readMetadata())return fail(diagnostics::FailureKind::invalidData,"Invalid local VST3 metadata");
            if(!slot.description.version.empty() && result->pluginVersion!=slot.description.version)
                return fail(diagnostics::FailureKind::invalidData,"The installed VST3 version differs from the project version");
            // Processor retirement remains non-blocking. The factory waits for
            // its helper supervisors before JUCE and its diagnostics shut down.
            supervisors.track(session,finished,supervisor.thread);
        }
        catch(const std::exception& e)
        {
            return fail(diagnostics::FailureKind::invalidData,e.what());
        }
        supervisor.validated.set_value(true);
        return result;
    }

    ~Processor() override{close();}
    void close() noexcept{ipc_.stop.store(true,std::memory_order_release);}
    void hideEditor() noexcept{ipc_.hideEditor.store(true);}
    bool showEditor() noexcept
    {if(runtimeUnavailable())return false;ipc_.showEditor.store(true);return true;}
    bool runtimeUnavailable() const noexcept override
    {return ipc_.stop.load(std::memory_order_acquire) || ipc_.stage.load(std::memory_order_acquire)!=Stage::prepared;}
    bool exportHealthy() const noexcept override{return !runtimeUnavailable() && !lost_.load();}
    int latency() const noexcept override{return latency_;}
    int parameterIndex(const std::string& id) const override
    {
        const auto found=std::find_if(info.begin(),info.end(),[&](const auto& parameter){return parameter.id==id;});
        return found==info.end()?-1:static_cast<int>(found-info.begin());
    }
    bool parameterIsDiscrete(int index) const noexcept override
    {return index>=0 && static_cast<std::size_t>(index)<info.size() && info[index].discrete;}
    void resetParameters() noexcept override
    {for(std::size_t i=0;i<info.size();++i)parameter(static_cast<int>(i),info[i].value);}
    void parameter(int index,double value) noexcept override
    {
        if(index<0 || static_cast<std::size_t>(index)>=info.size() || !validNormalizedParameterValue(value))return;
        if(values_[index].load(std::memory_order_relaxed)==static_cast<float>(value))return;
        if(input_.parameterCount==input_.parameters.size()){++lost_;return;}
        values_[index].store(static_cast<float>(value),std::memory_order_relaxed);
        input_.parameters[input_.parameterCount++]={static_cast<std::uint16_t>(offset_),static_cast<std::uint16_t>(index),static_cast<float>(value)};
    }
    void midi(std::uint8_t status,std::span<const std::uint8_t> bytes) noexcept override{note(0,status,bytes);}
    void note(std::uint64_t id,std::uint8_t status,std::span<const std::uint8_t> bytes) noexcept override
    {
        const bool append=status==0xf0 && (bytes.empty() || bytes.back()!=0xf7);
        const auto length=bytes.size()+1+append;
        if(length>input_.midi.size()-input_.midiBytes || input_.eventCount==input_.events.size()){++lost_;return;}
        const auto offset=input_.midiBytes;
        input_.midi[offset]=status;
        std::copy(bytes.begin(),bytes.end(),input_.midi.begin()+offset+1);
        if(append)input_.midi[offset+length-1]=0xf7;
        input_.events[input_.eventCount++]={static_cast<std::uint16_t>(offset_),offset,static_cast<std::uint16_t>(length),id};
        input_.midiBytes+=static_cast<std::uint16_t>(length);
    }
    void stop() noexcept override
    {
        const std::array<std::uint8_t,2> sustain{64,0},notes{123,0};
        for(int channel=0;channel<16;++channel){midi(0xb0+channel,sustain);midi(0xb0+channel,notes);}
    }
    void transportStop(const engine::PluginContext& context) noexcept override
    {
        input_.stopContext=context;
        input_.epoch=ipc_.audioEpoch.fetch_add(1,std::memory_order_acq_rel)+1;
        input_.eventCount=input_.midiBytes=0;
        for(unsigned n=0;n<input_.parameterCount;++n)input_.parameters[n].frame=0;
        offset_=0;firstBlock_=block_;
        haveOutput_=queuedOutput_=false;
        ipc_.output.discardPending();
    }
    void process(float& left,float& right,const engine::PluginContext& context) noexcept override
    {
        if(runtimeUnavailable()){left=right=0;return;}
        if(offset_==0)haveOutput_=readOutput();
        if(offset_%quantum_==0)input_.contexts[offset_/quantum_]=context;
        input_.left[offset_]=left;input_.right[offset_]=right;
        left=haveOutput_?output_.left[offset_]:0.f;
        right=haveOutput_?output_.right[offset_]:0.f;
        if(++offset_==frames)
        {
            input_.block=block_++;
            bool queued;
            {
                using Profile = engine::DspProfiler;
                Profile::MeasureIpc timing(&Profile::IpcTiming::pushNs, &Profile::IpcTiming::pushes);
                queued = ipc_.input.push(input_);
            }
            if(queued)
            {
                ++ipc_.submitted;
                using Profile = engine::DspProfiler;
                Profile::MeasureIpc timing(&Profile::IpcTiming::signalNs, &Profile::IpcTiming::signals);
                session_->mapping.notifyAudioInput();
            }
            else ++lost_;
            offset_=input_.eventCount=input_.midiBytes=input_.parameterCount=0;
        }
    }

    bool capture(std::vector<std::uint8_t>& out)
    {
        std::lock_guard lock(control_);
        if(runtimeUnavailable())return false;
        // A reply to an earlier timed-out capture must never become the
        // state of a later save or preset request.
        const auto requested=ipc_.capture.fetch_add(1,std::memory_order_acq_rel)+1;
        const auto until=std::chrono::steady_clock::now()+Session::captureBudget;
        while(ipc_.captured.load(std::memory_order_acquire)!=requested && !runtimeUnavailable() && std::chrono::steady_clock::now()<until)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if(ipc_.captured.load(std::memory_order_acquire)!=requested)
        {
            if(!runtimeUnavailable())diagnostics::event(diagnostics::Level::warn,"local_vst3","ISOLATED_STATE_TIMEOUT",
                "pid="+std::to_string(pid())+" limit_ms="+std::to_string(Session::captureBudget.count()),"STATE_TIMEOUT");
            return false;
        }
        const auto count=ipc_.stateSize.load(std::memory_order_relaxed);
        if(count>ipc_.state.size())return false;
        out.assign(ipc_.state.begin(),ipc_.state.begin()+count);
        return true;
    }
    bool awaitExit(std::stop_token stop) const noexcept
    {
        const auto limit=std::chrono::steady_clock::now()+std::chrono::milliseconds(2500);
        while(!session_->exited.load(std::memory_order_acquire) && !stop.stop_requested() && std::chrono::steady_clock::now()<limit)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return session_->exited.load(std::memory_order_acquire);
    }
    const char* runtimeState() const noexcept
    {
        if(session_->failure.load()!=Session::Failure::none)return "failed";
        if(!runtimeUnavailable())return "running";
        return session_->exited.load()?"stopped":"stopping";
    }
    std::uint32_t pid() const noexcept{return session_->pid;}
    std::uint64_t lost() const noexcept{return lost_.load();}
    std::string error() const
    {
        switch(session_->failure.load())
        {
            case Session::Failure::heartbeat:return "Local VST3 UI heartbeat timed out";
            case Session::Failure::processing:return "Local VST3 audio processing timed out";
            case Session::Failure::invalidAudio:return "Local VST3 returned invalid audio or changed its layout";
            case Session::Failure::exited:return "Local VST3 process exited";
            default:return runtimeUnavailable()?"Local VST3 process stopped":"Local VST3 ready";
        }
    }
    control::PluginParameterInfo parameterData(std::size_t index) const
    {
        auto result=info[index];
        result.value=values_[index].load(std::memory_order_relaxed);
        return result;
    }
    model::PluginSlot slot;
    double rate;
    std::string pluginVersion;
    std::vector<control::PluginParameterInfo> info;

private:
    Processor(std::shared_ptr<Session> session,const model::PluginSlot& descriptor,double rate_,bool offline)
        : slot(descriptor),rate(rate_),session_(std::move(session)),ipc_(*session_->mapping.get()),offline_(offline) {}
    static std::uint32_t currentPid() noexcept
    {
#if JUCE_WINDOWS
        return GetCurrentProcessId();
#elif JUCE_LINUX
        return getpid();
#else
        return 0;
#endif
    }
    bool readMetadata()
    {
        std::error_code ec;
        if(std::filesystem::file_size(session_->metadataPath,ec)>2*1024*1024 || ec)return false;
        auto xml=juce::XmlDocument::parse(juce::File(fileString(session_->metadataPath)));
        if(!xml || !xml->hasTagName("OPENDAW_ISOLATED_PLUGIN") || xml->getStringAttribute("nonce")!=juce::String(session_->token))
            return false;
        const auto latency=xml->getIntAttribute("latency",-1);
        if(latency<0 || latency>65536-int(delayFrames))return false;
        const auto quantum=xml->getIntAttribute("quantum");
        if(quantum!=minQuantum && quantum!=defaultQuantum)return false;
        quantum_=static_cast<unsigned>(quantum);
        latency_=latency+delayFrames;
        pluginVersion=xml->getStringAttribute("version").substring(0,128).toStdString();
        const auto count=static_cast<std::size_t>(xml->getNumChildElements());
        constexpr auto addressableParameters=std::size_t{std::numeric_limits<std::uint16_t>::max()}+1;
        if(count>addressableParameters || !parameterResourcesAllowed(count))
            throw std::runtime_error("Local VST3 parameter metadata exceeds the supported resource budget");
        parameterReservation_.emplace(count);
        info.reserve(count);
        values_=std::make_unique<std::atomic<float>[]>(count);
        std::set<std::string_view> ids;
        for(auto* row:xml->getChildWithTagNameIterator("PARAM"))
        {
            auto id=row->getStringAttribute("id").toStdString();
            auto name=row->getStringAttribute("name").toStdString();
            const auto value=row->getDoubleAttribute("value",-1);
            const auto fallback=row->getDoubleAttribute("default",-1);
            if(!model::validName(id) || !model::validName(name) ||
                !validNormalizedParameterValue(value) || !validNormalizedParameterValue(fallback))return false;
            info.push_back({std::move(id),std::move(name),value,row->getBoolAttribute("automatable"),
                row->getBoolAttribute("discrete"),fallback,row->getIntAttribute("steps")});
            if(!ids.insert(info.back().id).second)return false;
            values_[info.size()-1].store(static_cast<float>(value),std::memory_order_relaxed);
        }
        return true;
    }
    bool readOutput() noexcept
    {
        // The playback delay admits several callbacks of worker jitter. Offline
        // rendering uses the same delay but may wait for each promised block.
        if(block_-firstBlock_<delayBlocks)return false;
        const auto expected=block_-delayBlocks;
        const auto until=offline_?std::chrono::steady_clock::now()+std::chrono::seconds(2):std::chrono::steady_clock::time_point{};
        do
        {
            while(!queuedOutput_ || output_.epoch!=input_.epoch || output_.block<expected)
            {
                {
                    using Profile = engine::DspProfiler;
                    Profile::MeasureIpc timing(&Profile::IpcTiming::popNs, &Profile::IpcTiming::pops);
                    queuedOutput_=ipc_.output.pop(output_);
                }
                if(!queuedOutput_)break;
            }
            if(queuedOutput_ && output_.block==expected){queuedOutput_=false;return true;}
            if(!offline_ || queuedOutput_ || runtimeUnavailable())break;
            std::this_thread::sleep_for(std::chrono::microseconds(250));
        }while(std::chrono::steady_clock::now()<until);
        ++lost_;
        return false;
    }

    std::shared_ptr<Session> session_;
    Shared& ipc_;
    bool offline_{};
    std::mutex control_;
    int latency_{};
    Input input_;
    Output output_;
    std::optional<ParameterReservation> parameterReservation_;
    std::unique_ptr<std::atomic<float>[]> values_;
    std::atomic<std::uint64_t> lost_{};
    unsigned offset_{},quantum_{defaultQuantum};
    std::uint64_t block_{},firstBlock_{};
    bool haveOutput_{},queuedOutput_{};
};
}
