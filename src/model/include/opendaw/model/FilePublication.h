#pragma once
#include <filesystem>
#include <cstdio>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif
namespace opendaw::model
{
// Callers retain their scoped-directory publication guard. Staging and target
// are siblings on one filesystem; an unapproved overwrite must fail atomically.
inline bool copyFileExclusive(const std::filesystem::path& from,const std::filesystem::path& to)
{
#ifdef _WIN32
    return bool(CopyFileW(from.c_str(),to.c_str(),TRUE));
#else
    std::error_code error;return std::filesystem::copy_file(from,to,std::filesystem::copy_options::none,error)&&!error;
#endif
}
inline bool publishStagedFile(const std::filesystem::path& staging,const std::filesystem::path& destination,bool overwrite)
{
#ifdef _WIN32
    return bool(MoveFileExW(staging.c_str(),destination.c_str(),MOVEFILE_WRITE_THROUGH|(overwrite?MOVEFILE_REPLACE_EXISTING:0)));
#else
    if(overwrite)return ::rename(staging.c_str(),destination.c_str())==0;
    if(::link(staging.c_str(),destination.c_str())!=0)return false;
    (void)::unlink(staging.c_str());return true;
#endif
}
}
