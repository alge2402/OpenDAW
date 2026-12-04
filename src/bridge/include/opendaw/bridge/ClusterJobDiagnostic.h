#pragma once
#include <opendaw/bridge/Protocol.h>
#include <stdexcept>
#include <optional>

namespace opendaw::bridge::cluster
{
// Only these application-owned messages cross the process/TLS boundary. Never
// forward exception.what(), stderr, filenames or arbitrary peer diagnostic text.
inline Json jobDiagnostic(juce::String code,juce::String phase,std::optional<int> exitCode={})
{
    struct Entry {const char* code;const char* category;const char* message;};
    static constexpr Entry entries[]{
        {"ogg_flac_unsupported","unsupported_audio_format","Ogg/FLAC wird nicht unterstützt. Native FLAC oder WAV verwenden; keine automatische Konvertierung."},
        {"unsupported_audio_format","unsupported_audio_format","Audioformat nicht unterstützt. WAV/RF64, AIFF, native FLAC, MP3 Layer III oder Ogg Vorbis verwenden."},
        {"audio_decode_failed","audio_decode_failed","Audio nicht dekodierbar: Header, vollständige Audiodaten und endliche Samples erforderlich."},
        {"audio_limits","unsupported_audio_format","Analyse erfordert Mono/Stereo, 8-192 kHz, 2 oder mehr Frames und maximal 30 Minuten; Pitch maximal 5 Minuten."},
        {"compute_unavailable","process_start","Compute-Programm nicht vorhanden."},
        {"process_start","process_start","Compute-Prozess konnte nicht gestartet werden."},
        {"compute_failed","compute_failed","Compute-Prozess fehlgeschlagen oder unerwartet beendet."},
        {"memory_limit","memory_limit","Speicherlimit der Offline-Berechnung erreicht."},
        {"resource_limit_failed","resource_limit_failed","Ressourcengrenzen des Compute-Prozesses konnten nicht eingerichtet werden."},
        {"timeout","timeout","Zeitlimit der Offline-Berechnung überschritten."},
        {"cancelled","cancelled","Offline-Berechnung abgebrochen."},
        {"missing_result","invalid_result","Compute-Prozess hat keine Ergebnisdatei erzeugt."},
        {"invalid_result","invalid_result","Ergebnisdatei ist ungültig oder passt nicht zum Auftrag."},
        {"invalid_manifest","invalid_input","Jobmanifest oder Eingabeintegrität ungültig."},
        {"connection_lost","connection_lost","Authentifizierte Verbindung zum Worker unterbrochen."},
        {"job_failed","job_failed","Offline-Auftrag fehlgeschlagen; Eingaben, Berechtigungen und Ressourcen prüfen."},
        {"input_limit","input_limit","Eingabedatei überschreitet das Transfer- oder temporäre Speicherbudget."},
        {"render_failed","render_failed","Bestehende Offline-Renderengine hat den Auftrag abgewiesen."},
        {"master_authority","authorization","Master-Autorisierung, Generation, Epoche oder Projekt-Revision ungültig. Kein automatischer Masterwechsel; lokale Rollenfreigabe prüfen."}
    };
    const Entry* selected=nullptr;for(const auto& entry:entries)if(code==entry.code){selected=&entry;break;}
    if(!selected)selected=&entries[6];
    if(phase!="preparing"&&phase!="input_transfer"&&phase!="process_start"&&phase!="resource_limits"&&phase!="decoding"&&phase!="analysis"&&phase!="rendering"&&phase!="result_validation"&&phase!="result_transfer")phase="process_start";
    auto result=object({{"code",selected->code},{"category",selected->category},{"phase",phase},{"message",juce::String::fromUTF8(selected->message)},{"timedOut",juce::String(selected->code)=="timeout"},{"cancelled",juce::String(selected->code)=="cancelled"}});
    if(exitCode)result.getDynamicObject()->setProperty("exitCode",*exitCode);
    if(code=="ogg_flac_unsupported"){result.getDynamicObject()->setProperty("container","Ogg");result.getDynamicObject()->setProperty("codec","FLAC");result.getDynamicObject()->setProperty("decoder","bundled-libFLAC-without-Ogg");}
    return result;
}
inline Json safeJobDiagnostic(const Json& value)
{
    if(!value.isObject())return {};
    auto result=jobDiagnostic(value["code"].toString(),value["phase"].toString(),value["exitCode"].isInt()?std::optional<int>(int(value["exitCode"])):std::nullopt);
    if(value["signal"].isInt()&&int(value["signal"])>0&&int(value["signal"])<=64)result.getDynamicObject()->setProperty("signal",value["signal"]);return result;
}
inline juce::String jobDiagnosticText(const Json& d)
{
    auto text=d["message"].toString()+" ["+d["code"].toString()+"; "+d["phase"].toString();
    if(d["exitCode"].isInt())text+="; Exit "+d["exitCode"].toString();if(d["signal"].isInt())text+="; Signal "+d["signal"].toString();return text+"]";
}
class JobFailure final:public std::runtime_error
{
public:
    explicit JobFailure(Json d):std::runtime_error(jobDiagnosticText(d).toStdString()),diagnostic(std::move(d)){}
    JobFailure(const char* code,const char* phase,std::optional<int> exitCode={}):JobFailure(jobDiagnostic(code,phase,exitCode)){}
    Json diagnostic;
};
}
