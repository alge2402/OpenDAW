#pragma once
#include <atomic>
#include <memory>
#include <utility>

namespace opendaw
{
// Control/worker-thread snapshots only. Neither standard API promises lock-free
// shared ownership; the audio callback must continue using its existing handoff.
#if defined(__cpp_lib_atomic_shared_ptr) && __cpp_lib_atomic_shared_ptr >= 201711L
template<class T> using AtomicSharedPtr = std::atomic<std::shared_ptr<T>>;
#else
// Apple's libc++ SDKs may provide the C++11 atomic shared_ptr operations without
// the C++20 specialization. Keep the same ownership and memory-order semantics.
template<class T> class AtomicSharedPtr
{
public:
    AtomicSharedPtr() noexcept = default;
    AtomicSharedPtr(std::shared_ptr<T> value) noexcept : value_(std::move(value)) {}
    AtomicSharedPtr(const AtomicSharedPtr&) = delete;
    AtomicSharedPtr& operator=(const AtomicSharedPtr&) = delete;

    std::shared_ptr<T> load(std::memory_order order = std::memory_order_seq_cst) const noexcept
    { return std::atomic_load_explicit(&value_, order); }
    void store(std::shared_ptr<T> value, std::memory_order order = std::memory_order_seq_cst) noexcept
    { std::atomic_store_explicit(&value_, std::move(value), order); }
    std::shared_ptr<T> exchange(std::shared_ptr<T> value,
                              std::memory_order order = std::memory_order_seq_cst) noexcept
    { return std::atomic_exchange_explicit(&value_, std::move(value), order); }
    bool is_lock_free() const noexcept { return std::atomic_is_lock_free(&value_); }
private:
    std::shared_ptr<T> value_;
};
#endif
}
