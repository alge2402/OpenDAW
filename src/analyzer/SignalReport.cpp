#include <opendaw/analyzer/Analyzer.h>
namespace opendaw::analyzer
{
namespace
{
juce::var obj(std::initializer_list<std::pair<const char*,juce::var>> fields)
{auto* out=new juce::DynamicObject;for(const auto& [k,v]:fields)out->setProperty(k,v);return out;}
juce::var energy(const engine::SignalEnergy& s)
{return obj({{"peak_left",s.peak[0]},{"peak_right",s.peak[1]},{"rms_left",s.rms(0)},{"rms_right",s.rms(1)},{"frames",juce::String(s.frames)},{"non_finite",juce::String(s.nonFinite)},{"signal",s.audible()}});}
}
juce::var signalReportJson(const engine::SignalReport& r,std::size_t offset,std::size_t limit)
{
    juce::Array<juce::var> items;
    for(auto i=offset;i<std::min(r.tracks.size(),offset+std::min(limit,size_t(16)));++i)
    {
        const auto& t=r.tracks[i];const auto& s=r.probe.tracks[i];juce::Array<juce::var> issues,channels;
        for(const auto& issue:t.issues)issues.add(juce::String::fromUTF8(issue.c_str()));for(int c:t.channels)channels.add(c);
        items.add(obj({{"track_id",juce::String(t.id)},{"name",juce::String::fromUTF8(t.name.c_str())},{"kind",juce::String(t.instrumentKind)},{"soundfont_id",juce::String(t.soundFontId)},{"assigned_bank",t.bank},{"assigned_program",t.program},{"channels",channels},{"source_notes",int(t.sourceNotes)},{"invalid_notes",int(t.invalidNotes)},{"source_events",int(t.sourceEvents)},
            {"midi_input",t.sourceNotes>0},{"instrument_loaded",t.instrumentLoaded},{"assigned_preset_valid",t.presetValid},{"midi_events_processed",juce::String(s.notes+s.events)},{"note_on_processed",juce::String(s.notes)},{"note_on_accepted",juce::String(s.acceptedNotes)},
            {"instrument_audio",energy(s.instrument)},{"after_inserts",energy(s.effects)},{"mixer_audio",energy(s.mixer)},{"master_receives_audio",r.probe.master.instrument.audible()},{"output_bus",juce::String(t.output)},{"mute",t.mute},{"solo",t.solo},{"gain",t.gain},{"issues",issues}}));
    }
    const auto next=offset+size_t(items.size());
    return obj({{"mode","offline_snapshot"},{"project_changes",false},{"source_revision",juce::String(r.revision)},{"start_tick",r.startTick},{"duration_seconds",r.seconds},{"sample_rate",int(r.sampleRate)},{"frames",juce::String(r.frames)},{"complete",r.complete},{"cancelled",r.cancelled},{"error",juce::String::fromUTF8(r.error.c_str())},{"plugins_healthy",r.pluginsHealthy},{"master_input",energy(r.probe.master.instrument)},{"master_effects",energy(r.probe.master.effects)},{"master_output",energy(r.probe.master.mixer)},{"items",items},{"total",int(r.tracks.size())},{"next_offset",next<r.tracks.size()?juce::var(int(next)):juce::var()}});
}
}
