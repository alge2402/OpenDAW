#pragma once
#include <juce_cryptography/juce_cryptography.h>
#include <algorithm>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <vector>
#include <semaphore>
#include "ScanMetrics.h"
#if JUCE_WINDOWS
#include <winioctl.h>
#endif
#if JUCE_MAC
#include <CommonCrypto/CommonDigest.h>
#include <array>
#endif

namespace opendaw::plugins
{
#if JUCE_MAC
// Worker-only system SHA-256. Hash exactly the requested bytes, retaining the
// same digest/cache format and cancellation boundaries in unoptimised Debug.
inline std::optional<std::string> signatureContentDigest(juce::InputStream& input,
    std::uintmax_t bytes,std::stop_token stop)
{
    CC_SHA256_CTX context{};
    if(!CC_SHA256_Init(&context))return {};
    std::array<unsigned char,64*1024> buffer;
    while(bytes)
    {
        if(stop.stop_requested())return {};
        const auto count=input.read(buffer.data(),static_cast<int>(std::min<std::uintmax_t>(bytes,buffer.size())));
        if(count<=0 || !CC_SHA256_Update(&context,buffer.data(),static_cast<CC_LONG>(count)))return {};
        bytes-=static_cast<std::uintmax_t>(count);
    }
    if(stop.stop_requested())return {};
    std::array<unsigned char,CC_SHA256_DIGEST_LENGTH> result{};
    if(!CC_SHA256_Final(result.data(),&context))return {};
    return juce::String::toHexString(result.data(),static_cast<int>(result.size()),0).toStdString();
}
#endif
// A timestamp/size-only cache would miss preserved-mtime content edits. Only
// local NTFS with a readable per-file USN and file identity enables this fast
// path. Other filesystems or unavailable change tracking use full SHA-256.
inline std::optional<std::string> moduleFingerprint(const std::filesystem::path& module,std::stop_token stop)
{
#if JUCE_WINDOWS
    ScanMetric metric("METADATA_COST");
    std::vector<std::filesystem::path> pending{module};std::vector<std::string> records;
    while(!pending.empty())
    {
        if(stop.stop_requested() || records.size()+pending.size()>4096)return {};
        auto path=std::move(pending.back());pending.pop_back();
        if(path.native().size()>4096)return {};
        const auto handle=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(handle==INVALID_HANDLE_VALUE)return {};
        struct Close {HANDLE h;~Close(){CloseHandle(h);}} close{handle};
        FILE_BASIC_INFO basic{};BY_HANDLE_FILE_INFORMATION identity{};wchar_t fs[32]{},volume[MAX_PATH]{};
        if(!GetFileInformationByHandleEx(handle,FileBasicInfo,&basic,sizeof(basic)) || !GetFileInformationByHandle(handle,&identity)
            || !GetVolumeInformationByHandleW(handle,nullptr,0,nullptr,nullptr,nullptr,fs,32) || std::wstring(fs)!=L"NTFS"
            || !GetVolumePathNameW(path.c_str(),volume,MAX_PATH) || GetDriveTypeW(volume)!=DRIVE_FIXED
            || (basic.FileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))return {};
        std::uint64_t usn{};
        if(!(basic.FileAttributes&FILE_ATTRIBUTE_DIRECTORY))
        {
            alignas(8) char buffer[4096]{};DWORD size{};
            if(!DeviceIoControl(handle,FSCTL_READ_FILE_USN_DATA,nullptr,0,buffer,sizeof(buffer),&size,nullptr) || size<sizeof(USN_RECORD_V2))return {};
            const auto* record=reinterpret_cast<const USN_RECORD_V2*>(buffer);
            if(record->MajorVersion!=2 || record->Usn<=0)return {};usn=static_cast<std::uint64_t>(record->Usn);
        }
        const auto relative=path.lexically_relative(module).generic_u8string();
        std::string line(reinterpret_cast<const char*>(relative.data()),relative.size());
        line=std::to_string(line.size())+":"+line;
        for(const auto value:{static_cast<std::uint64_t>(identity.dwVolumeSerialNumber),
            (static_cast<std::uint64_t>(identity.nFileIndexHigh)<<32)|identity.nFileIndexLow,
            static_cast<std::uint64_t>(basic.CreationTime.QuadPart),static_cast<std::uint64_t>(basic.LastWriteTime.QuadPart),
            static_cast<std::uint64_t>(basic.ChangeTime.QuadPart),
            (static_cast<std::uint64_t>(identity.nFileSizeHigh)<<32)|identity.nFileSizeLow,usn})line+=":"+std::to_string(value);
        records.push_back(std::move(line));
        if(basic.FileAttributes&FILE_ATTRIBUTE_DIRECTORY)
        {
            std::error_code ec;std::filesystem::directory_iterator it(path,ec),end;if(ec)return {};
            for(;it!=end;it.increment(ec)){if(ec || pending.size()+records.size()>=4096)return {};pending.push_back(it->path());}if(ec)return {};
        }
    }
    std::sort(records.begin(),records.end());std::string manifest="ntfs-usn-change-v1\n";
    for(const auto& record:records){manifest+=record+"\n";if(manifest.size()>4*1024*1024)return {};}
    return juce::SHA256(manifest.data(),manifest.size()).toHexString().toStdString();
#else
    (void)module;(void)stop;return {};
#endif
}
// Worker-only. Hash every regular file in a bundle, including resources, without
// loading its DLL. Limits disable cache reuse, never plugin validation. A partial
// traversal/read or symlink cannot produce a cache hit. Recheck observed metadata
// at the end as well, so ordinary concurrent file/bundle changes invalidate it.
inline std::optional<std::string> moduleSignature(const std::filesystem::path& module,std::stop_token stop)
{
    static std::counting_semaphore<2> fileSlots(2);
    {ScanMetric wait("SIGNATURE_GATE_WAIT");while(!fileSlots.try_acquire_for(std::chrono::milliseconds(5)))if(stop.stop_requested())return {};}
    struct Release {std::counting_semaphore<2>& gate;~Release(){gate.release();}} release{fileSlots};
    ScanMetric metric("SHA256_COST");
    constexpr std::uintmax_t maxBytes=2ull*1024*1024*1024;
    constexpr std::size_t maxItems=4096;
    auto text=[](const auto& p){const auto u=p.generic_u8string();return std::string(reinterpret_cast<const char*>(u.data()),u.size());};
    auto timestamp=[](std::filesystem::file_time_type time)
    {
        // Darwin's filesystem clock uses a signed 128-bit tick count. Preserve
        // all digits rather than narrowing it to a to_string-supported integer.
        auto ticks=time.time_since_epoch().count();const bool negative=ticks<0;
        std::string value;
        do{const auto digit=ticks%10;value.push_back(static_cast<char>('0'+(digit<0?-digit:digit)));ticks/=10;}while(ticks!=0);
        if(negative)value.push_back('-');
        std::reverse(value.begin(),value.end());return value;
    };
    std::vector<std::filesystem::path> files,dirs{module};std::size_t visited=0;
    struct Stamp {std::filesystem::path path;std::filesystem::file_time_type time;std::optional<std::uintmax_t> size;};
    std::vector<Stamp> stamps;
    std::error_code ec;
    while(!dirs.empty())
    {
        if(stop.stop_requested() || ++visited>maxItems)return {};
        auto path=std::move(dirs.back());dirs.pop_back();const auto type=std::filesystem::symlink_status(path,ec);
        if(ec || std::filesystem::is_symlink(type) || text(path).size()>4096)return {};
        if(std::filesystem::is_regular_file(type)){files.push_back(std::move(path));continue;}
        if(!std::filesystem::is_directory(type))return {};
        const auto time=std::filesystem::last_write_time(path,ec);if(ec)return {};stamps.push_back({path,time,{}});
        std::filesystem::directory_iterator it(path,ec),end;if(ec)return {};
        for(;it!=end;it.increment(ec))
        {if(ec || stop.stop_requested() || dirs.size()+visited>=maxItems)return {};dirs.push_back(it->path());}
        if(ec)return {};
    }
    if(files.empty())return {};
    std::sort(files.begin(),files.end());std::string manifest="opendaw-sha256-tree-v1\n";std::uintmax_t bytes=0;
    struct Input final:juce::BufferedInputStream
    {
        Input(juce::FileInputStream& file,std::stop_token token):juce::BufferedInputStream(file,128*1024),stop(token){}
        int read(void* data,int size) override{return stop.stop_requested()?0:juce::BufferedInputStream::read(data,size);}
        std::stop_token stop;
    };
    for(const auto& file:files)
    {
        if(stop.stop_requested())return {};
        const auto size=std::filesystem::file_size(file,ec);if(ec || size>maxBytes-bytes)return {};bytes+=size;
        const auto time=std::filesystem::last_write_time(file,ec);if(ec)return {};
        stamps.push_back({file,time,size});
        juce::FileInputStream fileInput(juce::File(juce::String::fromUTF8(text(file).c_str())));if(!fileInput.openedOk())return {};
        Input input(fileInput,stop);
#if JUCE_MAC
        const auto nativeDigest=signatureContentDigest(input,size,stop);if(!nativeDigest)return {};
        const auto& digest=*nativeDigest;
#else
        const auto digest=juce::SHA256(input,static_cast<juce::int64>(size)).toHexString().toStdString();
#endif
        if(stop.stop_requested() || input.getPosition()!=static_cast<juce::int64>(size) || fileInput.getStatus().failed())return {};
        if(std::filesystem::file_size(file,ec)!=size || ec)return {};
        if(std::filesystem::last_write_time(file,ec)!=time || ec)return {};
        const auto relative=text(file.lexically_relative(module));
        manifest+=std::to_string(relative.size())+":"+relative+":"+std::to_string(size)+":"+timestamp(time)+":"+digest+"\n";
        if(manifest.size()>4*1024*1024)return {};
    }
    for(const auto& stamp:stamps)
    {
        if(stop.stop_requested())return {};
        const auto type=std::filesystem::symlink_status(stamp.path,ec);if(ec || std::filesystem::is_symlink(type))return {};
        if(std::filesystem::last_write_time(stamp.path,ec)!=stamp.time || ec)return {};
        if(stamp.size && (std::filesystem::file_size(stamp.path,ec)!=*stamp.size || ec))return {};
    }
    return juce::SHA256(manifest.data(),manifest.size()).toHexString().toStdString();
}
}
