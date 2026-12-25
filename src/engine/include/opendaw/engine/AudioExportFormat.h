#pragma once
#include <opendaw/model/ProjectState.h>
#include <opendaw/engine/DspConfiguration.h>
#include <filesystem>
#include <opendaw/model/DirectoryAccess.h>
namespace opendaw::engine
{
enum class WaveEncoding {pcm16,pcm24,float32};
enum class AudioExportFormat {wave,flac,mp3};
enum class StemProcessing {dry,track,master};
struct AudioExportOptions
{
    std::filesystem::path path,allowedDirectory;
    std::shared_ptr<model::DirectoryAccess> directoryAccess;
    unsigned sampleRate{48000};WaveEncoding encoding{WaveEncoding::pcm24};
    bool region{},realtimePacing{};double tailSeconds{};
    AudioExportFormat format{AudioExportFormat::wave};unsigned channels{2};
    unsigned mp3Bitrate{320},mp3VbrQuality{2},flacCompression{5};bool mp3Vbr{};
    bool stems{};StemProcessing stemProcessing{StemProcessing::track};
    std::vector<model::ObjectId> tracks; // Empty means all tracks; never changes common song range.
    bool respectMuteSolo{true};
    std::shared_ptr<model::DirectoryAccess> sourceDirectoryAccess;
    DspModeConfig offlineDsp;
    DspCategories dspCategories;
};
struct AudioExportResult
{
    bool ok{},cancelled{};std::string message;
    std::uint64_t frames{},clippedSamples{};double peak{};
    unsigned encoderDelay{},encoderPadding{};
    std::vector<std::string> files; // Basenames only; one atomic directory for a stem batch.
    std::string failure; // Path-free cause for status clients.
};
bool mp3EncoderAvailable() noexcept;
const char* exportExtension(AudioExportFormat) noexcept;
}
