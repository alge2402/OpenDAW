#include <opendaw/control/CommandService.h>
#include "SessionCommands.h"
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <map>
namespace opendaw::control
{
struct CommandService::SamplerPresetSession
{
 explicit SamplerPresetSession(std::filesystem::path root):worker(std::move(root)){}
 struct Binding {std::string id,name;model::SamplerSettings settings;};
 SamplerPresetWorker worker;SamplerPresetCommand command;SamplerPresetStatus status;
 std::vector<SavedSamplerPreset> entries;std::map<model::ObjectId,Binding> bindings;
 SamplerPreset loaded;std::shared_ptr<model::ProjectState> before,candidate;
 std::optional<UndoHistory> preparedHistory;
 std::uint64_t next{1},revision{},stagedRevision{},songGeneration{};bool disk{},staged{},published{},polling{};
};
void CommandService::initSamplerPresets(std::filesystem::path root){samplerPresets_=std::make_shared<SamplerPresetSession>(std::move(root));}
void CommandService::shutdownSamplerPresets(){if(samplerPresets_ && samplerPresets_->staged && !samplerPresets_->published)engine_.cancelInstrumentPreset();samplerPresets_.reset();}
void CommandService::clearSamplerPresetBindings(){samplerPresets_->bindings.clear();}
bool CommandService::samplerPresetBusy() const{return samplerPresets_->status.state==PluginOperationState::running;}
bool CommandService::samplerPresetLoading() const{return samplerPresetBusy() && std::holds_alternative<LoadSamplerPreset>(samplerPresets_->command);}
SamplerPresetStatus CommandService::samplerPresetStatus() const{return samplerPresets_->status;}
const std::filesystem::path& CommandService::samplerPresetDirectory() const{return samplerPresets_->worker.directory();}
SamplerPresetBinding CommandService::samplerPresetBinding(model::ObjectId track) const
{
 const auto& bindings=samplerPresets_->bindings;const auto at=bindings.find(track);if(at==bindings.end())return {};
 const auto& b=at->second;for(const auto& t:history_.current()->tracks)if(t.id==track)return {b.id,b.name,t.instrument.kind!=model::InstrumentKind::sampler || t.instrument.sampler!=b.settings};return {};
}
Page<SavedSamplerPreset> CommandService::savedSamplerPresets(std::size_t offset,std::size_t limit) const
{
 Page<SavedSamplerPreset> p;const auto& entries=samplerPresets_->entries;if(!limit || limit>maxPageSize || offset>entries.size()){p.result={Error::invalidPage};return p;}
 const auto end=offset+std::min(limit,entries.size()-offset);p.items.assign(entries.begin()+offset,entries.begin()+end);if(end<entries.size())p.nextOffset=end;return p;
}
Result CommandService::executeSamplerPreset(const SamplerPresetCommand& command)
{
 if(samplerPresetBusy() || instrumentPresetBusy())return {Error::busy};auto& s=*samplerPresets_;SamplerPreset preset;Result validation;
 std::visit([&](const auto& c){using T=std::decay_t<decltype(c)>;
  if constexpr(std::is_same_v<T,SaveSamplerPreset> || std::is_same_v<T,LoadSamplerPreset>)
  {
   const auto& tracks=history_.current()->tracks;const auto at=std::find_if(tracks.begin(),tracks.end(),[&](const auto& t){return t.id==c.trackId;});
   if(at==tracks.end()){validation={Error::trackNotFound};return;}if(at->kind!=model::TrackKind::midi){validation={Error::midiTrackRequired};return;}
   if constexpr(std::is_same_v<T,SaveSamplerPreset>){if(at->instrument.kind!=model::InstrumentKind::sampler){validation={Error::invalidInstrument};return;}preset.settings=at->instrument.sampler;preset.name=c.name;}
   else {const auto b=engine_.buildStatus();if(b->building || b->revision!=revision_)validation={Error::busy};}
  }
  if constexpr(std::is_same_v<T,SaveSamplerPreset> || std::is_same_v<T,RenameSamplerPreset>)if(!model::validName(c.name))validation={Error::invalidName};
  if constexpr(std::is_same_v<T,LoadSamplerPreset> || std::is_same_v<T,RenameSamplerPreset> || std::is_same_v<T,DeleteSamplerPreset>)if(!validInstrumentPresetId(c.presetId))validation={Error::invalidPresetId};
 },command);
 if(!validation.ok())return validation;
 s.command=command;s.status={};s.status.operationId=s.next++;s.status.startedMs=pluginProgressClock();s.status.state=PluginOperationState::running;s.status.phase=std::holds_alternative<SaveSamplerPreset>(command)?"SAMPLER_WRITE":"SAMPLER_READ";s.status.message=s.status.phase=="SAMPLER_WRITE"?"Sampler-Preset wird atomar gespeichert...":"Sampler-Presets werden gelesen und geprüft...";
 std::visit([&](const auto& c){using T=std::decay_t<decltype(c)>;if constexpr(std::is_same_v<T,SaveSamplerPreset> || std::is_same_v<T,LoadSamplerPreset>)s.status.trackId=c.trackId;},command);
 s.revision=revision_;s.songGeneration=songGeneration_;s.stagedRevision=0;s.staged=s.published=false;s.before.reset();s.candidate.reset();s.preparedHistory.reset();
 s.disk=s.worker.submit({s.status.operationId,command,std::move(preset)});if(!s.disk){s.status.state=PluginOperationState::failed;s.status.result={Error::busy};return s.status.result;}
 return {Error::none,s.status.operationId};
}
bool CommandService::pollSamplerPresets()
{
 auto& s=*samplerPresets_;if(s.polling)return false;
 std::erase_if(s.bindings,[&](const auto& entry){return std::none_of(history_.current()->tracks.begin(),history_.current()->tracks.end(),[&](const auto& t){return t.id==entry.first;});});
 if(!samplerPresetBusy())return false;s.polling=true;struct Guard{bool& b;~Guard(){b=false;}} guard{s.polling};
 auto finish=[&](Result r)
 {
  if(s.staged && !s.published)engine_.cancelInstrumentPreset();
  s.status.result=r;s.status.state=r.ok()?PluginOperationState::completed:PluginOperationState::failed;s.status.finishedMs=pluginProgressClock();s.status.phase=r.ok()?"SAMPLER_READY":"SAMPLER_FAILED";
  if(!r.ok())s.status.message=errorMessage(r.error);
  else if(s.published){s.status.message="Sampler-Preset im Audiopfad bestätigt. Fehlende Zonen können über Audiodatei auswählen neu zugeordnet werden.";s.bindings[s.status.trackId]={s.loaded.id,s.loaded.name,s.loaded.settings};}
  else s.status.message="Sampler-Presetbibliothek aktualisiert. Projekt separat speichern.";
  s.before.reset();s.candidate.reset();s.preparedHistory.reset();
  diagnostics::record("sampler_preset",s.status.phase,"duration_ms="+std::to_string(s.status.finishedMs-s.status.startedMs));return true;
 };
 try
 {
  if(s.disk)
  {
   auto done=s.worker.take();if(!done)return false;s.disk=false;if(!done->result.ok())return finish(done->result);
   if(std::holds_alternative<ListSamplerPresets>(s.command)){s.entries=std::move(done->entries);return finish({});}
   if(const auto* save=std::get_if<SaveSamplerPreset>(&s.command))
   {
    const auto& p=done->job.preset;s.status.presetId=p.id;s.entries.push_back({p.id,p.name,{},{}});if(s.songGeneration==songGeneration_)for(const auto& t:history_.current()->tracks)if(t.id==save->trackId && t.instrument.kind==model::InstrumentKind::sampler)s.bindings[save->trackId]={p.id,p.name,p.settings};return finish({});
   }
   if(const auto* c=std::get_if<RenameSamplerPreset>(&s.command))
   {for(auto& e:s.entries)if(e.id==c->presetId)e.name=c->name;for(auto& [id,b]:s.bindings)if(b.id==c->presetId)b.name=c->name;return finish({});}
   if(const auto* c=std::get_if<DeleteSamplerPreset>(&s.command))
   {std::erase_if(s.entries,[&](const auto& e){return e.id==c->presetId;});std::erase_if(s.bindings,[&](const auto& e){return e.second.id==c->presetId;});return finish({});}
   if(revision_!=s.revision)return finish({Error::staleRevision});s.loaded=std::move(done->job.preset);s.status.presetId=s.loaded.id;
   s.before=std::make_shared<model::ProjectState>(*history_.current());
   for(auto& slot:s.before->plugins)if(slot.instrument && slot.channel==s.status.trackId && plugins_)
   {std::vector<std::uint8_t> state;auto r=plugins_->capturePresetState(slot.id,state);if(!r.ok() && r.error!=Error::pluginUnavailable)return finish(r);if(r.ok()){slot.state=std::move(state);slot.stateCrc=model::pluginStateCrc(slot.state);}}
   if(!model::validProject(*s.before))return finish({Error::limitExceeded});
   s.candidate=std::make_shared<model::ProjectState>(*s.before);s.candidate->nextId=nextId_;
   model::InstrumentState instrument;instrument.kind=model::InstrumentKind::sampler;instrument.sampler=s.loaded.settings;
   auto r=applySessionTransaction(*s.candidate,SessionTransaction{{AssignInstrument{s.status.trackId,std::move(instrument)}}});if(!r.ok())return finish(r);
   s.preparedHistory=history_;if(*s.before!=*history_.current())s.preparedHistory->replaceCurrent(s.before);s.preparedHistory->commit(s.candidate);
   s.stagedRevision=revision_+1;s.status.phase="SAMPLER_PREPARE";s.status.message="WAV-Zonen werden im Hintergrund vorbereitet...";s.staged=true;
   if(!engine_.stageSamplerPreset(s.candidate,s.stagedRevision,s.status.trackId))return finish({Error::engineUnavailable});return false;
  }
  if(s.staged && !s.published)
  {
   if(revision_!=s.revision)return finish({Error::staleRevision});const auto b=engine_.buildStatus();
   if(b->revision!=s.stagedRevision || b->building || engine_.instrumentPresetPreparationPending())return false;
   if(!b->error.empty())return finish({Error::invalidAudioFile});if(!b->staged)return false;
   if(!engine_.publishInstrumentPreset(s.stagedRevision))return finish({Error::engineUnavailable});
   history_=std::move(*s.preparedHistory);s.preparedHistory.reset();nextId_=s.candidate->nextId;revision_=s.stagedRevision;s.published=true;
   if(plugins_)plugins_->slotsChanged(*s.candidate);s.status.phase="SAMPLER_GRAPH_UPDATE";s.status.message="Warte auf Übernahme im Audiopfad (Audio muss gestartet sein).";return true;
  }
  if(s.published && engine_.telemetry().activeRevision==s.stagedRevision)return finish({});
 }
 catch(const std::bad_alloc&){return finish({Error::allocationFailure});}
 catch(...){return finish({Error::internalFailure});}
 return false;
}
}
