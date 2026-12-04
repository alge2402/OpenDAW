#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/engine/DjAutomix.h>
#include <opendaw/engine/DjPlaylistFile.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <chrono>
#include <map>
#include <limits>
#include <algorithm>
namespace opendaw::engine
{
struct DjWorkspace::Impl
{
    struct Job
    {
        std::uint64_t id{},dataRevision{};DjJobKind kind{};std::filesystem::path path,source;
        bool overwrite{},ok{},done{};std::string error;std::optional<DjSessionData> session;
        AudioExportOptions options;std::stop_source cancel;std::shared_ptr<model::DirectoryAccess> access;
        std::function<bool(const DjSessionData&,std::string&)> validate;
        std::optional<DjPlaylist> playlist;std::uint64_t playlistId{},fileFingerprint{};bool playlistAssociationLost{};
        std::optional<std::uint64_t> expectedFingerprint;
        std::function<bool(const DjPlaylist&,std::string&)> validatePlaylist;
    };
    DjEngine& engine;DjLibrary library;DjCollections collections;std::vector<DjCollections> undo,redo;std::unique_ptr<DjAutomixController> automix;std::jthread worker;
    mutable std::mutex control;std::shared_ptr<Job> request,current;
    DjWorkspaceStatus state;std::atomic<double> progress{};bool stopped{};
    std::uint64_t nextId{},savedRevision{};std::vector<std::filesystem::path> savedRoots;
    struct PlaylistCheckpoint{std::filesystem::path path;DjPlaylist playlist;std::uint64_t fingerprint{};};
    std::map<std::uint64_t,PlaylistCheckpoint> playlistFiles;
    void trimPlaylistFiles(){const auto absent=[&](std::uint64_t id){return std::none_of(collections.playlists.begin(),collections.playlists.end(),[&](const auto& playlist){return playlist.id==id;});};std::erase_if(playlistFiles,[&](const auto& entry){return absent(entry.first);});if(current && current->kind==DjJobKind::savePlaylist && absent(current->playlistId))current->playlistAssociationLost=true;}
    explicit Impl(DjEngine& e):engine(e),savedRevision(e.dataRevision()){}
    bool begin(std::shared_ptr<Job> job)
    {
        std::lock_guard lock(control);if(stopped || current)return false;job->access=model::DirectoryAccess::current();job->id=++nextId;current=request=std::move(job);progress=0;state.job=current->id;state.kind=current->kind;state.phase=DjJobPhase::running;state.jobPath=current->path;state.playlistId=current->playlistId;state.error.clear();return true;
    }
    void run(std::stop_token stop)
    {
        while(!stop.stop_requested())
        {
            std::shared_ptr<Job> job;{std::lock_guard lock(control);job=std::move(request);}
            if(!job){std::this_thread::sleep_for(std::chrono::milliseconds(5));continue;}
            model::DirectoryAccess::Scope access(job->access);
            try
            {
                model::DirectoryAccess::require(job->path);
                if(job->cancel.stop_requested())job->error="dj_job_cancelled";
                else if(job->kind==DjJobKind::save)job->ok=writeDjSession(job->path,*job->session,job->overwrite,job->error,job->cancel.get_token());
                else if(job->kind==DjJobKind::open){const auto pin=model::DirectoryAccess::pinRead(job->path);job->session=readDjSession(job->path,job->error);job->ok=job->session.has_value();}
                else if(job->kind==DjJobKind::savePlaylist)job->ok=writeDjPlaylistFile(job->path,*job->playlist,job->overwrite,job->error,job->cancel.get_token(),job->expectedFingerprint,&job->fileFingerprint);
                else if(job->kind==DjJobKind::openPlaylist){const auto pin=model::DirectoryAccess::pinRead(job->path);job->playlist=readDjPlaylistFile(job->path,job->error,job->cancel.get_token(),&job->fileFingerprint);job->ok=job->playlist.has_value();}
                else {const auto result=exportDjMix(job->source,job->options,job->cancel.get_token(),[this](double p){progress=p;});job->ok=result.ok;job->error=result.message;}
            }catch(...){job->error="dj_job_failed";job->ok=false;}
            {std::lock_guard lock(control);job->done=true;}
        }
    }
};
DjWorkspace::DjWorkspace(DjEngine& engine):impl_(std::make_unique<Impl>(engine)){impl_->automix=std::make_unique<DjAutomixController>(engine,*this);impl_->library.onRootsChanged=[this]{impl_->engine.settingsChanged();};impl_->worker=std::jthread([this](std::stop_token stop){impl_->run(stop);});}
DjWorkspace::~DjWorkspace(){shutdown();}
void DjWorkspace::shutdown()
{ {std::lock_guard lock(impl_->control);if(impl_->stopped)return;impl_->stopped=true;if(impl_->current)impl_->current->cancel.request_stop();}impl_->automix->shutdown();impl_->worker.request_stop();if(impl_->worker.joinable())impl_->worker.join();impl_->library.shutdown();}
void DjWorkspace::cancel(){std::lock_guard lock(impl_->control);if(impl_->current){impl_->current->cancel.request_stop();impl_->current->validate={};impl_->current->validatePlaylist={};}}
DjLibrary& DjWorkspace::library() noexcept{return impl_->library;}
DjAutomixController& DjWorkspace::automix() noexcept{return *impl_->automix;}
const DjCollections& DjWorkspace::collections() const noexcept{return impl_->collections;}
bool DjWorkspace::editCollections(const std::function<bool(DjCollections&)>& edit)
{
    if(impl_->stopped)return false;auto next=impl_->collections;std::string error;
    if(!edit(next) || !validateDjCollections(next,error))return false;if(next==impl_->collections)return true;
    if(impl_->undo.size()>=32)impl_->undo.erase(impl_->undo.begin());impl_->undo.push_back(impl_->collections);impl_->redo.clear();impl_->collections=std::move(next);impl_->trimPlaylistFiles();impl_->engine.settingsChanged();return true;
}
bool DjWorkspace::undoCollections(const std::function<bool(const DjCollections&)>& validate)
{if(impl_->undo.empty() || validate && !validate(impl_->undo.back()))return false;impl_->redo.push_back(impl_->collections);impl_->collections=std::move(impl_->undo.back());impl_->undo.pop_back();impl_->trimPlaylistFiles();impl_->engine.settingsChanged();return true;}
bool DjWorkspace::redoCollections(const std::function<bool(const DjCollections&)>& validate)
{if(impl_->redo.empty() || validate && !validate(impl_->redo.back()))return false;impl_->undo.push_back(impl_->collections);impl_->collections=std::move(impl_->redo.back());impl_->redo.pop_back();impl_->trimPlaylistFiles();impl_->engine.settingsChanged();return true;}
DjWorkspaceStatus DjWorkspace::status() const
{std::lock_guard lock(impl_->control);auto state=impl_->state;state.progress=impl_->progress.load();state.dirty=impl_->engine.dataRevision()!=impl_->savedRevision || impl_->library.roots()!=impl_->savedRoots;return state;}
bool DjWorkspace::save(const std::filesystem::path& file,bool overwrite)
{
    {std::lock_guard lock(impl_->control);if(impl_->stopped || impl_->current)return false;}
    auto job=std::make_shared<Impl::Job>();job->kind=DjJobKind::save;job->path=file;job->overwrite=overwrite;job->dataRevision=impl_->engine.dataRevision();DjSessionData session;
    if(!impl_->engine.captureSession(session,job->error)){std::lock_guard lock(impl_->control);impl_->state.error=job->error;impl_->state.phase=DjJobPhase::failed;return false;}session.libraryRoots=impl_->library.roots();session.collections=impl_->collections;job->session=std::move(session);return impl_->begin(std::move(job));
}
bool DjWorkspace::open(const std::filesystem::path& file,std::function<bool(const DjSessionData&,std::string&)> validate)
{auto job=std::make_shared<Impl::Job>();job->kind=DjJobKind::open;job->path=file;job->dataRevision=impl_->engine.dataRevision();job->validate=std::move(validate);return impl_->begin(std::move(job));}
bool DjWorkspace::exportMix(const std::filesystem::path& source,const AudioExportOptions& options)
{auto job=std::make_shared<Impl::Job>();job->kind=DjJobKind::exportMix;job->source=source;job->path=options.path;job->options=options;return impl_->begin(std::move(job));}
DjPlaylistFileStatus DjWorkspace::playlistFileStatus(std::uint64_t id) const
{
    DjPlaylistFileStatus state;state.playlistId=id;const auto current=std::find_if(impl_->collections.playlists.begin(),impl_->collections.playlists.end(),[&](const auto& playlist){return playlist.id==id;});
    if(const auto saved=impl_->playlistFiles.find(id);saved!=impl_->playlistFiles.end())
    {state.path=saved->second.path;state.dirty=current==impl_->collections.playlists.end() || *current!=saved->second.playlist;}
    return state;
}
bool DjWorkspace::savePlaylist(std::uint64_t id,const std::filesystem::path& path,bool overwrite)
{
    {std::lock_guard lock(impl_->control);if(impl_->stopped || impl_->current)return false;}
    const auto playlist=std::find_if(impl_->collections.playlists.begin(),impl_->collections.playlists.end(),[&](const auto& entry){return entry.id==id;});
    if(playlist==impl_->collections.playlists.end())return false;
    auto job=std::make_shared<Impl::Job>();job->kind=DjJobKind::savePlaylist;job->playlistId=id;job->playlist=*playlist;job->overwrite=overwrite;job->path=path;
    if(const auto saved=impl_->playlistFiles.find(id);saved!=impl_->playlistFiles.end())
    {
        if(job->path.empty())job->path=saved->second.path;
        if(job->path.lexically_normal()==saved->second.path.lexically_normal())job->expectedFingerprint=saved->second.fingerprint;
    }
    if(job->path.empty()){std::lock_guard lock(impl_->control);impl_->state.kind=DjJobKind::savePlaylist;impl_->state.phase=DjJobPhase::failed;impl_->state.error="dj_playlist_no_path";impl_->state.playlistId=id;return false;}
    return impl_->begin(std::move(job));
}
bool DjWorkspace::openPlaylist(const std::filesystem::path& path,std::function<bool(const DjPlaylist&,std::string&)> validate)
{
    auto job=std::make_shared<Impl::Job>();job->kind=DjJobKind::openPlaylist;job->path=path;job->dataRevision=impl_->engine.dataRevision();job->validatePlaylist=std::move(validate);return impl_->begin(std::move(job));
}
bool DjWorkspace::queuePlaylist(std::uint64_t id)
{
    const auto phase=impl_->automix->status().phase;
    if(phase!=DjAutomixPhase::stopped && phase!=DjAutomixPhase::complete && phase!=DjAutomixPhase::failed)return false;
    return editCollections([&](auto& collections)
    {
        const auto playlist=std::find_if(collections.playlists.begin(),collections.playlists.end(),[&](const auto& entry){return entry.id==id;});
        if(playlist==collections.playlists.end() || playlist->tracks.empty())return false;
        collections.queue.clear();auto next=nextDjCollectionId(collections);
        if(next>=std::numeric_limits<std::uint64_t>::max()-playlist->tracks.size())return false;
        for(auto entry:playlist->tracks){entry.id=next++;collections.queue.push_back(std::move(entry));}
        collections.queueCursor=0;collections.activePlaylist=id;return true;
    });
}
void DjWorkspace::tick()
{
    impl_->automix->tick();
    std::shared_ptr<Impl::Job> job;{std::lock_guard lock(impl_->control);if(!impl_->current || !impl_->current->done)return;job=impl_->current;}
    // A successful atomic publication is already committed; a later cancel
    // cannot undo it or truthfully report that no file was saved.
    const bool cancelled=job->cancel.stop_requested() && (job->kind==DjJobKind::open || job->kind==DjJobKind::openPlaylist || !job->ok);
    if(!cancelled && job->ok && job->kind==DjJobKind::open)
    {
        if(impl_->engine.dataRevision()!=job->dataRevision){job->ok=false;job->error="dj_session_changed_during_load";}
        if(job->ok && job->validate && !job->validate(*job->session,job->error))job->ok=false;
        if(job->ok)job->ok=impl_->engine.restoreSession(*job->session,job->error);
        if(job->ok){impl_->collections=job->session->collections;impl_->playlistFiles.clear();impl_->undo.clear();impl_->redo.clear();impl_->automix->sessionRestored();impl_->library.setRoots(job->session->libraryRoots,true);job->session->libraryRoots=impl_->library.roots();job->dataRevision=impl_->engine.dataRevision();}
    }
    if(!cancelled && job->ok && job->kind==DjJobKind::openPlaylist)
    {
        if(impl_->engine.dataRevision()!=job->dataRevision){job->ok=false;job->error="dj_playlist_changed_during_load";}
        if(job->ok && job->validatePlaylist && !job->validatePlaylist(*job->playlist,job->error))job->ok=false;
        if(job->ok && impl_->engine.dataRevision()!=job->dataRevision){job->ok=false;job->error="dj_playlist_changed_during_load";}
        if(job->ok)
        {
            job->ok=editCollections([&](auto& collections)
            {
                if(collections.playlists.size()>=DjCollections::maxPlaylists)return false;
                auto playlist=*job->playlist;auto id=nextDjCollectionId(collections);
                if(id>=std::numeric_limits<std::uint64_t>::max()-playlist.tracks.size()-1)return false;
                playlist.id=id++;for(auto& entry:playlist.tracks)entry.id=id++;
                collections.activePlaylist=playlist.id;job->playlistId=playlist.id;job->playlist=playlist;collections.playlists.push_back(std::move(playlist));return true;
            });
            if(!job->ok)job->error="dj_playlist_limit";
        }
    }
    if(!cancelled && job->ok && (job->kind==DjJobKind::openPlaylist || job->kind==DjJobKind::savePlaylist))
    {
        if(!job->playlistAssociationLost && std::any_of(impl_->collections.playlists.begin(),impl_->collections.playlists.end(),[&](const auto& playlist){return playlist.id==job->playlistId;}))
            impl_->playlistFiles[job->playlistId]={job->path,*job->playlist,job->fileFingerprint};
    }
    std::lock_guard lock(impl_->control);impl_->state.phase=cancelled?DjJobPhase::cancelled:job->ok?DjJobPhase::complete:DjJobPhase::failed;impl_->state.error=job->error;
    impl_->state.playlistId=job->playlistId;
    if(!cancelled && job->ok && (job->kind==DjJobKind::open || job->kind==DjJobKind::save)){impl_->state.sessionPath=job->path;impl_->savedRevision=job->dataRevision;impl_->savedRoots=job->session->libraryRoots;}
    if(job->ok)impl_->progress=1;impl_->current.reset();
}
}
