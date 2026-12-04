#pragma once
#include <cstdint>
#include <filesystem>
#include <stop_token>
#include <string>
namespace opendaw::engine
{
struct AudioTags
{
    std::string title,artist,album,key,genre,year,comment;double bpm{};
    bool present{},limited{};
};
// Bounded read-only RIFF INFO, FLAC Vorbis comments and ID3 text. Worker only.
AudioTags readAudioTags(const std::filesystem::path&,std::stop_token={}) noexcept;
std::uint64_t audioTagIoThreadViolations() noexcept;
}
