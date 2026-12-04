#pragma once
#include <opendaw/model/SongMetadata.h>
#include <filesystem>
namespace opendaw::engine
{
bool decodableCover(const model::CoverImage&) noexcept;
// Worker-only bounded read and full decode; the original file is never modified.
std::shared_ptr<const model::CoverImage> readSongCover(const std::filesystem::path&,std::string& error);
}
