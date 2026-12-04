#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include <functional>
namespace opendaw::engine
{
enum class DjTransitionProfile {simpleFade,beatmatch,outroIntro,loop,energy};
struct DjAutomixSettings
{
    DjTransitionProfile profile{DjTransitionProfile::outroIntro};
    unsigned beats{16};double seconds{8},tempoLimit{.08};
    bool secondsMode{},beatSync{true},matchTempo{true},matchEnergy{};
    bool operator==(const DjAutomixSettings&) const =default;
};
struct DjListEntry
{
    std::uint64_t id{};std::filesystem::path path;
    double mixIn{-1},mixOut{-1};
    bool operator==(const DjListEntry&) const =default;
};
struct DjPlaylist
{
    std::uint64_t id{};std::string name;std::vector<DjListEntry> tracks;
    bool operator==(const DjPlaylist&) const =default;
};
struct DjCollections
{
    static constexpr unsigned maxPlaylists=32,maxEntries=64;
    std::vector<DjPlaylist> playlists;
    std::vector<DjListEntry> preparation,queue,history;
    std::uint64_t activePlaylist{};unsigned queueCursor{};
    DjAutomixSettings automix;
    bool operator==(const DjCollections&) const =default;
};
bool validateDjCollections(const DjCollections&,std::string& error);
std::uint64_t nextDjCollectionId(const DjCollections&) noexcept;
// Owner-thread transaction shared by GUI and command/MCP adapters.
bool addDjTracks(DjCollections&,std::vector<DjListEntry>&,const std::vector<std::filesystem::path>&);
bool moveDjTrack(std::vector<DjListEntry>&,unsigned from,unsigned to);
}
