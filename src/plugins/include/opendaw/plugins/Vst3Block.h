#pragma once
#include <cstdint>
#include <span>

namespace opendaw::plugins
{
// Scope the host's note identities to one synchronous JUCE processBlock call.
struct Vst3Block
{
    std::span<const std::uint64_t> noteKeys;
    bool stop{},processed{};
};
inline thread_local Vst3Block* currentVst3Block{};

class Vst3BlockScope
{
public:
    explicit Vst3BlockScope(Vst3Block& block) noexcept : previous(currentVst3Block)
    {currentVst3Block=&block;}
    ~Vst3BlockScope(){currentVst3Block=previous;}
    Vst3BlockScope(const Vst3BlockScope&)=delete;
    Vst3BlockScope& operator=(const Vst3BlockScope&)=delete;
private:
    Vst3Block* previous;
};
}
