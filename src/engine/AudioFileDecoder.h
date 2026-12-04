#pragma once
#include <opendaw/engine/WaveFile.h>
#include <array>
namespace opendaw::engine
{
struct AudioFileInfo {std::uint64_t frames{},fileBytes{};std::uint32_t channels{},sampleRate{},bits{};std::string format;std::uint32_t encoderDelayFrames{},endPaddingFrames{};std::size_t seekIndexBytes{};};
class AudioFileDecoder
{
public:
 virtual ~AudioFileDecoder()=default;
 AudioFileInfo info;
 virtual bool read(std::uint64_t frame,std::size_t count,float* interleaved,std::stop_token)=0;
 virtual std::uint64_t diskReads() const noexcept=0;
};
struct DecoderResult {std::unique_ptr<AudioFileDecoder> decoder;MediaError error{MediaError::none};std::string message;};
DecoderResult openAudioFile(const std::filesystem::path&,std::stop_token);
}
