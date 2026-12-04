#pragma once
#include <opendaw/engine/DjSession.h>
#include <opendaw/engine/DjLibrary.h>
#include <opendaw/engine/DjMixExport.h>
#include <functional>
namespace opendaw::engine
{
class DjAutomixController;
enum class DjJobKind {none,save,open,exportMix,savePlaylist,openPlaylist};
enum class DjJobPhase {idle,running,complete,failed,cancelled};
struct DjWorkspaceStatus
{
    std::uint64_t job{};DjJobKind kind{};DjJobPhase phase{};
    double progress{};bool dirty{};
    std::filesystem::path sessionPath,jobPath;std::string error;
    std::uint64_t playlistId{};
};
struct DjPlaylistFileStatus
{
    std::uint64_t playlistId{};std::filesystem::path path;bool dirty{true};
};
// GUI/control owner pumps completed jobs; disk work never calls a native plugin
// or changes live deck state. A load policy is rechecked on the owner at commit.
class DjWorkspace final
{
public:
    explicit DjWorkspace(DjEngine&);~DjWorkspace();
    void shutdown();void tick();void cancel();
    DjLibrary& library() noexcept;
    DjAutomixController& automix() noexcept;
    DjWorkspaceStatus status() const;
    const DjCollections& collections() const noexcept;
    bool editCollections(const std::function<bool(DjCollections&)>&);
    bool undoCollections(const std::function<bool(const DjCollections&)>& validate={});bool redoCollections(const std::function<bool(const DjCollections&)>& validate={});
    bool save(const std::filesystem::path&,bool overwrite=false);
    bool open(const std::filesystem::path&,std::function<bool(const DjSessionData&,std::string&)> validate={});
    bool exportMix(const std::filesystem::path& source,const AudioExportOptions&);
    bool savePlaylist(std::uint64_t playlist,const std::filesystem::path& path={},bool overwrite=false);
    bool openPlaylist(const std::filesystem::path&,std::function<bool(const DjPlaylist&,std::string&)> validate={});
    DjPlaylistFileStatus playlistFileStatus(std::uint64_t) const;
    bool queuePlaylist(std::uint64_t playlist);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
