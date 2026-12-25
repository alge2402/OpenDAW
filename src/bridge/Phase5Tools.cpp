#include <opendaw/bridge/Bridge.h>
#include <opendaw/control/SoundFontEditor.h>
#include "McpPermissions.h"
#include <algorithm>
#include <set>

namespace opendaw::bridge
{
namespace
{
Json ok5(Json data=object({})){return object({{"ok",true},{"data",data}});}
Json text5(const std::string& value){return juce::String::fromUTF8(value.c_str());}
std::uint64_t uid5(const Json& a,const char* key){std::uint64_t n{};unsignedId(a[key],n);return n;}
Json result5(control::Result r)
{
    if(r.ok())return ok5(object({{"id",id(r.id)}}));
    const auto code=r.error==control::Error::staleRevision?"stale_revision":r.error==control::Error::busy?"busy":"command_failed";
    auto response=failure(code,juce::String::fromUTF8(control::errorMessage(r.error)));response.getDynamicObject()->setProperty("control_code",int(r.error));return response;
}
template<class V>auto find5(V& values,std::uint64_t n){return std::find_if(values.begin(),values.end(),[&](const auto& v){return v.id==n;});}
Json generators5(const auto& values){auto out=array();for(const auto& v:values)out.append(object({{"kind",v.kind},{"amount",v.amount}}));return out;}
Json zone5(const instruments::Sf2Zone& z)
{
    return object({{"id",id(z.id)},{"sample_id",id(z.sampleId)},{"name",text5(z.name)},{"enabled",z.enabled},{"key_low",z.keyLow},{"key_high",z.keyHigh},{"velocity_low",z.velocityLow},{"velocity_high",z.velocityHigh},{"root_key",z.rootKey},{"coarse_tune",z.coarseTune},{"fine_tune",z.fineTune},{"attenuation",z.attenuation},{"pan",z.pan},{"start",double(z.start)},{"end",double(z.end)},{"loop_start",double(z.loopStart)},{"loop_end",double(z.loopEnd)},{"loop_mode",z.loopMode},{"delay",z.envelope.delay},{"attack",z.envelope.attack},{"hold",z.envelope.hold},{"decay",z.envelope.decay},{"sustain",z.envelope.sustain},{"release",z.envelope.release},{"generators",generators5(z.generators)}});
}
}
void Bridge::releaseSoundFontPreview()
{
    if(auto* editor=commands_.soundFontEditorIfCreated();editor && sfPreviewJob_)
    {
        const auto status=editor->status();
        if(status.job==sfPreviewJob_)editor->cancel();
        if(status.previewJob==sfPreviewJob_)editor->closePreview();
    }
    sfPreviewClient_.clear();sfPreviewSession_.clear();sfPreviewJob_=0;
}
Json Bridge::dispatchPhase5(const Request& request)
{
    using namespace control;using namespace instruments;
    const auto& n=request.name;const auto& a=request.arguments;
    if(n=="get_dynamic_style_pattern"){auto copy=request;copy.name="get_style_pattern";return dispatchStyle(copy);}
    if(n=="edit_arranger_part")
    {
        const auto action=a["action"].toString();auto cfg=commands_.arrangerSettings();const auto count=cfg.style.parts.size();
        const int part=int(a["part"]);if(action!="add" && (!a.hasProperty("part") || part>=int(count)))return failure("not_found","Select an existing dynamic part");
        if(action=="remove" && !policy_.allowDestructive)return failure("permission_denied","Part removal requires Destructive permission");
        if(action=="route" || action=="drum_map")
        {
            cfg.style=model::editableStyle(std::move(cfg.style));cfg.style.version=3;
            if(action=="route")
            {
                if(!a.hasProperty("section"))return failure("invalid_arguments","Route requires section");auto& p=cfg.style.sections[int(a["section"])].parts[part];
                if(a.hasProperty("enabled"))p.enabled=bool(a["enabled"]);if(a.hasProperty("target")){const int target=int(a["target"]);if(target>=int(count))return failure("not_found","Route target is absent");p.target=target;}if(a.hasProperty("channel"))p.channel=int(a["channel"]);if(a.hasProperty("velocity_percent"))p.velocityPercent=int(a["velocity_percent"]);
            }
            else{if(!a.hasProperty("source_key") || !a.hasProperty("destination_key") || cfg.style.parts[part].role!=model::ArrangerRole::drums)return failure("invalid_arguments","Drum map requires drum role and both MIDI keys");cfg.style.parts[part].drumMap[int(a["source_key"])]=int(a["destination_key"]);}
            return execute(ArrangerEdit{cfg},request);
        }
        ArrangerPartsEdit edit;edit.part=part;
        if(action=="add")edit.action=ArrangerPartsEdit::Action::add;
        else if(action=="remove")edit.action=ArrangerPartsEdit::Action::remove;
        else if(action=="duplicate")edit.action=ArrangerPartsEdit::Action::duplicate;
        else if(action=="move"){if(!a.hasProperty("index"))return failure("invalid_arguments","Move requires index");edit.action=ArrangerPartsEdit::Action::move;edit.destination=int(a["index"]);}
        else if(action=="update"){edit.action=ArrangerPartsEdit::Action::update;edit.value=cfg.style.parts[part];}
        else return failure("invalid_arguments","Unknown dynamic part action");
        if(a.hasProperty("name")){edit.name=a["name"].toString().toStdString();edit.value.name=edit.name;}
        if(a.hasProperty("role"))edit.value.role=model::ArrangerRole(int(a["role"]));
        for(auto pair:{std::pair{"channel",&edit.value.channel},std::pair{"bank",&edit.value.bank},std::pair{"program",&edit.value.program},std::pair{"register",&edit.value.registerRoot},std::pair{"low",&edit.value.low},std::pair{"high",&edit.value.high}})if(a.hasProperty(pair.first))*pair.second=int(a[pair.first]);
        if(a.hasProperty("volume"))edit.value.volume=double(a["volume"]);if(a.hasProperty("pan"))edit.value.pan=double(a["pan"]);if(a.hasProperty("enabled"))edit.value.enabled=bool(a["enabled"]);if(a.hasProperty("instrument_hint"))edit.value.instrumentHint=a["instrument_hint"].toString().toStdString();
        return execute(edit,request);
    }
    if(n=="edit_dynamic_style_pattern")
    {
        const auto cfg=commands_.arrangerSettings();const int part=int(a["part"]),section=int(a["section"]);if(part>=int(cfg.style.parts.size()))return failure("not_found","Style part is absent");
        const auto action=a["action"].toString();bool hasNotes=false;for(const auto& e:cfg.style.sections[section].events)hasNotes|=e.part==part;
        if((action=="remove" || hasNotes && (action=="replace" || action=="clear" || action=="duplicate" || action=="import")) && !policy_.allowDestructive)return failure("permission_denied","Removing/replacing pattern notes requires Destructive permission");
        StylePattern edit;edit.part=part;edit.section=section;
        const auto note=[&](const Json& v){model::StyleEvent e;e.part=part;e.tick=int(v["tick"]);e.length=int(v["length"]);e.degree=int(v["degree"]);e.octave=int(v["octave"]);e.velocity=int(v["velocity"]);e.chromatic=int(v["chromatic"]);return e;};
        if(action=="replace"){if(!a["notes"].isArray())return failure("invalid_arguments","Replace requires notes array");edit.action=StylePattern::Action::replace;for(const auto& v:*a["notes"].getArray())edit.notes.push_back(note(v));}
        else if(action=="add" || action=="update")
        {for(const auto* key:{"tick","length","degree","octave","velocity","chromatic"})if(!a.hasProperty(key))return failure("invalid_arguments","Note requires complete note fields");if(action=="update" && !uid5(a,"note_id"))return failure("invalid_arguments","Update requires note_id");edit.action=action=="add"?StylePattern::Action::add:StylePattern::Action::update;edit.note=note(a);edit.noteId=uid5(a,"note_id");}
        else if(action=="remove"){if(!uid5(a,"note_id"))return failure("invalid_arguments","Remove requires note_id");edit.action=StylePattern::Action::remove;edit.noteId=uid5(a,"note_id");}
        else if(action=="clear")edit.action=StylePattern::Action::clear;
        else if(action=="duplicate"){if(!a.hasProperty("source_part") || !a.hasProperty("source_section"))return failure("invalid_arguments","Duplicate requires source part/section");edit.action=StylePattern::Action::duplicate;edit.sourcePart=int(a["source_part"]);edit.sourceSection=int(a["source_section"]);}
        else if(action=="quantize"){if(!a.hasProperty("grid"))return failure("invalid_arguments","Quantize requires grid");edit.action=StylePattern::Action::quantize;edit.grid=int(a["grid"]);}
        else if(action=="import"){if(!uid5(a,"clip_id"))return failure("invalid_arguments","Import requires clip_id");edit.action=StylePattern::Action::importClip;edit.clip=uid5(a,"clip_id");edit.referenceMidi=a.hasProperty("reference_midi")?int(a["reference_midi"]):36;edit.referenceType=model::ChordType(int(a["chord_type"]));edit.allowChromatic=bool(a["allow_chromatic"]);}
        else return failure("invalid_arguments","Unknown pattern action");return execute(edit,request);
    }
    if(n!="get_soundfont_editor" && n!="edit_soundfont_editor" && n!="soundfont_file"
        && n!="soundfont_import_samples" && n!="soundfont_editor_preview")return Json{};
    auto& editor=commands_.soundFontEditor();editor.poll();const auto status=editor.status();const auto& project=editor.project();
    const auto clientAccess=mcpPermissions_->clientContentScope(request);
    const auto sourceAccess=sampleLibraryAccess();
    const auto allowed=[this,sourceAccess,clientAccess](const auto& path)
    {
        return policy_.allowExternal && sourceAccess && sourceAccess->allows(path)
            && (!clientAccess || clientAccess->allows(path));
    };
    const auto writable=[this,clientAccess](const auto& path)
    {
        return djPathAllowed(path) && (!clientAccess || clientAccess->allows(path));
    };
    const auto permitted=[allowed](const Sf2Project& p){for(const auto& sample:p.samples)if(!sample.sourcePath.empty() && !allowed(std::filesystem::u8path(sample.sourcePath)))return false;return true;};
    const auto currentAllowed=[&]{return permitted(project) && (status.file.empty() || allowed(status.file));};
    const auto denied=[] {return failure("path_denied","SoundFont document and sample origins require the current local folder grant");};
    const auto respond=[&](Result r){auto out=result5(r);out.getDynamicObject()->setProperty("editor_revision",id(editor.status().revision));return out;};
    if(n=="get_soundfont_editor")
    {
        if(a.hasProperty("revision") && uid5(a,"revision")!=commands_.snapshot().revision)return failure("stale_revision","DAW revision changed while reading editor metadata");
        if(a.hasProperty("editor_revision") && uid5(a,"editor_revision")!=status.revision)return failure("stale_editor_revision","SoundFont editor changed while paging");
        auto section=a.hasProperty("section")?a["section"].toString():juce::String("status");
        if(section=="status"){auto warnings=array();for(const auto& w:status.warnings)if(warnings.size()<32)warnings.append(text5(w));return ok5(object({{"progress",int(status.progress)},{"warnings",warnings},{"editor_revision",id(status.revision)},{"job_id",id(status.job)},{"last_job_id",id(status.lastJob)},{"job_state",status.busy?"running":!status.lastJob?"idle":status.lastError.ok()?"completed":status.lastError.error==Sf2Error::cancelled?"cancelled":"failed"},{"busy",status.busy},{"dirty",status.dirty},{"read_only",status.readOnly},{"can_undo",status.canUndo},{"can_redo",status.canRedo},{"operation",text5(status.operation)},{"error_code",int(status.lastError.error)},{"preview_ready",status.previewReady},{"preview_midi",status.previewMidi},{"samples",int(project.samples.size())},{"instruments",int(project.instruments.size())},{"presets",int(project.presets.size())}}));}
        const bool inspect=section.startsWith("inspection");if(inspect){if(!editor.inspection())return failure("not_found","No read-only inspection is open");if(!allowed(status.inspectedFile))return denied();}else if(!currentAllowed())return denied();
        if(section=="project")return ok5(object({{"editor_revision",id(status.revision)},{"name",text5(project.name)},{"author",text5(project.author)},{"description",text5(project.description)},{"read_only",false}}));
        if(section=="inspection"){const auto& p=*editor.inspection();auto unsupported=array();for(auto k:p.unsupportedGenerators)unsupported.append(k);return ok5(object({{"editor_revision",id(status.revision)},{"name",text5(p.name)},{"author",text5(p.author)},{"description",text5(p.description)},{"read_only",true},{"has_modulators",p.hasModulators},{"unsupported_generators",unsupported},{"samples",int(p.samples.size())},{"instruments",int(p.instruments.size())},{"presets",int(p.presets.size())},{"zones",int(p.zones.size())}}));}
        const auto offset=a.hasProperty("offset")?std::size_t(int(a["offset"])):0,limit=a.hasProperty("limit")?std::size_t(int(a["limit"])):64;auto items=array();std::size_t count{},next{},bytes{};
        const auto emit=[&](const Json& row){const auto index=count++;if(index<offset)return;const auto size=encode(row).getNumBytesAsUTF8();if(items.size()>=int(limit) || bytes+size>maxMessageBytes-8192){if(!next)next=index;return;}if(next)return;items.append(row);bytes+=size;};
        if(section=="samples")for(const auto& s:project.samples)emit(object({{"id",id(s.id)},{"name",text5(s.name)},{"frames",s.pcm?Json(double(s.pcm->frames)):Json()},{"sample_rate",s.pcm?Json(int(s.pcm->sampleRate)):Json()},{"channels",s.pcm?Json(int(s.pcm->channels)):Json()}}));
        else if(section=="instruments")for(const auto& i:project.instruments)emit(object({{"id",id(i.id)},{"name",text5(i.name)},{"zones",int(i.zones.size())}}));
        else if(section=="presets")for(const auto& p:project.presets){auto refs=array();for(auto i:p.instruments)refs.append(id(i));emit(object({{"id",id(p.id)},{"name",text5(p.name)},{"bank",p.bank},{"program",p.program},{"instrument_ids",refs}}));}
        else if(section=="zones"){const auto i=find5(project.instruments,uid5(a,"instrument_id"));if(i==project.instruments.end())return failure("not_found","Choose instrument_id for zones");for(const auto& z:i->zones)emit(zone5(z));}
        else if(section=="inspection_samples"){std::size_t index{};for(const auto& s:editor.inspection()->samples)emit(object({{"index",int(index++)},{"name",text5(s.name)},{"sample_rate",int(s.sampleRate)},{"start",double(s.start)},{"end",double(s.end)},{"loop_start",double(s.loopStart)},{"loop_end",double(s.loopEnd)},{"root_key",s.rootKey},{"link",s.link},{"type",s.type}}));}
        else if(section=="inspection_presets"){std::size_t index{};for(const auto& p:editor.inspection()->presets)emit(object({{"index",int(index++)},{"name",text5(p.name)},{"bank",p.bank},{"program",p.program},{"zones",int(p.zones.size())}}));}
        else if(section=="inspection_zones"){std::size_t index{};for(const auto& z:editor.inspection()->zones)emit(object({{"index",int(index++)},{"instrument_index",int(z.instrument)},{"sample_index",int(z.sample)},{"global",z.global},{"generators",generators5(z.generators)}}));}
        else return failure("invalid_arguments","Unknown SoundFont metadata section");
        if(offset>count)return failure("invalid_arguments","Page offset exceeds item count");return ok5(object({{"items",items},{"editor_revision",id(status.revision)},{"total",int(count)},{"next_offset",next?Json(int(next)):Json()}}));
    }
    const auto action=a["action"].toString();
    if(n=="soundfont_file" && action=="cancel" &&
       (!sfJob_ || status.job!=sfJob_ || sfJobClient_!=request.clientId || sfJobEpoch_!=epoch_))
        return failure("soundfont_job_not_owned","No pending SoundFont operation belongs to this client and epoch");
    const auto expected=uid5(a,"expected_editor_revision");if(expected!=status.revision)return failure("stale_editor_revision","Refresh shared SoundFont editor revision before editing");
    if(n=="soundfont_import_samples")
    {
        if(!currentAllowed())return denied();
        std::vector<std::filesystem::path> paths;
        for(const auto& path:*a["paths"].getArray())
        {
            paths.push_back(std::filesystem::u8path(path.toString().toStdString()));
            if(!allowed(paths.back()))return denied();
        }
        model::DirectoryAccess::Scope sourceScope(sampleLibraryAccess());
        const auto note=a.hasProperty("first_note")?std::optional<int>{int(a["first_note"])}:std::optional<int>{};
        const auto r=editor.importSamples(paths,uid5(a,"instrument_id"),expected,note);
        if(!r.ok())return respond(r);
        sfJob_=r.id;sfJobClient_=request.clientId;sfJobEpoch_=epoch_;sfJobPermit_=std::make_shared<std::atomic<bool>>(true);
        editor.setJobCommitGuard(r.id,[this,permit=sfJobPermit_,epoch=epoch_,revision=request.revision,paths=std::move(paths),permitted,allowed](const Sf2Project& p)
        {
            return permit->load() && epoch==epoch_ && commands_.snapshot().revision==revision
                && permitted(p) && std::all_of(paths.begin(),paths.end(),allowed);
        });
        return ok5(object({{"job_id",id(r.id)},{"status","pending"},{"editor_revision",id(expected)}}));
    }
    if(n=="soundfont_editor_preview")
    {
        const auto session=policy_.sessionGate?mcpPermissions_->observe(request):request.clientId;
        if(action=="prepare")
        {
            if(status.readOnly?!allowed(status.inspectedFile):!currentAllowed())return denied();
            if(!uid5(a,"preset_id"))return failure("invalid_arguments","Preview prepare requires a preset_id");
            model::DirectoryAccess::Scope scope(status.readOnly?sampleLibraryAccess():nullptr);
            const auto r=editor.preparePreview(uid5(a,"preset_id"),expected);
            if(!r.ok())return respond(r);
            sfPreviewJob_=r.id;sfPreviewClient_=request.clientId;sfPreviewSession_=session;
            editor.setJobCommitGuard(r.id,[this,epoch=epoch_,job=r.id,permitted,path=status.inspectedFile,allowed](const Sf2Project& p)
            {return epoch==epoch_ && job==sfPreviewJob_ && (path.empty()?permitted(p):allowed(path));});
            return ok5(object({{"job_id",id(r.id)},{"status","pending"}}));
        }
        if(!sfPreviewJob_ || sfPreviewSession_!=session || (status.job!=sfPreviewJob_ && status.previewJob!=sfPreviewJob_))
            return failure("not_found","Prepare a preview in this session first");
        if(action=="stop"){releaseSoundFontPreview();return ok5();}
        if(action=="all_notes_off"){editor.stopPreview();return ok5();}
        if(!status.previewReady)return failure("not_ready","Wait for SoundFont preview preparation");
        if(!a.hasProperty("note") || (action!="note_on" && action!="note_off"))return failure("invalid_arguments","Select note_on or note_off and supply a MIDI note");
        const int channel=a.hasProperty("channel")?int(a["channel"])-1:0;
        const int velocity=a.hasProperty("velocity")?int(a["velocity"]):100;
        if(!editor.previewMidi((action=="note_on"?0x90:0x80)+channel,int(a["note"]),action=="note_on"?velocity:0))
            return failure("not_ready","Preview MIDI was not delivered");
        return ok5();
    }
    if(n=="soundfont_file")
    {
        if(action=="cancel"){editor.cancel();return respond({});}
        if(!a.hasProperty("path"))return failure("invalid_arguments","File operation requires path");
        const auto path=std::filesystem::u8path(a["path"].toString().toStdString());
        const bool writing=action=="save" || action=="export";
        if(writing?!writable(path):!allowed(path))return denied();
        model::DirectoryAccess::Scope sourceScope(writing?directoryAccess_:sourceAccess);
        const bool overwrite=bool(a["overwrite"]),discard=bool(a["discard"]);
        if((overwrite || discard && status.dirty) && !policy_.allowDestructive)return failure("permission_denied","Explicit file replacement or dirty discard requires Destructive permission");
        if(action!="open" && action!="inspect" && action!="import_font" && !currentAllowed())return denied();
        Result r;
        if(action=="import_font")r=editor.importFontCopy(path,discard,expected);
        else if(action=="open")r=editor.openProject(path,discard,expected);
        else if(action=="inspect")r=editor.inspect(path,expected);
        else if(action=="save")r=editor.saveProject(path,overwrite && policy_.allowDestructive,expected);
        else if(action=="export")r=editor.exportSf2(path,overwrite && policy_.allowDestructive,expected);
        else if(action=="import")r=editor.importSample(path,uid5(a,"instrument_id"),expected);
        else return failure("invalid_arguments","Unknown SoundFont file action");
        if(!r.ok())return respond(r);sfJob_=editor.status().job;sfJobClient_=request.clientId;sfJobEpoch_=epoch_;sfJobPermit_=std::make_shared<std::atomic<bool>>(true);
        if(action=="open" || action=="import" || action=="import_font" || action=="inspect")
        {
            const auto permit=sfJobPermit_;const auto revision=request.revision;const auto capturedEpoch=epoch_;
            editor.setJobCommitGuard(sfJob_,[this,permit,revision,capturedEpoch,path,action,allowed,permitted](const Sf2Project& p)
            {
                return permit->load() && epoch_==capturedEpoch && policy_.enabled && policy_.allowEdit
                    && commands_.snapshot().revision==revision && allowed(path) && (action=="inspect" || permitted(p));
            });
        }
        return ok5(object({{"job_id",id(sfJob_)},{"queued",true},{"editor_revision",id(expected)}}));
    }
    const auto scope=a["scope"].toString();if(scope=="project" && (action=="new" || action=="close"))
    {const bool discard=bool(a["discard"]);if(discard && status.dirty && !policy_.allowDestructive)return failure("permission_denied","Discard requires Destructive permission");return respond(editor.newProject(a.hasProperty("name")?a["name"].toString().toStdString():"OpenDAW SoundFont",discard,expected));}
    if(scope=="project" && action=="return")return respond(editor.returnToEditing(expected));
    if(!currentAllowed())return denied();
    if((action=="delete" || action=="purge") && !policy_.allowDestructive)return failure("permission_denied","Deleting SoundFont objects requires Destructive permission");
    if(scope=="project")
    {
        if(action=="undo")return respond(editor.undo(expected,permitted));if(action=="redo")return respond(editor.redo(expected,permitted));
        if(action=="metadata")return respond(editor.edit(SfSetMetadata{a.hasProperty("name")?a["name"].toString().toStdString():project.name,a.hasProperty("author")?a["author"].toString().toStdString():project.author,a.hasProperty("description")?a["description"].toString().toStdString():project.description},expected));
    }
    const auto entity=uid5(a,"id"),instrument=uid5(a,"instrument_id");const auto name=a["name"].toString().toStdString();
    if(scope=="instrument")
    {if(action=="put"){if(!a.hasProperty("name"))return failure("invalid_arguments","Instrument put requires name");return respond(editor.edit(SfPutInstrument{entity,name},expected));}if(action=="delete")return respond(editor.edit(SfDeleteInstrument{entity,bool(a["remove_references"])},expected));if(action=="duplicate")return respond(editor.edit(SfDuplicateInstrument{entity,name},expected));}
    if(scope=="preset")
    {
        if(action=="delete")return respond(editor.edit(SfDeletePreset{entity},expected));
        if(action=="duplicate"){if(!a.hasProperty("bank") || !a.hasProperty("program"))return failure("invalid_arguments","Duplicate preset requires free bank/program");return respond(editor.edit(SfDuplicatePreset{entity,name,int(a["bank"]),int(a["program"])},expected));}
        if(action=="put"){Sf2Preset p;const auto existing=find5(project.presets,entity);if(entity){if(existing==project.presets.end())return failure("not_found","Preset is absent");p=*existing;}else if(!a.hasProperty("name"))return failure("invalid_arguments","New preset requires name");if(a.hasProperty("name"))p.name=name;if(a.hasProperty("bank"))p.bank=int(a["bank"]);if(a.hasProperty("program"))p.program=int(a["program"]);if(a.hasProperty("instrument_ids")){p.instruments.clear();for(const auto& v:*a["instrument_ids"].getArray()){std::uint64_t i{};unsignedId(v,i);p.instruments.push_back(i);}}return respond(editor.edit(SfPutPreset{p},expected));}
    }
    if(scope=="sample")
    {if(action=="purge")return respond(editor.edit(SfPurgeSamples{},expected));if(action=="delete")return respond(editor.edit(SfDeleteSample{entity},expected));if(action=="rename" && a.hasProperty("name"))return respond(editor.edit(SfRenameSample{entity,name},expected));}
    if(scope=="zone")
    {
        if(action=="delete")return respond(editor.edit(SfDeleteZone{instrument,entity},expected));if(action=="duplicate")return respond(editor.edit(SfDuplicateZone{instrument,entity},expected));if(action=="move" && a.hasProperty("index"))return respond(editor.edit(SfMoveZone{instrument,entity,std::size_t(int(a["index"]))},expected));
        if(action=="put")
        {
            const auto i=find5(project.instruments,instrument);if(i==project.instruments.end())return failure("not_found","Instrument is absent");Sf2Zone z;
            if(entity){const auto existing=find5(i->zones,entity);if(existing==i->zones.end())return failure("not_found","Zone is absent");z=*existing;}
            else{const auto s=find5(project.samples,uid5(a,"sample_id"));if(s==project.samples.end() || !s->pcm)return failure("not_found","New zone requires an imported sample_id");z.sampleId=s->id;z.name=s->name;z.end=s->pcm->frames;z.loopStart=8;z.loopEnd=z.end>8?z.end-8:0;}
            if(a.hasProperty("name"))z.name=name;if(a.hasProperty("sample_id"))z.sampleId=uid5(a,"sample_id");if(a.hasProperty("enabled"))z.enabled=bool(a["enabled"]);
            for(auto pair:{std::pair{"key_low",&z.keyLow},std::pair{"key_high",&z.keyHigh},std::pair{"velocity_low",&z.velocityLow},std::pair{"velocity_high",&z.velocityHigh},std::pair{"root_key",&z.rootKey},std::pair{"coarse_tune",&z.coarseTune},std::pair{"fine_tune",&z.fineTune},std::pair{"attenuation",&z.attenuation},std::pair{"pan",&z.pan},std::pair{"loop_mode",&z.loopMode},std::pair{"delay",&z.envelope.delay},std::pair{"attack",&z.envelope.attack},std::pair{"hold",&z.envelope.hold},std::pair{"decay",&z.envelope.decay},std::pair{"sustain",&z.envelope.sustain},std::pair{"release",&z.envelope.release}})if(a.hasProperty(pair.first))*pair.second=int(a[pair.first]);
            for(auto pair:{std::pair{"start",&z.start},std::pair{"end",&z.end},std::pair{"loop_start",&z.loopStart},std::pair{"loop_end",&z.loopEnd}})if(a.hasProperty(pair.first))*pair.second=std::uint64_t(double(a[pair.first]));
            if(a.hasProperty("generators")){z.generators.clear();for(const auto& g:*a["generators"].getArray())z.generators.push_back({int(g["kind"]),int(g["amount"])});}
            return respond(editor.edit(SfPutZone{instrument,z},expected));
        }
    }
    return failure("invalid_arguments","Unknown SoundFont scope/action or missing action fields");
}
}
