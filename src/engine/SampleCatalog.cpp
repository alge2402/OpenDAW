#include <opendaw/engine/SampleCatalog.h>
#include <opendaw/model/DirectoryAccess.h>
#include "AudioFileDecoder.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <mutex>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winsqlite/winsqlite3.h>
#else
#include <sqlite3.h>
#endif

namespace opendaw::engine
{
namespace
{
namespace fs=std::filesystem;
std::string utf8(const fs::path& path)
{
    const auto value=path.u8string();
    return {reinterpret_cast<const char*>(value.data()),value.size()};
}
std::string lower(std::string value)
{
    for(auto& c:value)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
bool isLink(const fs::path& path,const fs::file_status& status)
{
#ifdef _WIN32
    const auto attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES || (attributes&FILE_ATTRIBUTE_REPARSE_POINT))return true;
#else
    (void)path;
#endif
    return fs::is_symlink(status);
}
std::string formatFor(const fs::path& path)
{
    const auto extension=lower(utf8(path.extension()));
    if(extension==".wav" || extension==".wave")return "WAV";
    if(extension==".ogg" || extension==".oga")return "OGG";
    if(extension==".aif" || extension==".aiff" || extension==".aifc")return "AIFF";
    if(extension==".flac")return "FLAC";
    if(extension==".mp3")return "MP3";
    return {};
}
std::string categoryFor(std::string_view name)
{
    constexpr std::array keys{
        "kick","clap","snare","hi-hat","hihat","ride","crash","percussion","tom","bass","synth",
        "lead","pad","piano","guitar","strings","brass","woodwinds","choir","vocal","riser","impact","transition","fx"};
    for(const std::string_view category:keys)if(name.find(category)!=name.npos)
        return category=="hihat"?"hi-hat":std::string(category);
    return {};
}
void check(int code)
{
    if(code!=SQLITE_OK && code!=SQLITE_ROW && code!=SQLITE_DONE)throw std::runtime_error("sample_index_io_failed");
}
struct Db
{
    sqlite3* db{};
    Db(const fs::path& path,int mode)
    {
        const auto code=sqlite3_open_v2(utf8(path).c_str(),&db,mode,nullptr);
        if(code!=SQLITE_OK){sqlite3_close(db);check(code);}
    }
    ~Db(){sqlite3_close(db);}
    void run(const char* sql){check(sqlite3_exec(db,sql,nullptr,nullptr,nullptr));}
    Db(const Db&)=delete;
};
struct Statement
{
    sqlite3_stmt* value{};
    Statement(Db& db,const char* sql){check(sqlite3_prepare_v2(db.db,sql,-1,&value,nullptr));}
    ~Statement(){sqlite3_finalize(value);}
    void text(int index,const std::string& text){check(sqlite3_bind_text(value,index,text.c_str(),-1,SQLITE_TRANSIENT));}
    void number(int index,std::int64_t integer){check(sqlite3_bind_int64(value,index,integer));}
    void real(int index,double real){check(sqlite3_bind_double(value,index,real));}
    bool next(){const auto code=sqlite3_step(value);check(code);return code==SQLITE_ROW;}
    void commit(){(void)next();check(sqlite3_reset(value));}
    std::int64_t number(int index) const{return sqlite3_column_int64(value,index);}
    std::string text(int index) const
    {
        const auto* text=sqlite3_column_text(value,index);
        return text?reinterpret_cast<const char*>(text):"";
    }
    std::optional<double> real(int index) const
    {if(sqlite3_column_type(value,index)==SQLITE_NULL)return {};return sqlite3_column_double(value,index);}
    Statement(const Statement&)=delete;
};
CatalogSample row(const Statement& s,const fs::path& root)
{
    CatalogSample result;
    result.id=s.number(0);result.path=root/fs::u8path(s.text(1));result.name=s.text(2);
    result.format=s.text(3);result.category=s.text(4);result.bytes=s.number(5);result.modified=s.number(6);
    result.previewFile=s.number(7)!=0;result.frames=s.number(8);result.rate=static_cast<unsigned>(s.number(9));
    result.channels=static_cast<unsigned>(s.number(10));result.bits=static_cast<unsigned>(s.number(11));
    result.peak=s.real(12);result.rms=s.real(13);return result;
}
constexpr auto fields="id, relative, name, format, category, bytes, modified, preview, frames, rate, channels, bits, peak, rms";
}

struct SampleCatalog::Impl
{
    fs::path path;
    mutable std::mutex mutex;
    SampleCatalogStatus status;
    std::jthread worker;
    explicit Impl(fs::path p):path(std::move(p))
    {
        fs::create_directories(path.parent_path());
        Db db(path,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE);
        db.run("PRAGMA journal_mode=WAL");
        db.run("CREATE TABLE IF NOT EXISTS samples(id INTEGER PRIMARY KEY, library TEXT NOT NULL,"
            "relative TEXT NOT NULL, name TEXT NOT NULL, format TEXT NOT NULL, category TEXT NOT NULL,"
            "bytes INTEGER NOT NULL, modified INTEGER NOT NULL, preview INTEGER NOT NULL, seen INTEGER NOT NULL,"
            "frames INTEGER DEFAULT 0, rate INTEGER DEFAULT 0, channels INTEGER DEFAULT 0, bits INTEGER DEFAULT 0,"
            "peak REAL, rms REAL, UNIQUE(library,relative))");
        db.run("CREATE INDEX IF NOT EXISTS sample_name ON samples(library, name COLLATE NOCASE, id)");
    }
    void progress(std::uint64_t visited,std::uint64_t entries)
    {
        std::lock_guard lock(mutex);status.visited=visited;status.entries=entries;
    }
    template<class Work>
    std::uint64_t start(Work work)
    {
        std::lock_guard lock(mutex);
        if(status.state=="running")return 0;
        const auto operation=status.operation+1;
        status={operation,0,0,"running",{}};
        worker=std::jthread([this,work=std::move(work)](std::stop_token stop)
        {
            std::string error;
            try{work(stop);}
            catch(const std::filesystem::filesystem_error&){error="sample_index_filesystem_failed";}
            catch(const std::exception& e){error=e.what();}
            catch(...){error="sample_index_failed";}
            std::lock_guard finished(mutex);
            status.state=stop.stop_requested()?"cancelled":error.empty()?"completed":"failed";
            status.error=std::move(error);
        });
        return operation;
    }
};

SampleCatalog::SampleCatalog(const fs::path& database):impl_(std::make_unique<Impl>(database)){}
SampleCatalog::~SampleCatalog()=default;
SampleCatalogStatus SampleCatalog::status() const {std::lock_guard lock(impl_->mutex);return impl_->status;}
void SampleCatalog::cancel(){impl_->worker.request_stop();}
std::uint64_t SampleCatalog::scan(fs::path root,std::shared_ptr<model::DirectoryAccess> access)
{
    return impl_->start([p=impl_.get(),root=std::move(root),access=std::move(access)](std::stop_token stop)
    {
        if(!access || !access->allows(root,true))throw std::runtime_error("sample_library_access_revoked");
        Db db(p->path,SQLITE_OPEN_READWRITE);
        using Clock=std::chrono::system_clock;
        const auto generation=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
        const auto library=utf8(root);
        Statement update(db,"INSERT INTO samples(library,relative,name,format,category,bytes,modified,preview,seen)"
            " VALUES(?,?,?,?,?,?,?,?,?) ON CONFLICT(library,relative) DO UPDATE SET seen=excluded.seen,"
            " bytes=excluded.bytes, modified=excluded.modified,"
            " frames=CASE WHEN samples.bytes=excluded.bytes AND samples.modified=excluded.modified THEN samples.frames ELSE 0 END,"
            " rate=CASE WHEN samples.bytes=excluded.bytes AND samples.modified=excluded.modified THEN samples.rate ELSE 0 END,"
            " channels=CASE WHEN samples.bytes=excluded.bytes AND samples.modified=excluded.modified THEN samples.channels ELSE 0 END,"
            " bits=CASE WHEN samples.bytes=excluded.bytes AND samples.modified=excluded.modified THEN samples.bits ELSE 0 END,"
            " peak=CASE WHEN samples.bytes=excluded.bytes AND samples.modified=excluded.modified THEN samples.peak END,"
            " rms=CASE WHEN samples.bytes=excluded.bytes AND samples.modified=excluded.modified THEN samples.rms END");
        std::uint64_t visited{},entries{};
        bool incomplete=false;
        std::error_code error;
        fs::recursive_directory_iterator cursor(root,fs::directory_options::none,error),end;
        if(error)throw std::runtime_error("sample_library_unreadable");
        db.run("BEGIN");
        for(;cursor!=end && !stop.stop_requested() && access->active();)
        {
            const auto path=cursor->path();
            const auto attributes=cursor->symlink_status(error);
            ++visited;
            if(error || isLink(path,attributes))cursor.disable_recursion_pending();
            else if(fs::is_directory(attributes))
            {
                if(!access->allows(path,true)){incomplete=true;cursor.disable_recursion_pending();}
            }
            else if(fs::is_regular_file(attributes))
            {
                const auto format=formatFor(path);
                const auto relative=utf8(path.lexically_relative(root));
                if(!format.empty() && relative.size()<=4096)
                {
                    const auto stamp=cursor->last_write_time(error);
                    if(!error)
                    {
                        const auto size=cursor->file_size(error);
                        if(!error && size>0 && size<=(1ull<<40))
                        {
                            const auto name=utf8(path.filename());
                            const auto searchName=lower(name);
                            const auto searchablePath=lower(relative);
                            update.text(1,library);update.text(2,relative);update.text(3,name);update.text(4,format);
                            update.text(5,categoryFor(searchName));update.number(6,size);
                            update.number(7,stamp.time_since_epoch().count());
                            update.number(8,format=="OGG" && searchablePath.find(".previews")!=std::string::npos);
                            update.number(9,generation);update.commit();++entries;
                        }
                    }
                }
            }
            if(error){incomplete=true;error.clear();}
            if(visited%512==0){db.run("COMMIT");p->progress(visited,entries);db.run("BEGIN");}
            cursor.increment(error);
            if(error){incomplete=true;break;}
        }
        if(!stop.stop_requested() && access->active() && !incomplete)
        {
            Statement remove(db,"DELETE FROM samples WHERE library=? AND seen<>?");
            remove.text(1,library);remove.number(2,generation);remove.commit();
        }
        db.run("COMMIT");p->progress(visited,entries);
        if(!access->active())throw std::runtime_error("sample_library_access_revoked");
        if(incomplete)throw std::runtime_error("sample_scan_incomplete");
    });
}
std::uint64_t SampleCatalog::analyze(const CatalogSample& sample,fs::path root,std::shared_ptr<model::DirectoryAccess> access)
{
    return impl_->start([p=impl_.get(),sample,root=std::move(root),access=std::move(access)](std::stop_token stop)
    {
        if(!access || !access->allows(sample.path))throw std::runtime_error("sample_library_access_revoked");
        model::DirectoryAccess::Scope scope(access);
        const auto decoder=openAudioFile(sample.path,stop);
        if(!decoder.decoder)throw std::runtime_error("sample_decode_failed");
        const auto& info=decoder.decoder->info;
        if(info.frames>std::uint64_t(info.sampleRate)*600)throw std::runtime_error("sample_analysis_duration_limit");
        std::array<float,16384> buffer{};
        double energy{},peak{};
        for(std::uint64_t start=0;start<info.frames && !stop.stop_requested();)
        {
            const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(8192,info.frames-start));
            if(!decoder.decoder->read(start,count,buffer.data(),stop))throw std::runtime_error("sample_decode_failed");
            for(std::size_t i=0;i<count*info.channels;++i)
            {
                const double value=buffer[i];
                energy+=value*value;peak=std::max(peak,std::abs(value));
            }
            start+=count;p->progress(start,info.frames);
        }
        if(stop.stop_requested())return;
        const auto stamp=fs::last_write_time(sample.path).time_since_epoch().count();
        if(!access->active() || stamp!=sample.modified || info.fileBytes!=sample.bytes)
            throw std::runtime_error("sample_changed_rescan_required");
        Db db(p->path,SQLITE_OPEN_READWRITE);
        Statement update(db,"UPDATE samples SET frames=?,rate=?,channels=?,bits=?,peak=?,rms=? WHERE library=? AND id=? AND modified=?");
        update.number(1,info.frames);update.number(2,info.sampleRate);update.number(3,info.channels);update.number(4,info.bits);
        update.real(5,peak);update.real(6,std::sqrt(energy/double(info.frames*info.channels)));
        update.text(7,utf8(root));update.number(8,sample.id);update.number(9,sample.modified);update.commit();
    });
}
std::vector<CatalogSample> SampleCatalog::search(const fs::path& root,const std::string& query,
    const std::string& format,const std::string& category,unsigned offset,unsigned limit) const
{
    Db db(impl_->path,SQLITE_OPEN_READONLY);
    const auto sql=std::string("SELECT ")+fields+" FROM samples WHERE library=?"
        " AND (?='' OR instr(lower(relative),lower(?))>0) AND (?='' OR format=? COLLATE NOCASE)"
        " AND (?='' OR category=? COLLATE NOCASE) ORDER BY name COLLATE NOCASE,id LIMIT ? OFFSET ?";
    Statement result(db,sql.c_str());
    result.text(1,utf8(root));result.text(2,query);result.text(3,query);result.text(4,format);result.text(5,format);
    result.text(6,category);result.text(7,category);result.number(8,std::min(limit,129u));result.number(9,offset);
    std::vector<CatalogSample> samples;
    while(result.next())samples.push_back(row(result,root));
    return samples;
}
std::optional<CatalogSample> SampleCatalog::get(const fs::path& root,std::uint64_t id) const
{
    Db db(impl_->path,SQLITE_OPEN_READONLY);
    const auto sql=std::string("SELECT ")+fields+" FROM samples WHERE library=? AND id=?";
    Statement result(db,sql.c_str());result.text(1,utf8(root));result.number(2,id);
    if(!result.next())return {};
    return row(result,root);
}
}
