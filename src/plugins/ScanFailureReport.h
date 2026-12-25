#pragma once
#include "ScanProcess.h"
#include <juce_core/juce_core.h>
#include <opendaw/model/Diagnostics.h>
namespace opendaw::plugins
{
// Called exclusively by scanner/preflight workers. No thread suspension, stack
// walking, plugin state, environment, command line, or full paths in reports.
struct ScanFailureReport
{
    diagnostics::FailureReport report;
    std::chrono::steady_clock::time_point started{std::chrono::steady_clock::now()},nextThreadSample{};
    explicit ScanFailureReport(const std::filesystem::path& module,std::string operation="scan")
    {
        report.pluginName=diagnostics::assetName(module);report.vendor="unavailable";report.pluginVersion="unavailable";report.classId="unavailable";
        report.hostVersion=OPENDAW_VERSION;report.os=juce::SystemStats::getOperatingSystemName().toStdString();report.operation=std::move(operation);
        report.executionMode="scan_helper";
    }
    void phaseFile(const std::filesystem::path& file,const juce::String& nonce)
    {
        std::error_code ec;const auto size=std::filesystem::file_size(file,ec);if(ec || size>16384)return;
        const auto path=file.u8string();
        const auto xml=juce::XmlDocument::parse(juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(path.data()),static_cast<int>(path.size()))));
        phaseData(xml.get(),nonce);
    }
    void phaseData(const juce::XmlElement* xml,const juce::String& nonce)
    {
        if(!xml || !xml->hasTagName("OPENDAW_PREFLIGHT_PHASE") || xml->getStringAttribute("nonce")!=nonce)return;
        report.phase=xml->getStringAttribute("phase","unavailable").substring(0,64).toStdString();
        report.lastSuccessfulPhase=xml->getStringAttribute("last_successful_phase","unavailable").substring(0,64).toStdString();
#if JUCE_WINDOWS || JUCE_MAC
        const auto thread=xml->getStringAttribute("native_thread_id").getLargeIntValue();
        if(report.threadIds.empty() && thread>0 && static_cast<std::uint64_t>(thread)<=UINT32_MAX)
            report.threadIds={static_cast<std::uint32_t>(thread)};
#endif
        for(const auto& field:{"plugin_name","vendor","plugin_version","class_id"})
        {
            const auto value=xml->getStringAttribute(field).substring(0,100).toStdString();if(value.empty())continue;
            if(std::string_view(field)=="plugin_name")report.pluginName=value;
            else if(std::string_view(field)=="vendor")report.vendor=value;
            else if(std::string_view(field)=="plugin_version")report.pluginVersion=value;
            else report.classId=value;
        }
    }
    void sample(const ScanProcess& process)
    {report.processId=process.id();report.cpu100ns=process.cpuTime();report.peakMemoryBytes=process.peakMemory();if(std::chrono::steady_clock::now()>=nextThreadSample){const auto ids=process.threadIds();if(!ids.empty())report.threadIds=ids;nextThreadSample=std::chrono::steady_clock::now()+std::chrono::seconds(1);}}
    void timeout(std::string kind,std::chrono::milliseconds limit)
    {
        report.timeoutKind=std::move(kind);
        report.timeLimitMs=static_cast<std::uint64_t>(limit.count());
    }
    void cleanup(bool confirmed)
    {
        report.cleanupStatus=report.processId==0?"not_started":confirmed?"confirmed":"unconfirmed";
    }
    std::string phaseSummary() const
    {
        std::string text=" ["+report.phase+" / zuletzt "+report.lastSuccessfulPhase+
            " / "+std::to_string(report.durationMs)+" ms";
        if(report.timeLimitMs)text+=" / Limit "+std::to_string(report.timeLimitMs)+" ms";
        if(report.processId)text+=" / PID "+std::to_string(report.processId);
        return text+"]";
    }
    std::string finish(diagnostics::FailureKind kind,std::uint32_t exit)
    {
        report.kind=kind;report.exitCode=exit;report.durationMs=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
        using K=diagnostics::FailureKind;
        if(report.proven.empty())report.proven=kind==K::timeout?"Configured time limit reached. Underlying cause is unknown":
            kind==K::cancelled?(report.processId?"Cancellation requested; host requested helper termination":"Cancellation requested before helper start"):kind==K::crash?"Helper terminated with Windows exception status":
            kind==K::unexpectedExit?"Helper exited with nonzero application status; process validation failed":kind==K::initialization?"Plugin instantiation returned failure":
            kind==K::invalidData?"Plugin metadata or helper response failed validation":"Host scanner operation failed";
#if JUCE_LINUX || JUCE_MAC
        if(kind==K::crash && (exit&0xffffff00u)==0x80000000u)
            report.proven="Helper terminated with POSIX signal "+std::to_string(exit&0xffu);
#endif
        report.suspected=(kind==K::timeout || kind==K::crash || kind==K::unexpectedExit)?"Plugin or host defect possible; responsible module and root cause not proven":"Root cause not established";
        if(kind==K::crash)
        {
            const auto directory=diagnostics::logPath().parent_path()/"reports";const auto id=diagnostics::Operation::currentId();
            const auto temporary=directory/(id+".dmp.tmp");const auto target=directory/(id+".dmp");std::error_code ec;
            if(std::filesystem::is_regular_file(temporary,ec)){std::filesystem::rename(temporary,target,ec);report.dumpStatus=ec?"capture_failed":"captured_local_only";}
            else report.dumpStatus="disabled_or_unavailable";
        }
        const auto id=diagnostics::reportFailure(report);
        // reportFailure queues the JSON asynchronously. Do not publish a
        // completed scan and its report link before the writer has committed
        // that report. This bounded barrier runs only on scanner/preflight
        // workers, never on the message or audio thread.
        if(!id.empty() && !diagnostics::flush())diagnostics::record("scanner","FAILURE_REPORT_WRITE_FAILED");
        return id;
    }
};
}
