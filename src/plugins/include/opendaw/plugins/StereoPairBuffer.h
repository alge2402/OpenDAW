#pragma once
#include <array>
namespace opendaw::plugins
{
// Two input frames form one plugin call. Output is delayed by exactly two frames.
// Storage is fixed and processing performs no allocation or locking.
class StereoPairBuffer
{
public:
    int offset() const noexcept{return offset_;}
    void reset() noexcept{output={};offset_=0;}
    template<class Process> void process(float& left,float& right,Process&& full)
    {
        input[0][offset_]=left;input[1][offset_]=right;
        left=output[0][offset_];right=output[1][offset_];
        if(++offset_==2){full(input);output=input;offset_=0;}
    }
private:
    std::array<std::array<float,2>,2> input{},output{};int offset_{};
};
// Normal host quantum: fixed storage and exact 32-frame adapter latency.
class StereoBlockBuffer
{
public:
    int offset() const noexcept{return offset_;}
    void reset() noexcept{output={};offset_=0;}
    template<class Process> void process(float& left,float& right,Process&& full)
    {
        input[0][offset_]=left;input[1][offset_]=right;left=output[0][offset_];right=output[1][offset_];
        if(++offset_==32){full(input);output=input;offset_=0;}
    }
private:std::array<std::array<float,32>,2> input{},output{};int offset_{};
};
}
