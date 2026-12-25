#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/control/SoundFontEditor.h>
#include <opendaw/instruments/Sf2Import.h>
#include <opendaw/control/SoundFontProjectFile.h>
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/SoundFontSampleImport.h>
#include "PresetFiles.h"
#include <algorithm>
#include <atomic>
#include <fstream>
#include <functional>
#include <set>
#include <limits>
#include <thread>
namespace opendaw::control
{
namespace
{
using namespace instruments;
template<class V> auto findId(V& values,model::ObjectId id){return std::find_if(values.begin(),values.end(),[&](const auto& value){return value.id==id;});}
std::uint64_t fileHash(const std::filesystem::path& path,std::stop_token stop)
{
    const auto sourcePin=model::DirectoryAccess::pinRead(path);
    std::ifstream file(path,std::ios::binary);if(!file)throw std::runtime_error("Cannot inspect editing file on disk");std::array<char,65536> bytes{};std::uint64_t hash=1469598103934665603ull;
    while(file){if(stop.stop_requested())throw std::runtime_error("Operation cancelled");file.read(bytes.data(),bytes.size());for(std::streamsize n=0;n<file.gcount();++n){hash^=static_cast<unsigned char>(bytes[static_cast<std::size_t>(n)]);hash*=1099511628211ull;}}if(!file.eof())throw std::runtime_error("Cannot finish editing file inspection");return hash;
}
bool sameFile(const std::filesystem::path& a,const std::filesystem::path& b)
{if(a.empty() || b.empty())return false;std::error_code ec;if(std::filesystem::equivalent(a,b,ec) && !ec)return true;return a.lexically_normal()==b.lexically_normal();}
std::uint64_t pcmBytes(const Sf2Project& p){std::uint64_t n=0;for(const auto& sample:p.samples)if(sample.pcm)n+=sample.pcm->frames*sample.pcm->channels*2;return n;}
}
struct SoundFontEditor::Impl
{
    engine::AudioEngine& audio;
    std::vector<std::shared_ptr<const Sf2Project>> history;
    std::shared_ptr<const Sf2Project> saved;
    std::size_t cursor{};
    model::ObjectId nextId{1};
    std::uint64_t revision{},nextJob{1},savedHash{},lastJob{},previewJob{};
    Sf2Status error;
    std::filesystem::path path,inspectedPath,scratch;
    std::optional<Sf2Inspection> inspection;
    enum class Kind{import,fontCopy,open,save,exportSf2,inspect,preview};
    struct Job
    {
        Kind kind{};std::uint64_t id{},revision{},hash{};model::ObjectId target{};std::filesystem::path path;
        std::shared_ptr<const Sf2Project> snapshot;
        std::shared_ptr<Sf2Project> loaded;
        std::vector<Sf2Sample> imported;
        std::optional<int> firstNote;
        Sf2Inspection inspection;
        std::shared_ptr<SoundFontSynth> preview;
        Sf2Status result;
        ProjectGuard commitGuard;
        std::atomic<unsigned> progress{};
        std::atomic<bool> done{},cancelled{};
    };
    std::shared_ptr<Job> job;
    std::jthread worker;
    std::string operation;
    explicit Impl(engine::AudioEngine& e,std::filesystem::path root):audio(e),scratch(std::move(root))
    {history.push_back(std::make_shared<Sf2Project>());saved=history.front();const auto parent=scratch.empty()?std::filesystem::temp_directory_path():scratch;scratch=parent/std::filesystem::u8path("OpenDAW-SoundFontEditor-"+presetfiles::newId());}
    ~Impl(){worker.request_stop();if(worker.joinable())worker.join();audio.setInstrumentPreviewCapture(false);audio.stopInstrumentPreview();audio.setInstrumentPreview({});std::error_code ec;std::filesystem::remove(scratch,ec);}
    const Sf2Project& current() const{return *history[cursor];}
    Result fail(Error code,const char* message){error={Sf2Error::metadata,message};return {code};}
    Result check(std::optional<std::uint64_t> expected,bool allowInspection=false)
    {if(expected && *expected!=revision)return fail(Error::staleRevision,"SoundFont editor revision changed");if(job)return fail(Error::busy,"SoundFont disk/preparation operation is running");if(inspection && !allowInspection)return fail(Error::invalidSoundFont,"Imported SF2 is read-only; return to the editing project first");error={};return {};}
    Result commit(std::shared_ptr<Sf2Project> next,model::ObjectId id=0)
    {
        const auto valid=validateSf2Project(*next);if(!valid.ok()){error=valid;return {valid.error==Sf2Error::limit?Error::limitExceeded:Error::invalidSoundFont};}
        audio.stopInstrumentPreview();audio.setInstrumentPreview({},true);previewJob=0;
        nextId=std::max(nextId,next->nextId);history.resize(cursor+1);history.push_back(std::move(next));cursor=history.size()-1;
        const auto budget=[&]{std::set<const Sf2Pcm*> seen;std::set<const Sf2Archive*> archives;std::uint64_t bytes=0;const auto add=[&](const auto& p){if(p->archive && archives.insert(p->archive.get()).second)bytes+=p->archive->bytes.size();for(const auto& s:p->samples)if(s.pcm && seen.insert(s.pcm.get()).second)bytes+=s.pcm->frames*s.pcm->channels*2;};for(const auto& p:history)add(p);add(saved);return bytes;};
        while(history.size()>1 && (history.size()>32 || budget()>256ull*1024*1024)){history.erase(history.begin());--cursor;}
        ++revision;error={};return {{},id};
    }
    Result launch(Kind kind,const char* label,std::function<void(Job&,std::stop_token)> run,std::filesystem::path file={},model::ObjectId target=0)
    {
        auto next=std::make_shared<Job>();next->kind=kind;next->id=nextJob++;next->revision=revision;next->snapshot=history[cursor];next->path=std::move(file);next->target=target;job=next;operation=label;error={};
        worker=std::jthread([next,run=std::move(run),access=model::DirectoryAccess::current()](std::stop_token stop){model::DirectoryAccess::Scope scope(access);try{if(!next->path.empty())model::DirectoryAccess::require(next->path);run(*next,stop);}catch(const std::bad_alloc&){next->result={Sf2Error::limit,"SoundFont operation exhausted its memory budget"};}catch(const std::exception& e){next->result={stop.stop_requested()?Sf2Error::cancelled:Sf2Error::io,e.what()};}catch(...){next->result={Sf2Error::io,"SoundFont worker failed"};}next->done.store(true,std::memory_order_release);});return {{},next->id};
    }
};
SoundFontEditor::SoundFontEditor(engine::AudioEngine& e,std::filesystem::path scratch):impl_(std::make_unique<Impl>(e,std::move(scratch))){}
SoundFontEditor::~SoundFontEditor()=default;
const instruments::Sf2Project& SoundFontEditor::project() const noexcept{return impl_->current();}
const std::optional<instruments::Sf2Inspection>& SoundFontEditor::inspection() const noexcept{return impl_->inspection;}
SoundFontEditorStatus SoundFontEditor::status() const
{
    const auto& p=*impl_;return {p.revision,p.job?p.job->id:0,p.history[p.cursor]!=p.saved,bool(p.inspection),bool(p.job),!p.inspection && p.cursor>0,!p.inspection && p.cursor+1<p.history.size(),p.audio.instrumentPreviewReady(),p.audio.instrumentPreviewCapture(),p.job?p.job->progress.load():100,p.current().archive?p.current().archive->warnings:std::vector<std::string>{},p.operation,p.error,p.path,p.inspectedPath,p.lastJob,p.previewJob};
}
Result SoundFontEditor::edit(const SoundFontEdit& edit,std::optional<std::uint64_t> expected)
{
    auto& s=*impl_;if(const auto ready=s.check(expected);!ready.ok())return ready;
    auto p=std::make_shared<Sf2Project>(s.current());p->nextId=std::max(p->nextId,s.nextId);model::ObjectId resultId{};bool changed=true;
    const auto id=[&]{if(p->nextId==std::numeric_limits<model::ObjectId>::max())throw std::runtime_error("SoundFont object IDs exhausted");return p->nextId++;};
    const auto result=std::visit([&](const auto& action)->Result
    {
        using T=std::decay_t<decltype(action)>;
        if constexpr(std::is_same_v<T,SfSetMetadata>){changed=p->name!=action.name || p->author!=action.author || p->description!=action.description;p->name=action.name;p->author=action.author;p->description=action.description;}
        else if constexpr(std::is_same_v<T,SfPutInstrument>)
        {if(!action.id){resultId=id();p->instruments.push_back({resultId,action.name,{}});}else{const auto i=findId(p->instruments,action.id);if(i==p->instruments.end())return s.fail(Error::invalidInstrument,"Instrument not found");i->name=action.name;resultId=i->id;}}
        else if constexpr(std::is_same_v<T,SfDeleteInstrument>)
        {const auto i=findId(p->instruments,action.id);if(i==p->instruments.end())return s.fail(Error::invalidInstrument,"Instrument not found");for(auto& preset:p->presets)if(std::find(preset.instruments.begin(),preset.instruments.end(),action.id)!=preset.instruments.end()){if(!action.removePresetReferences)return s.fail(Error::fontInUse,"Instrument is assigned to a preset");std::erase(preset.instruments,action.id);}p->instruments.erase(i);}
        else if constexpr(std::is_same_v<T,SfDuplicateInstrument>)
        {const auto i=findId(p->instruments,action.id);if(i==p->instruments.end())return s.fail(Error::invalidInstrument,"Instrument not found");auto copy=*i;copy.id=id();resultId=copy.id;copy.name=action.name.empty()?copy.name.substr(0,14)+" Copy":action.name;for(auto& z:copy.zones)z.id=id();p->instruments.push_back(std::move(copy));}
        else if constexpr(std::is_same_v<T,SfPutPreset>)
        {auto preset=action.preset;if(!preset.id){preset.id=id();resultId=preset.id;p->presets.push_back(std::move(preset));}else{const auto i=findId(p->presets,preset.id);if(i==p->presets.end())return s.fail(Error::presetNotFound,"Preset not found");resultId=preset.id;changed=*i!=preset;*i=std::move(preset);}}
        else if constexpr(std::is_same_v<T,SfDeletePreset>)
        {const auto i=findId(p->presets,action.id);if(i==p->presets.end())return s.fail(Error::presetNotFound,"Preset not found");p->presets.erase(i);}
        else if constexpr(std::is_same_v<T,SfDuplicatePreset>)
        {const auto i=findId(p->presets,action.id);if(i==p->presets.end())return s.fail(Error::presetNotFound,"Preset not found");auto copy=*i;copy.id=id();resultId=copy.id;copy.name=action.name.empty()?copy.name.substr(0,14)+" Copy":action.name;copy.bank=action.bank;copy.program=action.program;p->presets.push_back(std::move(copy));}
        else if constexpr(std::is_same_v<T,SfPutZone> || std::is_same_v<T,SfDeleteZone> || std::is_same_v<T,SfDuplicateZone> || std::is_same_v<T,SfMoveZone>)
        {
            const auto instrument=findId(p->instruments,action.instrument);if(instrument==p->instruments.end())return s.fail(Error::invalidInstrument,"Instrument not found");auto& zones=instrument->zones;
            if constexpr(std::is_same_v<T,SfPutZone>){auto zone=action.zone;if(!zone.id){zone.id=id();resultId=zone.id;zones.push_back(std::move(zone));}else{const auto z=findId(zones,zone.id);if(z==zones.end())return s.fail(Error::invalidInstrument,"Zone not found");resultId=zone.id;changed=*z!=zone;*z=std::move(zone);}}
            else{const auto z=findId(zones,action.zone);if(z==zones.end())return s.fail(Error::invalidInstrument,"Zone not found");if constexpr(std::is_same_v<T,SfDeleteZone>)zones.erase(z);else if constexpr(std::is_same_v<T,SfDuplicateZone>){auto copy=*z;copy.id=id();resultId=copy.id;zones.insert(z+1,std::move(copy));}else{if(action.index>=zones.size())return s.fail(Error::invalidPage,"Zone position outside instrument");auto copy=*z;zones.erase(z);zones.insert(zones.begin()+action.index,std::move(copy));}}
        }
        else if constexpr(std::is_same_v<T,SfRenameSample> || std::is_same_v<T,SfDeleteSample>)
        {const auto i=findId(p->samples,action.id);if(i==p->samples.end())return s.fail(Error::invalidInstrument,"Sample not found");if constexpr(std::is_same_v<T,SfRenameSample>){const auto old=i->name;changed=old!=action.name;i->name=action.name;for(auto& instrument:p->instruments)for(auto& zone:instrument.zones)if(zone.sampleId==action.id && zone.name==old)zone.name=action.name;}else{for(const auto& instrument:p->instruments)for(const auto& zone:instrument.zones)if(zone.sampleId==action.id)return s.fail(Error::fontInUse,"Sample is referenced by a zone");p->samples.erase(i);}}
        else if constexpr(std::is_same_v<T,SfPurgeSamples>)
        {std::set<model::ObjectId> used;for(const auto& instrument:p->instruments)for(const auto& zone:instrument.zones)used.insert(zone.sampleId);const auto before=p->samples.size();std::erase_if(p->samples,[&](const auto& sample){return !used.contains(sample.id);});changed=p->samples.size()!=before;}
        return {};
    },edit);
    return result.ok()?(changed?s.commit(std::move(p),resultId):Result{}):result;
}
Result SoundFontEditor::undo(std::optional<std::uint64_t> expected,const ProjectGuard& validate)
{auto& s=*impl_;if(auto r=s.check(expected);!r.ok())return r;if(!s.cursor)return {Error::nothingToUndo};if(validate && !validate(*s.history[s.cursor-1]))return s.fail(Error::invalidSoundFont,"Restored sample origins are outside the current folder grant");closePreview();--s.cursor;++s.revision;return {};}
Result SoundFontEditor::redo(std::optional<std::uint64_t> expected,const ProjectGuard& validate)
{auto& s=*impl_;if(auto r=s.check(expected);!r.ok())return r;if(s.cursor+1==s.history.size())return {Error::nothingToRedo};if(validate && !validate(*s.history[s.cursor+1]))return s.fail(Error::invalidSoundFont,"Restored sample origins are outside the current folder grant");closePreview();++s.cursor;++s.revision;return {};}
bool SoundFontEditor::setJobCommitGuard(std::uint64_t id,ProjectGuard guard)
{auto& s=*impl_;if(!s.job || s.job->id!=id || s.job->kind==Impl::Kind::save || s.job->kind==Impl::Kind::exportSf2)return false;s.job->commitGuard=std::move(guard);return true;}
Result SoundFontEditor::newProject(const std::string& name,bool discard,std::optional<std::uint64_t> expected)
{
    auto& s=*impl_;if(auto r=s.check(expected,true);!r.ok())return r;if(s.history[s.cursor]!=s.saved && !discard)return s.fail(Error::busy,"Save or explicitly discard the current SoundFont editing project first");auto p=std::make_shared<Sf2Project>();p->name=name;const auto valid=validateSf2Project(*p);if(!valid.ok()){s.error=valid;return {Error::invalidSoundFont};}closePreview();s.history={p};s.saved=p;s.cursor=0;s.nextId=1;s.path.clear();s.inspectedPath.clear();s.inspection.reset();s.savedHash=0;++s.revision;return {};
}
Result SoundFontEditor::importSample(const std::filesystem::path& path,model::ObjectId instrument,std::optional<std::uint64_t> expected)
{return importSamples({path},instrument,expected);}
Result SoundFontEditor::importSamples(std::vector<std::filesystem::path> paths,model::ObjectId instrument,
    std::optional<std::uint64_t> expected,std::optional<int> firstNote)
{
    auto& s=*impl_;
    if(auto r=s.check(expected);!r.ok())return r;
    if(instrument && findId(s.current().instruments,instrument)==s.current().instruments.end())
        return s.fail(Error::invalidInstrument,"Import target instrument not found");
    if(paths.empty() || paths.size()>32 || paths.size()>maxSf2EditorSamples-s.current().samples.size())return {Error::limitExceeded};
    if(firstNote && (*firstNote<0 || *firstNote>128-int(paths.size())))return {Error::invalidNote};
    const auto remaining=maxSf2EditorPcmBytes-pcmBytes(s.current());
    return s.launch(Impl::Kind::import,"import",
        [paths=std::move(paths),budget=remaining,firstNote](auto& job,std::stop_token stop) mutable
        {
            job.firstNote=firstNote;
            for(const auto& path:paths)
            {
                auto decoded=engine::importSoundFontSample(path,stop,budget);
                if(!decoded.status.ok()){job.result=std::move(decoded.status);return;}
                budget-=decoded.sample.pcm->frames*decoded.sample.pcm->channels*2;
                job.imported.push_back(std::move(decoded.sample));
                job.progress.store(unsigned(job.imported.size()*100/paths.size()));
            }
        },{},instrument);
}
Result SoundFontEditor::openProject(const std::filesystem::path& path,bool discard,std::optional<std::uint64_t> expected)
{
    auto& s=*impl_;if(auto r=s.check(expected,true);!r.ok())return r;if(s.history[s.cursor]!=s.saved && !discard)return s.fail(Error::busy,"Save or explicitly discard the current editing project first");return s.launch(Impl::Kind::open,"open",[path](auto& job,std::stop_token stop){const auto sourcePin=model::DirectoryAccess::pinRead(path);job.loaded=std::make_shared<Sf2Project>();job.result=readSoundFontProject(path,*job.loaded,stop);if(job.result.ok())job.hash=fileHash(path,stop);},path);
}
Result SoundFontEditor::saveProject(const std::filesystem::path& path,bool replace,std::optional<std::uint64_t> expected)
{
    auto& s=*impl_;if(auto r=s.check(expected);!r.ok())return r;const auto same=sameFile(path,s.path);const auto expectedHash=s.savedHash;
    return s.launch(Impl::Kind::save,"save",[path,replace,same,expectedHash](auto& job,std::stop_token stop){if(same && expectedHash && fileHash(path,stop)!=expectedHash){job.result={Sf2Error::io,"Editing file changed externally; use Save As"};return;}job.result=writeSoundFontProject(path,*job.snapshot,replace,stop);if(job.result.ok())job.hash=fileHash(path,stop);},path);
}
Result SoundFontEditor::exportSf2(const std::filesystem::path& path,bool replace,std::optional<std::uint64_t> expected)
{auto& s=*impl_;if(auto r=s.check(expected);!r.ok())return r;return s.launch(Impl::Kind::exportSf2,"export",[path,replace](auto& job,std::stop_token stop){job.result=exportSoundFont(path,*job.snapshot,replace,stop);},path);}
Result SoundFontEditor::importFontCopy(const std::filesystem::path& path,bool discard,std::optional<std::uint64_t> expected)
{
    auto& s=*impl_;if(auto r=s.check(expected,true);!r.ok())return r;
    if(s.history[s.cursor]!=s.saved && !discard)return s.fail(Error::busy,"Save or explicitly discard the current editing project first");
    return s.launch(Impl::Kind::fontCopy,"import_font",[path](auto& job,std::stop_token stop){const auto sourcePin=model::DirectoryAccess::pinRead(path);job.loaded=std::make_shared<Sf2Project>();job.result=importSf2(path,*job.loaded,stop,[&](unsigned n){job.progress.store(n);});},path);
}
Result SoundFontEditor::inspect(const std::filesystem::path& path,std::optional<std::uint64_t> expected)
{auto& s=*impl_;if(auto r=s.check(expected,true);!r.ok())return r;return s.launch(Impl::Kind::inspect,"inspect",[path](auto& job,std::stop_token stop){const auto sourcePin=model::DirectoryAccess::pinRead(path);job.inspection=inspectSf2(path,stop);job.result=job.inspection.status;},path);}
Result SoundFontEditor::returnToEditing(std::optional<std::uint64_t> expected)
{auto& s=*impl_;if(auto r=s.check(expected,true);!r.ok())return r;if(s.inspection){closePreview();s.inspection.reset();s.inspectedPath.clear();++s.revision;}return {};}
Result SoundFontEditor::preparePreview(model::ObjectId preset,std::optional<std::uint64_t> expected)
{
    auto& s=*impl_;if(auto r=s.check(expected,true);!r.ok())return r;
    if(!s.audio.telemetry().prepared || s.audio.djActive())return s.fail(Error::engineUnavailable,"SoundFont preview needs an active audio engine outside DJ mode");
    if(s.inspection)
    {
        if(!preset || preset>s.inspection->presets.size())return {Error::presetNotFound};const auto bank=s.inspection->presets[preset-1].bank,program=s.inspection->presets[preset-1].program;const auto path=s.inspectedPath;
        s.audio.stopInstrumentPreview();s.audio.setInstrumentPreview({},true);s.previewJob=0;
        return s.launch(Impl::Kind::preview,"preview",[path,bank,program](auto& job,std::stop_token stop){if(stop.stop_requested()){job.result={Sf2Error::cancelled,"Preview cancelled"};return;}const auto sourcePin=model::DirectoryAccess::pinRead(path);const auto loaded=loadSoundFont(path,false);if(!loaded.bank){job.result={Sf2Error::invalidRiff,loaded.error};return;}job.preview=std::make_shared<SoundFontSynth>(loaded.bank,bank,program);if(!job.preview->valid())job.result={Sf2Error::metadata,"Preset is not playable"};});
    }
    const auto found=findId(s.current().presets,preset);if(found==s.current().presets.end())return {Error::presetNotFound};const auto bank=found->bank,program=found->program;const auto root=s.scratch;
    s.audio.stopInstrumentPreview();s.audio.setInstrumentPreview({},true);s.previewJob=0;
    return s.launch(Impl::Kind::preview,"preview",[preset,bank,program,root](auto& job,std::stop_token stop)
    {
        auto p=*job.snapshot;if(!p.archive){std::erase_if(p.presets,[&](const auto& item){return item.id!=preset;});std::set<model::ObjectId> instruments(p.presets[0].instruments.begin(),p.presets[0].instruments.end()),samples;
        std::erase_if(p.instruments,[&](const auto& item){return !instruments.contains(item.id);});for(const auto& i:p.instruments)for(const auto& z:i.zones)if(z.enabled)samples.insert(z.sampleId);std::erase_if(p.samples,[&](const auto& item){return !samples.contains(item.id);});
        p.name="OpenDAW preview";p.author.clear();p.description.clear();p.presets[0].name="Preview";unsigned number=0;for(auto& i:p.instruments)i.name="Instrument "+std::to_string(++number);number=0;for(auto& sample:p.samples)sample.name="Sample "+std::to_string(++number);}
        std::filesystem::create_directories(root);const auto file=root/("preview-"+std::to_string(job.id)+".sf2");struct Cleanup{std::filesystem::path file;bool owned{};~Cleanup(){if(owned){std::error_code ec;std::filesystem::remove(file,ec);}}} cleanup{file};job.result=exportSoundFont(file,p,false,stop);if(!job.result.ok())return;cleanup.owned=true;
        const auto loaded=loadSoundFont(file,false);if(!loaded.bank){job.result={Sf2Error::invalidRiff,loaded.error};return;}if(stop.stop_requested()){job.result={Sf2Error::cancelled,"Preview cancelled"};return;}job.preview=std::make_shared<SoundFontSynth>(loaded.bank,bank,program);if(!job.preview->valid())job.result={Sf2Error::metadata,"Preset is not playable"};
    });
}
bool SoundFontEditor::previewMidi(int status,int first,int second) noexcept
{return status>=0x80 && status<0xf0 && first>=0 && first<=127 && second>=0 && second<=127 && impl_->audio.sendInstrumentPreviewMidi(static_cast<std::uint8_t>(status),static_cast<std::uint8_t>(first),static_cast<std::uint8_t>(second));}
bool SoundFontEditor::captureMidi(bool enabled) noexcept{return impl_->audio.setInstrumentPreviewCapture(enabled);}
void SoundFontEditor::stopPreview() noexcept{impl_->audio.stopInstrumentPreview();}
void SoundFontEditor::closePreview(){impl_->previewJob=0;impl_->audio.setInstrumentPreviewCapture(false);impl_->audio.stopInstrumentPreview();impl_->audio.setInstrumentPreview({});}
void SoundFontEditor::cancel(){if(impl_->job)impl_->job->cancelled.store(true);impl_->worker.request_stop();}
bool SoundFontEditor::poll()
{
    auto& s=*impl_;s.audio.collectInstrumentPreviewGarbage();if(!s.job || !s.job->done.load(std::memory_order_acquire))return false;const auto job=std::move(s.job);s.job.reset();s.lastJob=job->id;
    if(job->cancelled.load() && job->kind!=Impl::Kind::save && job->kind!=Impl::Kind::exportSf2){s.error={Sf2Error::cancelled,"Prepared SoundFont operation discarded after cancellation"};return true;}
    if(!job->result.ok()){s.error=job->result;return true;}if(job->revision!=s.revision){s.error={Sf2Error::metadata,"Editor changed while an operation was prepared"};return true;}
    if(job->commitGuard)
    {bool allowed=false;try{allowed=job->commitGuard(job->loaded?*job->loaded:*job->snapshot);}catch(...){allowed=false;}if(!allowed){s.error={Sf2Error::cancelled,"SoundFont operation no longer satisfies its owner revision or folder policy"};return true;}}
    switch(job->kind)
    {
        case Impl::Kind::import:
        {
            auto p=std::make_shared<Sf2Project>(s.current());p->nextId=std::max(p->nextId,s.nextId);
            if(p->nextId>std::numeric_limits<model::ObjectId>::max()-2-2*job->imported.size())
            {s.error={Sf2Error::limit,"SoundFont object IDs exhausted"};break;}
            model::ObjectId instrument=job->target;if(!instrument && !p->instruments.empty())instrument=p->instruments.front().id;if(!instrument){instrument=p->nextId++;p->instruments.push_back({instrument,"Instrument 1",{}});}const auto target=findId(p->instruments,instrument);
            const auto firstSample=p->nextId;
            for(std::size_t index=0;index<job->imported.size();++index)
            {
                auto sample=std::move(job->imported[index]);sample.id=p->nextId++;
                Sf2Zone zone;zone.id=p->nextId++;zone.sampleId=sample.id;zone.name=sample.name;
                zone.end=sample.pcm->frames;zone.loopStart=8;zone.loopEnd=zone.end-8;
                if(job->firstNote)zone.rootKey=zone.keyLow=zone.keyHigh=*job->firstNote+int(index);
                p->samples.push_back(std::move(sample));target->zones.push_back(std::move(zone));
            }
            if(p->presets.empty()){Sf2Preset preset;preset.id=p->nextId++;preset.name="Preset 1";preset.instruments={instrument};p->presets.push_back(std::move(preset));}
            s.commit(std::move(p),firstSample);break;
        }
        case Impl::Kind::fontCopy:closePreview();s.inspection.reset();s.inspectedPath.clear();s.path.clear();s.savedHash=0;s.commit(job->loaded);break;
        case Impl::Kind::open:closePreview();s.history={job->loaded};s.cursor=0;s.saved=s.history[0];s.nextId=job->loaded->nextId;s.path=job->path;s.savedHash=job->hash;s.inspection.reset();s.inspectedPath.clear();++s.revision;break;
        case Impl::Kind::save:s.saved=job->snapshot;s.path=job->path;s.savedHash=job->hash;break;
        case Impl::Kind::inspect:closePreview();s.inspection=std::move(job->inspection);s.inspectedPath=job->path;++s.revision;break;
        case Impl::Kind::preview:if(s.audio.setInstrumentPreview(job->preview))s.previewJob=job->id;else s.error={Sf2Error::metadata,"Prepared preview could not be published"};break;
        case Impl::Kind::exportSf2:break;
    }
    return true;
}
}
