#include <opendaw/AtomicSharedPtr.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "PluginScanner.h"
#include "PluginDescription.h"
#include "ScanProcess.h"
#include "ScanFailureReport.h"
#include "ScanActivity.h"
#include "RegistryFile.h"
#include "ScanScratch.h"
#include "ModuleSignature.h"
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <ctime>
#include <map>
#include <optional>
#include <set>
#include <thread>
#include <future>
namespace opendaw::plugins
{
std::vector<std::string> defaultVst3Directories()
{
    using F=juce::File;std::vector<std::string> paths;
    auto add=[&](const F& f){paths.push_back(f.getFullPathName().toStdString());};
#if JUCE_WINDOWS
    const auto local=juce::SystemStats::getEnvironmentVariable("LOCALAPPDATA",{});
    if(local.isNotEmpty())add(F(local).getChildFile("Programs/Common/VST3"));
    add(F(juce::SystemStats::getEnvironmentVariable("ProgramFiles","C:\\Program Files")).getChildFile("Common Files/VST3"));
    add(F::getSpecialLocation(F::currentExecutableFile).getParentDirectory().getChildFile("VST3"));
#elif JUCE_MAC
    add(F::getSpecialLocation(F::userHomeDirectory).getChildFile("Library/Audio/Plug-Ins/VST3"));add(F("/Library/Audio/Plug-Ins/VST3"));
    add(F::getSpecialLocation(F::currentApplicationFile).getChildFile("Contents/VST3"));
#else
    add(F::getSpecialLocation(F::userHomeDirectory).getChildFile(".vst3"));
    for(const auto* p:{"/usr/lib64/vst3","/usr/lib/vst3","/usr/local/lib64/vst3","/usr/local/lib/vst3"})add(F(p));
    add(F::getSpecialLocation(F::currentExecutableFile).getParentDirectory().getChildFile("vst3"));
#endif
    return paths;
}
namespace
{
struct ScannerWorkers
{
    std::mutex mutex;std::condition_variable completed;unsigned active{};
};
ScannerWorkers scannerWorkers;
juce::String nativePath(const std::filesystem::path& p){const auto u=p.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(u.data()),static_cast<int>(u.size()));}
bool vst3(const std::filesystem::path& p){return nativePath(p.extension()).equalsIgnoreCase(".vst3");}
bool matchesCandidate(const std::filesystem::path& candidate,const juce::String& reported)
{
    if(juce::File(reported)==juce::File(nativePath(candidate)))return true;
#if JUCE_WINDOWS
    // VST3 discovery can report the binary when a bundle has no moduleinfo.json.
    // Accept only the layout that the Windows VST3 loader can open for this host.
    const wchar_t* architectures[]={
#if defined(_M_ARM64EC)
        L"arm64ec-win",L"arm64x-win",L"x86_64-win"
#elif defined(_M_ARM64) || defined(__aarch64__)
        L"arm64-win",L"arm64x-win"
#elif defined(_M_ARM) || defined(__arm__)
        L"arm-win"
#elif JUCE_64BIT
        L"x86_64-win"
#else
        L"x86-win"
#endif
    };
    const auto hasType=[](const std::filesystem::path& file,bool directory)
    {
        const auto attributes=GetFileAttributesW(file.c_str());
        return attributes!=INVALID_FILE_ATTRIBUTES && !(attributes&FILE_ATTRIBUTE_REPARSE_POINT)
            && ((attributes&FILE_ATTRIBUTE_DIRECTORY)!=0)==directory;
    };
    if(!vst3(candidate) || !hasType(candidate,true))return false;
    const auto contents=candidate/L"Contents";
    if(!hasType(contents,true))return false;
    for(const auto* architecture:architectures)
    {
        const auto folder=contents/architecture;
        const auto binary=folder/candidate.filename();
        if(reported.replaceCharacter('/','\\').equalsIgnoreCase(nativePath(binary).replaceCharacter('/','\\')))
            return hasType(folder,true) && hasType(binary,false);
    }
#endif
    return false;
}
std::string moduleKey(const std::string& path)
{
    auto normalized=nativePath(std::filesystem::absolute(std::filesystem::u8path(path)).lexically_normal());
#if JUCE_WINDOWS
    normalized=normalized.toLowerCase();
#endif
    return normalized.toStdString();
}
std::string utcNow()
{
    const auto now=std::time(nullptr);std::tm utc{};
#if JUCE_WINDOWS
    gmtime_s(&utc,&now);
#else
    gmtime_r(&now,&utc);
#endif
    char text[32]{};std::strftime(text,sizeof(text),"%Y-%m-%dT%H:%M:%SZ",&utc);return text;
}
}
struct Scanner::State
{
    struct Snapshot {std::vector<control::PluginEntry> entries;std::string status{"Scanner wird vorbereitet"};std::uint64_t generation{1};std::string operationId;std::uint64_t catalogGeneration{1};control::PluginScanProgress progress;};
    struct Request {std::vector<std::string> paths;bool force{};std::stop_source stop;std::string id;int workers{2};std::vector<std::string> serial;};
    std::filesystem::path directory,executable;
    opendaw::AtomicSharedPtr<const Snapshot> snapshot{std::make_shared<Snapshot>()};
    std::atomic<bool> running{};
    std::atomic<std::uint32_t> pid{};
    std::atomic<int> timeoutMs{60000},inactivityMs{20000};
    int parallelism{2};std::vector<std::string> serialPlugins;
    // This mutex protects only command handoff. No filesystem/plugin/JUCE calls
    // run under it, and the UI reads immutable snapshots without this mutex.
    std::mutex commands;std::condition_variable wake;
    bool closing{};std::optional<Request> pending;std::stop_source current;std::string currentOperationId;
    std::vector<std::pair<std::string,bool>> favourites,skipChanges;
    struct FailureHistory {std::string reportId,lastUtc;std::uint32_t count{};bool skip{};};
    std::map<std::string,FailureHistory> failures;
    // The following fields belong exclusively to the background worker.
    std::vector<control::PluginEntry> entries;
    std::vector<std::string> roots;
    std::optional<std::vector<std::string>> defaultPaths;
    std::map<std::string,std::string> blocked;
    struct Module {std::string signature,status,checkedAt,fingerprint,operationId;};
    std::map<std::string,Module> modules;
    std::string status{"Noch kein Scan gestartet"};bool saveError{};
    control::PluginScanProgress progress;
    std::atomic<std::uint64_t> requestedAt{};
    std::uint64_t acknowledgedGeneration{}; // message thread only
    void syncMetadata()
    {
        for(auto& e:entries)if(const auto m=modules.find(moduleKey(e.description.path));m!=modules.end())
        {e.fileSignature=m->second.signature;e.lastScanUtc=m->second.checkedAt;}
        for(auto& e:entries)if(const auto f=failures.find(moduleKey(e.description.path));f!=failures.end())
        {e.reportId=f->second.reportId;e.lastFailureUtc=f->second.lastUtc;e.failureCount=f->second.count;e.skipAutomatic=f->second.skip;}
    }
    void publish()
    {
        syncMetadata();progress.processed=progress.successful+progress.failed+progress.skipped;
        const auto previous=snapshot.load();auto id=diagnostics::Operation::currentId();if(id.empty())id=previous->operationId;
        const auto contentRevision=previous->catalogGeneration+(entries!=previous->entries?1:0);
        snapshot.store(std::make_shared<Snapshot>(Snapshot{entries,status,previous->generation+1,std::move(id),contentRevision,progress}));
    }
    bool applyFavourites()
    {
        std::vector<std::pair<std::string,bool>> changes,skips;
        {std::lock_guard lock(commands);changes.swap(favourites);skips.swap(skipChanges);}
        for(const auto& [key,value]:changes)for(auto& entry:entries)if(entry.description.key==key)entry.favourite=value;
        for(const auto& [key,value]:skips)for(auto& entry:entries)if(entry.description.key==key)failures[moduleKey(entry.description.path)].skip=value;
        if(!changes.empty() || !skips.empty()){save();publish();}return !changes.empty() || !skips.empty();
    }
    void load()
    {
        std::error_code ec;std::filesystem::create_directories(directory,ec);
        const auto path=directory/"registry.xml";const auto size=std::filesystem::file_size(path,ec);
        if(ec)return;
        if(size>32*1024*1024){diagnostics::record("scanner","REGISTRY_TOO_LARGE");return;}
        auto xml=juce::XmlDocument::parse(juce::File(nativePath(path)));
        if(!xml || !xml->hasTagName("OPENDAW_PLUGINS")){diagnostics::record("scanner","REGISTRY_INVALID");return;}
        std::set<std::pair<std::string,std::string>> identities;
        for(auto* e:xml->getChildIterator())
        {
            if(e->hasTagName("ROOT")){if(roots.size()<16)roots.push_back(e->getStringAttribute("path").toStdString());continue;}
            if(e->hasTagName("ERROR_HISTORY"))
            {const auto path=e->getStringAttribute("path").toStdString();if(failures.size()<4096 && model::validSourcePath(path))failures[moduleKey(path)]={e->getStringAttribute("report_id").substring(0,128).toStdString(),e->getStringAttribute("last_utc").substring(0,64).toStdString(),static_cast<std::uint32_t>(std::max(0,e->getIntAttribute("count"))),e->getBoolAttribute("skip")};continue;}
            if(e->hasTagName("FAILURE")){const auto path=e->getStringAttribute("path").toStdString();if(blocked.size()<4096 && model::validSourcePath(path))blocked[moduleKey(path)]=e->getStringAttribute("code").substring(0,128).toStdString();continue;}
            if(e->hasTagName("MODULE"))
            {
                const auto path=e->getStringAttribute("path").toStdString();const auto signature=e->getStringAttribute("signature");
                if(xml->getIntAttribute("cache_version")==1 && modules.size()<4096 && model::validSourcePath(path)
                   && e->getStringAttribute("status").isNotEmpty() && juce::Time::fromISO8601(e->getStringAttribute("checked_utc")).toMilliseconds()>0
                   && (signature.isEmpty() || (signature.length()==64 && signature.containsOnly("0123456789abcdef"))))
                    modules[moduleKey(path)]={signature.toStdString(),e->getStringAttribute("status").substring(0,512).toStdString(),e->getStringAttribute("checked_utc").substring(0,64).toStdString(),
                        e->getStringAttribute("fingerprint").length()==64 && e->getStringAttribute("fingerprint").containsOnly("0123456789abcdef")?e->getStringAttribute("fingerprint").toStdString():std::string{},e->getStringAttribute("operation_id").substring(0,128).toStdString()};
                continue;
            }
            if(entries.size()>=4096)continue;
            auto* desc=e->getChildByName("PLUGIN");juce::PluginDescription p;if(!desc || !p.loadFromXml(*desc))continue;
            auto d=description(p);if(e->hasAttribute("key"))d.key=e->getStringAttribute("key").toStdString();
            if(model::validPluginDescription(d) && identities.emplace(moduleKey(d.path),d.key).second)
            {
                control::PluginEntry entry{std::move(d),e->getStringAttribute("status").substring(0,512).toStdString(),e->getBoolAttribute("favourite"),e->getBoolAttribute("metadata_valid",e->getStringAttribute("status")=="OK"),e->getBoolAttribute("process_valid",e->getStringAttribute("status")=="OK")};
                entry.version=e->getStringAttribute("plugin_version",p.version).substring(0,128).toStdString();
                entry.description.version=entry.version;
                entry.classId=e->getStringAttribute("class_id").toStdString();if(!validClassId(entry.classId))entry.classId.clear();entries.push_back(std::move(entry));
            }
        }
        bool recovered=false;
        for(auto& [path,m]:modules)if(m.status=="interrupted")
        {
            auto& history=failures[path];
            // Persist the operation ID before launching a helper. Recovery uses
            // it to avoid duplicating a report if only the registry commit was lost.
            if(history.reportId!=m.operationId || history.reportId.empty())
            {
                // A report may already be durable while the final registry
                // transaction was interrupted. Preserve that stronger evidence.
                const auto existing=juce::JSON::parse(juce::String::fromUTF8(diagnostics::readReport(m.operationId).c_str()));
                const bool recorded=existing.isObject() && existing["report_id"].toString()==juce::String(m.operationId)
                    && existing["operation_id"].toString()==juce::String(m.operationId) && existing["code"].toString()=="PLUGIN_FAILURE_REPORT";
                if(recorded)history.reportId=m.operationId;
                else
                {
                    diagnostics::Operation operation("scanner",m.operationId);ScanFailureReport report(std::filesystem::u8path(path),"scan_recovery");
                    report.report.proven="Previous host session ended with a durable in-progress marker; helper outcome unavailable";
                    report.report.kind=diagnostics::FailureKind::unexpectedExit;report.report.suspected="Termination reason unavailable; a plugin crash is not proven";
                    history.reportId=diagnostics::reportFailure(report.report);
                }
                if(!recorded || existing["failure_kind"].toString()!="CANCELLED")
                {history.lastUtc=recorded?juce::Time(static_cast<juce::int64>(existing["time_ms"])).toISO8601(true).toStdString():utcNow();history.count=std::min(history.count+1,1000000u);}
                m.operationId=history.reportId;recovered=true;
            }
            for(auto& e:entries)if(moduleKey(e.description.path)==path){e.status="Vorherige Prüfung unterbrochen (Programmabbruch)";e.processValidated=false;}
        }
        if(recovered)save();
        status="Registry geladen: "+std::to_string(entries.size())+" Plugins";
        diagnostics::record("scanner","REGISTRY_LOADED","entries="+std::to_string(entries.size()));
    }
    void save()
    {
        const auto previousPhase=progress.phase;
        if(progress.state==control::PluginOperationState::running){progress.phase="REGISTRY_SAVE";publish();}
        ScanMetric metric("REGISTRY_COST");
        juce::XmlElement xml("OPENDAW_PLUGINS");
        xml.setAttribute("cache_version",1);
        for(const auto& root:roots){auto* r=xml.createNewChildElement("ROOT");r->setAttribute("path",juce::String::fromUTF8(root.c_str()));}
        for(const auto& [path,f]:failures){auto* r=xml.createNewChildElement("ERROR_HISTORY");r->setAttribute("path",juce::String::fromUTF8(path.c_str()));r->setAttribute("report_id",f.reportId);r->setAttribute("last_utc",f.lastUtc);r->setAttribute("count",static_cast<int>(f.count));r->setAttribute("skip",f.skip);}
        for(const auto& [path,code]:blocked){auto* r=xml.createNewChildElement("FAILURE");r->setAttribute("path",juce::String::fromUTF8(path.c_str()));r->setAttribute("code",code);}
        for(const auto& [path,module]:modules)
        {auto* r=xml.createNewChildElement("MODULE");r->setAttribute("path",juce::String::fromUTF8(path.c_str()));r->setAttribute("signature",module.signature);r->setAttribute("status",module.status);r->setAttribute("checked_utc",module.checkedAt);r->setAttribute("fingerprint",module.fingerprint);r->setAttribute("operation_id",module.operationId);}
        for(const auto& entry:entries)
        {auto* e=xml.createNewChildElement("ENTRY");e->setAttribute("key",entry.description.key);e->setAttribute("class_id",entry.classId);e->setAttribute("plugin_version",entry.version);e->setAttribute("status",entry.status);e->setAttribute("favourite",entry.favourite);e->setAttribute("metadata_valid",entry.metadataValidated);e->setAttribute("process_valid",entry.processValidated);e->addChildElement(nativeDescription(entry.description).createXml().release());}
        const auto text=xml.toString().toStdString();
        if(!writeRegistry(directory/"registry.xml",text)){saveError=true;diagnostics::record("scanner","REGISTRY_WRITE_FAILED");}
        progress.phase=previousPhase;
    }
    struct Validation {std::vector<control::PluginEntry> found;std::string failure;bool stable{},cancelled{};std::uint32_t exit{};std::string reportId;bool terminationConfirmed{true};};
    Validation validate(const std::filesystem::path& candidate,const std::optional<std::string>& signature,
                        const std::optional<std::string>& fingerprint,std::stop_token stop,const std::string& id,std::atomic<std::uint32_t>& pid)
    {
        diagnostics::Operation candidateOperation("scanner",id);ScanMetric metric("VALIDATION_COST");
        if(stop.stop_requested()){ScanFailureReport report(candidate);return {{},"Abgebrochen",false,true,0,report.finish(diagnostics::FailureKind::cancelled,0)};}
        const auto path=nativePath(candidate);const auto utf8=path.toStdString();const auto name=diagnostics::assetName(candidate);
        const auto nonce=juce::String(candidateOperation.id());
        const ScanScratch scratch(directory);
        const auto resultFile=scratch.path()/(nonce.toStdString()+".scan.xml");
        ScanActivity activity(candidateOperation.id(),true);ActivityWatch progressWatch(activity);
        std::string failure;std::uint32_t exit=0;bool timedOut=false,cancelled=false,startFailed=false,terminationConfirmed=true;
        ScanFailureReport report(candidate);
        const auto totalBudget=std::chrono::milliseconds(timeoutMs.load());
        const auto idleBudget=std::chrono::milliseconds(inactivityMs.load());
        auto recoverPhase=[&]
        {
#if JUCE_MAC
            if(terminationConfirmed)
            {
                const auto phase=activity.lastPhaseAfterExit();
                if(!phase.empty())
                {
                    const auto xml=juce::XmlDocument::parse(juce::String::fromUTF8(phase.data(),int(phase.size())));
                    report.phaseData(xml.get(),nonce);
                    if(xml && xml->getStringAttribute("nonce")==nonce)
                        candidateOperation.phase(report.report.phase,"last helper progress",report.report.lastSuccessfulPhase);
                    return;
                }
            }
#endif
            auto progress=resultFile;progress+=".phase";
            report.phaseFile(progress,nonce);
            candidateOperation.phase(report.report.phase,"last helper progress",report.report.lastSuccessfulPhase);
        };
        {
            ScanProcess child;
            const juce::StringArray args{nativePath(executable),path,nativePath(resultFile),nonce,nativePath(diagnostics::logPath().parent_path()/"reports")};
            candidateOperation.phase("HELPER_START_REQUESTED",name);
            if(!child.start(args,directory)){failure="Hostfehler: Hilfsprozess konnte nicht starten";startFailed=true;}
            report.sample(child);
            pid.store(child.id());if(!startFailed)candidateOperation.phase("HELPER_STARTED","pid="+std::to_string(child.id())+" timeout_ms="+std::to_string(totalBudget.count()));
            const auto deadline=std::chrono::steady_clock::now()+totalBudget;
            auto nextSample=std::chrono::steady_clock::now();
            auto nextReport=nextSample+std::chrono::seconds(5);
            while(failure.empty() && child.running())
            {
                // The watchdog never performs disk I/O or registry saves.
                // Queued favourites are applied after this candidate ends.
                if(stop.stop_requested()){failure="Abgebrochen";cancelled=true;break;}
                const auto now=std::chrono::steady_clock::now();
                if(now>=nextSample){report.sample(child);progressWatch.sample(child.cpuTime());nextSample=now+std::chrono::milliseconds(100);}
                if(now>=nextReport){diagnostics::record("scanner","SCAN_ACTIVITY",progressWatch.detail());nextReport=now+std::chrono::seconds(5);}
                if(now>=deadline){failure="Timeout / Gesamtzeitlimit";timedOut=true;report.timeout("total",totalBudget);diagnostics::event(diagnostics::Level::warn,"scanner",progressWatch.active()?"SCAN_DEADLINE_WITH_ACTIVITY":"SCAN_DEADLINE_WITHOUT_ACTIVITY",progressWatch.detail(),"TOTAL_TIMEOUT");break;}
                if(idleBudget.count()>0 && progressWatch.idleFor()>=idleBudget){failure="Timeout / keine beobachtbare Aktivität";timedOut=true;report.timeout("inactivity",idleBudget);diagnostics::event(diagnostics::Level::warn,"scanner","SCAN_STALLED",progressWatch.detail(),"INACTIVITY_TIMEOUT");break;}
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            if(!failure.empty())
            {
                diagnostics::event(diagnostics::Level::warn,"scanner","HELPER_ABORT_REASON",cancelled?"cancel_requested":timedOut?"deadline_exceeded":"helper_start_failed",cancelled?"CANCELLED":timedOut?"TIMEOUT":"HOST_ERROR");
                if(timedOut)diagnostics::captureHang("scanner helper deadline exceeded",child.id());
            }
            report.sample(child);
            exit=child.exitCode();
#if JUCE_WINDOWS
            terminationConfirmed=child.kill();
#else
            terminationConfirmed=failure.empty() || child.kill();
#endif
            if(!failure.empty())exit=child.exitCode();
            report.cleanup(terminationConfirmed);
            if(!terminationConfirmed)
            {
                if(failure.empty())failure="Prozessende nicht bestätigt";
                else failure+=" / Prozessende nicht bestätigt";
                diagnostics::record("scanner","PROCESS_TERMINATION_FAILED",name);
            }
            // Resource sampling is an observation, not completion of the
            // currently blocked native call. Preserve the recovered child phase.
            diagnostics::record("scanner","HELPER_RESOURCES","cpu_ms="+std::to_string(child.cpuTime()/10000)+" peak_rss_bytes="+std::to_string(child.peakMemory()));
        } // Job closes here, so plugin descendants cannot survive a scan.
        const auto helperPid=pid.exchange(0);
        recoverPhase();
        if(exit!=0 && failure.empty())diagnostics::event(diagnostics::Level::error,"scanner","HELPER_EXIT_FAILURE",exit==7?"PARAMETER_RESOURCE_LIMIT":exit==9?"JUCE_ASSERTION":exit==6?"INSTANTIATION_FAILED":"helper exited abnormally",std::to_string(exit));
        diagnostics::record("scanner","HELPER_EXIT","exit_code="+std::to_string(exit));
        auto helperPhase=resultFile;helperPhase+=".phase";
        auto checkpoint=resultFile;checkpoint+=".discovery";
        struct Cleanup
        {
            std::filesystem::path result,phase,checkpoint;
            ~Cleanup(){for(const auto* file:{&result,&phase,&checkpoint}){std::error_code ec;std::filesystem::remove(*file,ec);}}
        } cleanup{resultFile,helperPhase,checkpoint};
        std::vector<control::PluginEntry> found;bool invalidReply=false,discoveredOnly=false;
        const auto readReply=[&](const std::filesystem::path& file,const char* tag)
        {
            std::error_code ec;const auto size=std::filesystem::file_size(file,ec);
            if(!ec && size<=1024*1024)
            {
                if(auto xml=juce::XmlDocument::parse(juce::File(nativePath(file)));xml && xml->hasTagName(tag) && xml->getStringAttribute("nonce")==nonce && xml->getNumChildElements()<=32)
                for(auto* x:xml->getChildIterator())
                {
                    juce::PluginDescription p;if(!p.loadFromXml(*x)){invalidReply=true;continue;}auto d=description(p);
                    if(!model::validPluginDescription(d) || !matchesCandidate(candidate,juce::String::fromUTF8(d.path.c_str())) || std::any_of(found.begin(),found.end(),[&](const auto& entry){return entry.description.key==d.key;})){invalidReply=true;continue;}
                    d.path=utf8;diagnostics::record("scanner","PLUGIN_METADATA_VALID",d.name,d.key);found.push_back({std::move(d),"",false,true,false});found.back().version=p.version.substring(0,128).toStdString();found.back().classId=x->getStringAttribute("class_id").toStdString();if(!validClassId(found.back().classId))found.back().classId.clear();
                }
            }
            return !ec && size<=1024*1024;
        };
        {
            const bool finalReply=readReply(resultFile,"OPENDAW_SCAN");
            const auto& phase=report.report.phase;
            // A second module load can hang after discovery wrote a valid
            // checkpoint. Only a clean end can validate a completed scan.
            if(found.empty() && !invalidReply && timedOut && terminationConfirmed && signature)
            {
                readReply(checkpoint,"OPENDAW_SCAN_DISCOVERY");
                if(invalidReply)found.clear();
                discoveredOnly=!found.empty();
                if(discoveredOnly)diagnostics::record("scanner","DISCOVERY_CHECKPOINT_RECOVERED",phase);
            }
            if(failure.empty() && (exit!=0 || !finalReply))failure=exit==7?"Plugin-Parametertabelle überschreitet das Ressourcenbudget (Code 7)":
                "Scan fehlgeschlagen / keine gültige Antwort (Code "+std::to_string(exit)+")";
            if(failure.empty() && (found.empty() || invalidReply))failure="Keine unterstützte VST3-Klasse / ungültige Scanner-Antwort";
            for(auto& e:found)
            {
                e.processValidated=failure.empty() && exit==0;e.status=e.processValidated?"OK":"Metadaten geprüft; "+failure;
                if(e.processValidated)diagnostics::record("scanner","PLUGIN_VALID",e.description.name,e.description.key);
                else diagnostics::event(diagnostics::Level::warn,"scanner","METADATA_ONLY_SCAN",e.description.name+" exit="+std::to_string(exit),"HELPER_NOT_VALIDATED");
            }
        }
        if(!failure.empty())
        {
            const auto kind=diagnostics::classifyFailure(timedOut,cancelled,startFailed,exit,exit==0 && !timedOut && !cancelled && !startFailed);
            if(kind==diagnostics::FailureKind::crash)failure="Absturz des Scanner-Hilfsprozesses (Ausnahmecode "+std::to_string(exit)+"); Ursache nicht nachgewiesen";
            else if(kind==diagnostics::FailureKind::unexpectedExit)failure="Unerwartetes Prozessende (Code "+std::to_string(exit)+"); Ursache nicht nachgewiesen";
            else if(kind==diagnostics::FailureKind::initialization)failure="Plugin-Initialisierung fehlgeschlagen";
            for(auto& e:found){e.status="Metadaten geprüft; "+failure;e.processValidated=false;}
        }
        auto reportId=failure.empty()?std::string{}:report.finish(diagnostics::classifyFailure(timedOut,cancelled,startFailed,exit,exit==0 && !timedOut && !cancelled && !startFailed),exit);
        if(timedOut && !cancelled)
        {
            failure+=report.phaseSummary();
            for(auto& e:found)e.status="Metadaten geprüft / "+failure;
        }
        if(!failure.empty() && !cancelled && found.empty())
        {
            model::PluginDescription d;d.path=utf8;d.name=juce::String::fromUTF8(report.report.pluginName.c_str()).substring(0,60).toStdString();
            d.vendor=report.report.vendor=="unavailable"?"Unknown":report.report.vendor;d.category="VST3";
            d.key="failed:"+juce::String::toHexString(path.hashCode64()).toStdString();
            if(!model::validPluginDescription(d)){d.name=nativePath(candidate.stem()).substring(0,60).toStdString();d.vendor="Unknown";}
            found.push_back({std::move(d),failure,false});
        }
        if(terminationConfirmed)scratch.retainLog(helperPid,!failure.empty());
        if(cancelled)return {std::move(found),failure,false,true,exit,reportId,terminationConfirmed};
        // A reliable change token avoids a second full read. Without one the
        // original content check remains mandatory, including on other OSes.
        const auto currentFingerprint=moduleFingerprint(candidate,stop);
        const auto after=signature && fingerprint && fingerprint==currentFingerprint?signature:
            signature?moduleSignature(candidate,stop):std::optional<std::string>{};
        const bool stable=signature && after==signature;
        if(signature && !stable)
        {
            if(discoveredOnly)found.clear();
            failure="Datei während Prüfung geändert; erneuter Scan erforderlich";for(auto& e:found){e.status=failure;e.processValidated=false;}diagnostics::record("scanner","PLUGIN_CHANGED_DURING_SCAN",name);if(reportId.empty()){report.report.proven="Module content changed during validation";reportId=report.finish(diagnostics::FailureKind::invalidData,exit);}}
        return {std::move(found),std::move(failure),stable,false,exit,reportId,terminationConfirmed};
    }
    void scan(const Request& request)
    {
        diagnostics::Operation scanOperation("scanner",request.id);ScanMetric metric("SCAN_COST");scanOperation.phase("SCAN_STARTED");
        const auto stop=request.stop.get_token();auto paths=request.paths;
        if(paths.empty()){paths=defaultPaths?*defaultPaths:defaultVst3Directories();for(const auto& root:roots)if(std::find(paths.begin(),paths.end(),root)==paths.end())paths.push_back(root);}
        else if(!request.force)for(const auto& root:paths)if(roots.size()<16 && std::find(roots.begin(),roots.end(),root)==roots.end())roots.push_back(root);
        progress={};progress.operationId=request.id;progress.startedMs=requestedAt.load();progress.state=control::PluginOperationState::running;progress.phase="SCAN_SEARCH";
        status="Suche VST3-Dateien...";saveError=false;publish();
        auto searchPublished=std::chrono::steady_clock::now();
        struct Directory {std::filesystem::path path;int depth{};};std::vector<Directory> pendingDirs;
        for(const auto& p:paths)pendingDirs.push_back({std::filesystem::absolute(std::filesystem::u8path(p)).lexically_normal(),0});
        auto compare=[](const auto& a,const auto& b){return moduleKey(nativePath(a).toStdString())<moduleKey(nativePath(b).toStdString());};
        std::set<std::filesystem::path,decltype(compare)> candidates(compare);std::size_t visited=0,count=0;bool bounded=false;
        while(!pendingDirs.empty() && !stop.stop_requested())
        {
            const auto item=pendingDirs.back();pendingDirs.pop_back();if(++visited>2048){bounded=true;break;}
            std::error_code ec;scanOperation.phase("SCAN_PATH_CHECKED",diagnostics::assetName(item.path));if(std::filesystem::is_symlink(item.path,ec))continue;
            if(vst3(item.path) && std::filesystem::exists(item.path,ec)){candidates.insert(item.path.lexically_normal());if(candidates.size()>=1024){bounded=true;break;}continue;}
            std::filesystem::directory_iterator it(item.path,std::filesystem::directory_options::skip_permission_denied,ec),end;
            for(;!ec && it!=end;it.increment(ec))
            {
                if(stop.stop_requested())break;if(++count>32768){bounded=true;pendingDirs.clear();break;}
                const auto& path=it->path();if(it->is_symlink(ec))continue;
                if(vst3(path))candidates.insert(path.lexically_normal());
                else if(item.depth<3 && it->is_directory(ec) && pendingDirs.size()<2048)pendingDirs.push_back({path,item.depth+1});
                if(std::chrono::steady_clock::now()-searchPublished>=std::chrono::milliseconds(100)){progress.total=candidates.size();progress.currentPlugin=diagnostics::assetName(path);publish();searchPublished=std::chrono::steady_clock::now();}
                if(candidates.size()>=1024){bounded=true;pendingDirs.clear();break;}
            }
            applyFavourites();
            if(std::chrono::steady_clock::now()-searchPublished>=std::chrono::milliseconds(100))
            {progress.total=candidates.size();progress.currentPlugin=diagnostics::assetName(item.path);publish();searchPublished=std::chrono::steady_clock::now();}
        }
        progress.total=candidates.size();progress.totalKnown=!stop.stop_requested();progress.searchLimited=bounded;progress.phase="SIGNATURE_STARTED";publish();
        for(auto& e:entries)
        {std::error_code ec;const auto exists=std::filesystem::exists(std::filesystem::u8path(e.description.path),ec);if(!ec && !exists && e.status!="Datei fehlt")
            {e.status="Datei fehlt";e.processValidated=false;diagnostics::record("scanner","PLUGIN_REMOVED",e.description.name,e.description.key);}}
        std::size_t completed=0,skipped=0,cached=0,validated=0;std::string last;
        struct Signed {std::optional<std::string> signature,fingerprint;};
        struct Job
        {
            std::filesystem::path candidate;std::string key,name,id,previousBlock;std::optional<Module> previous;
            Signed signedModule;std::future<Signed> signing;std::future<Validation> validating;
            std::atomic<std::uint32_t> pid{};bool marked{},exclusive{};
            ~Job(){if(signing.valid())signing.wait();if(validating.valid())validating.wait();}
        };
        std::vector<std::unique_ptr<Job>> jobs;auto next=candidates.begin();
        auto lastPublish=std::chrono::steady_clock::now()-std::chrono::seconds(1);
        auto restore=[&](const Job& job)
        {if(job.previousBlock.empty())blocked.erase(job.key);else blocked[job.key]=job.previousBlock;if(job.previous)modules[job.key]=*job.previous;else modules.erase(job.key);};
        scanOperation.phase("SCAN_POOL","workers="+std::to_string(request.workers)+" signature_readers=2");
        // Jobs hold no Registry/UI/AudioEngine pointers. Only this coordinator
        // owns mutable catalog data. Futures are drained here, never by the GUI.
        while(next!=candidates.end() || !jobs.empty())
        {
            bool dirty=false;
            applyFavourites();
            while(!stop.stop_requested() && next!=candidates.end() && jobs.size()<static_cast<std::size_t>(request.workers))
            {
                const auto name=diagnostics::assetName(*next);
                const auto key=moduleKey(nativePath(*next).toStdString());
                if(!request.force && failures.contains(key) && failures[key].skip){progress.currentPlugin=name;++next;++completed;++skipped;++progress.skipped;continue;}
                const bool exclusive=std::any_of(request.serial.begin(),request.serial.end(),[&](const auto& item){return juce::String::fromUTF8(item.c_str()).equalsIgnoreCase(juce::String::fromUTF8(name.c_str()));});
                if((exclusive && !jobs.empty()) || std::any_of(jobs.begin(),jobs.end(),[](const auto& j){return j->exclusive;}))break;
                auto job=std::make_unique<Job>();job->candidate=*next++;job->name=name;job->key=moduleKey(nativePath(job->candidate).toStdString());job->exclusive=exclusive;job->id=diagnostics::newOperationId();
                if(const auto m=modules.find(job->key);m!=modules.end())job->previous=m->second;
                if(const auto b=blocked.find(job->key);b!=blocked.end())job->previousBlock=b->second;
                try{job->signing=std::async(std::launch::async,[candidate=job->candidate,previous=job->previous,force=request.force,stop,id=job->id,parent=request.id]
                {
                    ScanPriority priority;
                    diagnostics::Operation operation("scanner",id,parent);operation.phase("PLUGIN_FOUND",diagnostics::assetName(candidate));operation.phase("SIGNATURE_STARTED");
                    auto before=moduleFingerprint(candidate,stop);
                    const bool reuse=!force && before && previous && previous->fingerprint==*before && !previous->signature.empty();
                    auto signature=reuse?std::optional<std::string>(previous->signature):moduleSignature(candidate,stop);
                    auto after=moduleFingerprint(candidate,stop);
                    if(before!=after){signature.reset();after.reset();}
                    operation.phase(reuse?"SIGNATURE_REUSED":"SIGNATURE_COMPLETED",signature?"reusable":"not_reusable");
                    return Signed{std::move(signature),std::move(after)};
                });}
                catch(const std::exception&){++completed;++progress.failed;diagnostics::record("scanner","SIGNATURE_WORKER_START_FAILED",name);continue;}
                last=name;jobs.push_back(std::move(job));
            }
            // Batch durable crash markers for every newly ready candidate before
            // starting its helper; no process can run without its quarantine.
            std::vector<Job*> ready;
            for(auto& job:jobs)
            {
                if(!job->signing.valid() || job->signing.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)continue;
                diagnostics::Operation operation("scanner",job->id,request.id);
                try{job->signedModule=job->signing.get();}
                catch(const std::exception&){diagnostics::record("scanner","SIGNATURE_EXCEPTION",job->name);}
                if(stop.stop_requested()){++completed;continue;}
                const auto& signature=job->signedModule.signature;const auto& previous=job->previous;const auto& key=job->key;
                const bool hasEntries=std::any_of(entries.begin(),entries.end(),[&](const auto& e){return moduleKey(e.description.path)==key;});
                const bool validMetadata=!previous || previous->status!="OK" || std::all_of(entries.begin(),entries.end(),[&](const auto& e){return moduleKey(e.description.path)!=key || (e.metadataValidated && (e.processValidated || e.status=="Datei fehlt"));});
                if(!request.force && signature && previous && previous->signature==*signature && validMetadata && (hasEntries || previous->status=="interrupted"))
                {
                    if(previous->status=="OK"){++cached;++progress.successful;++progress.cached;}else{++skipped;++progress.skipped;}progress.phase=previous->status=="OK"?"PLUGIN_CACHE_HIT":"PLUGIN_SKIPPED";progress.currentPlugin=job->name;
                    for(auto& e:entries)if(moduleKey(e.description.path)==key){const auto status=previous->status=="interrupted"?"Vorherige Prüfung unterbrochen (Programmabbruch)":previous->status;dirty|=e.status!=status || e.processValidated!=(previous->status=="OK");e.status=status;e.processValidated=previous->status=="OK";}
                    if(!hasEntries){model::PluginDescription d;d.path=nativePath(job->candidate).toStdString();d.name=nativePath(job->candidate.stem()).substring(0,60).toStdString();d.vendor="Unknown";d.category="VST3";d.key="failed:"+juce::String::toHexString(nativePath(job->candidate).hashCode64()).toStdString();if(entries.size()<4096)entries.push_back({std::move(d),"Vorherige Prüfung unterbrochen (Programmabbruch)",false});}
                    // Migrate a content-verified legacy cache to strong change tokens.
                    const auto fingerprint=job->signedModule.fingerprint.value_or("");dirty|=modules[key].fingerprint!=fingerprint;modules[key].fingerprint=fingerprint;++completed;
                    operation.phase(previous->status=="OK"?"PLUGIN_CACHE_HIT":"PLUGIN_SKIPPED",job->name);continue;
                }
                operation.phase(request.force?"PLUGIN_REVALIDATION_REQUESTED":!signature?"SIGNATURE_UNAVAILABLE":previous?"PLUGIN_SIGNATURE_CHANGED":"PLUGIN_CACHE_MISS",job->name);
                if(modules.contains(key) || modules.size()<4096)modules[key]={signature.value_or(""),"interrupted",utcNow(),job->signedModule.fingerprint.value_or(""),job->id};
                if(blocked.contains(key) || blocked.size()<4096)blocked[key]="interrupted";
                job->marked=true;dirty=true;ready.push_back(job.get());
            }
            if(!ready.empty()){save();dirty=false;}
            for(auto* job:ready)
            {
                if(stop.stop_requested()){restore(*job);job->marked=false;++completed;dirty=true;continue;}
                ++validated;
                // std::async failure is handled just like a failed helper, without
                // losing other candidates or leaving an in-memory crash marker.
                try{job->validating=std::async(std::launch::async,[this,job,stop]{
                    ScanPriority priority;
                    return validate(job->candidate,job->signedModule.signature,job->signedModule.fingerprint,stop,job->id,job->pid);
                });}
                catch(const std::exception&){restore(*job);job->marked=false;++completed;diagnostics::record("scanner","WORKER_START_FAILED",job->name);ScanFailureReport report(job->candidate);auto& f=failures[job->key];f.reportId=report.finish(diagnostics::FailureKind::hostError,0);progress.reportId=f.reportId;++progress.failed;f.lastUtc=utcNow();f.count=std::min(f.count+1,1000000u);dirty=true;}
            }
            for(auto& job:jobs)
            {
                if(!job->validating.valid() || job->validating.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)continue;
                diagnostics::Operation operation("scanner",job->id,request.id);Validation result;
                try{result=job->validating.get();}
                catch(...){result.failure="Scan-Worker fehlgeschlagen";result.cancelled=stop.stop_requested();ScanFailureReport report(job->candidate);result.reportId=report.finish(result.cancelled?diagnostics::FailureKind::cancelled:diagnostics::FailureKind::hostError,0);}
                job->marked=false;job->pid.store(0);++completed;dirty=true;last=job->name;
                if(!result.reportId.empty()){auto& f=failures[job->key];f.reportId=result.reportId;if(!result.cancelled){f.lastUtc=utcNow();f.count=std::min(f.count+1,1000000u);}}
                progress.terminationUnconfirmed|=!result.terminationConfirmed;
                if(!result.reportId.empty())progress.reportId=result.reportId;
                if(!result.cancelled){if(result.failure.empty())++progress.successful;else ++progress.failed;}
                if(result.cancelled){restore(*job);operation.phase("SCAN_CANCELLED",job->name);continue;}
                if(!result.failure.empty())
                {
                    if(blocked.contains(job->key) || blocked.size()<4096)blocked[job->key]=result.failure;
                    operation.phase(result.failure.find("Timeout")!=std::string::npos?"PLUGIN_TIMEOUT":"PLUGIN_FAILED",job->name);
                    if(result.found.empty()){model::PluginDescription d;d.path=nativePath(job->candidate).toStdString();d.name=nativePath(job->candidate.stem()).substring(0,60).toStdString();d.vendor="Unknown";d.category="VST3";d.key="failed:"+juce::String::toHexString(nativePath(job->candidate).hashCode64()).toStdString();result.found.push_back({std::move(d),result.failure,false});}
                }
                else blocked.erase(job->key);
                if(modules.contains(job->key) || modules.size()<4096)modules[job->key]={result.stable?job->signedModule.signature.value_or(""):"",result.failure.empty()?"OK":result.found.front().status,utcNow(),result.stable?job->signedModule.fingerprint.value_or(""):""};
                for(auto& e:result.found){const auto old=std::find_if(entries.begin(),entries.end(),[&](const auto& a){return a.description.key==e.description.key;});if(old!=entries.end())e.favourite=old->favourite;}
                std::erase_if(entries,[&](const auto& e){return moduleKey(e.description.path)==job->key;});
                for(auto& e:result.found)if(entries.size()<4096 && std::none_of(entries.begin(),entries.end(),[&](const auto& a){return a.description.key==e.description.key && moduleKey(a.description.path)==job->key;}))entries.push_back(std::move(e));
                operation.phase("REGISTRY_UPDATED");
            }
            std::erase_if(jobs,[](const auto& job){return !job->signing.valid() && !job->validating.valid() && !job->marked;});
            std::uint32_t firstPid=0;for(const auto& job:jobs)if(const auto active=job->pid.load()){firstPid=active;break;}pid.store(firstPid);
            if(dirty)save();
            const auto now=std::chrono::steady_clock::now();
            const auto signing=std::count_if(jobs.begin(),jobs.end(),[](const auto& job){return job->signing.valid();});
            this->progress.processed=this->progress.successful+this->progress.failed+this->progress.skipped;
            if(!jobs.empty()){this->progress.currentPlugin=jobs.front()->name;this->progress.phase=jobs.front()->signing.valid()?"SIGNATURE_STARTED":"PLUGIN_VALIDATION";}
            const auto progress="Prüfung "+std::to_string(completed)+"/"+std::to_string(candidates.size())+", Signaturen: "+std::to_string(signing)+", Helper: "+std::to_string(jobs.size()-signing)+"; zuletzt: "+last;
            if(now-lastPublish>=std::chrono::milliseconds(100) && progress!=status)
            {status=progress;publish();scanOperation.phase("UI_SNAPSHOT_PUBLISHED");lastPublish=now;}
            if(stop.stop_requested() && jobs.empty())break;
            if(!jobs.empty())std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        pid.store(0);
        applyFavourites();save();
        status=stop.stop_requested()?"Scan abgebrochen":bounded?"Scan beendet (Suchgrenze erreicht)":"Scan beendet: "+std::to_string(candidates.size())+" Kandidaten, "+std::to_string(skipped)+" übersprungen";
        status+=", "+std::to_string(cached)+" aus Cache, "+std::to_string(validated)+" geprüft; "+std::to_string(completed)+"/"+std::to_string(candidates.size());
        if(!last.empty())status+="; zuletzt: "+last;
        if(saveError)status+="; Registry konnte nicht gespeichert werden";
        progress.processed=progress.successful+progress.failed+progress.skipped;progress.finishedMs=control::pluginProgressClock();
        progress.phase=stop.stop_requested()?"SCAN_CANCELLED":"SCAN_FINISHED";
        progress.state=progress.terminationUnconfirmed?control::PluginOperationState::failed:stop.stop_requested()?control::PluginOperationState::cancelled:(saveError || progress.failed)?control::PluginOperationState::failed:control::PluginOperationState::completed;
        if(progress.terminationUnconfirmed)progress.phase="SCAN_TERMINATION_UNCONFIRMED";
        if(saveError){ScanFailureReport report({},"registry_save");progress.reportId=report.finish(diagnostics::FailureKind::hostError,0);}
        scanOperation.phase(stop.stop_requested()?"SCAN_CANCELLED":"SCAN_FINISHED",saveError?"registry_write_failed":"");publish();
    }
    void work()
    {
        ScanPriority priority;
        try{load();publish();}catch(const std::exception&){status="Registry konnte nicht gelesen werden";diagnostics::record("scanner","REGISTRY_READ_FAILED");publish();}
        for(;;)
        {
            std::optional<Request> request;
            {
                std::unique_lock lock(commands);wake.wait(lock,[&]{return closing || pending.has_value() || !favourites.empty() || !skipChanges.empty();});
                request=std::move(pending);pending.reset();if(closing && !request && favourites.empty() && skipChanges.empty())break;
            }
            if(request)
            {
                try{scan(*request);}
                catch(...){diagnostics::Operation operation("scanner",request->id);status="Scanfehler: Verarbeitung fehlgeschlagen; Diagnoseprotokoll prüfen";diagnostics::record("scanner","SCAN_EXCEPTION");ScanFailureReport report({},"scan_host");progress.reportId=report.finish(diagnostics::FailureKind::hostError,0);progress.state=control::PluginOperationState::failed;progress.phase="SCAN_EXCEPTION";progress.finishedMs=control::pluginProgressClock();}
                running.store(false);publish();
            }
            else applyFavourites();
        }
    }
};
Scanner::Scanner(std::filesystem::path directory,std::filesystem::path executable,std::optional<std::vector<std::string>> defaultPaths):state_(std::make_shared<State>())
{
    state_->directory=std::move(directory);state_->executable=std::move(executable);
    state_->defaultPaths=std::move(defaultPaths);
    {std::lock_guard lock(scannerWorkers.mutex);++scannerWorkers.active;}
    try
    {
        std::thread([state=state_]() mutable
        {
            state->work();state.reset();
            // All worker-local/state-owned JUCE objects must be destroyed
            // before the application's final framework teardown.
            std::lock_guard lock(scannerWorkers.mutex);--scannerWorkers.active;scannerWorkers.completed.notify_all();
        }).detach();
    }
    catch(...){std::lock_guard lock(scannerWorkers.mutex);--scannerWorkers.active;scannerWorkers.completed.notify_all();throw;}
}
bool Scanner::drainWorkersForShutdown(std::chrono::milliseconds timeout)
{
    std::unique_lock lock(scannerWorkers.mutex);
    return scannerWorkers.completed.wait_for(lock,timeout,[]{return scannerWorkers.active==0;});
}
Scanner::~Scanner()
{
    // No join, disk write or wait on the message thread. Shared State owns all
    // cleanup and the active process Job until the worker has terminated it.
    {std::lock_guard lock(state_->commands);state_->closing=true;state_->current.request_stop();}
    state_->wake.notify_one();diagnostics::Operation operation("scanner",state_->currentOperationId);operation.phase(state_->running.load()?"SHUTDOWN_CANCEL_REQUESTED":"SCANNER_SHUTDOWN");
}
control::Result Scanner::start(std::vector<std::string> paths,bool force)
{
    if(paths.size()>16)return {control::Error::limitExceeded};
    for(const auto& p:paths)if(!model::validSourcePath(p))return {control::Error::invalidName};
    {std::lock_guard lock(state_->commands);if(state_->closing || state_->running.exchange(true))return {control::Error::busy};state_->requestedAt.store(control::pluginProgressClock());state_->current=std::stop_source{};state_->currentOperationId=diagnostics::newOperationId();state_->pending=State::Request{std::move(paths),force,state_->current,state_->currentOperationId,state_->parallelism,state_->serialPlugins};}
    state_->wake.notify_one();return {};
}
void Scanner::acknowledgeUi()
{
    const auto snapshot=state_->snapshot.load();if(snapshot->generation==state_->acknowledgedGeneration || snapshot->operationId.empty())return;
    state_->acknowledgedGeneration=snapshot->generation;diagnostics::Operation operation("scanner",snapshot->operationId);
    operation.phase("UI_ACKNOWLEDGED","generation="+std::to_string(snapshot->generation));
}
void Scanner::cancel(){std::lock_guard lock(state_->commands);state_->current.request_stop();state_->wake.notify_one();diagnostics::Operation operation("scanner",state_->currentOperationId);operation.phase("SCAN_CANCEL_REQUESTED");}
std::vector<control::PluginEntry> Scanner::entries() const{return state_->snapshot.load()->entries;}
std::shared_ptr<const std::vector<control::PluginEntry>> Scanner::entriesView() const
{auto snapshot=state_->snapshot.load();return {snapshot,&snapshot->entries};}
std::uint64_t Scanner::catalogGeneration() const noexcept{return state_->snapshot.load()->catalogGeneration;}
std::string Scanner::status() const{return state_->snapshot.load()->status;}
control::PluginScanProgress Scanner::progress() const
{
    auto value=state_->snapshot.load()->progress;
    std::lock_guard lock(state_->commands);
    if(state_->running.load())
    {
        if(value.operationId!=state_->currentOperationId){value={};value.operationId=state_->currentOperationId;value.startedMs=state_->requestedAt.load();value.phase="SCAN_REQUESTED";value.state=control::PluginOperationState::running;}
        if(state_->current.stop_requested())value.state=control::PluginOperationState::cancelling;
        else if(value.state==control::PluginOperationState::completed || value.state==control::PluginOperationState::failed)
        {value.state=control::PluginOperationState::running;value.phase="SCAN_FINALIZING";}
    }
    return value;
}
std::uint64_t Scanner::generation() const noexcept{return state_->snapshot.load()->generation;}
bool Scanner::running() const noexcept{return state_->running.load();}
std::uint32_t Scanner::activeProcessId() const noexcept{return state_->pid.load();}
void Scanner::setTimeout(std::chrono::milliseconds value){state_->timeoutMs=static_cast<int>(std::clamp(value,std::chrono::milliseconds(250),std::chrono::milliseconds(300000)).count());}
void Scanner::setInactivityTimeout(std::chrono::milliseconds value){state_->inactivityMs=static_cast<int>(std::clamp(value,std::chrono::milliseconds(0),std::chrono::milliseconds(300000)).count());}
void Scanner::setParallelism(int value){std::lock_guard lock(state_->commands);state_->parallelism=std::clamp(value,1,4);}
void Scanner::setSerialPlugins(std::vector<std::string> names)
{
    if(names.size()>64)names.resize(64);
    std::erase_if(names,[](const auto& name){return name.empty() || name.size()>255 || name.find_first_of("/\\")!=std::string::npos;});
    std::lock_guard lock(state_->commands);state_->serialPlugins=std::move(names);
}
void Scanner::skipAutomatic(const std::string& key,bool value)
{
    {std::lock_guard lock(state_->commands);if(state_->skipChanges.size()>=64)return;state_->skipChanges.emplace_back(key,value);}state_->wake.notify_one();
}
void Scanner::favourite(const std::string& key,bool value)
{
    {std::lock_guard lock(state_->commands);if(state_->favourites.size()>=64)return;state_->favourites.emplace_back(key,value);}
    state_->wake.notify_one();
}
}

