#pragma once
#include <cstdint>
#include <array>
#include <filesystem>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

namespace opendaw::engine
{
inline constexpr std::size_t maxWaveDecodedBytes=64*1024*1024;
inline constexpr std::size_t maxGraphDecodedBytes=256*1024*1024;
class SampleStream;
struct WaveData
{
    std::uint32_t sampleRate{},channels{};
    std::uint64_t frames{};
    std::string format{"WAV"};std::uint64_t sourceBytes{};std::uint32_t bits{};
    std::shared_ptr<SampleStream> stream;
    std::array<std::array<float,2>,512> preview{};
    std::vector<float> samples; // Interleaved, decoded once outside the callback.
};
enum class MediaError {none,io,invalidFormat,unsupported,tooLarge,cancelled};
struct WaveResult
{
    MediaError error{MediaError::none};
    std::string message;
    std::shared_ptr<const WaveData> audio;
    bool ok() const noexcept{return error==MediaError::none && audio!=nullptr;}
};
// Platform-native separators; parent components/symlink semantics stay intact. No I/O; non-RT only.
std::string waveResourceKey(const std::string& utf8Path);
WaveResult readWaveFile(const std::filesystem::path&,std::stop_token={});
}
