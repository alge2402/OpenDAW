#include <opendaw/analyzer/Analyzer.h>
#include <cmath>

namespace opendaw::analyzer
{
namespace
{
using J=juce::var;
J object(std::initializer_list<std::pair<juce::String,J>> values){auto* p=new juce::DynamicObject;for(const auto& [k,v]:values)p->setProperty(k,v);return J(p);}
J array(){return juce::Array<J>{};}
J id(std::uint64_t value){return juce::String(std::to_string(value));}
J number(std::optional<double> value){return value && std::isfinite(*value)?J(*value):J();}
J strings(const std::vector<std::string>& values){auto a=array();for(const auto& s:values)a.append(juce::String::fromUTF8(s.c_str()));return a;}
}
juce::var findingJson(const Finding& f)
{
    return object({{"finding_id",id(f.id)},{"category",juce::String::fromUTF8(f.category.c_str())},{"code",juce::String::fromUTF8(f.code.c_str())},{"track_id",id(f.track)},{"other_track_id",id(f.otherTrack)},{"clip_id",id(f.clip)},{"note_id",id(f.note)},{"song_tick",double(f.tick)},{"end_tick",double(f.endTick)},{"bar",id(std::uint64_t(f.position.bar))},{"beat",f.position.beat},{"tick_in_beat",f.position.tick},{"pitch",f.pitch>=0?J(f.pitch):J()},{"sounding_pitch",f.soundingPitch>=0?J(f.soundingPitch):J()},{"seconds",f.seconds},{"end_seconds",f.endSeconds},{"confidence",f.confidence},{"objective",f.objective},{"value",f.value},{"frequency_low_hz",f.frequencyLow},{"frequency_high_hz",f.frequencyHigh},{"harmonic_context",juce::String::fromUTF8(f.context.c_str())},{"message",juce::String::fromUTF8(f.message.c_str())},{"reason",juce::String::fromUTF8(f.reason.c_str())},{"suggestion",juce::String::fromUTF8(f.suggestion.c_str())}});
}
juce::var metricsJson(const AudioMetrics& m)
{
    auto bands=array();for(std::size_t i=0;i<8;++i)bands.append(object({{"low_hz",bandEdges[i]},{"high_hz",std::min(bandEdges[i+1],double(m.sampleRate)/2)},{"mean_square",m.bandEnergy[i]}}));
    auto spectrum=array();for(std::size_t i=0;i<128;++i)spectrum.append(object({{"frequency_hz",spectrumFrequency(i)},{"band_dbfs",m.spectrumDb[i]}}));
    return object({{"track_id",id(m.track)},{"name",juce::String::fromUTF8(m.name.c_str())},{"processing",juce::String::fromUTF8(m.processing.c_str())},{"sample_rate",int(m.sampleRate)},{"channels",int(m.channels)},{"source_bits",int(m.bits)},{"frames",id(m.frames)},{"start_seconds",m.startSeconds},{"duration_seconds",m.duration},{"sample_peak_dbfs",m.samplePeakDb},{"true_peak_dbtp",m.truePeakDb},{"true_peak_seconds",m.truePeakSeconds},{"rms_dbfs",m.rmsDb},{"crest_factor_db",m.rmsDb> -159?J(m.crestDb):J()},{"left_rms_dbfs",m.channelRmsDb[0]},{"right_rms_dbfs",m.channels==2?J(m.channelRmsDb[1]):J()},{"left_peak_dbfs",m.channelPeakDb[0]},{"right_peak_dbfs",m.channels==2?J(m.channelPeakDb[1]):J()},{"integrated_lufs",number(m.integratedLufs)},{"short_term_max_lufs",number(m.shortTermMaxLufs)},{"loudness_range_lu",number(m.loudnessRange)},{"loudness_reliable",m.loudnessReliable},{"lra_reliable",m.lraReliable},{"correlation",number(m.correlation)},{"full_scale_samples",id(m.fullScaleSamples)},{"non_finite_samples",id(m.nonFiniteSamples)},{"bands",bands},{"spectrum",spectrum},{"series_count",int(m.windows.size())},{"series_reduced",m.seriesReduced},{"limitations",strings(m.limitations)}});
}
juce::var windowJson(const Window& w)
{
    auto bands=array();for(auto energy:w.bands)bands.append(energy);
    return object({{"seconds",w.seconds},{"duration_seconds",w.duration},{"peak_linear",w.peak},{"rms_linear",w.rms},{"momentary_lufs",w.momentary> -159?J(w.momentary):J()},{"short_term_lufs",w.shortTerm> -159?J(w.shortTerm):J()},{"band_energy",bands},{"fundamental_hz",w.pitchConfidence>0?J(w.frequency):J()},{"midi_pitch",w.pitchConfidence>0?J(w.midiPitch):J()},{"cents",w.pitchConfidence>0?J(w.cents):J()},{"pitch_confidence",w.pitchConfidence}});
}
juce::var harmonyJson(const HarmonyFrame& f){return object({{"song_tick",double(f.tick)},{"end_tick",double(f.endTick)},{"root",f.root},{"bass",f.bass},{"candidates",strings(f.candidates)},{"confidence",f.confidence},{"ambiguous",f.ambiguous}});}
juce::var summaryJson(const Report& r,bool stale)
{
    auto keys=array();for(const auto& k:r.keys)keys.append(object({{"root",k.root},{"mode",k.minor?"minor":"major"},{"score",k.score},{"confidence",k.confidence},{"manual",r.options.keyRoot>=0}}));
    auto metrics=array();for(const auto& m:r.audio)metrics.append(object({{"track_id",id(m.track)},{"name",juce::String::fromUTF8(m.name.c_str())},{"processing",juce::String::fromUTF8(m.processing.c_str())},{"sample_peak_dbfs",m.samplePeakDb},{"true_peak_dbtp",m.truePeakDb},{"true_peak_seconds",m.truePeakSeconds},{"integrated_lufs",number(m.integratedLufs)},{"loudness_reliable",m.loudnessReliable}}));
    return object({{"analysis_id",id(r.id)},{"source_revision",id(r.revision)},{"song_generation",id(r.songGeneration)},{"stale",stale},{"external_file",r.external},{"mode",r.options.mode==Mode::audio?"audio":r.options.mode==Mode::midi?"midi":"combined"},{"in_tick",double(r.inTick)},{"out_tick",double(r.outTick)},{"start_seconds",r.startSeconds},{"end_seconds",r.endSeconds},{"notes_analyzed",int(r.notesAnalyzed)},{"drum_notes_excluded_from_harmony",int(r.drumNotesExcluded)},{"finding_count",int(r.findings.size())},{"harmony_count",int(r.harmony.size())},{"truncated",r.truncated},{"keys",keys},{"audio",metrics},{"limitations",strings(r.limitations)},{"project_changes",false},{"musical_assessments_are_hypotheses",true}});
}
juce::var reportJson(const Report& r,bool stale)
{
    auto out=summaryJson(r,stale),findings=array(),metrics=array(),harmony=array();for(const auto& f:r.findings)findings.append(findingJson(f));for(const auto& m:r.audio){auto row=metricsJson(m),series=array();for(const auto& w:m.windows)series.append(windowJson(w));row.getDynamicObject()->setProperty("series",series);metrics.append(row);}for(const auto& h:r.harmony)harmony.append(harmonyJson(h));out.getDynamicObject()->setProperty("findings",findings);out.getDynamicObject()->setProperty("metrics",metrics);out.getDynamicObject()->setProperty("harmony",harmony);return out;
}
}
