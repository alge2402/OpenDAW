#pragma once

#include <opendaw/bridge/Protocol.h>
#include <atomic>
#include <filesystem>
#include <map>
#include <memory>

namespace opendaw::bridge
{
class Kontakt8State
{
public:
    struct File
    {
        std::filesystem::path path, libraryRoot;
        juce::String key, name, library, category, instrumentFolder;
    };
    struct Catalog
    {
        std::filesystem::path root;
        juce::String epoch;
        std::vector<File> instruments, snapshots;
        std::atomic<bool> ready{};
        bool truncated{}, failed{};
    };
    struct Load
    {
        juce::String operation, session, principal, epoch, instrument, snapshot;
        std::uint64_t track{}, slot{}, generation{}, revision{}, instance{};
        std::filesystem::path script, receipt, sourcePath, snapshotPath;
        std::vector<std::uint8_t> before;
        juce::int64 expires{};
        bool openPending{};
        juce::String editorError;
    };
    struct Confirmed
    {
        juce::String source, name, snapshot;
        std::uint64_t slot{}, generation{};
    };
    ~Kontakt8State() { discardLoad(); }
    void discardLoad();

    std::shared_ptr<Catalog> catalog;
    std::optional<Load> load;
    std::map<std::uint64_t, Confirmed> confirmed;
};
}
