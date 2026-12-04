#pragma once
#include "PreflightProtocol.h"
#include "ScanProcess.h"
#include "ScanFailureReport.h"
#include "ScanActivity.h"
#include "ScanScratch.h"
#include <opendaw/model/Diagnostics.h>
#include <stop_token>
#include <thread>
#include <map>

namespace opendaw::plugins
{
// Owned by the graph/control worker. This routine never loads a plugin DLL in
// the host and never acquires a JUCE MessageManagerLock.
inline std::string preflightPlugin(const std::filesystem::path& directory,
    const std::filesystem::path& executable,const model::PluginSlot& slot,double rate,
    std::chrono::milliseconds timeout,std::stop_token stop,std::atomic<std::uint32_t>& pid,std::chrono::milliseconds inactivity=std::chrono::seconds(20),std::string* failureReportId=nullptr,bool* terminationConfirmed=nullptr,const std::string& expectedClassId={})
{
    ScanFailureReport report(std::filesystem::u8path(slot.description.path),"preflight");
    report.report.pluginName=slot.description.name;report.report.vendor=slot.description.vendor;
    auto finish=[&](diagnostics::FailureKind kind,std::uint32_t exit){auto id=report.finish(kind,exit);if(failureReportId)*failureReportId=std::move(id);};
    std::error_code ec;std::filesystem::create_directories(directory,ec);
    if(ec){finish(diagnostics::FailureKind::hostError,0);return "Plugin-Vorabprüfung: Verzeichnis nicht verfügbar";}
    const auto nonce=juce::String(diagnostics::Operation::currentId().empty()?diagnostics::newOperationId():diagnostics::Operation::currentId());
    const ScanScratch scratch(directory);
    const auto request=scratch.path()/(nonce.toStdString()+".preflight.xml");
    const auto result=scratch.path()/(nonce.toStdString()+".result.xml");
    auto progress=result;progress+=".phase";
    struct Cleanup
    {
        std::filesystem::path request,result,progress;std::atomic<std::uint32_t>& pid;
        ~Cleanup(){std::error_code ignored;std::filesystem::remove(request,ignored);std::filesystem::remove(result,ignored);std::filesystem::remove(progress,ignored);pid.store(0);}
    } cleanup{request,result,progress,pid};
    if(stop.stop_requested()){finish(diagnostics::FailureKind::cancelled,0);return "Plugin-Aufbau abgebrochen";}
    if(!writePreflightRequest(request,slot,rate,nonce,expectedClassId)){finish(diagnostics::FailureKind::hostError,0);return "Plugin-Vorabprüfung: Anfrage konnte nicht geschrieben werden";}
    diagnostics::record("plugin_load","PREFLIGHT_BEGIN",diagnostics::assetName(std::filesystem::u8path(slot.description.path)),slot.description.key);
    ScanActivity activity(nonce.toStdString(),true);ActivityWatch watch(activity);
    std::string failure;std::uint32_t exit{};bool timedOut=false,cancelled=false,startFailed=false;
    {
        ScanProcess child;
        if(!child.start({fileString(executable),"--preflight",fileString(request),fileString(result),nonce,fileString(diagnostics::logPath().parent_path()/"reports")},directory))
            {failure="Hilfsprozess konnte nicht starten";startFailed=true;}
        report.sample(child);
        pid.store(child.id());
        diagnostics::record("plugin_load","PREFLIGHT_PROCESS",std::to_string(child.id()),slot.description.key);
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        auto nextSample=std::chrono::steady_clock::now();
        auto nextReport=nextSample+std::chrono::seconds(5);
        while(failure.empty() && child.running())
        {
            if(stop.stop_requested()){failure="Abgebrochen";cancelled=true;break;}
            const auto now=std::chrono::steady_clock::now();if(now>=nextSample){report.sample(child);watch.sample(child.cpuTime());nextSample=now+std::chrono::milliseconds(100);}
            if(now>=nextReport){diagnostics::record("plugin_load","PREFLIGHT_ACTIVITY",watch.detail());nextReport=now+std::chrono::seconds(5);}
            if(now>=deadline){failure="Timeout / Gesamtzeitlimit";timedOut=true;diagnostics::event(diagnostics::Level::warn,"plugin_load",watch.active()?"PREFLIGHT_DEADLINE_WITH_ACTIVITY":"PREFLIGHT_DEADLINE_WITHOUT_ACTIVITY",watch.detail(),"TOTAL_TIMEOUT");break;}
            if(inactivity.count()>0 && watch.idleFor()>=inactivity){failure="Timeout / keine beobachtbare Aktivität";timedOut=true;diagnostics::event(diagnostics::Level::warn,"plugin_load","PREFLIGHT_STALLED",watch.detail(),"INACTIVITY_TIMEOUT");break;}
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        if(timedOut)
        {
            const auto size=std::filesystem::file_size(progress,ec);
            if(!ec && size<4096)if(auto xml=juce::XmlDocument::parse(juce::File(fileString(progress)));xml && xml->getStringAttribute("nonce")==nonce)
            {
                diagnostics::Operation::currentPhase(xml->getStringAttribute("phase").substring(0,64).toStdString(),xml->getStringAttribute("last_successful_phase").substring(0,64).toStdString());
                diagnostics::event(diagnostics::Level::warn,"plugin_load","LAST_HELPER_PHASE",xml->getStringAttribute("phase").substring(0,64).toStdString());
            }
            diagnostics::captureHang("plugin preflight deadline exceeded",child.id());
        }
        report.sample(child);
        if(!failure.empty() && !child.kill()){if(terminationConfirmed)*terminationConfirmed=false;failure+="; Prozessende nicht bestätigt";diagnostics::record("plugin_load","PREFLIGHT_TERMINATION_FAILED",{},slot.description.key);}
        exit=child.exitCode();
    }
    if(failure.empty() && exit!=0)failure=exit==13?"Plugin-Konfiguration / Metadaten abgewiesen":
        exit==11?"Instanziierung fehlgeschlagen":"Hilfsprozess beendet / Fehlercode "+std::to_string(exit);
    if(failure.empty())
    {
        const auto size=std::filesystem::file_size(result,ec);
        if(ec || size>4096)failure="Keine gültige Antwort";
        else
        {
            auto xml=juce::XmlDocument::parse(juce::File(fileString(result)));
            if(!xml || !xml->hasTagName("OPENDAW_PREFLIGHT_RESULT") || xml->getStringAttribute("nonce")!=nonce
                || !xml->getBoolAttribute("ok"))failure="Ungültige Antwort";
        }
    }
    scratch.retainLog(pid.load(),!failure.empty());
    if(failure.empty()){diagnostics::record("plugin_load","PREFLIGHT_OK",{},slot.description.key);return {};}
    std::string phase="start";
    const auto size=std::filesystem::file_size(progress,ec);
    if(!ec && size<4096)
        if(auto xml=juce::XmlDocument::parse(juce::File(fileString(progress)));xml && xml->getStringAttribute("nonce")==nonce)
        {
            phase=xml->getStringAttribute("phase").substring(0,64).toStdString();
            diagnostics::Operation::currentPhase(phase,xml->getStringAttribute("last_successful_phase").substring(0,64).toStdString());
        }
    report.phaseFile(progress,nonce);
    finish(diagnostics::classifyFailure(timedOut,cancelled,startFailed,exit,exit==0 && !timedOut && !cancelled && !startFailed),exit);
    diagnostics::record("plugin_load",cancelled?"PREFLIGHT_CANCELLED":"PREFLIGHT_FAILED",phase+": "+failure,slot.description.key);
    return "Plugin-Vorabprüfung "+phase+": "+failure;
}
}
