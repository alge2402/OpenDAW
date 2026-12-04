#pragma once
#include <opendaw/model/Diagnostics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <thread>
#include <fstream>
namespace opendaw::ui
{
// Rebuild exports from a schema allowlist. Unknown properties, free-form log
// details, paths, credentials and plugin state never cross this boundary.
inline std::string sanitizedDiagnosticJson(const std::string& line)
{
    const auto input=juce::JSON::parse(juce::String::fromUTF8(line.c_str()));if(!input.isObject())return {};
    auto object=new juce::DynamicObject;juce::var output(object);
    for(const auto* key:{"schema","time_ms","monotonic_ms","process_id","native_thread_id","duration_ms","phase_duration_ms","dropped_total","io_errors_total","helper_process_id","exit_code","elapsed_ms","cpu_100ns","peak_memory_bytes","gui_thread_id","heartbeat_age_ms","queue_wait_us","execution_us","thread_cpu_us","active_queue_wait_us","active_execution_us","active_thread_cpu_us"})
        if(input.hasProperty(key) && (input[key].isInt() || input[key].isInt64() || input[key].isDouble()))object->setProperty(key,input[key]);
    for(const auto* key:{"level","component","code","operation_id","parent_operation_id","phase","last_successful_phase","error_code","report_id","failure_kind","host_version","operation","helper_phase","helper_last_successful_phase","dump_status","last_completed_gui_phase","stack_status","live_stack_reason","process_state"})
    {
        const auto text=input[key].toString();if(input.hasProperty(key) && text.length()<=128 && text.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-."))object->setProperty(key,text);
    }
    for(const auto* key:{"plugin_name","vendor","plugin_version","vst3_class_id","os","proven_cause","suspected_cause"})
    {
        if(!input.hasProperty(key))continue;auto text=input[key].toString();const auto lower=text.toLowerCase();
        bool sensitive=text.length()>512 || text.containsAnyOf("/\\:=@") || lower.contains("token") || lower.contains("license") || lower.contains("licence") || lower.contains("password") || lower.contains("secret") || lower.contains("bearer") || lower.contains("state") || lower.contains("credential");
        // Arbitrary long words can carry credentials or encoded state. A valid
        // VST3 class ID is intentionally permitted as a dedicated hex field.
        if(juce::String(key)!="vst3_class_id")for(const auto& word:juce::StringArray::fromTokens(text," -_.,;()",{}))sensitive|=word.length()>32;
        object->setProperty(key,sensitive?juce::String("[redacted]"):text);
    }
    const auto threadIds=input["thread_ids"];if(const auto* ids=threadIds.getArray()){juce::Array<juce::var> safe;for(const auto& id:*ids)if(safe.size()<128 && (id.isInt() || id.isInt64()))safe.add(id);object->setProperty("thread_ids",safe);}
    return juce::JSON::toString(output,true).toStdString();
}
inline void showDiagnosticReport(const std::string& id)
{
    std::thread([id]{diagnostics::flush();const auto report=diagnostics::readReport(id);juce::MessageManager::callAsync([report]{
        auto editor=std::make_unique<juce::TextEditor>();editor->setMultiLine(true);editor->setReadOnly(true);editor->setScrollbarsShown(true);
        const auto parsed=juce::JSON::parse(juce::String::fromUTF8(report.c_str()));
        editor->setText(report.empty()?juce::String::fromUTF8("Bericht wurde rotiert oder ist nicht verfügbar."):juce::JSON::toString(parsed,false));editor->setSize(850,580);
        juce::DialogWindow::LaunchOptions options;options.dialogTitle="OpenDAW-Fehlerbericht - Nachweis und Vermutung";options.content.setOwned(editor.release());options.useNativeTitleBar=true;options.resizable=true;options.launchAsync();
    });}).detach();
}
inline void showDiagnosticReports()
{
    std::thread([]{std::vector<std::pair<std::string,juce::String>> reports;
        for(const auto& file:diagnostics::reportFiles()){
            const auto id=file.stem().string();const auto json=juce::JSON::parse(juce::String::fromUTF8(diagnostics::readReport(id).c_str()));
            reports.emplace_back(id,json["plugin_name"].toString()+" | "+json["failure_kind"].toString()+" | "+juce::Time(static_cast<juce::int64>(json["time_ms"])).toISO8601(true));}
        juce::MessageManager::callAsync([reports=std::move(reports)]{
            juce::PopupMenu menu;for(std::size_t i=0;i<reports.size();++i)menu.addItem(static_cast<int>(i+1),reports[i].second);
            if(reports.empty())menu.addItem(1,"Keine gespeicherten Fehlerberichte",false);
            menu.showMenuAsync({},[reports](int result){if(result>0 && result<=static_cast<int>(reports.size()))showDiagnosticReport(reports[result-1].first);});
        });
    }).detach();
}
inline bool diagnosticExportTargetAllowed(const std::filesystem::path& target)
{
    auto normalize=[](std::filesystem::path path){
#if JUCE_WINDOWS
        return std::filesystem::path(juce::String(path.wstring().c_str()).toLowerCase().toWideCharPointer());
#else
        return path;
#endif
    };
    std::error_code ec;const auto resolved=normalize(std::filesystem::weakly_canonical(target,ec));if(ec)return false;
    const auto path=diagnostics::logPath();if(path.empty())return false;
    for(const auto& root:{path.parent_path(),path.parent_path().parent_path()/"plugin-data"}){
        const auto internal=normalize(std::filesystem::weakly_canonical(root,ec));if(ec)return false;
        const auto relative=resolved.lexically_relative(internal);
        if(!relative.empty() && !relative.is_absolute() && *relative.begin()!="..")return false;
        if(resolved==internal)return false;
    }
    return true;
}
inline void exportDiagnosticReport(const std::string& id,const std::filesystem::path& target)
{
    std::thread([id,target]{
        const auto report=diagnostics::readReport(id);const auto text=sanitizedDiagnosticJson(report);bool ok=false;
        if(!text.empty() && diagnosticExportTargetAllowed(target)){
            std::ofstream out(target,std::ios::binary|std::ios::trunc);out<<text<<'\n';out.flush();ok=out.good();}
        juce::MessageManager::callAsync([ok]{juce::AlertWindow::showMessageBoxAsync(ok?juce::MessageBoxIconType::InfoIcon:juce::MessageBoxIconType::WarningIcon,"Bericht exportieren",ok?"Bereinigter Bericht exportiert. Diagnose-Dumps bleiben lokal.":"Export fehlgeschlagen; Ziel darf kein internes Diagnoseverzeichnis sein.");});
    }).detach();
}
}
