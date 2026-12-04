#include <opendaw/engine/SignalDiagnosis.h>
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/model/Diagnostics.h>
#include <set>
#include <thread>
namespace opendaw::engine
{
SignalReport diagnoseSignal(const model::ProjectState& source,std::uint64_t revision,double startTick,double seconds,PluginFactory* plugins,std::stop_token stop,std::function<void(double)> progress)
{
    SignalReport report;report.revision=revision;report.seconds=seconds;report.startTick=startTick;
    try
    {
        if(diagnostics::isRealtimeThread() || !model::validProject(source) || !std::isfinite(startTick) || startTick<0 || startTick>model::maxTimelineTicks || !std::isfinite(seconds) || seconds<.1 || seconds>30)throw std::runtime_error("Invalid bounded signal diagnosis snapshot/range");
        auto project=source;project.songRegion={}; // A detached copy, one linear pass.
        AudioEngine audio;if(!audio.prepare(report.sampleRate))throw std::runtime_error("Offline engine unavailable");
        AssetCache cache;cache.streaming=audio.streamingCache();auto built=buildRenderGraph(project,revision,cache,stop);if(!built.graph)throw std::runtime_error(built.error);
        compilePlugins(*built.graph,project,plugins,report.sampleRate,stop);
        std::vector<std::shared_ptr<instruments::InternalInstrument>> instruments;
        report.probe.tracks.resize(project.tracks.size());
        for(size_t i=0;i<project.tracks.size();++i)
        {
            const auto& track=project.tracks[i];const auto& runtime=built.graph->tracks[i];SignalTrackReport row;
            row.id=track.id;row.name=track.name;row.soundFontId=track.instrument.soundFontId;row.bank=track.instrument.bank;row.program=track.instrument.program;row.output=track.submixId;
            row.mute=track.mixer.mute;row.solo=track.mixer.solo;row.gain=track.mixer.volume;
            row.instrumentKind=track.kind==model::TrackKind::audio?"audio":track.kind==model::TrackKind::submix?"submix":runtime.pluginInstrument.id?"vst3":track.instrument.kind==model::InstrumentKind::soundFont?"soundfont":track.instrument.kind==model::InstrumentKind::sine?"sine":"sampler";
            row.instrumentLoaded=runtime.pluginInstrument.id?bool(runtime.pluginInstrument.processor):bool(runtime.instrument) || track.instrument.kind==model::InstrumentKind::sine;
            row.presetValid=runtime.pluginInstrument.id || track.instrument.kind!=model::InstrumentKind::soundFont;
            if(track.kind==model::TrackKind::midi && !row.instrumentLoaded)row.issues.push_back("instrument_not_loaded");
            if(!runtime.pluginInstrument.id && track.instrument.kind==model::InstrumentKind::soundFont)
            {
                const auto font=std::find_if(built.graph->fonts.begin(),built.graph->fonts.end(),[&](const auto& f){return f.id==row.soundFontId;});
                if(font==built.graph->fonts.end())row.issues.push_back("font_reference_missing");
                else if(!font->error.empty())row.issues.push_back("font_unavailable: "+font->error);
                else row.presetValid=std::any_of(font->presets.begin(),font->presets.end(),[&](const auto& p){return p.bank==row.bank && p.program==row.program;});
                if(row.instrumentLoaded && !row.presetValid)row.issues.push_back("assigned_preset_missing: bank="+std::to_string(row.bank)+" program="+std::to_string(row.program));
                if(font!=built.graph->fonts.end())for(const auto& event:built.graph->midi)if(event.track==i && event.kind==model::MidiEventKind::programChange && row.issues.size()<16)
                    if(std::none_of(font->presets.begin(),font->presets.end(),[&](const auto& p){return p.bank==event.presetBank && p.program==event.value;}))row.issues.push_back("midi_program_preset_missing: tick="+std::to_string(event.tick)+" channel="+std::to_string(event.channel)+" bank="+std::to_string(event.presetBank)+" program="+std::to_string(event.value));
            }
            std::set<int> channels;
            for(const auto& clip:track.clips)
            {
                row.sourceEvents+=clip.events.size();const auto position=model::toTicks(clip.position,project.timeSignature);
                for(const auto& note:clip.notes){++row.sourceNotes;channels.insert(note.channel);if(note.pitch<0 || note.pitch>127 || note.velocity<1 || note.velocity>127 || note.channel<1 || note.channel>16 || note.startTick<0 || note.lengthTicks<=0 || !position)++row.invalidNotes;}
            }
            row.channels.assign(channels.begin(),channels.end());if(row.invalidNotes)row.issues.push_back("invalid_note_data");
            if(runtime.clusterLive || runtime.clusterExternal)row.issues.push_back("live_remote_audio_not_in_offline_snapshot");
            report.probe.tracks[i].id=track.id;instruments.push_back(runtime.instrument);report.tracks.push_back(std::move(row));
        }
        if(!audio.installOfflineGraph(std::move(built.graph)) || !audio.attachOfflineSignalProbe(&report.probe))throw std::runtime_error("Offline diagnostic graph unavailable");
        audio.setPlaying(true);audio.render(nullptr,nullptr,0);if(!audio.seekOffline(startTick))throw std::runtime_error("Invalid diagnostic start tick");
        const auto total=static_cast<std::uint64_t>(std::llround(seconds*report.sampleRate));std::array<float,64> left{},right{};const auto begin=std::chrono::steady_clock::now();
        while(report.frames<total)
        {
            if(stop.stop_requested()){report.cancelled=true;break;}
            const auto count=int(std::min<std::uint64_t>(64,total-report.frames));if(!audio.warmOfflineBlock(count,stop))throw std::runtime_error("Asset streaming failed");
            audio.render(left.data(),right.data(),count);report.frames+=unsigned(count);if(progress)progress(double(report.frames)/double(total));
            if(plugins)std::this_thread::sleep_until(begin+std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(double(report.frames)/report.sampleRate)));
        }
        report.pluginsHealthy=audio.offlinePluginsHealthy();if(audio.telemetry().fault!=RenderFault::none)report.error="render_fault";
        for(size_t i=0;i<report.tracks.size();++i)
        {
            auto& row=report.tracks[i];const auto& signal=report.probe.tracks[i];
            if(auto* synth=dynamic_cast<instruments::SoundFontSynth*>(instruments[i].get()))for(int channel:row.channels)if(synth->bank(channel)<0 && row.issues.size()<16)row.issues.push_back("effective_preset_missing: channel="+std::to_string(channel)+" requested_program="+std::to_string(synth->program(channel)));
            if(row.sourceNotes && !signal.notes)row.issues.push_back("no_note_in_rendered_window_or_transpose_range");
            if(signal.notes && !signal.acceptedNotes)row.issues.push_back("instrument_rejected_all_notes");
            if(signal.acceptedNotes && !signal.instrument.audible())row.issues.push_back("instrument_silent_for_processed_notes: check_key_velocity_zones_cc7_cc11_and_envelopes");
            if(signal.instrument.audible() && !signal.effects.audible())row.issues.push_back("insert_chain_suppresses_audio");
            if(signal.effects.audible() && !signal.mixer.audible())row.issues.push_back("mixer_suppresses_audio: check_mute_solo_gain_and_automation");
            if(signal.mixer.audible() && !report.probe.master.mixer.audible())row.issues.push_back("master_or_submix_path_suppresses_audio");
        }
        audio.attachOfflineSignalProbe(nullptr);report.complete=!report.cancelled && report.error.empty();
    }
    catch(const std::exception& e){report.error=e.what();report.cancelled=stop.stop_requested();}
    return report;
}
}
