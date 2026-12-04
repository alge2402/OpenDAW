#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
namespace opendaw::engine
{
struct DjTempoAnalysis
{
    double bpm{},confidence{},firstBeatSeconds{},analyzedSeconds{};
    std::array<double,3> candidates{};
    bool uncertain{true},halfDoubleAmbiguous{};
};
// Bounded 100-Hz envelope, first 180 seconds only; accepts streaming chunks.
// Pure offline analysis, never called on the audio thread.
class DjTempoAnalyzer final
{
public:
    explicit DjTempoAnalyzer(unsigned sampleRate);
    void add(const float* interleaved,std::size_t frames,unsigned channels);
    DjTempoAnalysis finish() const;
private:
    unsigned rate_{},hop_{},count_{};std::uint64_t received_{};double energy_{};
    std::vector<double> envelope_;
};
}
