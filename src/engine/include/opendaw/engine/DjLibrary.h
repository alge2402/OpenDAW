#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <functional>
namespace opendaw::engine
{
struct DjLibraryRow
{
    std::uint64_t id{};std::filesystem::path path;
    std::string title,artist,album,key,format,genre,year,comment;unsigned rating{};
    double duration{},bpm{},confidence{};bool taggedBpm{},manualBpm{},uncertain{true},taggedKey{};
};
struct DjLibrarySnapshot
{
    std::vector<std::filesystem::path> roots;std::vector<DjLibraryRow> rows;
    std::uint64_t revision{};bool scanning{},limited{},cancelled{};
    unsigned unreadable{},visited{};std::string error;
};
class DjLibrary final
{
public:
    DjLibrary();~DjLibrary();
    void shutdown();void cancel();
    bool setRoots(std::vector<std::filesystem::path>,bool allowMissing=false);
    bool addRoot(const std::filesystem::path&);
    bool removeRoot(unsigned);
    void rescan();
    void setTrackCacheDirectory(const std::filesystem::path&);
    std::shared_ptr<const DjLibrarySnapshot> snapshot() const;
    std::vector<std::filesystem::path> roots() const;
    std::function<void()> onRootsChanged; // Control owner, never scan worker.
    static constexpr unsigned maxRoots=64,maxRows=20000,maxVisited=200000,maxDepth=16;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
