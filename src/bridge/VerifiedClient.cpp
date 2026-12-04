#include <opendaw/bridge/VerifiedClient.h>
#include <mbedtls/sha256.h>
#include <array>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#if JUCE_WINDOWS
#include <windows.h>
#include <tlhelp32.h>
#elif JUCE_MAC
#include <libproc.h>
#include <unistd.h>
#else
#include <unistd.h>
#endif
namespace opendaw::bridge
{
namespace
{
struct Process {std::uint64_t pid{},parent{},started{};std::filesystem::path image;};
std::optional<Process> process(std::uint64_t pid, bool ancestry = true)
{
    if(!pid || pid>0xffffffffu)return {};
    Process p;p.pid=pid;
#if JUCE_WINDOWS
    HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(pid));if(!h)return {};
    std::array<wchar_t,32768> path{};DWORD size=DWORD(path.size());FILETIME created{},ended{},kernel{},user{};
    const bool ok=QueryFullProcessImageNameW(h,0,path.data(),&size) && GetProcessTimes(h,&created,&ended,&kernel,&user);CloseHandle(h);if(!ok || ended.dwHighDateTime || ended.dwLowDateTime)return {};
    p.image=std::wstring(path.data(),size);p.started=(std::uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime;
    if (!ancestry) return p;
    h=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(h==INVALID_HANDLE_VALUE)return {};
    PROCESSENTRY32W entry{};entry.dwSize=sizeof(entry);
    if(Process32FirstW(h,&entry))do{if(entry.th32ProcessID==pid){p.parent=entry.th32ParentProcessID;break;}}while(Process32NextW(h,&entry));CloseHandle(h);
#elif JUCE_MAC
    proc_bsdinfo info{};if(proc_pidinfo(int(pid),PROC_PIDTBSDINFO,0,&info,sizeof(info))!=sizeof(info) || info.pbi_uid!=getuid())return {};
    std::array<char,PROC_PIDPATHINFO_MAXSIZE> path{};if(proc_pidpath(int(pid),path.data(),uint32_t(path.size()))<=0)return {};
    p.image=std::filesystem::u8path(path.data());p.parent=info.pbi_ppid;p.started=info.pbi_start_tvsec*1000000ull+info.pbi_start_tvusec;
#else
    const auto root=std::filesystem::path("/proc")/std::to_string(pid);std::ifstream f(root/"stat");std::string text;std::getline(f,text);const auto end=text.rfind(')');if(end==std::string::npos)return {};
    std::istringstream fields(text.substr(end+2));std::string token;
    for(int field=3;field<=22;++field){if(!(fields>>token))return {};if(field==3 && (token=="Z" || token=="X"))return {};if(field==4)p.parent=std::stoull(token);if(field==22)p.started=std::stoull(token);}
    // Opening /proc/PID/exe hashes the actual mapped inode even after rename.
    p.image=root/"exe";
#endif
    return p;
}
juce::String pathText(const std::filesystem::path& p)
{const auto u=p.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(u.data()),int(u.size()));}
struct Image {juce::String path,hash;std::uintmax_t size{};std::filesystem::file_time_type time{};};
std::optional<Image> image(const Process& p)
{
    static std::map<std::string,Image> cache;
    std::error_code ec;const auto canonical=std::filesystem::canonical(p.image,ec);if(ec)return {};
    const auto size=std::filesystem::file_size(p.image,ec);if(ec || !size || size>(512ull<<20))return {};
    const auto time=std::filesystem::last_write_time(p.image,ec);if(ec)return {};
    const auto encoded=canonical.u8string();const std::string key(reinterpret_cast<const char*>(encoded.data()),encoded.size());const auto at=cache.find(key);
    if(at!=cache.end() && at->second.size==size && at->second.time==time)return at->second;
    std::ifstream input(p.image,std::ios::binary);if(!input)return {};mbedtls_sha256_context hash;mbedtls_sha256_init(&hash);if(mbedtls_sha256_starts(&hash,0)){mbedtls_sha256_free(&hash);return {};}
    std::array<char,65536> bytes{};std::uintmax_t count{};
    while(input){input.read(bytes.data(),bytes.size());const auto n=input.gcount();if(n>0){if(mbedtls_sha256_update(&hash,reinterpret_cast<const unsigned char*>(bytes.data()),std::size_t(n))){mbedtls_sha256_free(&hash);return {};}count+=std::uintmax_t(n);}}
    std::array<unsigned char,32> digest{};const auto finished=mbedtls_sha256_finish(&hash,digest.data());mbedtls_sha256_free(&hash);if(finished)return {};
    if(count!=size || std::filesystem::file_size(p.image,ec)!=size || ec || std::filesystem::last_write_time(p.image,ec)!=time || ec)return {};
    Image result{pathText(canonical),juce::String::toHexString(digest.data(),digest.size(),0),size,time};if(cache.size()>64)cache.clear();cache[key]=result;return result;
}
}
std::uint64_t localProcessStart(std::uint64_t pid)
{
    try
    {
        if (const auto candidate = process(pid,false)) return candidate->started;
    }
    catch (...) {}
    return 0;
}

Json verifiedLocalClient(std::uint64_t pid)
{
    try
    {
        const auto server=process(pid);if(!server)return {};
        const auto leaf=juce::File(pathText(std::filesystem::canonical(server->image))).getFileName().toLowerCase();
        if(leaf!="opendaw-mcp-server.exe" && leaf!="opendaw-mcp-server")return {};
        const auto binary=image(*server);if(!binary)return {};
        auto parent=server->parent;std::set<std::uint64_t> seen{pid};
        for(int i=0;i<8 && parent && seen.insert(parent).second;++i)
        {
            const auto candidate=process(parent);if(!candidate || candidate->started>server->started)return {};
            const auto name=juce::File(pathText(std::filesystem::canonical(candidate->image))).getFileName().toLowerCase();
            if(name=="opencode.exe" || name=="opencode")
            {
                const auto info=image(*candidate);if(!info)return {};
                return object({{"verified",true},{"mechanism","os-peer-pid-and-pinned-executables"},{"server_path",binary->path},{"server_sha256",binary->hash},{"application_path",info->path},{"application_sha256",info->hash},{"application_pid",id(candidate->pid)},{"process_start",id(server->started)}});
            }
            parent=candidate->parent;
        }
    }
    catch(...){return {};}
    return {};
}
juce::String verifiedClientId(const Json& identity)
{
    if(!bool(identity["verified"]))return {};
    const auto encoded=encode(object({{"domain","opendaw-local-client-v1"},{"server",identity["server_path"]},{"server_hash",identity["server_sha256"]},{"app",identity["application_path"]},{"app_hash",identity["application_sha256"]}}));
    std::array<unsigned char,32> digest{};
    if(mbedtls_sha256(reinterpret_cast<const unsigned char*>(encoded.toRawUTF8()),encoded.getNumBytesAsUTF8(),digest.data(),0))return {};
    return juce::String::toHexString(digest.data(),digest.size(),0);
}
}
