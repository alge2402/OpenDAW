#include <opendaw/model/DirectoryAccess.h>
#include <algorithm>
#include <stdexcept>
#include <cwctype>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winternl.h>
#elif defined(__linux__) || defined(__APPLE__)
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace opendaw::model
{
namespace
{
thread_local std::shared_ptr<DirectoryAccess> scopedAccess;
#ifdef _WIN32
HANDLE lockDirectoryContents(HANDLE directory)
{
    // A locked, delete-on-close entry keeps the directory nonempty. Windows
    // refuses FSCTL_SET_REPARSE_POINT on nonempty directories. Use a relative
    // native open so a concurrent name change cannot redirect marker creation.
    using Create=NTSTATUS(NTAPI*)(PHANDLE,ACCESS_MASK,POBJECT_ATTRIBUTES,PIO_STATUS_BLOCK,PLARGE_INTEGER,ULONG,ULONG,ULONG,ULONG,PVOID,ULONG);
    const auto create=reinterpret_cast<Create>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtCreateFile"));
    if(!create)return INVALID_HANDLE_VALUE;
    static std::atomic<unsigned long> sequence{};
    auto name=L".opendaw-mcp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(sequence.fetch_add(1))+L".lock";
    UNICODE_STRING text{};text.Buffer=name.data();text.Length=static_cast<USHORT>(name.size()*sizeof(wchar_t));text.MaximumLength=text.Length;
    OBJECT_ATTRIBUTES attributes{};attributes.Length=sizeof(attributes);attributes.RootDirectory=directory;attributes.ObjectName=&text;attributes.Attributes=0x40; // OBJ_CASE_INSENSITIVE
    IO_STATUS_BLOCK status{};HANDLE file{};
    const auto result=create(&file,GENERIC_WRITE|DELETE|SYNCHRONIZE,&attributes,&status,nullptr,
        FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_TEMPORARY,FILE_SHARE_READ,2,0x40|0x1000|0x20,nullptr,0); // CREATE, NON_DIRECTORY, DELETE_ON_CLOSE, SYNCHRONOUS
    return result>=0?file:INVALID_HANDLE_VALUE;
}
bool expectedDirectory(HANDLE handle,const std::filesystem::path& path)
{
    std::vector<wchar_t> name(32768);const auto size=GetFinalPathNameByHandleW(handle,name.data(),DWORD(name.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    if(!size || size>=name.size())return false;
    std::wstring final(name.data(),size);if(final.starts_with(L"\\\\?\\"))final.erase(0,4);
    auto actual=std::filesystem::path(final).lexically_normal(),expected=path.lexically_normal();
    if(actual!=actual.root_path() && actual.filename().empty())actual=actual.parent_path();
    if(expected!=expected.root_path() && expected.filename().empty())expected=expected.parent_path();
    return CompareStringOrdinal(actual.c_str(),-1,expected.c_str(),-1,TRUE)==CSTR_EQUAL;
}
#endif
bool localPath(const std::filesystem::path& path)
{
    if(!path.is_absolute() || path.native().find(std::filesystem::path::value_type{})!=path.native().npos)return false;
#ifdef _WIN32
    const auto s=path.native();
    if(s.size()<3 || s[1]!=L':' || (s[2]!=L'\\' && s[2]!=L'/') || s.find(L':',2)!=s.npos)return false;
    if(GetDriveTypeW(path.root_path().c_str())!=DRIVE_FIXED)return false;
    for(const auto& part:path.relative_path())
    {
        const auto p=part.native();
        if(p.empty() || p==L"." || p==L"..")continue;
        if(p.back()==L'.' || p.back()==L' ' || p.find_first_of(L"<>\"|?*\r\n")!=p.npos)return false;
        auto base=p.substr(0,p.find(L'.'));while(!base.empty() && base.back()==L' ')base.pop_back();std::transform(base.begin(),base.end(),base.begin(),::towupper);
        if(base==L"CON" || base==L"PRN" || base==L"AUX" || base==L"NUL" || base==L"CONIN$" || base==L"CONOUT$" || base==L"CLOCK$")return false;
        if(base.size()==4 && (base.substr(0,3)==L"COM" || base.substr(0,3)==L"LPT") && ((base[3]>=L'0' && base[3]<=L'9') || base[3]==L'\u00b9' || base[3]==L'\u00b2' || base[3]==L'\u00b3'))return false;
    }
#endif
    return true;
}
bool sameComponent(const std::filesystem::path& a,const std::filesystem::path& b)
{
#ifdef _WIN32
    return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_EQUAL;
#else
    return a==b;
#endif
}
bool within(const std::filesystem::path& path,const std::filesystem::path& root,bool allowRoot)
{
    auto p=path.begin();for(auto r=root.begin();r!=root.end();++r,++p)if(p==path.end() || !sameComponent(*p,*r))return false;
    return allowRoot || p!=path.end();
}
}
struct DirectoryAccess::Pins
{
#ifdef _WIN32
    mutable std::map<std::filesystem::path,HANDLE> directories;
    mutable std::map<std::filesystem::path,HANDLE> markers;
    ~Pins(){for(const auto& [path,handle]:markers)CloseHandle(handle);for(const auto& [path,handle]:directories)CloseHandle(handle);}
#elif defined(__linux__) || defined(__APPLE__)
    mutable std::map<std::filesystem::path,int> directories;
    ~Pins(){for(const auto& [path,fd]:directories)::close(fd);}
#endif
};
DirectoryAccess::~DirectoryAccess()=default;
bool DirectoryAccess::validate(const std::filesystem::path& path,bool directory) const
{
    if(!localPath(path))return false;
    // Inspect the original components, before removing '..': a junction must
    // never acquire authority merely because lexical normalization hides it.
    auto current=path.root_path();
    std::vector<std::filesystem::path> parts{current};
    for(const auto& part:path.relative_path()){current/=part;parts.push_back(current);}
    for(std::size_t i=0;i<parts.size();++i)
    {
        const bool last=i+1==parts.size();
#ifdef _WIN32
        const auto attributes=GetFileAttributesW(parts[i].c_str());
        if(attributes==INVALID_FILE_ATTRIBUTES)
        {
            const auto error=GetLastError();
            return last && !directory && (error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND);
        }
        if(attributes&FILE_ATTRIBUTE_REPARSE_POINT)return false;
        if((!last || directory) && !(attributes&FILE_ATTRIBUTE_DIRECTORY))return false;
        if(attributes&FILE_ATTRIBUTE_DIRECTORY)
        {
            const auto key=parts[i].lexically_normal();
            const auto existing=pins_->directories.find(key);
            {
                if(existing==pins_->directories.end() && pins_->directories.size()>=4096)return false;
                const auto handle=CreateFileW(parts[i].c_str(),FILE_LIST_DIRECTORY|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,
                    nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
                if(handle==INVALID_HANDLE_VALUE)return false;
                BY_HANDLE_FILE_INFORMATION info{};
                if(!GetFileInformationByHandle(handle,&info) || (info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) || !expectedDirectory(handle,key)) {CloseHandle(handle);return false;}
                FILE_CASE_SENSITIVE_INFO caseInfo{};
                if(GetFileInformationByHandleEx(handle,FileCaseSensitiveInfo,&caseInfo,sizeof(caseInfo)) && caseInfo.Flags&FILE_CS_FLAG_CASE_SENSITIVE_DIR){CloseHandle(handle);return false;}
                if(existing!=pins_->directories.end())
                {
                    BY_HANDLE_FILE_INFORMATION original{};const bool same=GetFileInformationByHandle(existing->second,&original) && original.dwVolumeSerialNumber==info.dwVolumeSerialNumber && original.nFileIndexHigh==info.nFileIndexHigh && original.nFileIndexLow==info.nFileIndexLow;
                    CloseHandle(handle);if(!same)return false;
                }
                else pins_->directories.emplace(key,handle);
            }
            const bool protect=last && directory || std::any_of(roots_.begin(),roots_.end(),[&](const auto& root){return within(key,root,true);});
            if(!readOnly_ && protect && !pins_->markers.contains(key))
            {
                const auto handle=pins_->directories.at(key);const auto marker=lockDirectoryContents(handle);
                if(marker==INVALID_HANDLE_VALUE)return false;
                BY_HANDLE_FILE_INFORMATION info{};
                if(!GetFileInformationByHandle(handle,&info) || info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT || !expectedDirectory(handle,key)){CloseHandle(marker);return false;}
                pins_->markers.emplace(key,marker);
            }
        }
        else
        {
            const auto handle=CreateFileW(parts[i].c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,
                nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
            if(handle==INVALID_HANDLE_VALUE)return false;
            BY_HANDLE_FILE_INFORMATION info{};const bool ok=GetFileInformationByHandle(handle,&info) && !(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) && info.nNumberOfLinks==1;
            CloseHandle(handle);if(!ok)return false;
        }
#else
        std::error_code ec;const auto status=std::filesystem::symlink_status(parts[i],ec);
        if(ec || !std::filesystem::exists(status))return last && !directory;
        if(std::filesystem::is_symlink(status) || ((!last || directory) && !std::filesystem::is_directory(status)))return false;
       #if defined(__linux__) || defined(__APPLE__)
        if(std::filesystem::is_directory(status))
        {
            const auto key=parts[i].lexically_normal();const auto previous=pins_->directories.find(key);
            if(previous==pins_->directories.end()&&pins_->directories.size()>=4096)return false;
            const int fd=::open(parts[i].c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if(fd<0)return false;
            struct stat fresh{},original{};const bool valid=::fstat(fd,&fresh)==0&&S_ISDIR(fresh.st_mode);
            if(!valid){::close(fd);return false;}
            if(previous!=pins_->directories.end())
            {const bool same=::fstat(previous->second,&original)==0&&original.st_dev==fresh.st_dev&&original.st_ino==fresh.st_ino;::close(fd);if(!same)return false;}
            else pins_->directories.emplace(key,fd);
        }
        else
        {
            const int fd=::open(parts[i].c_str(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);if(fd<0)return false;
            struct stat s{};const bool valid=::fstat(fd,&s)==0&&S_ISREG(s.st_mode)&&s.st_nlink==1;::close(fd);if(!valid)return false;
        }
       #endif
#endif
    }
    return true;
}
DirectoryAccess::DirectoryAccess(const std::vector<std::filesystem::path>& roots,bool readOnly)
    :pins_(std::make_unique<Pins>()),readOnly_(readOnly)
{
    for(const auto& root:roots)
    {
        if(roots_.size()>=128)break;
        if(!validate(root,true))continue;
        auto normalized=root.lexically_normal();if(normalized!=normalized.root_path() && normalized.filename().empty())normalized=normalized.parent_path();
        if(std::none_of(roots_.begin(),roots_.end(),[&](const auto& p){return sameComponent(p,normalized);}))roots_.push_back(normalized);
    }
}
std::filesystem::path DirectoryAccess::rootFor(const std::filesystem::path& path,bool allowRoot) const
{
    if(!active() || !localPath(path))return {};
    const auto normalized=path.lexically_normal();
    std::lock_guard lock(mutex_);
    for(const auto& root:roots_)if(within(normalized,root,allowRoot) && validate(root,true) && validate(path,false) && active())return root;
    return {};
}
bool DirectoryAccess::allows(const std::filesystem::path& path,bool allowRoot) const {return !rootFor(path,allowRoot).empty();}
bool DirectoryAccess::allowVerifiedRead(const std::filesystem::path& path)
{
    std::lock_guard lock(mutex_);
    std::error_code ec;
    if(!active() || !validate(path,false) || !std::filesystem::is_regular_file(path,ec))return false;
    verifiedReads_.push_back(path);
    return true;
}
bool DirectoryAccess::allowsRead(const std::filesystem::path& path) const
{
    if(allows(path))return true;
    std::lock_guard lock(mutex_);
    return active() && std::find(verifiedReads_.begin(),verifiedReads_.end(),path)!=verifiedReads_.end() &&
           validate(path,false);
}
void DirectoryAccess::revoke() noexcept {std::lock_guard lock(mutex_);active_.store(false,std::memory_order_release);}
DirectoryAccess::Scope::Scope(std::shared_ptr<DirectoryAccess> access):previous_(std::move(scopedAccess)){scopedAccess=std::move(access);}
DirectoryAccess::Scope::~Scope(){scopedAccess=std::move(previous_);}
std::shared_ptr<DirectoryAccess> DirectoryAccess::current(){return scopedAccess;}
void DirectoryAccess::require(const std::filesystem::path& path)
{
    if(scopedAccess && !scopedAccess->allows(path))throw std::runtime_error("External directory grant revoked or path denied");
}
std::shared_ptr<void> DirectoryAccess::pinRead(const std::filesystem::path& path)
{
    if(!scopedAccess)return {};
    const auto requireRead=[&]{if(!scopedAccess->allowsRead(path))throw std::runtime_error("External directory grant revoked or source path denied");};
    requireRead();
#ifdef _WIN32
    const auto handle=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(handle==INVALID_HANDLE_VALUE)throw std::runtime_error("External source cannot be locked safely");
    std::shared_ptr<void> pin(handle,[](void* p){CloseHandle(p);});BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(handle,&info) || info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)
        || info.nNumberOfLinks!=1 || !expectedDirectory(handle,path))
        throw std::runtime_error("External source is a reparse point, directory or hard link");
    requireRead();return pin;
#elif defined(__linux__) || defined(__APPLE__)
    const auto normalized=path.lexically_normal();
    int parent=::open(normalized.root_path().c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    const auto relative=normalized.relative_path();
    for(auto at=relative.begin();parent>=0 && at!=relative.end();)
    {
        const auto name=*at++;
        const auto next=::openat(parent,name.c_str(),
            O_RDONLY|O_NOFOLLOW|O_CLOEXEC|(at==relative.end()?O_NONBLOCK:O_DIRECTORY));
        ::close(parent);parent=next;
    }
    const int fd=parent;
    if(fd<0)throw std::runtime_error("External source cannot be opened safely");
    std::shared_ptr<void> pin(new int(fd),[](void* value){auto* owned=static_cast<int*>(value);::close(*owned);delete owned;});
    struct stat info{};if(::fstat(fd,&info)!=0||!S_ISREG(info.st_mode)||info.st_nlink!=1)throw std::runtime_error("External source is not a single-link regular file");
    requireRead();return pin;
#else
    return {};
#endif
}
std::unique_lock<std::mutex> DirectoryAccess::publication(const std::filesystem::path& path)
{
    if(!scopedAccess)return {};
    if(scopedAccess->readOnly_)throw std::runtime_error("External directory grant is read-only");
    require(path);std::unique_lock lock(scopedAccess->mutex_);
    if(!scopedAccess->active())throw std::runtime_error("External directory grant revoked before publication");
    return lock;
}
void DirectoryAccess::releaseOwnedDirectory(const std::filesystem::path& path)
{
    std::lock_guard lock(mutex_);
#ifdef _WIN32
    for(auto it=pins_->markers.begin();it!=pins_->markers.end();)
        if(within(it->first,path.lexically_normal(),true)){CloseHandle(it->second);it=pins_->markers.erase(it);}else ++it;
    for(auto it=pins_->directories.begin();it!=pins_->directories.end();)
        if(within(it->first,path.lexically_normal(),true)){CloseHandle(it->second);it=pins_->directories.erase(it);}else ++it;
#elif defined(__linux__) || defined(__APPLE__)
    for(auto it=pins_->directories.begin();it!=pins_->directories.end();)
        if(within(it->first,path.lexically_normal(),true)){::close(it->second);it=pins_->directories.erase(it);}else ++it;
#endif
}
}
