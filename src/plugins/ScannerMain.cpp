#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "PluginDescription.h"
#include "RegistryFile.h"
#include "PreflightProtocol.h"
#include "PluginPreparation.h"
#include "Vst3Identity.h"
#include "ScanActivity.h"
#include "ScanMetrics.h"
#include "CrashDump.h"
#include <cstdlib>
#include <map>
#include <array>
#if JUCE_LINUX || JUCE_MAC
#include <sys/resource.h>
#endif
#if JUCE_MAC
#include <pthread.h>
#endif
#include <opendaw/model/Diagnostics.h>
#if JUCE_WINDOWS
#include <windows.h>
#endif
namespace {std::function<void(const char*)> nativePhase;
std::function<void(const char*,const char*,const char*,const char*)> reportMetadata;}
extern "C" void opendawVst3ReportMetadata(const char* name,const char* vendor,const char* version,const char* cid) noexcept
{try{if(reportMetadata)reportMetadata(name,vendor,version,cid);}catch(...){}}
extern "C" void opendawVst3HostEvent(int,int) noexcept {}
extern "C" void opendawVst3DiagnosticPhase(const char* phase) noexcept
{try{if(nativePhase)nativePhase(phase);}catch(...){}}
namespace
{
class ActivityPulse final:private juce::Timer
{
public:
    explicit ActivityPulse(opendaw::plugins::ScanActivity& activity):activity_(activity){startTimer(100);}
    ~ActivityPulse() override{stopTimer();}
private:void timerCallback() override{activity_.pulse();}opendaw::plugins::ScanActivity& activity_;
};
class ScannerApplication final : public juce::JUCEApplication, private juce::Logger
{
public:
    const juce::String getApplicationName() override{return "OpenDAWPluginScanner";}
    const juce::String getApplicationVersion() override{return OPENDAW_VERSION;}
    bool moreThanOneInstanceAllowed() override{return true;}
    void initialise(const juce::String& commandLine) override
    {
#if JUCE_LINUX || JUCE_MAC
        // A helper crash is reported through wait4. Do not leave unbounded
        // native core files containing third-party plugin state in QA folders.
        const rlimit coreLimit{0,0};setrlimit(RLIMIT_CORE,&coreLimit);
#endif
#if JUCE_WINDOWS
        SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
#endif
        const auto args=getCommandLineParameterArray();
        preflight_=(args.size()==4 || args.size()==5) && args[0]=="--preflight";
        if(!preflight_ && args.size()!=3 && args.size()!=4){finish(2);return;}
        path_=args[preflight_?1:0];output_=std::filesystem::u8path(args[preflight_?2:1].toStdString());nonce_=args[preflight_?3:2];
        if(args.size()==(preflight_?5:4))opendaw::plugins::configureCrashDump(std::filesystem::u8path(args[preflight_?4:3].toStdString()),nonce_.toStdString());
        // Arguments: --preflight request result nonce. Includes exactly four tokens.
        opendaw::diagnostics::Options logOptions;logOptions.childProcess=true;
        opendaw::diagnostics::configure(output_.parent_path()/"diagnostics",logOptions);
        operation_=std::make_unique<opendaw::diagnostics::Operation>(preflight_?"preflight_child":"scanner_child",nonce_.toStdString());
        activity_=std::make_unique<opendaw::plugins::ScanActivity>(nonce_.toStdString(),false);pulse_=std::make_unique<ActivityPulse>(*activity_);
        opendaw::diagnostics::record("scanner_child","ACTIVITY_IPC",activity_->connected()?"connected=1":"connected=0; CPU and phase-file diagnostics remain available");
        reportMetadata=[this](const char* n,const char* v,const char* version,const char* cid){pluginName_=n;vendor_=v;version_=version;classId_=cid;classMetadata_[pluginName_]={vendor_,version_,classId_};preflightPhase("PLUGIN_METADATA_AVAILABLE");};
        nativePhase=[this](const char* phase){preflightPhase(phase);};
        preflightPhase("HELPER_READY");
        juce::Logger::setCurrentLogger(this);
        result_.setAttribute("nonce",nonce_);format_.addFormat(std::make_unique<juce::VST3PluginFormat>());
        // Queue discovery directly on the message loop. A one-shot Timer
        // first waits for the shared timer thread to post to that same loop.
        const auto queued=opendaw::diagnostics::monotonicMicroseconds();
        if(!juce::MessageManager::callAsync([this,queued]
        {
            if(!finished_)discover(queued);
        }))finish(8);
    }
    void shutdown() override{const bool qaLateFailure=!preflight_ && !found_.isEmpty() && found_[0]->manufacturerName=="OpenDAW QA" && juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_SCANNER_LATE_EXIT",{})=="1";pulse_.reset();if(operation_ && !preflight_)preflightPhase("HELPER_SHUTDOWN_BEGIN");juce::Logger::setCurrentLogger(nullptr);found_.clear();if(operation_ && !preflight_)preflightPhase("HELPER_SHUTDOWN_COMPLETED");nativePhase={};reportMetadata={};operation_.reset();opendaw::diagnostics::shutdown();if(qaLateFailure)std::_Exit(77);}
    void systemRequestedQuit() override{finish(8);}
private:
    void logMessage(const juce::String& message) override
    {
        if(message.containsIgnoreCase("Assertion failure")){assertion_=true;opendaw::diagnostics::record("scanner_child","THREAD_OR_JUCE_ASSERTION");}
        juce::Logger::outputDebugString(message);
    }
    void finish(int code){finished_=true;setApplicationReturnValue(code);quit();}
    void discover(std::uint64_t queued)
    {
        JUCE_ASSERT_MESSAGE_THREAD;
        opendaw::diagnostics::record("scanner_child","DISCOVERY_DISPATCH",
            "queue_us="+std::to_string(opendaw::diagnostics::monotonicMicroseconds()-queued),nonce_.toStdString());
        if(activity_)activity_->pulse(); // Evidence that the dispatch loop entered this callback.
        if(preflight_){runPreflight();return;}
        preflightPhase("DISCOVERY_BEGIN");
#if JUCE_MAC
        preflightPhase("DLL_LOAD_BEGIN"); // CFBundle may execute initializers here.
#endif
        format_.getFormat(0)->findAllTypesForFile(found_,path_);
        preflightPhase("PLUGIN_CLASSES_DETECTED");
        if(found_.isEmpty() || found_.size()>32){finish(3);return;}
        next();
    }
    void preflightPhase(const char* phase)
    {
        const juce::String current(phase);
        // A BEGIN event is an entered operation, never evidence of its return.
        // Keep explicit successful native returns separate from the previous event.
        if(current.endsWith("_OK") || current=="DLL_LOADED" || current=="HELPER_READY"
            || current=="PLUGIN_CLASSES_DETECTED" || current=="PARAMETERS_CHECKED"
            || current=="PLUGIN_VALIDATED" || current=="SCAN_RESULT_WRITTEN" || current=="complete")
            completedPhase_=current;
        if(activity_)activity_->phase();
        const auto cpu=opendaw::plugins::scanThreadCpu();
        operation_->phase(phase,"message_thread="+std::to_string(juce::MessageManager::getInstance()->isThisTheMessageThread())
            +" previous_phase_thread_cpu_ms="+std::to_string(cpu-lastPhaseCpu_),completedPhase_.toStdString());lastPhaseCpu_=cpu;
        juce::XmlElement xml("OPENDAW_PREFLIGHT_PHASE");xml.setAttribute("nonce",nonce_);xml.setAttribute("phase",phase);xml.setAttribute("last_successful_phase",completedPhase_);
#if JUCE_MAC
        std::uint64_t nativeThread{};
        if(pthread_threadid_np(nullptr,&nativeThread)==0)xml.setAttribute("native_thread_id",juce::String(static_cast<juce::int64>(nativeThread)));
#endif
        xml.setAttribute("plugin_name",pluginName_);xml.setAttribute("vendor",vendor_);xml.setAttribute("plugin_version",version_);xml.setAttribute("class_id",classId_);
        const auto phaseText=xml.toString().toStdString();
#if JUCE_MAC
        // Keep the helper watchdog path clear of synchronous rename calls.
        if(!preflight_ && activity_ && activity_->publishPhase(phaseText))return;
#endif
        auto progress=output_;progress+=".phase";
        // Diagnostic progress must not reject an otherwise valid plugin, for
        // example when an indexer temporarily denies replacing this file.
        const auto writeStart=opendaw::diagnostics::monotonicMicroseconds();
        if(!opendaw::plugins::writeRegistry(progress,phaseText))
            opendaw::diagnostics::record("preflight_child","PHASE_WRITE_FAILED",phase,preflightSlot_.description.key);
        const auto writeUs=opendaw::diagnostics::monotonicMicroseconds()-writeStart;
        if(writeUs>=10000)opendaw::diagnostics::record("scanner_child","PHASE_WRITE_SLOW",
            std::string(phase)+" us="+std::to_string(writeUs),nonce_.toStdString());
    }
    void runPreflight()
    {
        if(!opendaw::plugins::readPreflightRequest(std::filesystem::u8path(path_.toStdString()),nonce_,preflightSlot_,preflightRate_,&expectedPresetClassId_))
        {finish(10);return;}
        preflightPhase("instantiate");
#if JUCE_MAC
        // The fresh helper is about to ask JUCE to open a native CFBundle.
        // Preserve the existing cross-platform protocol name for this attempt;
        // Windows/Linux additionally instrument their native loader directly.
        preflightPhase("DLL_LOAD_BEGIN");
#endif
        format_.createPluginInstanceAsync(opendaw::plugins::nativeDescription(preflightSlot_.description),preflightRate_,32,
            [this](std::unique_ptr<juce::AudioPluginInstance> instance,const juce::String&)
            {
                try
                {
                    JUCE_ASSERT_MESSAGE_THREAD;
                    if(!instance){finish(11);return;}
                    preflightPhase("PLUGIN_CREATE_OK");
                    if(!expectedPresetClassId_.empty())
                    {
                        preflightPhase("PRESET_CLASS_VALIDATION");
                        if(opendaw::plugins::nativeInstrumentIdentity(*instance).classId!=expectedPresetClassId_)throw std::runtime_error("VST3 preset class mismatch");
                    }
                    (void)opendaw::plugins::preparePlugin(*instance,preflightSlot_,preflightRate_,nullptr,[this](const char* phase){preflightPhase(phase);});
                    preflightPhase("release_resources");instance->setPlayHead(nullptr);instance->releaseResources();
                    preflightPhase("destroy");instance.reset();preflightPhase("complete");
                    juce::XmlElement result("OPENDAW_PREFLIGHT_RESULT");result.setAttribute("nonce",nonce_);result.setAttribute("ok",!assertion_);
                    finish(!assertion_ && opendaw::plugins::writeRegistry(output_,result.toString().toStdString())?0:12);
                }
                catch(const std::exception&){opendaw::diagnostics::record("preflight_child","FAILED",{},preflightSlot_.description.key);finish(13);}
            });
    }
    void next()
    {
        JUCE_ASSERT_MESSAGE_THREAD;
        if(index_==found_.size())
        {
            if(!found_.isEmpty() && found_[0]->manufacturerName=="OpenDAW QA" && juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_SCANNER_RESPONSE",{})=="invalid")result_.createNewChildElement("INVALID");
            const auto text=result_.toString().toStdString();
            if(assertion_){finish(9);return;}
            if(text.size()>1024*1024){finish(4);return;}
            preflightPhase("SCAN_RESULT_WRITE_BEGIN");
            if(opendaw::plugins::writeRegistry(output_,text)){preflightPhase("SCAN_RESULT_WRITTEN");finish(0);}else finish(5);return;
        }
        auto* description=found_[index_];
        pluginName_=description->name;vendor_=description->manufacturerName;version_=description->version;classId_.clear();
        if(const auto metadata=classMetadata_.find(pluginName_);metadata!=classMetadata_.end())classId_=metadata->second[2];
        preflightPhase("PLUGIN_CREATE_BEGIN");
        if(description->manufacturerName=="OpenDAW QA" && juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_SCANNER_INITIALIZATION",{})=="fail"){finish(6);return;}
        format_.createPluginInstanceAsync(*description,48000,32,
            [this](std::unique_ptr<juce::AudioPluginInstance> instance,const juce::String&)
            {
                JUCE_ASSERT_MESSAGE_THREAD;
                if(!instance){opendaw::diagnostics::record("scanner_child","INITIALIZE_FAILED");finish(6);return;}
                preflightPhase("PARAMETERS_CHECK_BEGIN");
                const auto parameterCount=static_cast<std::size_t>(instance->getParameters().size());
                opendaw::diagnostics::record("scanner_child","PARAMETER_RESOURCES","native_count="+std::to_string(parameterCount)+" estimated_host_bytes="+std::to_string(opendaw::plugins::parameterMemory(parameterCount)));
                if(!opendaw::plugins::parameterResourcesAllowed(parameterCount)){operation_->failure("PARAMETER_RESOURCE_LIMIT","parameter memory budget exceeded");finish(7);return;}
                auto* description=found_[index_++];
                description->numInputChannels=instance->getMainBusNumInputChannels();
                description->numOutputChannels=instance->getMainBusNumOutputChannels();
                auto xml=description->createXml();xml->setAttribute("class_id",classId_);result_.addChildElement(xml.release());preflightPhase("PARAMETERS_CHECKED");
                preflightPhase("PLUGIN_RELEASE_BEGIN");instance.reset();preflightPhase("PLUGIN_VALIDATED"); // Also bound plugin destruction by the parent timeout.
                if(!juce::MessageManager::callAsync([this]{if(!finished_)next();}))finish(8);
            });
    }
    std::unique_ptr<opendaw::plugins::ScanActivity> activity_;std::unique_ptr<ActivityPulse> pulse_;
    std::unique_ptr<opendaw::diagnostics::Operation> operation_;
    std::map<juce::String,std::array<juce::String,3>> classMetadata_;
    juce::String completedPhase_,pluginName_,vendor_,version_,classId_;
    std::uint64_t lastPhaseCpu_{};
    juce::String path_,nonce_;std::filesystem::path output_;
    juce::OwnedArray<juce::PluginDescription> found_;juce::AudioPluginFormatManager format_;
    juce::XmlElement result_{"OPENDAW_SCAN"};int index_{};bool assertion_{};
    std::string expectedPresetClassId_;
    bool preflight_{},finished_{};opendaw::model::PluginSlot preflightSlot_;double preflightRate_{};
};
}
START_JUCE_APPLICATION(ScannerApplication)
