#include <opendaw/control/CommandService.h>
#include <opendaw/engine/DjEngine.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/control/SoundFontEditor.h>
#include "MediaImporter.h"
#include <opendaw/model/Diagnostics.h>
#include <algorithm>

namespace opendaw::control
{
struct CommandService::InstrumentPresetSession
{
    explicit InstrumentPresetSession(std::filesystem::path path):worker(std::move(path)){}
    InstrumentPresetWorker worker;
    InstrumentPresetCommand command;
    InstrumentPresetStatus status;
    std::vector<SavedInstrumentPreset> entries;
    std::shared_ptr<model::ProjectState> before,candidate;
    std::optional<UndoHistory> preparedHistory;
    std::uint64_t nextOperation{1},revision{},stagedRevision{};
    bool awaitingDisk{},stageSubmitted{},published{},polling{},cancelRequested{};
};
CommandService::CommandService(engine::AudioEngine& engine,std::filesystem::path presetDirectory,std::filesystem::path samplerDirectory)
    :presets_(std::make_unique<InstrumentPresetSession>(std::move(presetDirectory))),engine_(engine),
    history_(std::make_shared<model::ProjectState>()),saved_(history_.current()),importer_(std::make_unique<MediaImporter>(engine.streamingCache()))
{initSamplerPresets(std::move(samplerDirectory));(void)engine_.submitProject(history_.current(),revision_);}
CommandService::~CommandService()
{
    soundFontEditor_.reset();
    if(djWorkspace_)djWorkspace_->shutdown();
    analyzer_.shutdown();
    shutdownAudioExport();
    engine_.audioRecorder().waitUntilFinished();
    if(presets_->stageSubmitted && !presets_->published)engine_.cancelInstrumentPreset();
    shutdownSamplerPresets();presets_.reset();engine_.endMidiCapture();engine_.panicLiveMidi();
}
bool CommandService::instrumentPresetBusy() const
{return presets_->status.state==PluginOperationState::running || presets_->status.state==PluginOperationState::cancelling;}
InstrumentPresetStatus CommandService::instrumentPresetStatus() const{return presets_->status;}
const std::filesystem::path& CommandService::instrumentPresetDirectory() const{return presets_->worker.directory();}
engine::DjEngine& CommandService::dj()
{
    auto& result=engine_.dj();
    // Configuration is accepted only before the first track load. Repeated
    // access does not change the storage location of an existing DJ session.
    if(!djStorageConfigured_){result.setStorageDirectory(instrumentPresetDirectory().parent_path()/"DJ"/"TrackCache");djStorageConfigured_=true;}return result;
}
engine::DjWorkspace& CommandService::djWorkspace()
{
    if(!djWorkspace_){djWorkspace_=std::make_unique<engine::DjWorkspace>(dj());djWorkspace_->library().setTrackCacheDirectory(instrumentPresetDirectory().parent_path()/"DJ"/"TrackCache");}return *djWorkspace_;
}
SoundFontEditor& CommandService::soundFontEditor()
{if(!soundFontEditor_)soundFontEditor_=std::make_unique<SoundFontEditor>(engine_);return *soundFontEditor_;}
bool CommandService::setDjMode(bool enabled)
{
    if(projectLifecycleLocked_)return false;
    if(auto* current=djIfCreated();current && current->active()==enabled)return true;
    if(enabled)
    {
        if(midiRecordingStatus().recording || audioRecordingStatus().busy)return false;
        if(!execute(Stop{}).ok())return false;panicLiveMidi();dj().setActive(true);
    }
    else if(auto* current=djIfCreated())current->setActive(false);
    return true;
}
Page<SavedInstrumentPreset> CommandService::savedInstrumentPresets(std::size_t offset,std::size_t limit) const
{
    Page<SavedInstrumentPreset> page;const auto& source=presets_->entries;
    if(!limit || limit>maxPageSize || offset>source.size()){page.result={Error::invalidPage};return page;}
    const auto end=offset+std::min(limit,source.size()-offset);page.items.assign(source.begin()+offset,source.begin()+end);if(end<source.size())page.nextOffset=end;
    const auto catalogView=plugins_ && !page.items.empty()?plugins_->catalogSnapshot():nullptr;
    std::vector<PluginEntry> fallback;if(plugins_ && !page.items.empty() && !catalogView)fallback=plugins_->catalog();
    const auto& catalog=catalogView?*catalogView:fallback;
    for(auto& item:page.items)if(item.result.ok())
    {
        item.available=std::any_of(catalog.begin(),catalog.end(),[&](const auto& entry){return entry.status=="OK" && entry.metadataValidated && entry.processValidated && entry.description.instrument && entry.description.key==item.preset.plugin.key && entry.description.vendor==item.preset.plugin.vendor;});
        item.message=item.available?"Geprüft; VST3-Klasse wird beim Laden bestätigt":"Plugin nicht verfügbar; vorhandene Registry prüfen";
    }
    return page;
}
Result CommandService::executeInstrumentPreset(const InstrumentPresetCommand& command)
{
    auto& s=*presets_;
    if(const auto* cancel=std::get_if<CancelInstrumentPreset>(&command))
    {
        if(!instrumentPresetBusy() || cancel->operationId!=s.status.operationId)return {Error::staleRevision};
        // Publication is the commit boundary. A committed load is undone via Undo.
        if(s.published)return {Error::busy};
        s.cancelRequested=true;s.status.state=PluginOperationState::cancelling;s.status.message="Abbruch angefordert; Ende nativer Aufrufe wird bestätigt";
        if(s.awaitingDisk)s.worker.cancel();if(s.stageSubmitted)engine_.cancelInstrumentPreset();return {Error::none,s.status.operationId};
    }
    if(instrumentPresetBusy() || samplerPresetLoading())return {Error::busy};
    Result validation;
    std::visit([&](const auto& c){using T=std::decay_t<decltype(c)>;
        if constexpr(std::is_same_v<T,SaveInstrumentPreset>)
        {
            if(!model::validName(c.name) || (!c.library.empty() && !model::validName(c.library))){validation={Error::invalidName};return;}
            const auto& slots=history_.current()->plugins;const auto it=std::find_if(slots.begin(),slots.end(),[&](const auto& slot){return slot.id==c.slotId && slot.instrument;});
            if(it==slots.end()){validation={Error::pluginNotFound};return;}
            if(!plugins_)validation={Error::pluginUnavailable};
        }
        if constexpr(std::is_same_v<T,LoadInstrumentPreset> || std::is_same_v<T,RenameInstrumentPreset> || std::is_same_v<T,DeleteInstrumentPreset>)
            if(!validInstrumentPresetId(c.presetId))validation={Error::invalidPresetId};
        if constexpr(std::is_same_v<T,LoadInstrumentPreset>)
        {
            const auto& tracks=history_.current()->tracks;const auto it=std::find_if(tracks.begin(),tracks.end(),[&](const auto& t){return t.id==c.trackId;});
            if(it==tracks.end())validation={Error::trackNotFound};else if(it->kind!=model::TrackKind::midi)validation={Error::midiTrackRequired};
            else if(!plugins_)validation={Error::pluginUnavailable};
            else{const auto build=engine_.buildStatus();if(build->building || build->revision!=revision_)validation={Error::busy};}
        }
        if constexpr(std::is_same_v<T,RenameInstrumentPreset>)if(!model::validName(c.name))validation={Error::invalidName};
        if constexpr(std::is_same_v<T,RenameInstrumentPreset> || std::is_same_v<T,DeleteInstrumentPreset>)if(!model::validName(c.expectedName))validation={Error::invalidName};
    },command);
    if(!validation.ok())return validation;
    s.command=command;s.status={};s.status.operationId=s.nextOperation++;s.status.startedMs=pluginProgressClock();s.status.state=PluginOperationState::running;
    s.revision=revision_;s.stagedRevision=0;s.awaitingDisk=s.stageSubmitted=s.published=s.cancelRequested=false;s.before.reset();s.candidate.reset();s.preparedHistory.reset();
    if(const auto* save=std::get_if<SaveInstrumentPreset>(&command)){s.status.slotId=save->slotId;s.status.phase="PRESET_CAPTURE_QUEUED";s.status.message="Plugin-State wird gesichert (nativer Aufruf)";}
    else
    {
        if(const auto* load=std::get_if<LoadInstrumentPreset>(&command)){s.status.trackId=load->trackId;s.status.presetId=load->presetId;}
        s.status.phase="PRESET_READ";s.status.message="Preset wird gelesen und geprüft";
        s.awaitingDisk=s.worker.submit({s.status.operationId,command,{}});
        if(!s.awaitingDisk){s.status.state=PluginOperationState::failed;s.status.result={Error::busy};return s.status.result;}
    }
    diagnostics::record("instrument_preset","REQUESTED","operation="+std::to_string(s.status.operationId));
    // Success here acknowledges only the request. The status owns its final result.
    return {Error::none,s.status.operationId};
}
bool CommandService::pollInstrumentPresets()
{
    auto& s=*presets_;if(!instrumentPresetBusy() || s.polling)return false;
    s.polling=true;struct PollGuard{bool& value;~PollGuard(){value=false;}} guard{s.polling};
    auto finish=[&](Result result,bool cancelled=false)
    {
        if(s.stageSubmitted && !s.published)engine_.cancelInstrumentPreset();
        if(s.status.slotId && s.stageSubmitted && plugins_)plugins_->releasePresetSlot(s.status.slotId);
        const bool preparationError=s.status.phase=="PRESET_PREPARE_ERROR";s.status.nativeCallActive=false;
        s.status.result=result;s.status.state=cancelled?PluginOperationState::cancelled:result.ok()?PluginOperationState::completed:PluginOperationState::failed;
        s.status.finishedMs=pluginProgressClock();s.status.phase=cancelled?"PRESET_CANCELLED":result.ok()?"PRESET_READY":"PRESET_FAILED";
        if(!result.ok())
        {
            if(!preparationError)
            {
            s.status.message=errorMessage(result.error);
            if(result.error==Error::limitExceeded)
                s.status.message=result.message.empty()?"Preset-Limit überschritten (16 MiB je Plugin-State, 32 MiB je Song, 512 gespeicherte Presets).":result.message;
            if(result.error==Error::ioFailure)s.status.message="Lokale Presetdatei konnte nicht sicher gelesen oder atomar geschrieben werden.";
            if(result.error==Error::pluginStateInvalid)s.status.message="Presetdatei beschädigt: Schema, Metadaten, State-Länge oder Prüfsumme ungültig.";
            if(result.error==Error::unsupportedVersion)s.status.message="Dieses OpenDAW-Presetschema wird nicht unterstützt.";
            }
        }
        else if(s.published)s.status.message="Bereit: Audiopfad hat den vorbereiteten Zustand übernommen. Sample-Bereitschaft meldet das Plugin nicht.";
        else s.status.message="Abgeschlossen";
        s.before.reset();s.candidate.reset();s.preparedHistory.reset();
        diagnostics::record("instrument_preset",s.status.phase,"operation="+std::to_string(s.status.operationId)+" duration_ms="+std::to_string(s.status.finishedMs-s.status.startedMs));
        return true;
    };
    try
    {
        if(s.cancelRequested && !s.awaitingDisk)
        {
            bool native=false;if(plugins_)if(const auto view=plugins_->loadProgress())for(const auto& p:*view)if(p.slot==s.status.slotId)native|=p.nativeCallActive;
            s.status.nativeCallActive=native;
            if(!s.stageSubmitted || (!engine_.instrumentPresetPreparationPending() && !native))return finish({Error::operationCancelled},true);
            return false;
        }
        if(s.status.phase=="PRESET_CAPTURE_QUEUED" && pluginProgressClock()-s.status.startedMs>=200)
        {
            if(revision_!=s.revision)return finish({Error::staleRevision});
            const auto& c=std::get<SaveInstrumentPreset>(s.command);InstrumentPreset preset;preset.name=c.name;preset.library=c.library;
            for(const auto& slot:history_.current()->plugins)if(slot.id==c.slotId)preset.plugin=slot.description;
            s.status.phase="PRESET_CAPTURE";s.status.nativeCallActive=true;
            auto result=plugins_->capturePresetState(c.slotId,preset.state);
            if(result.ok())result=plugins_->instrumentIdentity(c.slotId,preset.identity);
            s.status.nativeCallActive=false;
            if(!result.ok())return finish(result);if(s.cancelRequested)return finish({Error::operationCancelled},true);
            if(!validVst3ClassId(preset.identity.classId))return finish({Error::pluginIdentityMismatch});
            s.status.phase="PRESET_WRITE";s.status.message="Preset wird atomar gespeichert";
            s.awaitingDisk=s.worker.submit({s.status.operationId,s.command,std::move(preset)});if(!s.awaitingDisk)return finish({Error::busy});
        }
        if(s.awaitingDisk)
        {
            auto done=s.worker.take();if(!done)return false;s.awaitingDisk=false;
            if(done->job.id!=s.status.operationId)return finish({Error::staleRevision});
            if(done->cancelled)return finish({Error::operationCancelled},true);if(!done->result.ok())return finish(done->result);
            if(std::holds_alternative<ListSavedInstrumentPresets>(s.command)){s.entries=std::move(done->entries);return finish({});}
            if(std::holds_alternative<SaveInstrumentPreset>(s.command))
            {
                s.status.presetId=done->job.preset.id;SavedInstrumentPreset entry;entry.preset=std::move(done->job.preset);entry.preset.state.clear();s.entries.push_back(std::move(entry));return finish({});
            }
            if(const auto* rename=std::get_if<RenameInstrumentPreset>(&s.command)){for(auto& entry:s.entries)if(entry.preset.id==rename->presetId)entry.preset.name=rename->name;return finish({});}
            if(const auto* remove=std::get_if<DeleteInstrumentPreset>(&s.command)){std::erase_if(s.entries,[&](const auto& e){return e.preset.id==remove->presetId;});return finish({});}
            if(s.cancelRequested)return finish({Error::operationCancelled},true);
            if(revision_!=s.revision)return finish({Error::staleRevision});
            auto& preset=done->job.preset;const auto& load=std::get<LoadInstrumentPreset>(s.command);
            if(!validVst3ClassId(preset.identity.classId))return finish({Error::pluginIdentityMismatch});
            const auto catalogView=plugins_->catalogSnapshot();const auto fallback=catalogView?std::vector<PluginEntry>{}:plugins_->catalog();const auto& catalog=catalogView?*catalogView:fallback;const auto plugin=std::find_if(catalog.begin(),catalog.end(),[&](const auto& entry){return entry.description.key==preset.plugin.key && entry.description.vendor==preset.plugin.vendor && entry.description.instrument && entry.status=="OK" && entry.metadataValidated && entry.processValidated;});
            if(plugin==catalog.end())return finish({Error::pluginUnavailable});
            s.before=std::make_shared<model::ProjectState>(*history_.current());
            // Capture the actual previous native state for one accurate Undo step.
            int transpose=0;
            for(auto& old:s.before->plugins)if(old.instrument && old.channel==load.trackId)
            {
                transpose=old.midiTranspose;std::vector<std::uint8_t> bytes;s.status.nativeCallActive=true;
                const auto r=plugins_->capturePresetState(old.id,bytes);s.status.nativeCallActive=false;
                if(!r.ok() && r.error!=Error::pluginUnavailable)return finish(r);
                if(r.ok()){old.state=std::move(bytes);old.stateCrc=model::pluginStateCrc(old.state);}
            }
            if(s.cancelRequested)return finish({Error::operationCancelled},true);
            s.candidate=std::make_shared<model::ProjectState>(*s.before);s.candidate->nextId=nextId_;
            const auto added=applyPluginTransaction(*s.candidate,PluginTransaction{{LoadPlugin{load.trackId,0,true,plugin->description}}});if(!added.ok())return finish(added);
            s.status.slotId=added.id;
            auto slot=std::find_if(s.candidate->plugins.begin(),s.candidate->plugins.end(),[&](const auto& v){return v.id==added.id;});
            slot->state=std::move(preset.state);slot->stateCrc=preset.stateCrc;slot->midiTranspose=transpose;
            if(!model::validProject(*s.before) || !model::validProject(*s.candidate))return finish({Error::limitExceeded});
            s.preparedHistory=history_;if(*s.before!=*history_.current())s.preparedHistory->replaceCurrent(s.before);s.preparedHistory->commit(s.candidate);
            s.stagedRevision=revision_+1;s.status.phase="PRESET_PREPARE";s.status.message="Plugin wird vorbereitet; VST3-Klasse und State werden geprüft";
            plugins_->reservePresetSlot(*slot,s.stagedRevision);s.stageSubmitted=true;
            engine_.stageInstrumentPreset(s.candidate,s.stagedRevision,slot->id,preset.identity.classId);return false;
        }
        if(s.stageSubmitted && !s.published)
        {
            if(revision_!=s.revision){engine_.cancelInstrumentPreset();return finish({Error::staleRevision});}
            if(const auto view=plugins_->loadProgress())for(const auto& p:*view)if(p.slot==s.status.slotId)
            {s.status.nativeCallActive=p.nativeCallActive;s.status.reportId=p.reportId;if(p.phase=="state_restore"){s.status.phase="PRESET_STATE_RESTORE";s.status.message="Plugin-State wird wiederhergestellt";}}
            const auto build=engine_.buildStatus();
            if(build->revision!=s.stagedRevision || build->building || engine_.instrumentPresetPreparationPending())return false;
            if(!build->error.empty())
            {
                // A deadline can expire before the synchronous native callback returns.
                // Keep cancellation/diagnostics truthful and wait for native return.
                if(s.status.nativeCallActive)return false;
                s.status.message=build->error;s.status.phase="PRESET_PREPARE_ERROR";
                const auto error=build->error.find("PRESET_CLASS_VALIDATION")!=std::string::npos || build->error.find("VST3-Klassen-ID")!=std::string::npos?Error::pluginIdentityMismatch:Error::pluginUnavailable;
                return finish({error});
            }
            if(!build->staged)return false;
            s.status.phase="PRESET_GRAPH_UPDATE";s.status.message=engine_.telemetry().prepared?"Audiograph wird aktualisiert; Übernahme wird bestätigt":"Audiograph vorbereitet; Audio starten, um die Übernahme im Audiopfad zu bestätigen";
            if(!engine_.publishInstrumentPreset(s.stagedRevision))return finish({Error::engineUnavailable});
            history_=std::move(*s.preparedHistory);s.preparedHistory.reset();nextId_=s.candidate->nextId;revision_=s.stagedRevision;s.published=true;
            plugins_->slotsChanged(*s.candidate);return true;
        }
        if(s.published && engine_.telemetry().activeRevision==s.stagedRevision)return finish({});
    }
    catch(const std::bad_alloc&){if(s.stageSubmitted && !s.published)engine_.cancelInstrumentPreset();return finish({Error::allocationFailure});}
    catch(...){if(s.stageSubmitted && !s.published)engine_.cancelInstrumentPreset();return finish({Error::internalFailure});}
    return false;
}
}
