#pragma once
#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace opendaw::model
{
// Session-only capability. Never serialized into preferences or projects.
// Windows directory handles prohibit directory replacement while jobs retain it.
class DirectoryAccess final
{
public:
    explicit DirectoryAccess(const std::vector<std::filesystem::path>&,bool readOnly=false);
    ~DirectoryAccess();
    DirectoryAccess(const DirectoryAccess&)=delete;
    DirectoryAccess& operator=(const DirectoryAccess&)=delete;
    const std::vector<std::filesystem::path>& roots() const { return roots_; }
    bool allows(const std::filesystem::path&,bool allowRoot=false) const;
    std::filesystem::path rootFor(const std::filesystem::path&,bool allowRoot=false) const;
    // Application-owned, verified inputs for one job. These grant no publication rights.
    bool allowVerifiedRead(const std::filesystem::path&);
    void revoke() noexcept;
    bool active() const noexcept { return active_.load(std::memory_order_acquire); }
    // Propagated only to explicitly owned workers; ordinary GUI I/O has no scope.
    class Scope
    {
    public:
        explicit Scope(std::shared_ptr<DirectoryAccess>);
        ~Scope();
    private:std::shared_ptr<DirectoryAccess> previous_;
    };
    static std::shared_ptr<DirectoryAccess> current();
    static void require(const std::filesystem::path&);
    static std::shared_ptr<void> pinRead(const std::filesystem::path&);
    static std::unique_lock<std::mutex> publication(const std::filesystem::path&);
    void releaseOwnedDirectory(const std::filesystem::path&);
private:
    struct Pins;
    std::unique_ptr<Pins> pins_;
    std::vector<std::filesystem::path> roots_;
    std::vector<std::filesystem::path> verifiedReads_;
    std::atomic<bool> active_{true};
    bool readOnly_{};
    mutable std::mutex mutex_;
    bool validate(const std::filesystem::path&,bool directory) const;
    bool allowsRead(const std::filesystem::path&) const;
};
}
