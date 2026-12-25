#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace opendaw::model {class DirectoryAccess;}
namespace opendaw::engine
{
struct CatalogSample
{
    std::uint64_t id{},bytes{},frames{};
    std::int64_t modified{};
    std::filesystem::path path;
    std::string name,format,category;
    unsigned rate{},channels{},bits{};
    std::optional<double> peak,rms;
    bool previewFile{};
};
struct SampleCatalogStatus
{
    std::uint64_t operation{},visited{},entries{};
    std::string state{"idle"},error;
};

// The GUI and MCP use this index. Scan and analysis workers do not enter the
// audio engine's realtime path. Existing project media references still use
// the normal Arranger, Sampler and SoundFont import commands.
class SampleCatalog final
{
public:
    explicit SampleCatalog(const std::filesystem::path& database);
    ~SampleCatalog();
    SampleCatalog(const SampleCatalog&)=delete;
    SampleCatalog& operator=(const SampleCatalog&)=delete;
    SampleCatalogStatus status() const;
    std::uint64_t scan(std::filesystem::path root,std::shared_ptr<model::DirectoryAccess>);
    std::uint64_t analyze(const CatalogSample&,std::filesystem::path root,std::shared_ptr<model::DirectoryAccess>);
    void cancel();
    std::vector<CatalogSample> search(const std::filesystem::path& root,const std::string& query,
        const std::string& format,const std::string& category,unsigned offset,unsigned limit) const;
    std::optional<CatalogSample> get(const std::filesystem::path& root,std::uint64_t id) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
