#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

namespace opendaw::engine
{
// Exactly one producer and one consumer. Payloads cannot allocate or own resources.
template<class T,std::size_t Capacity> class SpscRing final
{
    static_assert(std::is_trivially_copyable_v<T> && Capacity>0);
    static_assert(std::atomic<std::size_t>::is_always_lock_free);
public:
    bool canPush() const noexcept {return next(write_.load(std::memory_order_relaxed))!=read_.load(std::memory_order_acquire);}
    bool push(T value) noexcept
    {
        const auto w=write_.load(std::memory_order_relaxed),n=next(w);
        if(n==read_.load(std::memory_order_acquire))return false;
        values_[w]=value;write_.store(n,std::memory_order_release);return true;
    }
    bool pop(T& value) noexcept
    {
        const auto r=read_.load(std::memory_order_relaxed);
        if(r==write_.load(std::memory_order_acquire))return false;
        value=values_[r];read_.store(next(r),std::memory_order_release);return true;
    }
    // Consumer-only epoch handover; never resets the producer's write index.
    // A concurrently completing old push is still rejected by its payload epoch.
    void discardPending() noexcept {read_.store(write_.load(std::memory_order_acquire),std::memory_order_release);}
    std::size_t size() const noexcept
    {const auto r=read_.load(std::memory_order_acquire),w=write_.load(std::memory_order_acquire);return w>=r?w-r:Capacity+1-r+w;}
    // Consumer-only observation; the producer cannot overwrite an unread slot.
    bool peek(T& value,std::size_t offset=0) const noexcept
    {
        const auto r=read_.load(std::memory_order_relaxed);
        const auto w=write_.load(std::memory_order_acquire);
        const auto available=w>=r?w-r:Capacity+1-r+w;
        if(offset>=available)return false;
        value=values_[(r+offset)%(Capacity+1)];return true;
    }
private:
    static constexpr std::size_t next(std::size_t i) noexcept {return i==Capacity?0:i+1;}
    std::array<T,Capacity+1> values_{};
    alignas(64) std::atomic<std::size_t> write_{};
    alignas(64) std::atomic<std::size_t> read_{};
};
}
