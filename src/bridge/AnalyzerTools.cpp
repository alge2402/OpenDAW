#include <opendaw/bridge/Bridge.h>
#include <algorithm>

namespace opendaw::bridge
{
namespace
{
Json success(Json data){return object({{"ok",true},{"data",data}});}
std::uint64_t ref(const Json& a,const char* key){std::uint64_t out{};unsignedId(a[key],out);return out;}

}
Json Bridge::dispatchAnalyzer(const Request& r)
{
    const auto& a=r.arguments;const auto& name=r.name;auto& service=commands_.analyzer();
    if(name=="start_midi_audio_diagnosis")
    {
        analyzer::Options options;options.signalDiagnosis=true;options.includeTracks=false;options.signalStartTick=a.hasProperty("start_tick")?double(a["start_tick"]):0;options.signalSeconds=a.hasProperty("seconds")?double(a["seconds"]):5;
        const auto started=commands_.startAnalysis(options);if(!started.ok())return failure("diagnosis_rejected",juce::String::fromUTF8(started.message.empty()?control::errorMessage(started.error):started.message.c_str()));
        while(analysisOwners_.size()>=32)analysisOwners_.erase(analysisOwners_.begin());analysisOwners_[started.id]={r.clientId,epoch_};return success(object({{"analysis_id",id(started.id)},{"source_revision",id(commands_.snapshot().revision)},{"project_changes",false}}));
    }
    if(name=="get_analyzer_capabilities")return success(object({{"read_only",true},{"max_parallel_jobs",1},{"retained_reports",4},{"max_tracks",int(analyzer::maxAnalysisTracks)},{"max_duration_seconds",analyzer::maxDurationSeconds},{"max_findings",int(analyzer::maxFindings)},{"max_page_size",64},{"project_format_changed",false},{"loudness_method","BS.1770 K-weighting, 400 ms / 100 ms hop, -70 LUFS / -10 LU gates"},{"true_peak_method","BS.1770 Annex 2 four-phase FIR interpolation; reference-tested, no full conformance certification"},{"pitch_method","optional monophonic YIN, 45-1200 Hz; maximum 300 seconds"},{"track_processing","track_pre_master by default; include_master_effects explicitly enables master-processed stems"},{"scope","include_tracks=true: selected track_ids or all (max 16); master=true adds mix. include_tracks=false selects master only. region=true uses IN/OUT once, never repeats loops."},{"timing_modes","0 quantized, 1 human, 2 swing 2:1, 3 free"},{"musical_assessments_are_hypotheses",true}}));
    if(name=="start_audio_analysis" || name=="start_midi_analysis" || name=="start_combined_analysis")
    {
        if(a.hasProperty("revision") && ref(a,"revision")!=commands_.snapshot().revision)return failure("stale_revision","Refresh project revision before starting analysis");
        analyzer::Options o;o.mode=name=="start_audio_analysis"?analyzer::Mode::audio:name=="start_midi_analysis"?analyzer::Mode::midi:analyzer::Mode::combined;
        if(a["track_ids"].isArray())for(const auto& v:*a["track_ids"].getArray()){std::uint64_t value{};unsignedId(v,value);o.tracks.push_back(value);}
        auto boolean=[&](const char* key,bool fallback){return a.hasProperty(key)?bool(a[key]):fallback;};
        o.master=boolean("master",true);o.includeTracks=boolean("include_tracks",true);o.region=boolean("region",false);o.pitch=boolean("pitch",false);o.masterEffectsOnStems=boolean("include_master_effects",false);o.respectMuteSolo=boolean("respect_mute_solo",true);
        if(a.hasProperty("key_root"))o.keyRoot=int(a["key_root"]);o.minor=boolean("minor",false);if(a.hasProperty("timing_mode"))o.timing=static_cast<analyzer::Timing>(int(a["timing_mode"]));if(a.hasProperty("grid_ticks"))o.gridTicks=static_cast<model::Tick>(double(a["grid_ticks"]));if(a.hasProperty("tolerance_ticks"))o.toleranceTicks=static_cast<model::Tick>(double(a["tolerance_ticks"]));if(a.hasProperty("range_low"))o.rangeLow=int(a["range_low"]);if(a.hasProperty("range_high"))o.rangeHigh=int(a["range_high"]);
        if(a.hasProperty("path")){if(o.mode!=analyzer::Mode::audio)return failure("invalid_arguments","External files support audio analysis only");o.directoryAccess=directoryAccess_;o.externalFile=std::filesystem::u8path(a["path"].toString().toStdString());if(!policy_.allowExternal || !djPathAllowed(o.externalFile) || !std::filesystem::is_regular_file(o.externalFile))return failure("permission_denied","External analysis requires External permission and an existing file inside the approved directory");}
        if(service.status().running)return failure("busy","One analysis job is already running");
        const auto started=commands_.startAnalysis(std::move(o));if(!started.ok())return failure(started.error==control::Error::busy?"busy":"analysis_rejected",juce::String::fromUTF8(started.message.empty()?control::errorMessage(started.error):started.message.c_str()));
        while(analysisOwners_.size()>=32)analysisOwners_.erase(analysisOwners_.begin());analysisOwners_[started.id]={r.clientId,epoch_};return success(object({{"analysis_id",id(started.id)},{"source_revision",id(commands_.snapshot().revision)},{"project_changes",false}}));
    }
    const auto requested=ref(a,"analysis_id");auto owner=analysisOwners_.find(requested);if(!requested || owner==analysisOwners_.end() || owner->second.first!=r.clientId || owner->second.second!=epoch_)return failure("not_found","Analysis handle not available for this client and bridge epoch");
    const auto status=service.status(requested);if(!status.id)return failure("not_found","Analysis report expired from bounded retention");const auto stale=commands_.analysisStale(status);
    if(name=="cancel_analysis")return success(object({{"cancel_requested",service.cancel(requested)},{"project_changes",false}}));
    if(name=="get_analysis_status")return success(object({{"analysis_id",id(status.id)},{"source_revision",id(status.revision)},{"stale",stale},{"progress",status.progress},{"status",status.running?"running":status.cancelled?"cancelled":!status.error.empty()?"failed":"completed"},{"error",juce::String::fromUTF8(status.error.c_str())},{"report_available",bool(status.report)}}));
    if(!status.report)return failure(status.running?"busy":"report_unavailable",status.running?"Analysis is still running":juce::String(status.error));const auto& report=*status.report;
    if(name=="get_midi_audio_diagnosis")
    {
        if(!report.signal)return failure("not_found","This analysis is not a signal diagnosis");const auto offset=a.hasProperty("offset")?size_t(int(a["offset"])):0;if(offset>report.signal->tracks.size())return failure("invalid_page","Offset exceeds track count");
        auto out=analyzer::signalReportJson(*report.signal,offset,a.hasProperty("limit")?size_t(int(a["limit"])):8);out.getDynamicObject()->setProperty("stale",stale);
        const auto device=commands_.deviceState();out.getDynamicObject()->setProperty("current_audio_device",object({{"observed",bool(device)},{"running",device && device->phase==engine::DevicePhase::running},{"available",device && device->phase==engine::DevicePhase::running && !device->activeOutputs.empty()},{"output",device?juce::String::fromUTF8(device->config.outputDevice.c_str()):juce::String{}},{"error",device?juce::String::fromUTF8(device->error.c_str()):juce::String("No physical device controller attached; offline diagnosis remains valid")}}));return success(out);
    }
    if(a.hasProperty("revision") && ref(a,"revision")!=report.revision)return failure("stale_revision","Page revision must match the analyzed source revision");
    if(name=="get_analysis_summary")return success(analyzer::summaryJson(report,stale));
    if(name=="get_analysis_finding"){for(const auto& f:report.findings)if(f.id==ref(a,"finding_id")){auto out=analyzer::findingJson(f);out.getDynamicObject()->setProperty("stale",stale);out.getDynamicObject()->setProperty("source_revision",id(report.revision));return success(out);}return failure("not_found","Finding not available");}
    if(name=="get_track_audio_metrics"){for(const auto& m:report.audio)if(m.track==ref(a,"track_id")){auto out=analyzer::metricsJson(m);out.getDynamicObject()->setProperty("stale",stale);out.getDynamicObject()->setProperty("source_revision",id(report.revision));return success(out);}return failure("not_found","No measured signal for this track (0 = master/external)");}
    const auto offset=a.hasProperty("offset")?std::size_t(int(a["offset"])):0,limit=a.hasProperty("limit")?std::size_t(int(a["limit"])):32;auto items=array();std::size_t total=0;
    std::size_t pageBytes=0;bool pageFull=false;
    auto append=[&](auto value){if(total>=offset && !pageFull){const auto bytes=encode(value).getNumBytesAsUTF8()+1;if(items.size()>=int(limit) || pageBytes+bytes>maxMessageBytes-4096)pageFull=true;else{pageBytes+=bytes;items.append(std::move(value));}}++total;};
    if(name=="get_harmony_analysis"){for(const auto& h:report.harmony)append(analyzer::harmonyJson(h));}
    else if(name=="get_analysis_series"){auto found=std::find_if(report.audio.begin(),report.audio.end(),[&](const auto& m){return m.track==ref(a,"track_id");});if(found==report.audio.end())return failure("not_found","Signal unavailable");for(const auto& w:found->windows)append(analyzer::windowJson(w));}
    else for(const auto& f:report.findings){if(name=="get_frequency_conflicts" && f.code!="spectral_overlap")continue;if(a.hasProperty("category") && f.category!=a["category"].toString().toStdString())continue;if(a.hasProperty("track_id") && f.track!=ref(a,"track_id") && (!f.otherTrack || f.otherTrack!=ref(a,"track_id")))continue;append(analyzer::findingJson(f));}
    if(offset>total)return failure("invalid_page","Offset exceeds result count");
    const auto next=offset+std::size_t(items.size());
    return success(object({{"analysis_id",id(requested)},{"source_revision",id(report.revision)},{"stale",stale},{"items",items},{"total",int(total)},{"next_offset",next<total?Json(int(next)):Json()}}));
}
}
