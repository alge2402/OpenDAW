#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>
namespace opendaw::model
{
inline constexpr std::size_t songMetadataFieldCount=12,maxSongMetadataBytes=65536,maxMetadataFieldBytes=4096,maxMetadataCommentBytes=16384,maxCoverBytes=4*1024*1024;
inline constexpr std::array<const char*,songMetadataFieldCount> songMetadataKeys{"title","artist","album","album_artist","date","genre","track_number","disc_number","composer","comment","copyright","isrc"};
class CoverImage final
{
public:
    const std::string& mime() const noexcept{return mime_;}
    const std::vector<std::uint8_t>& data() const noexcept{return bytes_;}
    unsigned width() const noexcept{return width_;}unsigned height() const noexcept{return height_;}
    unsigned depth() const noexcept{return depth_;}unsigned colors() const noexcept{return colors_;}
    bool operator==(const CoverImage&) const = default;
private:
    std::string mime_;std::vector<std::uint8_t> bytes_;unsigned width_{},height_{},depth_{24},colors_{};
    CoverImage()=default;
    friend std::shared_ptr<const CoverImage> makeCoverImage(std::vector<std::uint8_t>);
};
// Immutable, bounded original PNG/JPEG bytes. Validates container and dimensions once;
// validating a project must not rescan a multi-megabyte cover on every note edit.
std::shared_ptr<const CoverImage> makeCoverImage(std::vector<std::uint8_t>);
struct SongMetadata
{
    std::string title,artist,album,albumArtist,date,genre,trackNumber,discNumber,composer,comment,copyright,isrc;
    std::shared_ptr<const CoverImage> cover;
    bool operator==(const SongMetadata&) const;
};
std::array<std::string*,songMetadataFieldCount> metadataFields(SongMetadata&) noexcept;
std::array<const std::string*,songMetadataFieldCount> metadataFields(const SongMetadata&) noexcept;
bool validSongMetadata(const SongMetadata&) noexcept;
bool emptySongMetadata(const SongMetadata&) noexcept;
std::size_t metadataBytes(const SongMetadata&) noexcept;
}
