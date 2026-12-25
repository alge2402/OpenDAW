#pragma once
#include "../src/plugins/PluginScanner.h"
#include <opendaw/ui/DiagnosticReports.h>
#include <opendaw/model/Diagnostics.h>
#include <fstream>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <stdexcept>
namespace
{
inline void failureReportTest(const juce::StringArray& args,const std::filesystem::path& directory,const std::filesystem::path& executable)
{
    using namespace opendaw;using K=diagnostics::FailureKind;
    auto require=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    auto wait=[&](auto ready,int ms=10000){const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);do{if(ready())return;juce::MessageManager::getInstance()->runDispatchLoopUntil(2);}while(std::chrono::steady_clock::now()<end);require(ready(),"Report test wait timed out");};
    auto utf8=[](const std::filesystem::path& p){return juce::String(p.wstring().c_str()).toStdString();};
    const auto mode=args[6];const auto data=directory/("case-"+diagnostics::newOperationId());std::filesystem::create_directories(data);
    diagnostics::configure(data/"diagnostics");
    auto setEnvironment=[](const char* key,const char* value){
#if JUCE_WINDOWS
        SetEnvironmentVariableA(key,value);
#else
        if(value)setenv(key,value,1);else unsetenv(key);
#endif
    };
    struct Reset {decltype(setEnvironment)& set;~Reset(){for(const auto* key:{"OPENDAW_QA_LIFECYCLE_CRASH","OPENDAW_QA_SCANNER_LATE_EXIT","OPENDAW_DIAGNOSTIC_DUMPS","OPENDAW_ALLOW_DIAGNOSTIC_DUMPS","OPENDAW_QA_SCANNER_RESPONSE","OPENDAW_QA_SCANNER_INITIALIZATION"})set(key,nullptr);}} reset{setEnvironment};
    if(mode=="reports_export")
    {
        auto object=new juce::DynamicObject;juce::var input(object);object->setProperty("schema",2);object->setProperty("failure_kind","TIMEOUT");
        object->setProperty("plugin_name","C:\\Users\\Private\\Plugin");object->setProperty("vendor","license=abc");object->setProperty("plugin_version","Bearer abc");
        object->setProperty("detail","token=private-secret");object->setProperty("state","opaque-state-data");object->setProperty("private_path","/home/private");object->setProperty("token","sensitive");
        const auto text=ui::sanitizedDiagnosticJson(juce::JSON::toString(input,true).toStdString());
        for(const auto* secret:{"Private","license=abc","Bearer abc","private-secret","opaque-state-data","/home/private","sensitive"})require(text.find(secret)==text.npos,"Export leaked sensitive content");
        require(text.find("TIMEOUT")!=text.npos && text.find("redacted")!=text.npos,"Export lost safe classification");
        require(!ui::diagnosticExportTargetAllowed(diagnostics::logPath().parent_path()/"reports"/"test.json"),"Export can overwrite internal reports");
        require(ui::diagnosticExportTargetAllowed(data/"export.json"),"Safe export target rejected");return;
    }
    auto scanner=std::make_unique<plugins::Scanner>(data/"registry",mode=="reports_host"?data/"missing-scanner.exe":executable,std::vector<std::string>{});
    scanner->setTimeout(std::chrono::milliseconds(900));scanner->setInactivityTimeout(std::chrono::milliseconds(0));
    auto scan=[&](std::string path,bool force=true){require(scanner->start({std::move(path)},force).ok(),"Report scan rejected");wait([&]{return !scanner->running();});require(diagnostics::flush(),"Report writer failed");};
    auto reportFor=[&](const control::PluginEntry& e){require(!e.reportId.empty(),"Browser entry has no report ID");const auto text=diagnostics::readReport(e.reportId);require(!text.empty(),"Atomic report missing");return juce::JSON::parse(juce::String::fromUTF8(text.c_str()));};
    std::string path;K expected=K::invalidData;
    if(mode=="reports_crash" || mode=="reports_dump")
    {setEnvironment("OPENDAW_ALLOW_DIAGNOSTIC_DUMPS",nullptr);setEnvironment("OPENDAW_DIAGNOSTIC_DUMPS","1");setEnvironment("OPENDAW_QA_LIFECYCLE_CRASH","initialize");if(mode=="reports_dump"){setEnvironment("OPENDAW_DIAGNOSTIC_DUMPS","1");setEnvironment("OPENDAW_ALLOW_DIAGNOSTIC_DUMPS","1");}path=args[1].unquoted().toStdString();scanner->setTimeout(std::chrono::seconds(15));expected=K::crash;}
    else if(mode=="reports_timeout" || mode=="reports_cancel"){path=args[3].unquoted().toStdString();expected=mode=="reports_timeout"?K::timeout:K::cancelled;}
    else if(mode=="reports_unexpected"){path=args[2].unquoted().toStdString();expected=K::unexpectedExit;}
    else if(mode=="reports_metadata"){setEnvironment("OPENDAW_QA_SCANNER_LATE_EXIT","1");scanner->setTimeout(std::chrono::seconds(15));path=args[1].unquoted().toStdString();expected=K::unexpectedExit;}
    else if(mode=="reports_discovery" || mode=="reports_discovery_entry")
    {
        setEnvironment("OPENDAW_QA_SCANNER_INITIALIZATION",mode=="reports_discovery_entry"?"discovery_entry_hang":"discovery_hang");
        path=args[1].unquoted().toStdString();scanner->setTimeout(std::chrono::seconds(4));expected=K::timeout;
    }
    else if(mode=="reports_protocol"){setEnvironment("OPENDAW_QA_SCANNER_RESPONSE","invalid");path=args[1].unquoted().toStdString();scanner->setTimeout(std::chrono::seconds(15));expected=K::invalidData;}
    else if(mode=="reports_initialization"){setEnvironment("OPENDAW_QA_SCANNER_INITIALIZATION","fail");path=args[1].unquoted().toStdString();scanner->setTimeout(std::chrono::seconds(15));expected=K::initialization;}
    else if(mode=="reports_host"){path=args[1].unquoted().toStdString();expected=K::hostError;}
    else if(mode=="reports_history" || mode=="reports_recovery"){path=args[1].unquoted().toStdString();scanner->setTimeout(std::chrono::seconds(15));}
    else {const auto file=data/"invalid.vst3";std::ofstream(file)<<"Not a DLL";path=utf8(file);}
    if(mode=="reports_cancel")
    {
        require(scanner->start({path},true).ok(),"Cancel report scan rejected");wait([&]{return scanner->activeProcessId()!=0;});scanner->cancel();wait([&]{return !scanner->running();});require(diagnostics::flush(),"Cancel flush");
        bool found=false;for(const auto& file:diagnostics::reportFiles()){const auto r=juce::JSON::parse(juce::String::fromUTF8(diagnostics::readReport(file.stem().string()).c_str()));found|=r["failure_kind"].toString()=="CANCELLED";}
        require(found,"Cancellation report missing");require(scanner->entries().empty(),"Cancelled new plugin quarantined as failure");return;
    }
    if(mode=="reports_recovery")
    {
        scan(path);const auto registry=data/"registry"/"registry.xml";scanner.reset();wait([&]{return true;});
        const auto file=juce::File(juce::String(registry.wstring().c_str()));auto xml=juce::XmlDocument::parse(file);require(xml!=nullptr,"Recovery registry");
        xml->getChildByName("MODULE")->setAttribute("status","interrupted");xml->getChildByName("MODULE")->setAttribute("operation_id",diagnostics::newOperationId());require(file.replaceWithText(xml->toString()),"Recovery marker");
        scanner=std::make_unique<plugins::Scanner>(data/"registry",executable);wait([&]{return !scanner->entries().empty();});require(diagnostics::flush(),"Recovery report flush");
        auto entry=scanner->entries().front();require(!entry.processValidated && entry.failureCount==1,"Recovery accepted interrupted plugin");const auto report=reportFor(entry);
        require(report["failure_kind"].toString()=="UNEXPECTED_EXIT" && report["proven_cause"].toString().contains("outcome unavailable"),"Recovery invented crash cause");
        scanner.reset();scanner=std::make_unique<plugins::Scanner>(data/"registry",executable);wait([&]{return !scanner->entries().empty();});require(scanner->entries().front().failureCount==1,"Recovery double counted one interruption");
        scan(path);require(scanner->entries().front().status=="OK" && scanner->entries().front().failureCount==1,"Retry failed to recover plugin");
        scanner.reset();const auto durableId=diagnostics::newOperationId();
        {diagnostics::Operation operation("scanner",durableId);diagnostics::FailureReport durable;durable.kind=K::crash;durable.pluginName="QA";durable.proven="Existing native crash evidence";diagnostics::reportFailure(durable);require(diagnostics::flush(),"Durable crash evidence");}
        xml=juce::XmlDocument::parse(file);require(xml!=nullptr,"Read interrupted commit fixture");xml->getChildByName("MODULE")->setAttribute("status","interrupted");xml->getChildByName("MODULE")->setAttribute("operation_id",durableId);require(file.replaceWithText(xml->toString()),"Interrupted commit fixture");
        scanner=std::make_unique<plugins::Scanner>(data/"registry",executable);wait([&]{return !scanner->entries().empty();});entry=scanner->entries().front();
        require(entry.failureCount==2 && entry.reportId==durableId && reportFor(entry)["proven_cause"].toString()=="Existing native crash evidence","Recovery overwrote proven crash evidence");return;
    }
    if(mode=="reports_history")
    {
        scan(path);auto entry=scanner->entries().front();scanner->skipAutomatic(entry.description.key,true);wait([&]{return scanner->entries().front().skipAutomatic;});
        scanner.reset();scanner=std::make_unique<plugins::Scanner>(data/"registry",executable);wait([&]{return !scanner->entries().empty();});require(scanner->entries().front().skipAutomatic,"Skip preference not persisted");
        require(scanner->start({path},false).ok(),"Automatic skip scan");wait([&]{return !scanner->running();});require(scanner->status().find("1 übersprungen")!=std::string::npos,"Explicit skip ignored");
        setEnvironment("OPENDAW_QA_SCANNER_LATE_EXIT","1");scan(path);entry=scanner->entries().front();require(entry.failureCount==1 && !entry.lastFailureUtc.empty(),"First failure history");
        scan(path);entry=scanner->entries().front();require(entry.failureCount==2,"Repeated failures not counted");
        setEnvironment("OPENDAW_QA_SCANNER_LATE_EXIT",nullptr);scan(path);entry=scanner->entries().front();require(entry.status=="OK" && entry.processValidated && entry.failureCount==2,"Failure history permanently disabled plugin");return;
    }
    scan(path);const auto entries=scanner->entries();require(entries.size()==1 && !entries.front().processValidated,"Failed plugin disappeared or became loadable");
    const auto report=reportFor(entries.front());require(report["failure_kind"].toString()==diagnostics::failureCode(expected),"Wrong report failure category");
    for(const auto* field:{"plugin_name","vendor","plugin_version","vst3_class_id","host_version","os","operation","helper_phase","helper_last_successful_phase","elapsed_ms","helper_process_id","exit_code","thread_ids","proven_cause","suspected_cause","operation_id","report_id"})require(report.hasProperty(field),"Required report field missing");
    require(!report["proven_cause"].toString().isEmpty() && !report["suspected_cause"].toString().isEmpty(),"Evidence not separated from speculation");
    if(mode=="reports_host")require(report["thread_ids"].size()==0,"Failed launch sampled unrelated system threads");
    if(mode!="reports_host")require(static_cast<juce::int64>(report["helper_process_id"])!=0,"Helper PID missing");
    if(mode=="reports_timeout")require(report["dump_status"].toString()=="disabled" && static_cast<juce::int64>(report["exit_code"])==92,"Timeout mislabeled or dumped");
    if(mode=="reports_discovery" || mode=="reports_discovery_entry")
    {
        const auto phase=mode=="reports_discovery_entry"?"MODULE_ENTRY_BEGIN":"MODULE_EXIT_BEGIN";
        require(entries.front().metadataValidated && entries.front().classId.size()==32,"Discovery checkpoint lost its stable class identity");
        require(report["helper_phase"].toString()==phase,"Discovery timeout phase was lost");
        require(report["timeout_kind"].toString()=="total" && static_cast<juce::int64>(report["time_limit_ms"])==4000 &&
            report["cleanup_status"].toString()=="confirmed","Timeout report lost its limit or cleanup status");
        scanner.reset();scanner=std::make_unique<plugins::Scanner>(data/"registry",executable);
        wait([&]{return !scanner->entries().empty();});
        require(scanner->entries().front().metadataValidated && !scanner->entries().front().processValidated,"Checkpoint was promoted to full validation on registry reload");
    }
    if(mode=="reports_metadata"){require(report["vst3_class_id"].toString().length()==32,"Full VST3 class ID unavailable after discovery");require(report["plugin_version"].toString()!="unavailable" && report["vendor"].toString()=="OpenDAW QA","Known plugin metadata not recovered");}
    if(mode=="reports_crash")require(report["dump_status"].toString()!="captured_local_only","Dump generated without permission gate");
    if(mode=="reports_dump"){require(report["dump_status"].toString()=="captured_local_only","Enabled crash dump not generated");const auto dump=diagnostics::logPath().parent_path()/"reports"/(entries.front().reportId+".dmp");require(std::filesystem::file_size(dump)>32,"Crash dump missing");}
    const auto log=diagnostics::recent();bool correlated=false;for(const auto& line:log)correlated|=line.find(entries.front().reportId)!=line.npos && line.find("PLUGIN_FAILURE_REPORT")!=line.npos;require(correlated,"Report not available in system JSONL diagnostics");
}
}
