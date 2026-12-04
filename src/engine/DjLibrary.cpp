#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/engine/DjLibrary.h>
#include <opendaw/AtomicSharedPtr.h>
#include "AudioFileDecoder.h"
#include "AudioTags.h"
#include "DjTrackStore.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cwctype>
#include <mutex>
#include <set>
#include <stop_token>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace opendaw::engine
{
namespace
{
bool reparse(const std::filesystem::path& path)
{
#ifdef _WIN32
    const auto flags=GetFileAttributesW(path.c_str());return flags==INVALID_FILE_ATTRIBUTES || (flags&FILE_ATTRIBUTE_REPARSE_POINT)!=0;
#else
    std::error_code error;return std::filesystem::is_symlink(path,error) || bool(error);
#endif
}
std::string utf8(const std::filesystem::path& path){const auto text=path.u8string();return {reinterpret_cast<const char*>(text.data()),text.size()};}
struct PathLess
{
    bool operator()(const std::filesystem::path& a,const std::filesystem::path& b) const
    {
#ifdef _WIN32
        return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;
#else
        return a<b;
#endif
    }
};
std::uint64_t rowId(const std::filesystem::path& path)
{
    auto text=path.native();
#ifdef _WIN32
    for(auto& c:text)c=static_cast<std::filesystem::path::value_type>(std::towlower(c));
#endif
    std::uint64_t value=14695981039346656037ull;for(const auto c:text){value^=std::uint64_t(c);value*=1099511628211ull;}return value?value:1;
}
}
struct DjLibrary::Impl
{
    mutable std::mutex control;std::vector<std::filesystem::path> roots;std::filesystem::path cache;
    std::atomic<std::uint64_t> serial{1},cancelledSerial{};std::atomic<bool> stopped{};std::stop_source cancel;
    opendaw::AtomicSharedPtr<const DjLibrarySnapshot> published;std::jthread worker;
    Impl(){published.store(std::make_shared<DjLibrarySnapshot>());}
    std::shared_ptr<model::DirectoryAccess> access;
    void request(){access=model::DirectoryAccess::current();cancel.request_stop();++serial;auto pending=std::make_shared<DjLibrarySnapshot>();pending->roots=roots;pending->revision=serial.load();pending->scanning=!roots.empty();published.store(std::move(pending));}
    void run(std::stop_token stop)
    {
        std::uint64_t seen=0;
        while(!stop.stop_requested())
        {
            const auto wanted=serial.load();if(seen==wanted){std::this_thread::sleep_for(std::chrono::milliseconds(10));continue;}seen=wanted;
            std::shared_ptr<model::DirectoryAccess> externalAccess;std::vector<std::filesystem::path> folders;std::filesystem::path trackCache;std::stop_source job;
            {std::lock_guard lock(control);if(wanted!=serial.load())continue;folders=roots;externalAccess=access;trackCache=cache;cancel=job;if(cancelledSerial.load()==wanted)job.request_stop();}
            model::DirectoryAccess::Scope scope(externalAccess);
            std::stop_callback stopping(stop,[job]()mutable{job.request_stop();});auto result=std::make_shared<DjLibrarySnapshot>();result->roots=folders;result->revision=wanted;result->scanning=!folders.empty();
            const auto publish=[&]{if(wanted==serial.load() && !stop.stop_requested())published.store(std::make_shared<DjLibrarySnapshot>(*result));};publish();
            try
            {
                std::set<std::filesystem::path,PathLess> paths;std::set<std::uint64_t> ids;std::size_t bytes=0;bool budgetReached=false;auto lastPublish=std::chrono::steady_clock::now();
                for(const auto& folder:folders)
                {
                    if(job.stop_requested() || budgetReached || externalAccess && !externalAccess->active())break;
                    if(externalAccess && !externalAccess->allows(folder,true)){++result->unreadable;continue;}std::error_code ec;
                    std::filesystem::recursive_directory_iterator it(folder,std::filesystem::directory_options::skip_permission_denied,ec),end;
                    if(ec){++result->unreadable;continue;}
                    while(it!=end && !job.stop_requested() && !budgetReached)
                    {
                        if(++result->visited>maxVisited){result->limited=budgetReached=true;break;}
                        const auto path=it->path();
                        if(reparse(path) || externalAccess && !externalAccess->allows(path,true)){it.disable_recursion_pending();it.increment(ec);if(ec){++result->unreadable;ec.clear();}continue;}
                        const bool directory=it->is_directory(ec);if(directory && it.depth()>=int(maxDepth)){result->limited=true;it.disable_recursion_pending();}
                        if(!directory && it->is_regular_file(ec))
                        {
                            auto extension=path.extension().wstring();std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t c){return std::towlower(c);});
                            if((extension==L".wav" || extension==L".flac" || extension==L".mp3") && utf8(path).size()<=4096 && paths.insert(path).second)
                            {
                                auto opened=openAudioFile(path,job.get_token());
                                if(!opened.decoder)++result->unreadable;
                                else
                                {
                                    const auto tags=readAudioTags(path,job.get_token());if(job.stop_requested())break;
                                    DjLibraryRow row;row.path=path;row.id=rowId(path);while(!ids.insert(row.id).second)++row.id;
                                    row.title=tags.title.empty()?utf8(path.stem()):tags.title;row.artist=tags.artist;row.album=tags.album;row.genre=tags.genre;row.year=tags.year;row.comment=tags.comment;row.key=tags.key;row.bpm=tags.bpm;row.taggedBpm=row.bpm>0;row.taggedKey=!row.key.empty();
                                    row.format=opened.decoder->info.format;row.duration=double(opened.decoder->info.frames)/opened.decoder->info.sampleRate;
                                    if(!trackCache.empty())
                                    {
                                        DjTrack track;track.path=path;track.frames=opened.decoder->info.frames;track.fileBytes=opened.decoder->info.fileBytes;track.sampleRate=opened.decoder->info.sampleRate;track.duration=row.duration;
                                        const auto stamp=std::filesystem::last_write_time(path,ec);if(!ec)track.modifiedStamp=stamp.time_since_epoch().count();
                                        if(const auto summary=readDjTempoSummary(trackCache,track);summary && summary->bpm>0){row.bpm=summary->bpm;row.confidence=summary->confidence;row.manualBpm=summary->manual;row.uncertain=summary->uncertain;row.taggedBpm=false;}
                                    }
                                    const auto cost=sizeof(row)+utf8(path).size()*2+row.title.size()+row.artist.size()+row.album.size()+row.key.size()+row.format.size()+row.genre.size()+row.year.size()+row.comment.size();
                                    if(result->rows.size()>=maxRows || cost>64*1024*1024-bytes){result->limited=budgetReached=true;break;}bytes+=cost;result->rows.push_back(std::move(row));
                                    const auto now=std::chrono::steady_clock::now();if(now-lastPublish>=std::chrono::milliseconds(250)){publish();lastPublish=now;}
                                }
                            }
                        }
                        it.increment(ec);if(ec){++result->unreadable;ec.clear();}
                    }
                }
                result->cancelled=job.stop_requested();result->scanning=false;publish();
            }
            catch(...){result->scanning=false;result->error="library_scan_failed";publish();}
        }
    }
};
DjLibrary::DjLibrary():impl_(std::make_unique<Impl>()){impl_->worker=std::jthread([this](std::stop_token stop){impl_->run(stop);});}
DjLibrary::~DjLibrary(){shutdown();}
std::vector<std::filesystem::path> DjLibrary::roots() const{std::lock_guard lock(impl_->control);return impl_->roots;}
void DjLibrary::shutdown(){if(impl_->stopped.exchange(true))return;impl_->worker.request_stop();cancel();if(impl_->worker.joinable())impl_->worker.join();}
void DjLibrary::cancel(){std::lock_guard lock(impl_->control);impl_->cancelledSerial=impl_->serial.load();impl_->cancel.request_stop();}
bool DjLibrary::setRoots(std::vector<std::filesystem::path> roots,bool allowMissing)
{
    if(roots.size()>maxRoots || impl_->stopped.load())return false;std::vector<std::filesystem::path> normalized;
    for(const auto& root:roots)
    {
        if(!root.is_absolute() || root.native().find(std::filesystem::path::value_type{})!=std::filesystem::path::string_type::npos || utf8(root).size()>4096)return false;
        std::error_code ec;auto canonical=std::filesystem::weakly_canonical(root,ec);if(ec && allowMissing){canonical=root.lexically_normal();ec.clear();}if(ec || (!allowMissing && !std::filesystem::is_directory(canonical,ec)) || ec)return false;
        if(std::none_of(normalized.begin(),normalized.end(),[&](const auto& existing){return !PathLess{}(existing,canonical) && !PathLess{}(canonical,existing);}))normalized.push_back(std::move(canonical));
    }
    bool changed=false;{std::lock_guard lock(impl_->control);changed=impl_->roots!=normalized;impl_->roots=std::move(normalized);impl_->request();}if(changed && onRootsChanged)onRootsChanged();return true;
}
bool DjLibrary::addRoot(const std::filesystem::path& root){std::vector<std::filesystem::path> roots;{std::lock_guard lock(impl_->control);roots=impl_->roots;}roots.push_back(root);return setRoots(std::move(roots));}
bool DjLibrary::removeRoot(unsigned index){std::vector<std::filesystem::path> roots;{std::lock_guard lock(impl_->control);roots=impl_->roots;}if(index>=roots.size())return false;roots.erase(roots.begin()+index);return setRoots(std::move(roots),true);}
void DjLibrary::rescan(){if(!impl_->stopped.load()){std::lock_guard lock(impl_->control);impl_->request();}}
void DjLibrary::setTrackCacheDirectory(const std::filesystem::path& path){std::lock_guard lock(impl_->control);if(impl_->cache!=path){impl_->cache=path;impl_->request();}}
std::shared_ptr<const DjLibrarySnapshot> DjLibrary::snapshot() const{return impl_->published.load();}
}
