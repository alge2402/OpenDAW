#include <unordered_set>
#include <opendaw/control/CommandService.h>
#include <map>
#include <opendaw/model/Diagnostics.h>
#include <opendaw/engine/DjEngine.h>
#include <opendaw/model/MidiPitch.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/control/ClusterTracks.h>
#include "MasterCommands.h"
#include "MidiCommands.h"
#include "MidiEventCommands.h"
#include "MediaImporter.h"
#include "PatternCommands.h"
#include "SessionCommands.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <type_traits>
#include <tuple>
#include <juce_core/juce_core.h>

namespace opendaw::control
{
const char* errorMessage(Error error) noexcept
{
    switch (error)
    {
        case Error::editorWindowNotAuthorized:return "Plugin editor input is not authorized";
        case Error::editorWindowClosed:return "Plugin editor is closed";
        case Error::editorWindowHandleInvalid:return "Plugin editor has no valid scoped native input target";
        case Error::editorTargetNotFocused:return "The authorized plugin editor needs local keyboard focus";
        case Error::editorModalDialogBlocking:return "A dialog, menu or native window operation blocks this editor";
        case Error::editorInputQueueFull:return "The scoped editor input queue is full";
        case Error::editorHostSessionMismatch:return "The authenticated editor host session is no longer current";
        case Error::invalidPlugin:return "Ungültige VST3-Beschreibung oder Zuordnung";
        case Error::pluginNotFound:return "Plugin-Slot nicht gefunden";
        case Error::unsupportedPluginBus:return "Nur Mono-/Stereo-Hauptbusse werden unterstützt";
        case Error::invalidPluginParameter:return "Plugin-Parameter muss eine stabile Kennung und Wert 0..1 besitzen";
        case Error::pluginUnavailable:return "Plugin fehlt, ist noch nicht bereit oder der Host ist nicht verfügbar";
        case Error::pluginStateInvalid:return "Plugin-Zustand ist zu groß oder beschädigt";
        case Error::pluginProgramUnavailable:return "Das Plugin stellt dieses Programm nicht zur Verfügung";
        case Error::pluginPresetRejected:return "Das Plugin hat die Presetdatei abgelehnt";
        case Error::pluginPresetUnconfirmed:return "Das Plugin hat keinen überprüfbaren Programmzustand geliefert";
        case Error::pluginPresetRollbackFailed:return "Der vorherige Plugin-Zustand konnte nicht bestätigt werden";
        case Error::fontNotFound:return "SoundFont-Referenz nicht gefunden";
        case Error::fontInUse:return "SoundFont wird noch verwendet; explizit mit Sinus-Fallback entladen";
        case Error::invalidInstrument:return "Ungültiges Instrument oder Preset";
        case Error::invalidSoundFont:return "Keine gültige oder unterstützte SF2/SF3-Datei; bisheriges Instrument bleibt erhalten";
        case Error::soundFontTooLarge:return "SoundFont überschreitet die TSF-Einzeldateigrenze von 2 GiB minus 1 Byte; mehrere kleinere Banken verwenden";
        case Error::sceneNotFound:return "Scene nicht gefunden";
        case Error::invalidScene:return "Ungültige Scene, Spurzuordnung oder Quantisierung";
        case Error::launchRejected:return "Launch abgewiesen: Warteschlange voll oder Revision veraltet";
        case Error::patternNotFound:return "Pattern nicht gefunden";
        case Error::groupNotFound:return "Group nicht gefunden";
        case Error::slotNotFound:return "Sound-Slot nicht gefunden";
        case Error::instanceNotFound:return "Pattern-Instanz nicht gefunden";
        case Error::patternInUse:return "Pattern/Sound wird noch referenziert; zuerst Referenzen entfernen oder explizit mit Instanzen löschen";
        case Error::invalidPattern:return "Ungültige Pattern-Konfiguration oder Sound-Zuordnung";
        case Error::duplicateStep:return "Doppelter Step im atomaren Batch";
        case Error::invalidMidiEvent:return "Ungültiges MIDI-Ereignis (Typ, Zeit, Kanal, Wert oder Payload)";
        case Error::midiEventNotFound:return "MIDI-Ereignis nicht gefunden";
        case Error::duplicateMidiEventId:return "Doppelte MIDI-Ereignis-ID im Batch";
        case Error::invalidTempoMap:return "Ungültige Tempo-/Taktart-Map";
        case Error::invalidMidiFile:return "Beschädigte MIDI-Datei";
        case Error::unsupportedMidiFile:return "Nicht unterstützte MIDI-Dateivariante";
        case Error::midiQuantizationFailure:return "Ziel-PPQ würde eine Note auf Länge null runden";
        case Error::invalidPresetId: return "Ungültige Preset-ID";
        case Error::presetNotFound: return "Instrumentenpreset nicht gefunden";
        case Error::operationCancelled: return "Vorgang abgebrochen";
        case Error::invalidSamplerPreset: return "Sampler-Preset beschädigt oder ungültig";
        case Error::clusterExportUnsynchronized: return "Audio export requires the synchronized cluster project on its coordinator";
        case Error::clusterExportRenderRequired: return "Render the current worker audio before exporting the cluster project";
        case Error::pluginIdentityMismatch: return "VST3-Klassen-ID stimmt nicht überein";
        case Error::none: return "OK";
        case Error::invalidTempo: return "Tempo must be finite and between 20 and 400 BPM";
        case Error::batchTooLarge: return "At most 64 commands per batch";
        case Error::resultBufferTooSmall: return "Result buffer too small";
        case Error::invalidName: return "Name must contain 1-128 UTF-8 bytes, without control characters";
        case Error::invalidTimeSignature: return "Meter: numerator 1-32, denominator 1, 2, 4, 8, 16 or 32";
        case Error::invalidTrackKind: return "Unknown track kind";
        case Error::trackNotFound: return "Track not found";
        case Error::clipNotFound: return "Clip not found";
        case Error::midiTrackRequired: return "MIDI clips require a MIDI track";
        case Error::invalidPosition: return "Invalid musical position";
        case Error::invalidLength: return "Clip length must be positive and within the timeline";
        case Error::limitExceeded: return "Project size limit exceeded";
        case Error::idExhausted: return "Object ID space exhausted";
        case Error::nothingToUndo: return "Nothing to undo";
        case Error::nothingToRedo: return "Nothing to redo";
        case Error::invalidPage: return "Invalid page: limit 1-128 and offset within collection";
        case Error::staleRevision: return "Song changed; refresh the revision and retry";
        case Error::ioFailure: return "Could not read or write the project file";
        case Error::invalidProject: return "Malformed or inconsistent OpenDAW project";
        case Error::unsupportedVersion: return "Unsupported project format version";
        case Error::allocationFailure: return "Insufficient memory; command was not applied";
        case Error::internalFailure: return "Command failed unexpectedly";
        case Error::invalidMixerParameter: return "Volume: 0..2, pan: -1..1, mute/solo: 0 or 1";
        case Error::invalidAutomationPoint: return "Invalid automation parameter, time or value";
        case Error::automationConflict: return "An automation point already exists at this tick";
        case Error::pointNotFound: return "Automation point not found";
        case Error::effectNotFound: return "Effect metadata slot not found";
        case Error::invalidNote: return "Invalid note pitch, time, length, velocity or channel (notes must fit inside the clip)";
        case Error::noteNotFound: return "Note not found in this clip";
        case Error::duplicateNoteId: return "A note ID occurs more than once in the batch";
        case Error::invalidQuantization: return "Quantization grid must be 1..maxTimelineTicks";
        case Error::busy:return "Audio job queue is full";
        case Error::audioTrackRequired:return "WAV import requires an audio track";
        case Error::invalidAudioFile:return "WAV file could not be decoded";
        case Error::engineUnavailable:return "Audio device service unavailable";
    }
    return "Unknown error";
}

namespace
{
model::MidiClipSummary summarize(const model::MidiClip& clip)
{
    return {clip.id,clip.name,clip.position,clip.lengthTicks,clip.notes.size(),clip.events.size(),clip.sourceOffsetTicks,model::midiContentTicks(clip)};
}
model::Track* findTrack(model::ProjectState& project, model::ObjectId id)
{
    const auto found = std::find_if(project.tracks.begin(), project.tracks.end(),
                                    [id](const auto& track) { return track.id == id; });
    return found == project.tracks.end() ? nullptr : &*found;
}
struct ClipLocation { model::Track* track {}; std::size_t index {}; };
ClipLocation findClip(model::ProjectState& project, model::ObjectId id)
{
    for (auto& track : project.tracks)
        for (std::size_t i = 0; i < track.clips.size(); ++i)
            if (track.clips[i].id == id) return { &track, i };
    return {};
}
#include "ClipEditingApply.inc"
Result apply(model::ProjectState& project, const Command& command,PluginController* plugins)
{
    if(const auto* metadata=std::get_if<SetSongMetadata>(&command))
    {if(!model::validSongMetadata(metadata->metadata))return {Error::invalidProject};project.songMetadata=metadata->metadata;return {};}
    if(const auto* region=std::get_if<SetLoopRegion>(&command))
    {const model::SongRegion value{region->in,region->out,project.songRegion.loop};if(!model::validSongRegion(value) || !value.out)return {Error::invalidPosition};project.songRegion=value;return {};}
    if(const auto* enabled=std::get_if<SetLoopEnabled>(&command))
    {auto value=model::effectiveSongRegion(project);value.loop=enabled->enabled;if(!model::validSongRegion(value))return {Error::invalidPosition};project.songRegion=value;return {};}
    if(const auto* rate=std::get_if<SetTimecodeRate>(&command))
    {if(!model::validTimecodeRate(rate->fps))return {Error::invalidPosition};project.timecodeFps=rate->fps;return {};}
    if(std::holds_alternative<AddMarker>(command) || std::holds_alternative<UpdateMarker>(command) || std::holds_alternative<DeleteMarker>(command))
    {
        model::ObjectId id=0;
        if(const auto* add=std::get_if<AddMarker>(&command))
        {
            if(project.markers.size()>=model::maxSongMarkers)return {Error::limitExceeded};
            if(project.nextId==std::numeric_limits<model::ObjectId>::max())return {Error::idExhausted};
            auto name=add->name.empty()?"Marker "+std::to_string(project.markers.size()+1):add->name;
            if(!model::validName(name))return {Error::invalidName};
            if(add->tick<0 || add->tick>model::maxTimelineTicks)return {Error::invalidPosition};
            id=project.nextId++;project.markers.push_back({id,std::move(name),add->tick,add->colour});
        }
        else
        {
            const auto* edit=std::get_if<UpdateMarker>(&command);id=edit?edit->marker.id:std::get<DeleteMarker>(command).id;
            const auto found=std::find_if(project.markers.begin(),project.markers.end(),[&](const auto& m){return m.id==id;});
            if(found==project.markers.end())return {Error::invalidPosition};
            if(!edit)project.markers.erase(found);
            else {if(!model::validName(edit->marker.name))return {Error::invalidName};if(edit->marker.tick<0 || edit->marker.tick>model::maxTimelineTicks)return {Error::invalidPosition};*found=edit->marker;}
        }
        std::sort(project.markers.begin(),project.markers.end(),[](const auto& a,const auto& b){return std::tie(a.tick,a.id)<std::tie(b.tick,b.id);});
        return {Error::none,id};
    }
    if(const auto* part=std::get_if<ArrangerPartsEdit>(&command))return applyArrangerPartsEdit(project,*part,plugins);
    if(const auto* a=std::get_if<ArrangerEdit>(&command))
    {
        if(a->settings.style.parts.size()>model::maxArrangerParts)return {Error::limitExceeded};
        project.arranger=a->settings;if(project.arranger.style.version==3)for(std::size_t n=0;n<project.arranger.style.parts.size();++n)project.arranger.style.parts[n].enabled=project.arranger.parts[n].enabled;if(a->settings.enabled)project.keyboard.enabled=true;
        for(std::size_t i=0;i<a->settings.style.parts.size();++i)for(auto& t:project.tracks)if(t.id==a->settings.parts[i].trackId){t.mixer.volume=a->settings.parts[i].volume*a->settings.volume;t.mixer.pan=a->settings.parts[i].pan;}
        return {model::validProject(project)?Error::none:Error::invalidProject};
    }
    if(const auto* keyboard=std::get_if<KeyboardCommand>(&command))return applyKeyboardCommand(project,*keyboard);
    if(const auto* tx=std::get_if<PluginTransaction>(&command))return applyPluginTransaction(project,*tx);
    if(const auto* tx=std::get_if<ClipTransaction>(&command))return applyClipEdits(project,*tx,[&](const Command& c){return apply(project,c,plugins);});
    if(const auto* tx=std::get_if<AutomationPointsEdit>(&command))return applyAutomationPoints(project,*tx,plugins);
    if(const auto* config=std::get_if<ConfigureSubmix>(&command))
    {
        auto group=config->group;
        if(!group)
        {
            if(!config->name)return {Error::invalidName};
            const auto created=apply(project,AddTrack{model::TrackKind::submix,*config->name},plugins);
            if(!created.ok())return created;group=created.id;
        }
        const auto* target=findTrack(project,group);if(!target)return {Error::trackNotFound};
        if(target->kind!=model::TrackKind::submix)return {Error::invalidTrackKind};
        if(config->name){const auto r=apply(project,RenameTrack{group,*config->name},plugins);if(!r.ok())return r;}
        MixerTransaction tx;
        if(config->colour)tx.edits.push_back(SetChannelColour{group,*config->colour});
        for(const auto member:config->members)tx.edits.push_back(SetSubmixParent{member,group});
        if(config->index)tx.edits.push_back(MoveTrack{group,*config->index});
        if(const auto r=applyMixerTransaction(project,tx);!r.ok())return r;
        for(const auto& [parameter,value]:{std::pair{model::MixerParameter::volume,config->volume},std::pair{model::MixerParameter::pan,config->pan},std::pair{model::MixerParameter::mute,config->mute?std::optional<double>(*config->mute?1:0):std::nullopt},std::pair{model::MixerParameter::solo,config->solo?std::optional<double>(*config->solo?1:0):std::nullopt}})
            if(value){const auto r=apply(project,SetTrackMixerParameter{group,parameter,*value},plugins);if(!r.ok())return r;}
        return {Error::none,group};
    }
    if(const auto* tx=std::get_if<MixerTransaction>(&command))return applyMixerTransaction(project,*tx);
    if(const auto* tx=std::get_if<SessionTransaction>(&command))return applySessionTransaction(project,*tx);
    if(const auto* transaction=std::get_if<PatternTransaction>(&command))return applyPatternTransaction(project,*transaction);
    return std::visit([&](const auto& value) -> Result
    {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, SetTrackMidiTranspose>)
        {
            auto* track=findTrack(project,value.trackId);
            if(!track)return {Error::trackNotFound};
            if(track->kind!=model::TrackKind::midi)return {Error::midiTrackRequired};
            if(!model::validMidiTranspose(value.semitones))return {Error::invalidNote};
            track->midiTranspose=value.semitones;
        }
        else if constexpr (std::is_same_v<T, SetPluginMidiTranspose>)
        {
            const auto slot=std::find_if(project.plugins.begin(),project.plugins.end(),[&](const auto& s){return s.id==value.slotId;});
            if(slot==project.plugins.end())return {Error::pluginNotFound};
            if(!slot->instrument || !model::validMidiTranspose(value.semitones))return {Error::invalidPlugin};
            slot->midiTranspose=value.semitones;
        }
        else if constexpr (std::is_same_v<T, SetTempo>)
        {
            if (!std::isfinite(value.bpm) || value.bpm < 20.0 || value.bpm > 400.0) return { Error::invalidTempo };
            project.tempoBpm = value.bpm;
            if(!project.tempoMap.empty() && project.tempoMap.front().tick==0)project.tempoMap.front().microseconds=static_cast<std::uint32_t>(std::llround(60000000.0/value.bpm));
            if(!model::updateAudioLengths(project))return {Error::invalidLength};
        }
        else if constexpr (std::is_same_v<T, SetTimeSignature>)
        {
            if (!model::validTimeSignature(value.value)) return { Error::invalidTimeSignature };
            for (auto& track : project.tracks)
            {
                for (auto& clip : track.clips)
                    clip.position = model::fromTicks(*model::toTicks(clip.position, project.timeSignature), value.value);
                for(auto& clip:track.instances)clip.position=model::fromTicks(*model::toTicks(clip.position,project.timeSignature),value.value);
                for(auto& clip:track.audioClips)clip.position=model::fromTicks(*model::toTicks(clip.position,project.timeSignature),value.value);
            }
            project.timeSignature = value.value;
            if(!project.meterMap.empty() && project.meterMap.front().tick==0)project.meterMap.front().meter=value.value;
        }
        else if constexpr (std::is_same_v<T, AddTrack>)
        {
            if (value.kind != model::TrackKind::audio && value.kind != model::TrackKind::midi && value.kind != model::TrackKind::submix && value.kind != model::TrackKind::clusterHost) return { Error::invalidTrackKind };
            if (!model::validName(value.name)) return { Error::invalidName };
            if (project.tracks.size() >= model::maxTracks) return { Error::limitExceeded };
            if (project.nextId == std::numeric_limits<model::ObjectId>::max()) return { Error::idExhausted };
            const auto id = project.nextId++;
            project.tracks.push_back({ id, value.kind, value.name, {} });
            if(value.parent)
            {
                const auto grouped=applyMixerTransaction(project,MixerTransaction{{SetSubmixParent{id,value.parent}}});
                if(!grouped.ok())return grouped;
            }
            return { Error::none, id };
        }
        else if constexpr (std::is_same_v<T, ConfigureClusterTrack>)
        {
            auto* track=findTrack(project,value.trackId);
            if(!track)return {Error::trackNotFound};
            if(value.assignment)
            {
                if(track->kind!=model::TrackKind::clusterHost)return {Error::invalidTrackKind};
                if(!model::validClusterAssignment(*value.assignment))return {Error::invalidProject};
                if(track->cluster.mode!=value.assignment->mode || track->cluster.nodeId!=value.assignment->nodeId)
                {
                    // A saved binding belongs to the previous worker. Retire it in
                    // the same undoable command as the new assignment.
                    track->clusterMaster={};track->clusterPlayback.mode=model::ClusterPlaybackMode::disabled;
                    if(track->clusterPlayback.rendered)track->clusterPlayback.rendered->stale=true;
                }
                track->cluster=*value.assignment;
            }
            if(value.hostId)
            {
                if(track->kind!=model::TrackKind::audio && track->kind!=model::TrackKind::midi && track->kind!=model::TrackKind::submix)return {Error::invalidTrackKind};
                const auto* host=findTrack(project,*value.hostId);
                if(*value.hostId && (!host || host->kind!=model::TrackKind::clusterHost))return {Error::invalidTrackKind};
                track->clusterHostId=*value.hostId;
                if(track->kind==model::TrackKind::submix)for(auto& child:project.tracks)if(model::trackDescendsFrom(project,child.id,track->id))child.clusterHostId=*value.hostId;
            }
            return {Error::none,value.trackId};
        }
        else if constexpr (std::is_same_v<T, RenameTrack> || std::is_same_v<T, DeleteTrack>)
        {
            auto* track = findTrack(project, value.trackId);
            if (!track) return { Error::trackNotFound };
            if constexpr (std::is_same_v<T, RenameTrack>)
            {
                if (!model::validName(value.name)) return { Error::invalidName };
                track->name = value.name;
                for(auto& c:track->clips)for(auto& e:c.events)if(e.kind==model::MidiEventKind::meta && e.number==3 && e.tick==0)e.payload.assign(value.name.begin(),value.name.end());
                if(model::midiPayloadBytes(project)>model::maxSongMidiBytes)return {Error::limitExceeded};
                for(const auto& c:track->clips){std::size_t bytes=0;for(const auto& e:c.events)bytes+=e.payload.size();if(bytes>model::maxClipMidiBytes)return {Error::limitExceeded};}
            }
            else {for(auto& member:project.tracks){if(member.submixId==value.trackId)member.submixId=track->submixId;if(member.clusterHostId==value.trackId)member.clusterHostId=0;}removeTrackPatternReferences(project,value.trackId);std::erase_if(project.tracks, [&](const auto& item) { return item.id == value.trackId; });}
            return { Error::none, value.trackId };
        }
        else if constexpr (std::is_same_v<T, DuplicateTrack>)
        {
            const auto* original=findTrack(project,value.trackId);
            if(!original)return {Error::trackNotFound};
            if(!model::validName(value.name))return {Error::invalidName};
            if(original->kind==model::TrackKind::clusterHost || !original->clusterMaster.id.empty() || !original->instances.empty())return {Error::invalidTrackKind};
            if(project.tracks.size()>=model::maxTracks)return {Error::limitExceeded};
            auto copy=*original;std::map<model::ObjectId,model::ObjectId> ids;
            const auto fresh=[&](model::ObjectId old){if(project.nextId==UINT64_MAX)throw std::overflow_error("IDs exhausted");const auto id=project.nextId++;ids[old]=id;return id;};
            copy.id=fresh(copy.id);copy.name=value.name;copy.clusterPlayback.rendered.reset();
            for(auto& c:copy.clips){c.id=fresh(c.id);for(auto& n:c.notes)n.id=fresh(n.id);for(auto& e:c.events)e.id=fresh(e.id);}
            for(auto& c:copy.audioClips)c.id=fresh(c.id);
            for(auto& curve:copy.automation)for(auto& p:curve.points)p.id=fresh(p.id);
            for(auto& e:copy.effects)e.id=fresh(e.id);
            auto plugins=project.plugins;
            for(auto slot:plugins)if(slot.channel==original->id)
            {
                slot.channel=copy.id;slot.id=ids.contains(slot.id)?ids.at(slot.id):fresh(slot.id);
                for(auto& p:slot.parameters)for(auto& point:p.automation.points)point.id=fresh(point.id);
                project.plugins.push_back(std::move(slot));
            }
            const auto id=copy.id;project.tracks.push_back(std::move(copy));return {Error::none,id};
        }
        else if constexpr (std::is_same_v<T, AddMidiClip>)
        {
            auto* track = findTrack(project, value.trackId);
            if (!track) return { Error::trackNotFound };
            if (track->kind != model::TrackKind::midi) return { Error::midiTrackRequired };
            if (!model::validName(value.name)) return { Error::invalidName };
            if (!model::toTicks(value.position, project.timeSignature)) return { Error::invalidPosition };
            if (!model::validClipRange(value.position, value.lengthTicks, project.timeSignature)) return { Error::invalidLength };
            if (model::clipCount(project) >= model::maxClips) return { Error::limitExceeded };
            if (project.nextId == std::numeric_limits<model::ObjectId>::max()) return { Error::idExhausted };
            const auto id = project.nextId++;
            track->clips.push_back({ id, value.name, value.position, value.lengthTicks });
            return { Error::none, id };
        }
        else if constexpr (std::is_same_v<T,ScaleMidiClip>)
        {
            if(!value.numerator || !value.denominator || value.numerator>64 || value.denominator>64)return {Error::invalidLength};
            const auto location=findClip(project,value.clipId);if(!location.track)return {Error::clipNotFound};
            auto clip=location.track->clips[location.index];
            const auto scale=[&](model::Tick tick){return (tick*value.numerator+value.denominator/2)/value.denominator;};
            clip.lengthTicks=scale(clip.lengthTicks);clip.contentLengthTicks=scale(clip.contentLengthTicks);clip.sourceOffsetTicks=scale(clip.sourceOffsetTicks);if(clip.endOfTrackTick)clip.endOfTrackTick=scale(*clip.endOfTrackTick);
            if(!model::validClipRange(clip.position,clip.lengthTicks,project.timeSignature))return {Error::invalidLength};
            for(auto& note:clip.notes){const auto end=scale(note.startTick+note.lengthTicks);note.startTick=scale(note.startTick);note.lengthTicks=end-note.startTick;if(!model::validNote(note,model::midiContentTicks(clip)))return {Error::invalidLength};}
            for(auto& event:clip.events){event.tick=scale(event.tick);if(!model::validMidiEvent(event,model::midiContentTicks(clip)))return {Error::invalidLength};}
            location.track->clips[location.index]=std::move(clip);return {Error::none,value.clipId};
        }
        else if constexpr (std::is_same_v<T, MoveMidiClip> || std::is_same_v<T, CopyMidiClip>
                           || std::is_same_v<T, ResizeMidiClip> || std::is_same_v<T, DeleteMidiClip>)
        {
            if constexpr(std::is_same_v<T,ResizeMidiClip>)
                for(const auto& p:project.patterns)for(const auto& lane:p.lanes)if(lane.sequence.id==value.clipId)
                {
                    const auto result=applyPatternTransaction(project,PatternTransaction{{ConfigurePattern{p.id,value.lengthTicks,p.stepTicks}}});
                    return {result.error,value.clipId};
                }
            const auto location = findClip(project, value.clipId);
            if (!location.track) return { Error::clipNotFound };
            auto clip = location.track->clips[location.index];
            if constexpr (std::is_same_v<T, ResizeMidiClip>)
            {
                if (!model::validClipRange(clip.position, value.lengthTicks, project.timeSignature)) return { Error::invalidLength };
                for(const auto& note:clip.notes)if(!model::validNote(note,value.lengthTicks))return {Error::invalidLength};
                for(const auto& e:clip.events)if(e.tick>=value.lengthTicks)return {Error::invalidLength};
                if(clip.lengthTicks!=value.lengthTicks){location.track->clips[location.index].lengthTicks = value.lengthTicks;location.track->clips[location.index].endOfTrackTick=value.lengthTicks;}
            }
            else if constexpr (std::is_same_v<T, DeleteMidiClip>)
                location.track->clips.erase(location.track->clips.begin() + static_cast<std::ptrdiff_t>(location.index));
            else
            {
                auto* target = findTrack(project, value.targetTrackId);
                if (!target) return { Error::trackNotFound };
                if (target->kind != model::TrackKind::midi) return { Error::midiTrackRequired };
                if (!model::toTicks(value.position, project.timeSignature)) return { Error::invalidPosition };
                if (!model::validClipRange(value.position, clip.lengthTicks, project.timeSignature)) return { Error::invalidLength };
                clip.position = value.position;
                if constexpr (std::is_same_v<T, CopyMidiClip>)
                {
                    if (model::clipCount(project) >= model::maxClips) return { Error::limitExceeded };
                    if (clip.notes.size()+clip.events.size()+1 > std::numeric_limits<model::ObjectId>::max()-project.nextId) return { Error::idExhausted };
                    if (clip.notes.size() > model::maxSongNotes-model::noteCount(project))return {Error::limitExceeded};
                    if(clip.events.size()>model::maxSongMidiEvents-model::midiEventCount(project))return {Error::limitExceeded};
                    std::size_t bytes=0;for(const auto& e:clip.events)bytes+=e.payload.size();if(bytes>model::maxSongMidiBytes-model::midiPayloadBytes(project))return {Error::limitExceeded};
                    clip.id = project.nextId++;
                    for(auto& note:clip.notes)note.id=project.nextId++;
                    for(auto& e:clip.events)e.id=project.nextId++;
                }
                else if (target == location.track)
                {
                    location.track->clips[location.index].position = value.position;
                    return { Error::none, value.clipId };
                }
                else location.track->clips.erase(location.track->clips.begin() + static_cast<std::ptrdiff_t>(location.index));
                target->clips.push_back(std::move(clip));
                return { Error::none, target->clips.back().id };
            }
            return { Error::none, value.clipId };
        }
        if constexpr(std::is_same_v<T,AttachAudioClip>)
        {
            auto* track=findTrack(project,value.trackId);if(!track)return {Error::trackNotFound};
            if(track->kind!=model::TrackKind::audio)return {Error::audioTrackRequired};
            if(model::audioClipCount(project)>=model::maxAudioClips || model::clipCount(project)>=model::maxClips)return {Error::limitExceeded};
            auto clip=value.clip;const auto duration=model::audioDurationTicks(project,clip.position,model::audioClipFrames(clip),clip.sourceSampleRate);
            if(!model::validName(clip.name) || !model::validSourcePath(clip.sourcePath))return {Error::invalidName};
            if(!duration || clip.sourceOffsetFrames>=clip.sourceFrames || model::audioClipFrames(clip)>clip.sourceFrames-clip.sourceOffsetFrames || !std::isfinite(clip.gain) || clip.gain<0 || clip.gain>16 || (clip.sourceChannels!=1 && clip.sourceChannels!=2)
                || !model::validClipRange(clip.position,*duration,project.timeSignature))return {Error::invalidLength};
            if(project.nextId==std::numeric_limits<model::ObjectId>::max())return {Error::idExhausted};
            clip.id=project.nextId++;clip.lengthTicks=*duration;track->audioClips.push_back(std::move(clip));return {Error::none,track->audioClips.back().id};
        }
        else if constexpr(std::is_same_v<T,MoveAudioClip> || std::is_same_v<T,DeleteAudioClip> || std::is_same_v<T,CopyAudioClip> || std::is_same_v<T,TrimAudioClip> || std::is_same_v<T,SetAudioClip> || std::is_same_v<T,RelinkAudioClip>)
        {
            for(auto& track:project.tracks)for(std::size_t i=0;i<track.audioClips.size();++i)if(track.audioClips[i].id==value.clipId)
            {
                if constexpr(std::is_same_v<T,TrimAudioClip>)
                {
                    auto& clip=track.audioClips[i];
                    if(!value.lengthFrames || value.offsetFrames>=clip.sourceFrames || value.lengthFrames>clip.sourceFrames-value.offsetFrames)return {Error::invalidLength};
                    const auto duration=model::audioDurationTicks(project,value.position,value.lengthFrames,clip.sourceSampleRate);
                    if(!duration || !model::validClipRange(value.position,*duration,project.timeSignature))return {Error::invalidLength};
                    clip.position=value.position;clip.sourceOffsetFrames=value.offsetFrames;clip.sourceLengthFrames=value.lengthFrames;clip.lengthTicks=*duration;
                }
                else if constexpr(std::is_same_v<T,SetAudioClip>)
                {if(!std::isfinite(value.gain) || value.gain<0 || value.gain>16)return {Error::invalidLength};track.audioClips[i].gain=value.gain;track.audioClips[i].enabled=value.enabled;}
                else if constexpr(std::is_same_v<T,RelinkAudioClip>)
                {
                    auto& clip=track.audioClips[i];
                    if(!model::validSourcePath(value.sourcePath) || value.sampleRate!=clip.sourceSampleRate || value.channels!=clip.sourceChannels || value.frames!=clip.sourceFrames)return {Error::invalidAudioFile};
                    clip.sourcePath=value.sourcePath;clip.mediaHash.clear();clip.mediaBytes=0;
                }
                else if constexpr(std::is_same_v<T,DeleteAudioClip>)track.audioClips.erase(track.audioClips.begin()+static_cast<std::ptrdiff_t>(i));
                else
                {
                    auto* target=findTrack(project,value.targetTrackId);if(!target)return {Error::trackNotFound};
                    if(target->kind!=model::TrackKind::audio)return {Error::audioTrackRequired};
                    auto clip=track.audioClips[i];if(!model::validClipRange(value.position,clip.lengthTicks,project.timeSignature))return {Error::invalidPosition};
                    clip.position=value.position;const auto duration=model::audioDurationTicks(project,clip.position,model::audioClipFrames(clip),clip.sourceSampleRate);if(!duration || !model::validClipRange(clip.position,*duration,project.timeSignature))return {Error::invalidLength};clip.lengthTicks=*duration;
                    if constexpr(std::is_same_v<T,CopyAudioClip>)
                    {
                        if(model::audioClipCount(project)>=model::maxAudioClips || model::clipCount(project)>=model::maxClips)return {Error::limitExceeded};
                        if(project.nextId==std::numeric_limits<model::ObjectId>::max())return {Error::idExhausted};
                        clip.id=project.nextId++;const auto id=clip.id;target->audioClips.push_back(std::move(clip));return {Error::none,id};
                    }
                    else if(target==&track)track.audioClips[i]=std::move(clip);
                    else{track.audioClips.erase(track.audioClips.begin()+static_cast<std::ptrdiff_t>(i));target->audioClips.push_back(std::move(clip));}
                }
                return {Error::none,value.clipId};
            }
            return {Error::clipNotFound};
        }
        else if constexpr(std::is_same_v<T,CreateNotes> || std::is_same_v<T,UpdateNotes> || std::is_same_v<T,DeleteNotes>
                     || std::is_same_v<T,TransformNotes> || std::is_same_v<T,QuantizeNotes>)
            return applyMidiCommand(project,command);
        else if constexpr(std::is_same_v<T,CreateMidiEvents> || std::is_same_v<T,UpdateMidiEvents> || std::is_same_v<T,DeleteMidiEvents> || std::is_same_v<T,SetTempoMap> || std::is_same_v<T,SetMeterMap>)return applyMidiEventCommand(project,command);
        else return applyMasterCommand(project,command);
    }, command);
}
}



Result CommandService::changeVst3Preset(const Vst3PresetChange& change,std::uint64_t expected,
    Vst3PresetResult& outcome,const std::function<bool()>& authorized)
{
    if(!plugins_ || remoteView_)return {Error::pluginUnavailable};
    if(expected!=revision_)return {Error::staleRevision};
    if(projectLifecycleLocked_ || nativePluginNotificationsHeld(change.slot) || instrumentPresetBusy()
        || samplerPresetLoading() || midiCapture_ || audioBusy_ || writeCapture_ || controlGesturePending()
        || engine_.telemetry().playing || engine_.arrangerStatus().recording)return {Error::busy};
    const auto source=history_.current();
    const auto slot=std::find_if(source->plugins.begin(),source->plugins.end(),[&](const auto& item)
        {return item.id==change.slot && item.instrument && item.enabled;});
    if(slot==source->plugins.end())return {Error::pluginUnavailable};

    struct Reset {bool& busy;~Reset(){busy=false;}} reset{changingNativePreset_};
    changingNativePreset_=true;
    const auto result=plugins_->changeVst3Preset(change,outcome,[&](const auto& before,const auto& after,const auto& values)->Result
    {
        if(revision_!=expected || history_.current()!=source || !authorized())return {Error::staleRevision};
        auto candidate=std::make_shared<model::ProjectState>(*source);
        auto& next=candidate->plugins[std::distance(source->plugins.begin(),slot)];
        next.state=after;
        next.stateCrc=model::pluginStateCrc(after);
        for(auto& parameter:next.parameters)
        {
            const auto value=std::find_if(values.begin(),values.end(),[&](const auto& item){return item.id==parameter.id;});
            if(value!=values.end())parameter.value=value->value;
        }
        if(*candidate==*source)return {};
        invalidateClusterRenders(*candidate,*source);
        auto previous=std::make_shared<model::ProjectState>(*source);
        auto& old=previous->plugins[std::distance(source->plugins.begin(),slot)];
        old.state=before;
        old.stateCrc=model::pluginStateCrc(before);
        if(!model::validProject(*candidate) || !model::validProject(*previous))return {Error::limitExceeded};
        history_.commit(candidate,*previous==*source ? nullptr : previous);
        ++revision_;
        return {};
    });
    if(result.ok() && revision_!=expected)
    {
        plugins_->slotsChanged(*history_.current());
        (void)engine_.submitProject(history_.current(),revision_);
    }
    return result;
}

Result CommandService::execute(const Command& command, std::optional<std::uint64_t> expectedRevision)
{
    if(changingNativePreset_)return {Error::busy};
    if(projectLifecycleLocked_ && !std::holds_alternative<Stop>(command))return {Error::busy};
    if (expectedRevision && *expectedRevision != revision_) return { Error::staleRevision };
    try { if(transportCommand)if(auto result=transportCommand(command))return *result;return executeImpl(command); }
    catch (const std::bad_alloc&) { diagnostics::record("control","ALLOCATION_FAILED");return { Error::allocationFailure }; }
    catch (const std::filesystem::filesystem_error& e) { diagnostics::record("control","IO_ERROR",std::to_string(e.code().value()));return { Error::ioFailure }; }
    catch (const std::exception&) { diagnostics::record("control","COMMAND_EXCEPTION");return { Error::internalFailure }; }
    catch (...) { diagnostics::record("control","COMMAND_UNKNOWN_EXCEPTION");return { Error::internalFailure }; }
}

SharedTimeline CommandService::sharedTimeline() const
{
    const auto& p=*history_.current();
    return {p.tempoBpm,p.timeSignature,p.tempoMap,p.meterMap,p.markers,p.songRegion,p.timecodeFps};
}
bool CommandService::undoChangesSharedTimeline(bool redo) const
{
    const auto target=redo?history_.redoTarget():history_.undoTarget();if(!target)return false;
    return sharedTimeline()!=SharedTimeline{target->tempoBpm,target->timeSignature,target->tempoMap,target->meterMap,target->markers,target->songRegion,target->timecodeFps};
}
Result CommandService::acceptSharedTimeline(const SharedTimeline& value,bool foreignChange)
{
    if(projectLifecycleLocked_)return {Error::busy};
    if(midiCapture_ || audioBusy_ || writeCapture_ || controlGesturePending())return {Error::busy};
    if(value==sharedTimeline()){if(foreignChange)history_=UndoHistory(history_.current());return {};}
    auto p=std::make_shared<model::ProjectState>(*history_.current());p->nextId=nextId_;
    const auto meterResult=apply(*p,SetTimeSignature{value.meter},plugins_);if(!meterResult.ok())return meterResult;
    p->tempoBpm=value.tempo;p->tempoMap=value.tempos;p->meterMap=value.meters;
    p->markers=value.markers;p->songRegion=value.region;p->timecodeFps=value.fps;
    for(const auto& marker:p->markers){if(marker.id==UINT64_MAX)return {Error::idExhausted};p->nextId=std::max(p->nextId,marker.id+1);}
    for(auto& track:p->tracks)for(auto& clip:track.audioClips)
    {const auto ticks=model::audioDurationTicks(*p,clip.position,model::audioClipFrames(clip),clip.sourceSampleRate);if(!ticks)return {Error::invalidPosition};clip.lengthTicks=*ticks;}
    if(!model::validProject(*p))return {Error::invalidProject};
    history_.commit(p);nextId_=p->nextId;++revision_;
    if(foreignChange)history_=UndoHistory(history_.current());
    (void)engine_.submitProject(history_.current(),revision_);return {};
}

void CommandService::configureMetronomePreference(std::filesystem::path path)
{
    engine_.setMetronome(false);engine_.setMetronomeLocalOutput(false);
    metronomePreference_=std::move(path);
    if(metronomePreference_.empty())return;
    const auto u=metronomePreference_.u8string();juce::File file(juce::String::fromUTF8(reinterpret_cast<const char*>(u.c_str())));
    const auto value=file.loadFileAsString().trim();
    if(value=="OPENDAW_METRONOME_1 0 0" || value=="OPENDAW_METRONOME_1 0 1" || value=="OPENDAW_METRONOME_1 1 0" || value=="OPENDAW_METRONOME_1 1 1")
    {engine_.setMetronome(value[20]=='1');engine_.setMetronomeLocalOutput(value[22]=='1');}
}
bool CommandService::saveMetronomePreference(bool enabled,bool local)
{
    if(metronomePreference_.empty())return true;
    const auto u=metronomePreference_.u8string();juce::File file(juce::String::fromUTF8(reinterpret_cast<const char*>(u.c_str())));
    return file.getParentDirectory().createDirectory().wasOk() && file.replaceWithText("OPENDAW_METRONOME_1 "+juce::String(int(enabled))+" "+juce::String(int(local))+"\n");
}
Result CommandService::executeImpl(const Command& command)
{
    if(const auto* c=std::get_if<SetMetronome>(&command))
    {if(!saveMetronomePreference(c->enabled,metronomeLocalOutput()))return {Error::ioFailure};engine_.setMetronome(c->enabled);return {};}
    if(const auto* c=std::get_if<SetMetronomeOutput>(&command))
    {if(!saveMetronomePreference(metronomeEnabled(),c->local))return {Error::ioFailure};engine_.setMetronomeLocalOutput(c->local);return {};}

    if(auto* dj=djIfCreated();dj && dj->active())
    {
        if(std::holds_alternative<Play>(command) || std::holds_alternative<Record>(command))return {Error::busy};
        if(std::holds_alternative<KeyboardCommand>(command))setDjMode(false);
    }
    if(const auto* preview=std::get_if<StylePreview>(&command);preview&&!preview->play)return executeStylePreview(*preview);
    const auto arranger=engine_.arrangerStatus();
    bool recordingVariation=false;
    if(arranger.recording)if(const auto* edit=std::get_if<ArrangerEdit>(&command))
    {auto unchanged=edit->settings;unchanged.variation=history_.current()->arranger.variation;recordingVariation=unchanged==history_.current()->arranger;}
    if(arranger.recording && !recordingVariation && !std::holds_alternative<ArrangerAction>(command)&&!std::holds_alternative<SetTempo>(command)&&!std::holds_alternative<Stop>(command)&&!std::holds_alternative<Play>(command)&&!std::holds_alternative<StartAudioEngine>(command)&&!std::holds_alternative<StopAudioEngine>(command))return {Error::busy};
    if(arranger.takeReady&&!std::holds_alternative<CommitArrangerToMidi>(command)&&!std::holds_alternative<ArrangerAction>(command)&&!std::holds_alternative<Stop>(command)&&!std::holds_alternative<Play>(command)&&!std::holds_alternative<StartAudioEngine>(command)&&!std::holds_alternative<StopAudioEngine>(command))return {Error::busy};
    if(const auto* style=std::get_if<StyleLibrary>(&command))return executeStyleLibrary(*style);
    if(const auto* pattern=std::get_if<StylePattern>(&command))return executeStylePattern(*pattern);
    if(const auto* preview=std::get_if<StylePreview>(&command))return executeStylePreview(*preview);
    if(const auto* a=std::get_if<LoadArrangerStyle>(&command))return loadArrangerStyle(*a);
    if(const auto* a=std::get_if<ArrangerAction>(&command))return arrangerAction(*a);
    if(std::holds_alternative<CommitArrangerToMidi>(command))return commitArrangerTake();
    if(const auto* cancel=std::get_if<CancelAudioExport>(&command))return {cancelAudioExport(cancel->id)?Error::none:Error::operationCancelled};
    if(const auto* exportRequest=std::get_if<ExportAudio>(&command))return startAudioExport(exportRequest->options);
    if(audioBusy_ && !audioCommit_)
    {
        if(std::holds_alternative<Stop>(command)){stopAudioRecording();return {};}
        if(std::holds_alternative<Play>(command))return {};
        return {Error::busy};
    }
    if(const auto* gesture=std::get_if<ControlGesture>(&command))return controlGesture(*gesture);
    if(!midiCapture_ && controlGesturePending()){const auto result=controlGesture({ControlGestureAction::commit});if(!result.ok())return result;}

    if(const auto* arm=std::get_if<SetRecordArm>(&command))
    {
        if(midiCapture_)return {Error::busy};
        if(arm->source>1)return {Error::invalidMidiEvent};
        if(arm->trackId)
        {
            const auto& tracks=history_.current()->tracks;const auto track=std::find_if(tracks.begin(),tracks.end(),[&](const auto& t){return t.id==arm->trackId;});if(track==tracks.end())return {Error::trackNotFound};
            if(track->kind==model::TrackKind::audio)
            {
                const auto configured=configureAudioRecording(track->id,audioRecording_.first,audioRecording_.channels,audioRecording_.monitor);
                if(!configured.ok())return configured;
                audioRecording_.armedTrack=track->id;midiRecording_.armedTrack=0;return {};
            }
        }
        audioRecording_.armedTrack=0;
        (void)configureAudioRecording(0,audioRecording_.first,audioRecording_.channels,false);
        midiRecording_.armedTrack=arm->trackId;midiRecording_.source=arm->source;return {};
    }
    if(std::holds_alternative<Record>(command))return audioRecording_.armedTrack?startAudioRecording():startMidiRecording();
    if(midiCapture_)
    {
        if(std::holds_alternative<Stop>(command)){const auto result=finishMidiRecording();if(result.ok() && !midiCapture_)(void)controlGesture({ControlGestureAction::commit});return result;}
        if(std::holds_alternative<Play>(command))return {};
        return {Error::busy}; // Stop before editing, seeking, switching modes/devices or saving.
    }
    if(const auto* c=std::get_if<PerformancePreset>(&command))return executePerformancePreset(*c);
    if(const auto* c=std::get_if<ListSamplerPresets>(&command))return executeSamplerPreset(*c);
    if(const auto* c=std::get_if<SaveSamplerPreset>(&command))return executeSamplerPreset(*c);
    if(const auto* c=std::get_if<LoadSamplerPreset>(&command))return executeSamplerPreset(*c);
    if(const auto* c=std::get_if<RenameSamplerPreset>(&command))return executeSamplerPreset(*c);
    if(const auto* c=std::get_if<DeleteSamplerPreset>(&command))return executeSamplerPreset(*c);
    if(samplerPresetLoading() && !std::holds_alternative<Stop>(command) && !(std::holds_alternative<StartAudioEngine>(command) && samplerPresetStatus().phase=="SAMPLER_GRAPH_UPDATE"))return {Error::busy};
    if(const auto* c=std::get_if<ListSavedInstrumentPresets>(&command))return executeInstrumentPreset(*c);
    if(const auto* c=std::get_if<SaveInstrumentPreset>(&command))return executeInstrumentPreset(*c);
    if(const auto* c=std::get_if<LoadInstrumentPreset>(&command))return executeInstrumentPreset(*c);
    if(const auto* c=std::get_if<RenameInstrumentPreset>(&command))return executeInstrumentPreset(*c);
    if(const auto* c=std::get_if<DeleteInstrumentPreset>(&command))return executeInstrumentPreset(*c);
    if(const auto* c=std::get_if<CancelInstrumentPreset>(&command))return executeInstrumentPreset(*c);
    if(instrumentPresetBusy() && !std::holds_alternative<Stop>(command) && !(std::holds_alternative<StartAudioEngine>(command) && instrumentPresetStatus().phase=="PRESET_GRAPH_UPDATE"))return {Error::busy};
    Result runtimeResult;if(mixerRuntimeCommand(command,runtimeResult))return runtimeResult;
    if(writeCapture_ && !std::holds_alternative<Play>(command) && !std::holds_alternative<Stop>(command) && !std::holds_alternative<ReloadSoundFonts>(command)
        && !std::holds_alternative<SaveProject>(command) && !std::holds_alternative<ExportMidiFile>(command) && !std::holds_alternative<RescanAudioDevices>(command))cancelAutomationCapture(Error::staleRevision);

    auto fileError=[](midi::FileError error){switch(error){case midi::FileError::none:return Error::none;case midi::FileError::io:return Error::ioFailure;case midi::FileError::invalid:return Error::invalidMidiFile;case midi::FileError::unsupported:return Error::unsupportedMidiFile;case midi::FileError::limit:return Error::limitExceeded;case midi::FileError::quantization:return Error::midiQuantizationFailure;}return Error::invalidMidiFile;};
    if(const auto* out=std::get_if<ExportMidiFile>(&command)){if(arranger.running||arranger.recording||arranger.takeReady)return {Error::busy};if(!out->includeControlData&&std::any_of(history_.current()->tracks.begin(),history_.current()->tracks.end(),[](const auto& t){return t.arrangerControlData;}))
        {auto musical=*history_.current();for(auto& t:musical.tracks)if(t.arrangerControlData)t.clips.clear();midiReport_=midi::writeSmf(out->path,musical,out->format,out->ppq);}
        else midiReport_=midi::writeSmf(out->path,*history_.current(),out->format,out->ppq);return {fileError(midiReport_.error)};}
    if(const auto* assign=std::get_if<AssignDefaultSoundFont>(&command))
    {
        const auto standard=defaultFont_.status();if(!standard.bank)return {Error::busy};
        if(std::none_of(standard.bank->presets.begin(),standard.bank->presets.end(),[&](const auto& p){return p.bank==assign->bank&&p.program==assign->program;}))return {Error::presetNotFound};
        auto candidate=std::make_shared<model::ProjectState>(*history_.current());candidate->nextId=nextId_;
        const auto encoded=standard.settings.path.u8string();const std::string path(encoded.begin(),encoded.end());
        auto ref=std::find_if(candidate->soundFonts.begin(),candidate->soundFonts.end(),[&](const auto& f){return f.path==path;});
        if(ref==candidate->soundFonts.end())
        {
            if(candidate->soundFonts.size()>=model::maxSoundFonts||candidate->nextId==std::numeric_limits<model::ObjectId>::max())return {Error::limitExceeded};
            candidate->soundFonts.push_back({candidate->nextId++,"Standard-SoundFont",path});ref=std::prev(candidate->soundFonts.end());
        }
        const auto applied=applySessionTransaction(*candidate,SessionTransaction{{AssignInstrument{assign->trackId,{model::InstrumentKind::soundFont,ref->id,assign->bank,assign->program}}}},nullptr);
        if(!applied.ok())return applied;removeOrphanPlugins(*candidate);if(!model::validProject(*candidate))return {Error::invalidProject};
        history_.commit(candidate);nextId_=candidate->nextId;++revision_;(void)engine_.submitProject(history_.current(),revision_);return {};
    }
    if(std::holds_alternative<ImportMidiFile>(command)||std::holds_alternative<ImportPreparedMidi>(command))
    {
        const auto* prepared=std::get_if<ImportPreparedMidi>(&command);if(prepared&&!prepared->parsed)return {Error::invalidMidiFile};
        const auto* in=prepared?&prepared->options:&std::get<ImportMidiFile>(command);
        const auto standard=defaultFont_.status();
        if(standard.settings.automatic && standard.phase==DefaultFontPhase::loading)return {Error::busy};
        auto parsed=prepared?std::move(*prepared->parsed):midi::readSmf(in->path,midi::TrackLayout::song);midiReport_=std::move(parsed.report);if(!midiReport_.ok())return {fileError(midiReport_.error)};
        auto candidate=std::make_shared<model::ProjectState>(*history_.current());candidate->nextId=nextId_;
        const auto result=mergeMidiImport(*candidate,std::move(parsed.project),*in,midiReport_);if(!result.ok()){midiReport_.error=midi::FileError::limit;midiReport_.message=errorMessage(result.error);return result;}
        if(standard.settings.automatic && standard.bank && !candidate->midiImports.back().tracks.empty())
        {
            std::erase_if(midiReport_.warnings,[](const auto& warning){return warning.starts_with("Testsynth:");});
            const auto& imported=candidate->midiImports.back().tracks;
            const auto already=std::count_if(candidate->tracks.begin(),candidate->tracks.end(),[](const auto& t){return t.instrument.kind==model::InstrumentKind::soundFont;});
            if(imported.size()>model::maxSoundFontTracks-already){midiReport_.message="Automatische SoundFont-Zuordnung würde die Grenze von 16 Instrumentenspuren überschreiten. Automatik im Instrumentbrowser deaktivieren oder Spuren reduzieren.";return {Error::limitExceeded};}
            const auto encoded=standard.settings.path.u8string();const std::string path(encoded.begin(),encoded.end());
            auto ref=std::find_if(candidate->soundFonts.begin(),candidate->soundFonts.end(),[&](const auto& f){return f.path==path;});
            if(ref==candidate->soundFonts.end())
            {
                if(candidate->soundFonts.size()>=model::maxSoundFonts || candidate->nextId==std::numeric_limits<model::ObjectId>::max())return {Error::limitExceeded};
                const auto name=standard.settings.path.stem().u8string();std::string label(name.begin(),name.end());if(!model::validName(label))label="Standard-SoundFont";
                candidate->soundFonts.push_back({candidate->nextId++,label,path});ref=std::prev(candidate->soundFonts.end());
            }
            for(auto& track:candidate->tracks)if(std::find(imported.begin(),imported.end(),track.id)!=imported.end())
            {
                // Only newly created tracks. No changes to existing tracks,
                // plugin slots, names, controller events or musical maps.
                int channel=1,program=0,msb=0,lsb=0;model::Tick first=model::maxTimelineTicks;std::uint32_t firstOrder=UINT32_MAX;
                for(const auto& clip:track.clips)for(const auto& note:clip.notes)if(std::tie(note.startTick,note.onOrder)<std::tie(first,firstOrder)){first=note.startTick;firstOrder=note.onOrder;channel=note.channel;}
                int bank=channel==10?128:0;
                for(const auto& clip:track.clips)for(const auto& e:clip.events)if(e.channel==channel && std::tie(e.tick,e.order)<std::tie(first,firstOrder))
                {if(e.kind==model::MidiEventKind::programChange){program=e.value;bank=channel==10 && msb==0 && lsb==0?128:msb*128+lsb;}else if(e.kind==model::MidiEventKind::cc){if(e.number==0)msb=e.value;else if(e.number==32)lsb=e.value;}}
                track.instrument={model::InstrumentKind::soundFont,ref->id,bank,program};
                const auto preset=std::find_if(standard.bank->presets.begin(),standard.bank->presets.end(),[&](const auto& p){return p.bank==bank && p.program==program;});
                midiReport_.warnings.push_back(track.name+": automatisch "+ref->name+", Bank "+std::to_string(bank)+", Program "+std::to_string(program)+(preset==standard.bank->presets.end()?" (Preset fehlt: Sinus-Fallback bis verfügbarem Program Change)":" / "+preset->name));
            }
        }
        else if(standard.settings.automatic && standard.phase==DefaultFontPhase::failed)midiReport_.warnings.push_back(standard.message+" Import ohne automatische Instrumentzuordnung.");
        history_.commit(candidate);nextId_=candidate->nextId;++revision_;
        if(in->replaceSong){clipSelection_.clear();for(auto& copy:clipClipboard_)copy.track=0;engine_.resetPlaybackToArranger();engine_.setPlaying(false);(void)engine_.seek(0);++songGeneration_;midiRouteGeneration_.fetch_add(1);controllerChannel_.reset();filePath_.clear();}
        (void)engine_.submitProject(history_.current(),revision_);return {};
    }
    if(std::holds_alternative<LaunchScene>(command) || std::holds_alternative<LaunchSlot>(command) || std::holds_alternative<StopSlot>(command) || std::holds_alternative<ReturnToArranger>(command) || std::holds_alternative<StopSession>(command))
    {
        if(engine_.telemetry().fault==engine::RenderFault::graphFailure)return {Error::engineUnavailable};
        if(!engine_.telemetry().prepared){if(std::holds_alternative<ReturnToArranger>(command)){engine_.resetPlaybackToArranger();return {};}return {Error::engineUnavailable};}engine::LaunchAction action=engine::LaunchAction::arranger;model::ObjectId target=0;
        if(const auto* c=std::get_if<LaunchScene>(&command)){target=c->sceneId;action=engine::LaunchAction::scene;if(std::none_of(history_.current()->scenes.begin(),history_.current()->scenes.end(),[&](const auto& s){return s.id==target;}))return {Error::sceneNotFound};}
        if(const auto* c=std::get_if<LaunchSlot>(&command)){target=c->slotId;action=engine::LaunchAction::clip;}
        if(const auto* c=std::get_if<StopSlot>(&command)){target=c->slotId;action=engine::LaunchAction::stopClip;}
        if(action==engine::LaunchAction::clip || action==engine::LaunchAction::stopClip){bool found=false;for(const auto& s:history_.current()->scenes)for(const auto& c:s.slots)if(c.id==target)found=true;if(!found)return {Error::slotNotFound};}
        if(std::holds_alternative<StopSession>(command))action=engine::LaunchAction::stopAll;
        auto q=history_.current()->launchQuantization;if(!engine_.isPlaying() && (action==engine::LaunchAction::arranger || action==engine::LaunchAction::stopAll))q=model::LaunchQuantization::immediate;
        const auto id=engine_.launch(action,target,revision_,q);if(!id)return {Error::launchRejected};if(action==engine::LaunchAction::scene || action==engine::LaunchAction::clip)engine_.setPlaying(true);return {Error::none,id};
    }
    if(std::holds_alternative<ReloadSoundFonts>(command)){engine::PreparedAsset reload;reload.reloadFonts=true;(void)engine_.submitProject(history_.current(),revision_,std::move(reload));return {};}
    if(const auto* seek=std::get_if<Seek>(&command))return {engine_.seek(seek->tick)?Error::none:Error::invalidPosition};
    if(const auto* navigation=std::get_if<NavigateMarker>(&command))
    {
        const auto tick=std::clamp(engine_.telemetry().positionTicks,0.0,double(model::maxTimelineTicks));
        const auto& list=history_.current()->markers;model::Tick target=0;
        if(navigation->forward)
        {const auto it=std::find_if(list.begin(),list.end(),[&](const auto& m){return double(m.tick)>tick+1e-6;});if(it==list.end())return {};target=it->tick;}
        else {for(const auto& m:list){if(double(m.tick)>=tick-1e-6)break;target=m.tick;}}
        return {engine_.seek(target)?Error::none:Error::invalidPosition};
    }
    if(std::holds_alternative<NewProject>(command))
    {
        auto empty=std::make_shared<model::ProjectState>();empty->nextId=nextId_;
        empty->identity.songId=juce::Uuid().toString().toStdString();
        empty->identity.songGeneration=juce::Uuid().toString().toStdString();
        const auto result=installLoadedProject({},empty,revision_);
        if(result.ok() && plugins_){plugins_->closeProjectEditors();plugins_->slotsChanged(*empty);}
        return result;
    }
    if(std::holds_alternative<StartAudioEngine>(command) || std::holds_alternative<StopAudioEngine>(command)
        || std::holds_alternative<RescanAudioDevices>(command) || std::holds_alternative<ConfigureAudioDevice>(command))
    {
        if(!devices_)return {Error::engineUnavailable};
        engine::DeviceConfig config;engine::DeviceAction action=engine::DeviceAction::start;
        if(std::holds_alternative<StopAudioEngine>(command)){engine_.setPlaying(false);action=engine::DeviceAction::stop;}
        if(std::holds_alternative<RescanAudioDevices>(command))action=engine::DeviceAction::rescan;
        if(const auto* c=std::get_if<ConfigureAudioDevice>(&command))
        {
            config=c->config;action=engine::DeviceAction::configure;
            if(config.backend.size()>512 || config.outputDevice.size()>512 || config.inputDevice.size()>512
                || (!config.backend.empty() && !model::validSourcePath(config.backend)) || (!config.outputDevice.empty() && !model::validSourcePath(config.outputDevice))
                || !std::isfinite(config.sampleRate) || config.sampleRate<0 || config.sampleRate>384000
                || (!config.inputDevice.empty() && !model::validSourcePath(config.inputDevice))
                || config.bufferSize<0 || config.bufferSize>8192 || config.outputStart<0 || config.outputStart>126
                || config.outputChannels<1 || config.outputChannels>32 || (config.outputChannels>2 && config.outputChannels%2) || config.outputStart+config.outputChannels>128 || config.inputStart<0 || config.inputStart>126 || config.inputChannels<0 || config.inputChannels>2
                || (config.inputChannels>0 && config.inputDevice.empty()))return {Error::invalidLength};
        }
        return {devices_->request(action,config)?Error::none:Error::busy};
    }
    if(const auto* request=std::get_if<ImportWav>(&command))
    {
        const auto& tracks=history_.current()->tracks;const auto track=std::find_if(tracks.begin(),tracks.end(),[&](const auto& t){return t.id==request->trackId;});
        if(track==tracks.end())return {Error::trackNotFound};if(track->kind!=model::TrackKind::audio)return {Error::audioTrackRequired};
        if(!model::toTicks(request->position,history_.current()->timeSignature))return {Error::invalidPosition};
        std::size_t slot=imports_.size();
        for(std::size_t i=0;i<imports_.size();++i)if(!imports_[i] || imports_[i]->phase!=ImportPhase::queued){slot=i;break;}
        if(slot==imports_.size())return {Error::busy};
        const auto id=nextImportId_++;auto job=std::make_unique<ImportRequest>(ImportRequest{id,songGeneration_,request->trackId,*model::toTicks(request->position,history_.current()->timeSignature),request->path,request->replaceClipId});
        ImportStatus queued{id,ImportPhase::queued,{},"Audioimport läuft"};
        if(!importer_->submit(std::move(job)))return {Error::busy};imports_[slot]=std::move(queued);return {Error::none,id};
    }
    if (std::holds_alternative<Play>(command)) { engine_.setPlaying(true); return {}; }
    if (std::holds_alternative<Stop>(command)) { engine_.setPlaying(false); return {}; }
    if (std::holds_alternative<Undo>(command))
    {
        const auto previous=history_.current();
        const auto target=history_.undoTarget();if(!target)return {Error::nothingToUndo};
        auto enriched=std::make_shared<model::ProjectState>(*target);retainClusterLedgers(*enriched,*previous);
        if (!history_.undo()) return { Error::nothingToUndo };
        // Preserve snapshot identity when no safety metadata changed, so Undo
        // can return to the actual saved marker without inventing a dirty edit.
        if(*enriched!=*target)history_.replaceCurrent(enriched);
        ++revision_;(void)engine_.submitProject(history_.current(),revision_); return {};
    }
    if (std::holds_alternative<Redo>(command))
    {
        const auto previous=history_.current();
        const auto target=history_.redoTarget();if(!target)return {Error::nothingToRedo};
        auto enriched=std::make_shared<model::ProjectState>(*target);retainClusterLedgers(*enriched,*previous);
        if (!history_.redo()) return { Error::nothingToRedo };
        // Preserve snapshot identity when no safety metadata changed, so Undo
        // can return to the actual saved marker without inventing a dirty edit.
        if(*enriched!=*target)history_.replaceCurrent(enriched);
        ++revision_;(void)engine_.submitProject(history_.current(),revision_); return {};
    }
    if (const auto* save = std::get_if<SaveProject>(&command))
    {
        ProjectSaveSnapshot snapshot;const auto prepared=prepareProjectSave(snapshot);if(!prepared.ok())return prepared;
        auto path = save->path; // Allocate before writing; state commit below cannot throw.
        auto result = writeProjectFile(path, *snapshot.project, snapshot.nextId);
        if (result.ok())result=finishProjectSave(std::move(path),snapshot);
        return result;
    }
    if (const auto* load = std::get_if<LoadProject>(&command))
    {
        auto path = load->path;
        auto state = std::make_shared<model::ProjectState>();
        auto result = readProjectFile(path, *state);
        if (!result.ok()) return result;
        return installLoadedProject(std::move(path),std::move(state),revision_);
    }
    if(const auto* tx=std::get_if<PluginTransaction>(&command);tx && plugins_)
        for(const auto& edit:tx->edits)if(const auto* shape=std::get_if<SetPluginSegmentCurve>(&edit))
            if(const auto info=plugins_->parameterInfo(shape->slot,shape->parameter);info && info->discrete)return {Error::invalidPluginParameter};
    if(const auto* action=std::get_if<PluginAction>(&command))
    {
        if(!plugins_)return {Error::pluginUnavailable};
        if(action->kind==PluginActionKind::capture){std::vector<std::uint8_t> state;const auto r=plugins_->capture(action->slot,state);if(!r.ok())return r;const auto result=executeImpl(PluginTransaction{{SetPluginState{action->slot,std::move(state)}}});if(result.ok())(void)engine_.submitProject(history_.current(),revision_);return result;}
        return plugins_->action(*action,revision_);
    }
    if(const auto* clipboard=std::get_if<ClipClipboard>(&command))return executeClipClipboard(*clipboard);
    const auto editSource=history_.current();const auto editRevision=revision_;
    auto candidate = std::make_shared<model::ProjectState>(*history_.current());
    candidate->nextId = nextId_;
    const auto catalog=engine_.buildStatus();
    const auto result = std::holds_alternative<SessionTransaction>(command)?applySessionTransaction(*candidate,std::get<SessionTransaction>(command),catalog->revision==revision_ && !catalog->building?&catalog->fonts:nullptr):apply(*candidate,command,plugins_);
    if (!result.ok()) return result;
    // Capturing a cloned native instrument may pump the message thread.
    if(history_.current()!=editSource || revision_!=editRevision)return {Error::staleRevision};
    std::erase_if(candidate->keyboard.zones,[&](const auto& z){return std::none_of(candidate->tracks.begin(),candidate->tracks.end(),[&](const auto& t){return t.id==z.trackId;});});
    for(auto& part:candidate->arranger.parts)if(part.trackId&&std::none_of(candidate->tracks.begin(),candidate->tracks.end(),[&](const auto& t){return t.id==part.trackId;})){part.trackId=0;part.enabled=false;}
    for(auto& z:candidate->keyboard.zones)for(const auto& t:candidate->tracks)if(t.id==z.trackId){z.volume=t.mixer.volume;z.pan=t.mixer.pan;}
    removeOrphanPlugins(*candidate);
    if(plugins_ && std::holds_alternative<PluginTransaction>(command) && std::any_of(candidate->plugins.begin(),candidate->plugins.end(),[&](const auto& slot){return slot.classId.empty() && std::none_of(history_.current()->plugins.begin(),history_.current()->plugins.end(),[&](const auto& old){return old.id==slot.id;});}))
    {
        // Attach the scanner's full component FUID when assigning a new instance.
        // Older projects without a FUID retain their established recovery path.
        const auto snapshot=plugins_->catalogSnapshot();
        const auto fallback=snapshot?std::vector<PluginEntry>{}:plugins_->catalog();
        const auto& catalog=snapshot?*snapshot:fallback;
        for(auto& slot:candidate->plugins)if(slot.classId.empty() && std::none_of(history_.current()->plugins.begin(),history_.current()->plugins.end(),[&](const auto& old){return old.id==slot.id;}))
            for(const auto& entry:catalog)if(entry.description.key==slot.description.key && entry.metadataValidated){slot.classId=entry.classId;break;}
    }
    invalidateClusterRenders(*candidate,*history_.current());
    if(!model::validPatternPlaybackBudget(*candidate))return {Error::limitExceeded};
    if(!model::validProject(*candidate))return {Error::invalidProject};
    // No-op edits preserve redo and the saved marker (high-water ID is not musical content).
    const auto allocatedNextId = candidate->nextId;
    candidate->nextId = history_.current()->nextId;
    if (*candidate == *history_.current())
    {
        if(std::holds_alternative<RelinkAudioClip>(command))
            (void)engine_.submitProject(history_.current(),revision_,std::move(preparedAsset_));
        // Relinking the same descriptor is an explicit runtime retry after a
        // rescan. Rebuild without inventing a song edit or changing undo state.
        if(const auto* plugins=std::get_if<PluginTransaction>(&command);plugins
            && std::any_of(plugins->edits.begin(),plugins->edits.end(),[](const auto& edit){return std::holds_alternative<RelinkPlugin>(edit);}))
        {
            if(plugins_)for(const auto& slot:history_.current()->plugins)if(std::any_of(plugins->edits.begin(),plugins->edits.end(),[&](const auto& edit){const auto* relink=std::get_if<RelinkPlugin>(&edit);return relink && relink->slot==slot.id;}))plugins_->loadRequested(slot.id,slot.description.name,revision_);
            if(plugins_)plugins_->slotsChanged(*history_.current());
            (void)engine_.submitProject(history_.current(),revision_);
        }
        return result;
    }
    candidate->nextId = allocatedNextId;
    std::shared_ptr<model::ProjectState> capturedPrevious;
    const auto captureSource=history_.current();const auto captureRevision=revision_;
    if(plugins_)for(const auto& slot:captureSource->plugins)
    {
        if(std::any_of(candidate->plugins.begin(),candidate->plugins.end(),[&](const auto& next){return next.id==slot.id && next.description==slot.description;}))continue;
        std::vector<std::uint8_t> bytes;const auto capture=plugins_->capturePresetState(slot.id,bytes);
        // Foreign state capture may pump native messages. Retain the source
        // snapshot and reject a nested edit/project switch before committing.
        if(revision_!=captureRevision || history_.current()!=captureSource)return {Error::staleRevision};
        if(!capture.ok()){if(capture.error==Error::pluginUnavailable)continue;return capture;}
        if(bytes==slot.state)continue;
        if(!capturedPrevious)capturedPrevious=std::make_shared<model::ProjectState>(*captureSource);
        for(auto& saved:capturedPrevious->plugins)if(saved.id==slot.id){saved.state=std::move(bytes);saved.stateCrc=model::pluginStateCrc(saved.state);}
    }
    if(capturedPrevious && !model::validProject(*capturedPrevious))return {Error::limitExceeded};
    history_.commit(candidate,std::move(capturedPrevious));
    nextId_ = candidate->nextId;
    ++revision_;
    if(plugins_)
    {
        plugins_->slotsChanged(*candidate);
        if(const auto* tx=std::get_if<PluginTransaction>(&command))for(const auto& slot:candidate->plugins)
            if(std::any_of(tx->edits.begin(),tx->edits.end(),[&](const auto& edit){return std::visit([&](const auto& e){using T=std::decay_t<decltype(e)>;if constexpr(std::is_same_v<T,LoadPlugin>)return e.channel==slot.channel && e.description==slot.description;else if constexpr(std::is_same_v<T,RelinkPlugin>)return e.slot==slot.id;else return false;},edit);}))
                plugins_->loadRequested(slot.id,slot.description.name,revision_);
    }
    (void)engine_.submitProject(history_.current(),revision_,std::move(preparedAsset_));
    return result;
}

BatchResult CommandService::executeBatch(std::span<const Command> commands, std::span<Result> results)
{
    if (commands.size() > maxBatchSize) return { { Error::batchTooLarge }, 0 };
    if (results.size() < commands.size()) return { { Error::resultBufferTooSmall }, 0 };
    for (std::size_t i = 0; i < commands.size(); ++i) results[i] = execute(commands[i]);
    return { {}, commands.size() };
}

Result CommandService::executeAtomicEdits(std::span<const Command> edits,std::uint64_t expected,std::vector<Result>& results)
{
    results.clear();if(expected!=revision_)return {Error::staleRevision};
    if(edits.empty() || edits.size()>maxBatchSize)return {Error::batchTooLarge};
    if(projectLifecycleLocked_ || !projectSwitchBlocker(true).empty())return {Error::busy};
    // This is deliberately narrower than executeBatch. Side-effecting commands
    // can never run during a speculative transaction or before its final check.
    const auto permitted=[](const Command& command){return std::visit([](const auto& v){using T=std::decay_t<decltype(v)>;return
        std::is_same_v<T,AddTrack> || std::is_same_v<T,RenameTrack> || std::is_same_v<T,DeleteTrack> || std::is_same_v<T,DuplicateTrack> ||
        std::is_same_v<T,ConfigureClusterTrack> || std::is_same_v<T,ConfigureSubmix> || std::is_same_v<T,MixerTransaction> ||
        std::is_same_v<T,AddMidiClip> || std::is_same_v<T,MoveMidiClip> || std::is_same_v<T,CopyMidiClip> || std::is_same_v<T,ResizeMidiClip> || std::is_same_v<T,ScaleMidiClip> || std::is_same_v<T,DeleteMidiClip> ||
        std::is_same_v<T,CreateNotes> || std::is_same_v<T,UpdateNotes> || std::is_same_v<T,DeleteNotes> || std::is_same_v<T,TransformNotes> || std::is_same_v<T,QuantizeNotes> ||
        std::is_same_v<T,CreateMidiEvents> || std::is_same_v<T,UpdateMidiEvents> || std::is_same_v<T,DeleteMidiEvents> ||
        std::is_same_v<T,SetTrackMixerParameter> || std::is_same_v<T,SetMasterParameter> || std::is_same_v<T,SetTrackMidiTranspose> ||
        std::is_same_v<T,SetTempo> || std::is_same_v<T,SetTimeSignature> || std::is_same_v<T,SetTempoMap> || std::is_same_v<T,SetMeterMap> ||
        std::is_same_v<T,SetLoopRegion> || std::is_same_v<T,SetLoopEnabled> || std::is_same_v<T,AddMarker> || std::is_same_v<T,UpdateMarker> || std::is_same_v<T,DeleteMarker> ||
        std::is_same_v<T,SetAudioClip> || std::is_same_v<T,MoveAudioClip> || std::is_same_v<T,CopyAudioClip> || std::is_same_v<T,TrimAudioClip> || std::is_same_v<T,DeleteAudioClip> ||
        std::is_same_v<T,AutomationPointsEdit> || std::is_same_v<T,ClipTransaction>;
    },command);};
    for(const auto& edit:edits)if(!permitted(edit))return {Error::invalidProject};
    try
    {
        const auto source=history_.current();auto candidate=std::make_shared<model::ProjectState>(*source);candidate->nextId=nextId_;
        for(const auto& edit:edits){const auto r=apply(*candidate,edit,plugins_);if(!r.ok()){results.clear();return r;}results.push_back(r);}
        if(source!=history_.current() || expected!=revision_){results.clear();return {Error::staleRevision};}
        std::erase_if(candidate->keyboard.zones,[&](const auto& z){return !findTrack(*candidate,z.trackId);});
        for(auto& p:candidate->arranger.parts)if(p.trackId && !findTrack(*candidate,p.trackId)){p.trackId=0;p.enabled=false;}
        for(auto& z:candidate->keyboard.zones)if(const auto* t=findTrack(*candidate,z.trackId)){z.volume=t->mixer.volume;z.pan=t->mixer.pan;}
        removeOrphanPlugins(*candidate);invalidateClusterRenders(*candidate,*source);
        if(!model::validProject(*candidate) || !model::validPatternPlaybackBudget(*candidate)){results.clear();return {Error::invalidProject};}
        const auto allocated=candidate->nextId;candidate->nextId=source->nextId;if(*candidate==*source)return {};candidate->nextId=allocated;
        history_.commit(candidate);nextId_=candidate->nextId;++revision_;
        if(plugins_)plugins_->slotsChanged(*candidate);
        (void)engine_.submitProject(history_.current(),revision_);return {};
    }
    catch(const std::bad_alloc&){results.clear();return {Error::allocationFailure};}
    catch(...){results.clear();return {Error::internalFailure};}
}

std::optional<model::Track> CommandService::clusterMasterTrack(model::ObjectId id) const
{
    for(const auto& t:history_.current()->tracks)if(t.id==id && (t.kind==model::TrackKind::clusterHost || t.kind==model::TrackKind::submix))return t;
    return {};
}
Result CommandService::prepareClusterIdentities(model::ObjectId channel,const std::string& node,std::uint64_t sequence)
{
    if(projectLifecycleLocked_)return {Error::busy};
    auto enriched=std::make_shared<model::ProjectState>(*history_.current());
    const auto result=registerClusterObjects(*enriched,channel,node);if(!result.ok())return result;
    for(auto& t:enriched->tracks)if(t.id==channel && !t.clusterMaster.objects.empty())t.clusterMaster.sequence=std::max(t.clusterMaster.sequence,sequence);
    if(*enriched!=*history_.current())history_.replaceCurrent(enriched);
    return {};
}
Result CommandService::rememberClusterMedia(model::ObjectId id,const std::string& expected,const std::string& path,const std::string& hash,std::uint64_t bytes)
{
    if(projectLifecycleLocked_)return {Error::busy};
    bool found{};
    for(const auto& t:history_.current()->tracks)for(const auto& c:t.audioClips)if(c.id==id)
    {
        if(c.sourcePath!=expected)return {Error::staleRevision};
        if(c.sourcePath==path && c.mediaHash==hash && c.mediaBytes==bytes)return {};
        found=true;
    }
    if(!found)return {Error::clipNotFound};
    auto enriched=std::make_shared<model::ProjectState>(*history_.current());
    for(auto& t:enriched->tracks)for(auto& c:t.audioClips)if(c.id==id){c.sourcePath=path;c.mediaHash=hash;c.mediaBytes=bytes;}
    if(!model::validProject(*enriched))return {Error::invalidProject};
    history_.replaceCurrent(enriched);++revision_;(void)engine_.submitProject(history_.current(),revision_);return {};
}
Result CommandService::acceptClusterMasterState(const ReplaceClusterMasterState& state,bool foreignChange,const ReplaceClusterTracks* tracks)
{
    if(projectLifecycleLocked_)return {Error::busy};
    if(writeCapture_ || controlGesturePending())return {Error::busy};
    MixerTransaction tx{{state}};if(tracks)tx.edits.push_back(*tracks);
    const auto before=revision_;const auto result=execute(tx,revision_);
    // The existing snapshot history cannot selectively undo foreign edits.
    if(result.ok() && foreignChange && revision_!=before)history_=UndoHistory(history_.current());
    return result;
}
Result CommandService::installRemoteView(std::shared_ptr<const model::ProjectState> state,bool own)
{
    if(!remoteView_ || !state || !model::validProject(*state))return {Error::invalidProject};
    const auto changed=state->identity!=history_.current()->identity;
    if(own && !changed)history_.replaceCurrent(state);else history_=UndoHistory(state);
    saved_=state;nextId_=state->nextId;++revision_;if(changed)++songGeneration_;
    (void)engine_.submitProject(state,revision_);return {};
}
Result CommandService::acceptRemoteProject(std::shared_ptr<model::ProjectState> state,std::uint64_t expected)
{
    if(expected!=revision_)return {Error::staleRevision};
    if(projectLifecycleLocked_ || projectFileBusy_ || writeCapture_ || controlGesturePending() || midiCapture_ || audioBusy_)return {Error::busy};
    if(!state || state->nextId<nextId_ || !model::validProject(*state))return {Error::invalidProject};
    const auto& old=*history_.current();auto permitted=old;
    // Remote editing may use ordinary mixer/track/clip commands. Identity,
    // authority, native plugin state and external instrument paths stay owned here.
    for(auto& t:state->tracks)
    {
        const auto at=std::find_if(old.tracks.begin(),old.tracks.end(),[&](const auto& v){return v.id==t.id;});
        if(at==old.tracks.end())
        {if(t.kind==model::TrackKind::clusterHost || t.instrument!=model::InstrumentState{} || !t.clusterMaster.id.empty() || t.cluster!=model::ClusterAssignment{} || !t.instances.empty())return {Error::invalidProject};}
        else
        {
            // Identity ledgers and sequence acknowledgements can advance without
            // a musical edit. Preserve current owner metadata in a view commit.
            auto binding=t.clusterMaster;binding.sequence=at->clusterMaster.sequence;binding.points=at->clusterMaster.points;binding.objects=at->clusterMaster.objects;
            if(binding!=at->clusterMaster)return {Error::invalidProject};t.clusterMaster=at->clusterMaster;
            auto playback=t.clusterPlayback;if(playback.rendered && at->clusterPlayback.rendered)playback.rendered->stale=at->clusterPlayback.rendered->stale;
            if(t.kind!=at->kind || t.instrument!=at->instrument || t.cluster!=at->cluster || t.clusterHostId!=at->clusterHostId || t.clusterMaster!=at->clusterMaster || playback!=at->clusterPlayback || t.instances!=at->instances)return {Error::invalidProject};
        }
    }
    for(const auto& t:old.tracks)if(std::none_of(state->tracks.begin(),state->tracks.end(),[&](const auto& v){return v.id==t.id;}))
    {
        if(t.kind==model::TrackKind::clusterHost || !t.clusterMaster.id.empty())return {Error::invalidProject};
        removeTrackPatternReferences(permitted,t.id);
        std::erase_if(permitted.plugins,[&](const auto& slot){return slot.channel==t.id;});
    }
    permitted.master=state->master;permitted.tracks=state->tracks;permitted.nextId=state->nextId;permitted.mixerLayout=state->mixerLayout;
    if(permitted!=*state)return {Error::invalidProject};
    invalidateClusterRenders(*state,old);if(*state==old)return {};
    history_.commit(state);history_=UndoHistory(history_.current());nextId_=state->nextId;++revision_;
    if(plugins_)plugins_->slotsChanged(*state);
    (void)engine_.submitProject(state,revision_);return {};
}
Snapshot CommandService::snapshot() const
{
    const auto& project = *history_.current();
    return { static_cast<const model::ProjectSettings&>(project), engine_.isPlaying(), history_.canUndo(),
             history_.canRedo(), history_.current() != saved_ || bool(midiCapture_) || audioBusy_ || controlGesturePending() || engine_.arrangerStatus().recording || engine_.arrangerStatus().takeReady, project.tracks.size(), model::clipCount(project), revision_, filePath_,
             {project.master.volume,project.master.pan,project.master.arrangerVisible,project.master.effects.size(),
              {project.master.automation[0].points.size(),project.master.automation[1].points.size()},
              {project.master.automation[0].enabled,project.master.automation[1].enabled}},model::noteCount(project) };
}
std::string CommandService::projectSwitchBlocker(bool ignoreGraph) const
{
    if(projectFileBusy_)return "Speicher- oder Ladeoperation aktiv";
    if(audioBusy_)return "Audioaufnahme oder Aufnahmeabschluss aktiv";
    if(midiCapture_)return "MIDI-Aufnahme aktiv";
    const auto arranger=engine_.arrangerStatus();
    if(arranger.running || arranger.recording || arranger.takeReady)return "Arranger-Aufnahme oder unbestätigte Aufnahme aktiv";
    if(instrumentPresetBusy() || samplerPresetLoading())return "Plugin- oder Presetzustand wird geladen";
    if(writeCapture_ || controlGesturePending())return "Automation oder Reglergeste noch nicht abgeschlossen";
    if(audioExportStatus().running)return "Audioexport oder Renderoperation aktiv";
    for(const auto& job:imports_)if(job && job->phase==ImportPhase::queued)return "Audioimport aktiv";
    const auto build=engine_.buildStatus();
    if(!ignoreGraph && (build->building || build->revision!=revision_))return "Audiograph wird vorbereitet";
    if(!ignoreGraph && !build->error.empty())return "Aktueller Audiograph ist nicht verfügbar: "+build->error;
    return {};
}
void CommandService::setProjectLifecycleLocked(bool value,bool pauseAudio)
{
    projectLifecycleLocked_=value;
    const auto barrier=value && pauseAudio;
    if(engine_.projectBarrier()!=barrier)engine_.setProjectBarrier(barrier);
    if(value && plugins_)plugins_->closeProjectEditors();
}
Result CommandService::installCoordinatedProject(std::shared_ptr<const model::ProjectState> state,std::uint64_t expected)
{
    if(!projectLifecycleLocked_ || !state || !model::validProject(*state))return {Error::invalidProject};
    struct Bypass {bool& flag;~Bypass(){flag=false;}} bypass{coordinatedProjectIo_};coordinatedProjectIo_=true;
    return installLoadedProject({},std::move(state),expected);
}
Result CommandService::captureDetachedPluginStates(model::ProjectState& project)
{
    const auto source=history_.current();
    const auto revision=revision_;
    std::size_t total{};
    for(auto& slot:project.plugins)
    {
        std::vector<std::uint8_t> state;
        const auto captured=plugins_?plugins_->capturePresetState(slot.id,state):Result{Error::pluginUnavailable};
        if(history_.current()!=source || revision_!=revision)return {Error::staleRevision};
        if(!captured.ok() && captured.error!=Error::pluginUnavailable)
            return describePluginStateFailure(project,slot,captured);
        const auto size=captured.ok()?state.size():slot.state.size();
        if(auto bound=countPluginStateBytes(project,slot,size,total);!bound.ok())return bound;
        if(captured.ok())
        {
            slot.state=std::move(state);
            slot.stateCrc=model::pluginStateCrc(slot.state);
        }
    }
    return {};
}
Result CommandService::prepareProjectSave(ProjectSaveSnapshot& out)
{
    if(changingNativePreset_)return {Error::busy};
    if(!coordinatedProjectIo_ && (projectLifecycleLocked_ || history_.current()->identity.type==model::ProjectType::cluster))return {Error::busy};
    try
    {
        if(midiCapture_ || audioBusy_ || instrumentPresetBusy() || samplerPresetLoading() || engine_.arrangerStatus().recording || engine_.arrangerStatus().takeReady)return {Error::busy};
        if(controlGesturePending()){const auto done=controlGesture({ControlGestureAction::commit});if(!done.ok())return done;}
        if(plugins_)
        {
            const auto source=history_.current();
            const auto revision=revision_;
            std::size_t total{};
            PluginTransaction tx;std::vector<std::pair<model::ObjectId,std::string>> identities;
            for(const auto& slot:source->plugins)
            {
                std::vector<std::uint8_t> state;const auto captured=plugins_->capture(slot.id,state);
                if(history_.current()!=source || revision_!=revision)return {Error::staleRevision};
                if(!captured.ok() && captured.error!=Error::pluginUnavailable)
                    return describePluginStateFailure(*source,slot,captured);
                const auto size=captured.ok()?state.size():slot.state.size();
                if(auto bound=countPluginStateBytes(*source,slot,size,total);!bound.ok())return bound;
                if(captured.ok())
                {
                    InstrumentPluginIdentity identity;
                    if(plugins_->instrumentIdentity(slot.id,identity).ok() && identity.classId!=slot.classId)identities.emplace_back(slot.id,std::move(identity.classId));
                    if(history_.current()!=source || revision_!=revision)return {Error::staleRevision};
                    if(state!=slot.state)tx.edits.push_back(SetPluginState{slot.id,std::move(state)});
                }
            }
            if(!tx.edits.empty()){const auto result=executeImpl(tx);if(!result.ok())return result;}
            if(!identities.empty())
            {
                // Discovery metadata changes neither DSP nor the user's saved
                // marker. Avoid rebuilding the graph merely to attach a FUID.
                const auto before=history_.current();auto enriched=std::make_shared<model::ProjectState>(*before);
                for(auto& slot:enriched->plugins)for(const auto& [id,identity]:identities)if(slot.id==id)slot.classId=identity;
                if(!model::validProject(*enriched))return {Error::pluginIdentityMismatch};
                history_.replaceCurrent(enriched);if(saved_==before)saved_=enriched;
            }
        }
        out={history_.current(),nextId_,songGeneration_};return {};
    }
    catch(const std::bad_alloc&){return {Error::allocationFailure};}catch(...){return {Error::internalFailure};}
}
Result CommandService::captureProjectForLifecycle(ProjectSaveSnapshot& out)
{
    if(!projectLifecycleLocked_)return {Error::busy};
    struct Bypass {bool& flag;~Bypass(){flag=false;}} bypass{coordinatedProjectIo_};coordinatedProjectIo_=true;
    return prepareProjectSave(out);
}
Result CommandService::captureProjectForProcessing(ProjectSaveSnapshot& out)
{
    if(projectLifecycleLocked_)return {Error::busy};
    struct Bypass {bool& flag;~Bypass(){flag=false;}} bypass{coordinatedProjectIo_};coordinatedProjectIo_=true;
    return prepareProjectSave(out);
}
Result CommandService::finishProjectSave(std::filesystem::path path,const ProjectSaveSnapshot& snapshot)
{
    if(snapshot.songGeneration!=songGeneration_ || !snapshot.project)return {Error::staleRevision};
    filePath_.swap(path);saved_=snapshot.project;return {};
}
Result CommandService::installLoadedProject(std::filesystem::path path,std::shared_ptr<const model::ProjectState> state,std::uint64_t expected)
{
    if(changingNativePreset_)return {Error::busy};
    if(!coordinatedProjectIo_ && (projectLifecycleLocked_ || state && state->identity.type==model::ProjectType::cluster))return {Error::busy};
    const auto take=engine_.arrangerStatus();if(take.recording||take.takeReady)return {Error::busy};
    if(audioBusy_){stopAudioRecording();return {Error::busy};}
    if(instrumentPresetBusy() || samplerPresetLoading())return {Error::busy};
    if(expected!=revision_)return {Error::staleRevision};
    if(!state)return {Error::invalidProject};
    if(soundFontResolver_ && !remoteView_)
    {
        auto resolved=std::make_shared<model::ProjectState>(*state);
        for(auto& font:resolved->soundFonts)font.path=soundFontResolver_(font);
        if(!model::validProject(*resolved))return {Error::invalidProject};state=std::move(resolved);
    }
    const auto cancelled=controlGesture({ControlGestureAction::cancel});if(!cancelled.ok())return cancelled;controllerChannel_.reset();
    if(midiCapture_){const auto result=finishMidiRecording(true);if(!result.ok())return result;}
    stylePreviewOwned_=false;engine_.panicLiveMidi();midiRecording_={};midiRoute_=0;midiRouteGeneration_.fetch_add(1);
    audioRecording_={};engine_.setAudioInputRoute(0,0,1,false);
    clearSamplerPresetBindings();UndoHistory replacement(state);history_=std::move(replacement);saved_=history_.current();nextId_=state->nextId;filePath_.swap(path);
    clipSelection_.clear();for(auto& copy:clipClipboard_)copy.track=0;
    engine_.resetPlaybackToArranger();engine_.setPlaying(false);(void)engine_.seek(0);++songGeneration_;++revision_;
    if(plugins_){plugins_->closeProjectEditors();if(coordinatedProjectIo_)plugins_->slotsChanged(model::ProjectState{});plugins_->slotsChanged(*history_.current());for(const auto& slot:history_.current()->plugins)plugins_->loadRequested(slot.id,slot.description.name,revision_);}
    engine::PreparedAsset assets;assets.resetProjectAssets=coordinatedProjectIo_;
    (void)engine_.submitProject(history_.current(),revision_,std::move(assets));return {};
}

Page<TrackSummary> CommandService::tracks(std::size_t offset, std::size_t limit,
                                         std::optional<std::uint64_t> expectedRevision) const
{
    Page<TrackSummary> page;
    page.revision = revision_;
    const auto& source = history_.current()->tracks;
    if (expectedRevision && *expectedRevision != revision_) { page.result.error = Error::staleRevision; return page; }
    if (limit == 0 || limit > maxPageSize || offset > source.size()) { page.result.error = Error::invalidPage; return page; }
    try
    {
        const auto end = offset + std::min(limit, source.size() - offset);
        for (auto i = offset; i < end; ++i)
            page.items.push_back({ source[i].id, source[i].kind, source[i].name, source[i].clips.size()+source[i].audioClips.size()+source[i].instances.size(), source[i].mixer,source[i].instrument,source[i].colour,source[i].midiTranspose,source[i].submixId,source[i].submixCollapsed,source[i].cluster,source[i].clusterHostId,source[i].clusterMaster.worker && !source[i].clusterMaster.id.empty() });
        if (end < source.size()) page.nextOffset = end;
    }
    catch (const std::bad_alloc&) { page.items.clear(); page.result.error = Error::allocationFailure; }
    return page;
}

Page<model::MidiClipSummary> CommandService::clips(model::ObjectId trackId, std::size_t offset, std::size_t limit,
                                          std::optional<std::uint64_t> expectedRevision) const
{
    Page<model::MidiClipSummary> page;
    page.revision = revision_;
    if (expectedRevision && *expectedRevision != revision_) { page.result.error = Error::staleRevision; return page; }
    const auto& source = history_.current()->tracks;
    const auto track = std::find_if(source.begin(), source.end(), [trackId](const auto& item) { return item.id == trackId; });
    if (track == source.end()) { page.result.error = Error::trackNotFound; return page; }
    if (limit == 0 || limit > maxPageSize || offset > track->clips.size()) { page.result.error = Error::invalidPage; return page; }
    try
    {
        const auto end = offset + std::min(limit, track->clips.size() - offset);
        for(auto i=offset;i<end;++i)page.items.push_back(summarize(track->clips[i]));
        if (end < track->clips.size()) page.nextOffset = end;
    }
    catch (const std::bad_alloc&) { page.items.clear(); page.result.error = Error::allocationFailure; }
    return page;
}

namespace
{
template<class T> Page<T> readPage(const std::vector<T>& source, std::size_t offset, std::size_t limit,
                                  std::uint64_t revision, std::optional<std::uint64_t> expected)
{
    Page<T> page;
    page.revision = revision;
    if (expected && *expected != revision) {page.result.error = Error::staleRevision; return page;}
    if (!limit || limit > CommandService::maxPageSize || offset > source.size()) {page.result.error = Error::invalidPage; return page;}
    try
    {
        const auto end = offset + std::min(limit,source.size()-offset);
        page.items.insert(page.items.end(),source.begin()+static_cast<std::ptrdiff_t>(offset),source.begin()+static_cast<std::ptrdiff_t>(end));
        if (end < source.size()) page.nextOffset = end;
    }
    catch (const std::bad_alloc&) {page.items.clear(); page.result.error = Error::allocationFailure;}
    return page;
}
}
Page<model::AutomationPoint> CommandService::masterPoints(model::MasterParameter parameter, std::size_t offset,
    std::size_t limit, std::optional<std::uint64_t> expected) const
{
    if (!model::validMasterParameter(parameter))
    {
        Page<model::AutomationPoint> page; page.result.error = Error::invalidAutomationPoint; page.revision = revision_; return page;
    }
    return readPage(history_.current()->master.automation[static_cast<std::size_t>(parameter)].points,offset,limit,revision_,expected);
}
Page<model::EffectSlot> CommandService::masterEffects(std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    return readPage(history_.current()->master.effects,offset,limit,revision_,expected);
}
ClipResult CommandService::clip(model::ObjectId id,std::optional<std::uint64_t> expected) const
{
    ClipResult result;result.revision=revision_;
    if(expected && *expected!=revision_){result.result.error=Error::staleRevision;return result;}
    try
    {
        if(const auto* c=model::findSequence(*history_.current(),id)){result.clip=summarize(*c);return result;}
    }
    catch(const std::bad_alloc&){result.result.error=Error::allocationFailure;return result;}
    result.result.error=Error::clipNotFound;return result;
}
Page<model::MidiNote> CommandService::notes(model::ObjectId id,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    if(expected && *expected!=revision_){Page<model::MidiNote> p;p.result.error=Error::staleRevision;p.revision=revision_;return p;}
    if(const auto* c=model::findSequence(*history_.current(),id))return readPage(c->notes,offset,limit,revision_,expected);
    Page<model::MidiNote> p;p.result.error=Error::clipNotFound;p.revision=revision_;return p;
}
Page<model::AudioClip> CommandService::audioClips(model::ObjectId trackId,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    for(const auto& track:history_.current()->tracks)if(track.id==trackId)return readPage(track.audioClips,offset,limit,revision_,expected);
    Page<model::AudioClip> page;page.revision=revision_;page.result.error=expected && *expected!=revision_?Error::staleRevision:Error::trackNotFound;return page;
}
std::optional<ImportStatus> CommandService::importStatus(std::uint64_t id) const
{
    std::optional<ImportStatus> latest;for(const auto& status:imports_)if(status && (status->jobId==id || (!id && (!latest || status->jobId>latest->jobId))))latest=status;return latest;
}
bool CommandService::pollImports()
{
    bool changed=false;
    for(std::size_t n=0;n<8;++n)
    {
        auto failure=importer_->pollFailed();if(!failure)break;
        for(auto& status:imports_)if(status && status->jobId==failure->jobId)
        {status->phase=ImportPhase::failed;status->result={Error::allocationFailure};status->message.clear();changed=true;}
    }
    for(std::size_t n=0;n<8;++n)
    {
        auto completion=importer_->poll();if(!completion)break;
        for(auto& status:imports_)if(status && status->jobId==completion->request.jobId)
        {
            try
            {
            changed=true;Result result;
            audioCommit_=audioBusy_ && completion->request.jobId==audioImport_;
            if(completion->request.generation!=songGeneration_)result={Error::staleRevision};
            else if(!completion->wave.ok())result={completion->wave.error==engine::MediaError::tooLarge?Error::limitExceeded:Error::invalidAudioFile};
            else
            {
                const auto& wave=*completion->wave.audio;auto name=completion->request.path.stem().u8string();
                std::string title(reinterpret_cast<const char*>(name.data()),name.size());if(!model::validName(title))title="Audio";
                model::AudioClip clip{0,std::move(title),model::fromTicks(completion->request.startTick,history_.current()->timeSignature),0,wave.sampleRate,wave.channels,wave.frames,completion->path};
                preparedAsset_={completion->path,completion->wave.audio};if(completion->request.replaceClipId)result=execute(RelinkAudioClip{completion->request.replaceClipId,completion->path,wave.frames,wave.sampleRate,wave.channels});
                else result=execute(AttachAudioClip{completion->request.trackId,std::move(clip)});preparedAsset_={};
            }
            audioCommit_=false;status->result=result;status->phase=result.ok()?ImportPhase::complete:ImportPhase::failed;
            status->message=result.ok()?"Audio importiert":completion->wave.message.empty()?errorMessage(result.error):completion->wave.message;
            }
            catch(...){audioCommit_=false;preparedAsset_={};status->phase=ImportPhase::failed;status->result={Error::allocationFailure};status->message.clear();changed=true;}
        }
    }
    return changed;
}
Page<model::MidiEventSummary> CommandService::midiEvents(model::ObjectId id,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    Page<model::MidiEventSummary> page;page.revision=revision_;
    if(expected && *expected!=revision_){page.result.error=Error::staleRevision;return page;}
    if(const auto* source=model::findSequence(*history_.current(),id))
    {
        const auto& c=*source;
        if(!limit || limit>maxPageSize || offset>c.events.size()){page.result.error=Error::invalidPage;return page;}
        try{const auto end=offset+std::min(limit,c.events.size()-offset);for(auto i=offset;i<end;++i){const auto& e=c.events[i];page.items.push_back({e.id,e.kind,e.tick,e.channel,e.number,e.value,e.order,e.payload.size()});}if(end<c.events.size())page.nextOffset=end;}
        catch(const std::bad_alloc&){page.items.clear();page.result.error=Error::allocationFailure;}return page;
    }
    page.result.error=Error::clipNotFound;return page;
}
Page<std::uint8_t> CommandService::midiPayload(model::ObjectId clipId,model::ObjectId eventId,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    Page<std::uint8_t> page;page.revision=revision_;
    if(expected && *expected!=revision_){page.result.error=Error::staleRevision;return page;}
    if(!limit || limit>4096){page.result.error=Error::invalidPage;return page;}
    if(const auto* c=model::findSequence(*history_.current(),clipId))for(const auto& e:c->events)if(e.id==eventId)
    {
        if(offset>e.payload.size()){page.result.error=Error::invalidPage;return page;}
        try{const auto end=offset+std::min(limit,e.payload.size()-offset);page.items.insert(page.items.end(),e.payload.begin()+static_cast<std::ptrdiff_t>(offset),e.payload.begin()+static_cast<std::ptrdiff_t>(end));if(end<e.payload.size())page.nextOffset=end;}
        catch(const std::bad_alloc&){page.items.clear();page.result.error=Error::allocationFailure;}return page;
    }
    page.result.error=Error::midiEventNotFound;return page;
}
Page<model::ProjectState::TempoPoint> CommandService::tempoMap(std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const{return readPage(history_.current()->tempoMap,offset,limit,revision_,expected);}
Page<model::SongMarker> CommandService::markers(std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const{return readPage(history_.current()->markers,offset,limit,revision_,expected);}
std::string CommandService::midiSongInformation() const
{
    auto text=midi::songInformation(*history_.current());
    if(!midiReport_.message.empty())
    {
        text+="\nLetzte MIDI-Dateioperation (Sitzungsdiagnose, keine Herkunftsmetadaten): "+midiReport_.message+"\n";
        for(const auto& warning:midiReport_.warnings)text+="- "+warning+"\n";
    }
    return text;
}
int CommandService::timecodeRate() const noexcept{return history_.current()->timecodeFps;}
std::string CommandService::timecode(double tick) const{return model::timecodeFromSeconds(model::tickToSeconds(*history_.current(),tick),timecodeRate());}
Page<model::ProjectState::MeterPoint> CommandService::meterMap(std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const{return readPage(history_.current()->meterMap,offset,limit,revision_,expected);}

std::optional<model::Tick> CommandService::nextMeterChange(model::Tick tick) const noexcept
{const auto& map=history_.current()->meterMap;const auto found=std::upper_bound(map.begin(),map.end(),tick,[](auto t,const auto& v){return t<v.tick;});if(found==map.end())return {};return found->tick;}

Page<PatternSummary> CommandService::patterns(std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    Page<PatternSummary> out;out.revision=revision_;const auto& p=*history_.current();
    if(expected && *expected!=revision_){out.result.error=Error::staleRevision;return out;}
    if(!limit || limit>maxPageSize || offset>p.patterns.size()){out.result.error=Error::invalidPage;return out;}
    try {const auto end=std::min(offset+limit,p.patterns.size());for(auto i=offset;i<end;++i){const auto& a=p.patterns[i];std::size_t count=0;for(const auto& t:p.tracks)for(const auto& v:t.instances)if(v.patternId==a.id)++count;out.items.push_back({a.id,a.name,a.lengthTicks,a.stepTicks,a.groupId,a.lanes.size(),count});}if(end<p.patterns.size())out.nextOffset=end;}
    catch(const std::bad_alloc&){out.items.clear();out.result.error=Error::allocationFailure;}return out;
}
Page<PatternLaneSummary> CommandService::patternLanes(model::ObjectId id,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    Page<PatternLaneSummary> out;out.revision=revision_;if(expected && *expected!=revision_){out.result.error=Error::staleRevision;return out;}
    for(const auto& p:history_.current()->patterns)if(p.id==id)
    {if(!limit || limit>maxPageSize || offset>p.lanes.size()){out.result.error=Error::invalidPage;return out;}try{const auto end=std::min(offset+limit,p.lanes.size());for(auto i=offset;i<end;++i){const auto& l=p.lanes[i];out.items.push_back({l.trackId,l.sequence.id,l.sequence.notes.size(),l.sequence.events.size(),l.stepPitch,l.stepChannel});}if(end<p.lanes.size())out.nextOffset=end;}catch(const std::bad_alloc&){out.items.clear();out.result.error=Error::allocationFailure;}return out;}
    out.result.error=Error::patternNotFound;return out;
}
Page<GroupSummary> CommandService::groups(std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    Page<GroupSummary> out;out.revision=revision_;const auto& source=history_.current()->groups;if(expected && *expected!=revision_){out.result.error=Error::staleRevision;return out;}
    if(!limit || limit>maxPageSize || offset>source.size()){out.result.error=Error::invalidPage;return out;}try{const auto end=std::min(offset+limit,source.size());for(auto i=offset;i<end;++i)out.items.push_back({source[i].id,source[i].name,source[i].slots.size()});if(end<source.size())out.nextOffset=end;}catch(const std::bad_alloc&){out.items.clear();out.result.error=Error::allocationFailure;}return out;
}
Page<model::SoundSlot> CommandService::soundSlots(model::ObjectId id,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{for(const auto& g:history_.current()->groups)if(g.id==id)return readPage(g.slots,offset,limit,revision_,expected);Page<model::SoundSlot> out;out.revision=revision_;out.result.error=expected && *expected!=revision_?Error::staleRevision:Error::groupNotFound;return out;}
Page<model::PatternInstance> CommandService::patternInstances(model::ObjectId id,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{for(const auto& t:history_.current()->tracks)if(t.id==id)return readPage(t.instances,offset,limit,revision_,expected);Page<model::PatternInstance> out;out.revision=revision_;out.result.error=expected && *expected!=revision_?Error::staleRevision:Error::trackNotFound;return out;}

Page<SceneSummary> CommandService::scenes(std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    Page<SceneSummary> out;out.revision=revision_;const auto& all=history_.current()->scenes;if(expected && *expected!=revision_){out.result.error=Error::staleRevision;return out;}if(!limit || limit>maxPageSize || offset>all.size()){out.result.error=Error::invalidPage;return out;}
    try{const auto end=std::min(offset+limit,all.size());for(auto i=offset;i<end;++i)out.items.push_back({all[i].id,all[i].name,all[i].slots.size()});if(end<all.size())out.nextOffset=end;}catch(const std::bad_alloc&){out.result.error=Error::allocationFailure;out.items.clear();}return out;
}
Page<model::SceneSlot> CommandService::sceneSlots(model::ObjectId id,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{for(const auto& s:history_.current()->scenes)if(s.id==id)return readPage(s.slots,offset,limit,revision_,expected);Page<model::SceneSlot> out;out.revision=revision_;out.result.error=expected && *expected!=revision_?Error::staleRevision:Error::sceneNotFound;return out;}
Page<model::SoundFontReference> CommandService::soundFonts(std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const{return readPage(history_.current()->soundFonts,offset,limit,revision_,expected);}

Page<instruments::Preset> CommandService::soundFontPresets(model::ObjectId id,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    auto status=engine_.buildStatus();if(status->revision==revision_ && !status->building)for(const auto& f:status->fonts)if(f.id==id)return readPage(f.presets,offset,limit,revision_,expected);
    Page<instruments::Preset> out;out.revision=revision_;out.result.error=expected && *expected!=revision_?Error::staleRevision:Error::busy;return out;
}

Page<engine::LiveTrackState> CommandService::liveTracks(std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected,std::optional<std::uint64_t> generation) const
{
    Page<engine::LiveTrackState> out;out.revision=revision_;out.runtimeGeneration=engine_.sessionGeneration();if((out.runtimeGeneration&1) || (generation && *generation!=out.runtimeGeneration)){out.result.error=Error::busy;return out;}const auto& tracks=history_.current()->tracks;if(expected && *expected!=revision_){out.result.error=Error::staleRevision;return out;}if(!limit || limit>maxPageSize || offset>tracks.size()){out.result.error=Error::invalidPage;return out;}
    try{const auto end=std::min(offset+limit,tracks.size());for(auto t=offset;t<end;++t){engine::LiveTrackState value;value.trackId=tracks[t].id;for(std::size_t i=0;i<model::maxTracks;++i){const auto live=engine_.liveTrack(i);if(live.trackId==value.trackId){value=live;break;}}out.items.push_back(value);}if(end<tracks.size())out.nextOffset=end;if(out.runtimeGeneration!=engine_.sessionGeneration()){out.items.clear();out.nextOffset.reset();out.result.error=Error::busy;}}catch(const std::bad_alloc&){out.items.clear();out.result.error=Error::allocationFailure;}return out;
}

}
