#pragma once
#include <opendaw/model/Diagnostics.h>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#if defined(__APPLE__)
#include <sys/mount.h>
#include <unistd.h>
#endif

namespace opendaw::plugins
{
// The short-lived helper exchange can stay on the host's local disk even if
// the registry itself lives on an external or network-backed profile volume.
class ScanScratch
{
public:
    explicit ScanScratch(const std::filesystem::path& registry) : registry_(registry)
    {
#if defined(__APPLE__)
        const auto size=::confstr(_CS_DARWIN_USER_TEMP_DIR,nullptr,0);
        if(size)
        {
            std::string local(size,'\0');
            if(::confstr(_CS_DARWIN_USER_TEMP_DIR,local.data(),local.size())==size)
            {
                local.resize(size-1);
                struct statfs volume{};
                if(!local.empty() && ::statfs(local.c_str(),&volume)==0 && (volume.f_flags&MNT_LOCAL))
                {
                    auto name=(std::filesystem::path(local)/"opendaw-scan-XXXXXX").string();
                    if(::mkdtemp(name.data()))scratch_=std::filesystem::path(name);
                }
            }
        }
        diagnostics::record("scanner","HELPER_EXCHANGE_STORAGE",scratch_.empty()?"registry":"private_local");
#endif
    }

    ScanScratch(const ScanScratch&)=delete;
    ScanScratch& operator=(const ScanScratch&)=delete;
    ~ScanScratch()
    {
        if(scratch_.empty())return;
        std::error_code ec;
        std::filesystem::remove_all(scratch_,ec);
    }

    const std::filesystem::path& path() const noexcept {return scratch_.empty()?registry_:scratch_;}

    void retainLog(std::uint32_t pid,bool failed) const
    {
        if(scratch_.empty() || pid==0)return;
        const auto keep=std::getenv("OPENDAW_QA_KEEP_SCAN_HELPER_LOGS");
        if(!failed && (!keep || std::string_view(keep)!="1"))return;
        const auto leaf="scanner-"+std::to_string(pid)+".jsonl";
        const auto from=scratch_/"diagnostics"/leaf;
        std::error_code ec;
        if(std::filesystem::file_size(from,ec)>1024*1024 || ec)return;
        const auto to=registry_/"diagnostics";
        std::filesystem::create_directories(to,ec);
        if(!ec)std::filesystem::copy_file(from,to/leaf,ec);
        if(ec)diagnostics::record("scanner","HELPER_LOG_RETENTION_FAILED");
    }

private:
    std::filesystem::path registry_,scratch_;
};
}
