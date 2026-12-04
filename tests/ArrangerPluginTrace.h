#pragma once
#include <array>
#include <cstdint>

// Original QA instrument only. Fixed storage is filled in processBlock and
// exported via opaque state on the message thread, never via audio-thread I/O.
namespace arrangerqa
{
inline constexpr std::array<char,8> traceMagic{'O','D','A','R','T','R','C','1'};
struct Event
{
    std::uint64_t frame{};
    int offset{},blockSize{},status{},first{},second{},accepted{};
};
struct Trace
{
    std::array<Event,8192> events{};
    std::uint64_t frames{};
    unsigned count{},overflow{};
    bool enabled{};
    int channel{};
    void add(int offset,int size,int status,int first,int second,bool accepted) noexcept
    {
        if(!enabled)return;
        if(count==events.size()){++overflow;return;}
        events[count++]={frames+unsigned(offset),offset,size,status,first,second,int(accepted)};
    }
};
}
