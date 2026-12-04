#pragma once
#include <opendaw/engine/DjCollections.h>
#include <optional>
#include <stop_token>
namespace opendaw::engine
{
inline constexpr std::uintmax_t maxDjPlaylistFileBytes=1024*1024;
std::optional<std::uint64_t> djPlaylistFileFingerprint(const std::filesystem::path&);
std::optional<DjPlaylist> readDjPlaylistFile(const std::filesystem::path&,std::string& error,std::stop_token={},std::uint64_t* loadedFingerprint=nullptr);
bool writeDjPlaylistFile(const std::filesystem::path&,const DjPlaylist&,bool overwrite,std::string& error,std::stop_token={},std::optional<std::uint64_t> expectedFingerprint={},std::uint64_t* publishedFingerprint=nullptr);
}
