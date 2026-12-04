#pragma once
#include <opendaw/instruments/Sf2Writer.h>
namespace opendaw::engine
{
struct SoundFontSampleImport
{
    instruments::Sf2Status status;
    instruments::Sf2Sample sample;
    std::string format;
    std::uint64_t sourceBytes{},clippedValues{};
};
SoundFontSampleImport importSoundFontSample(const std::filesystem::path&,std::stop_token={},std::uint64_t byteBudget=instruments::maxSf2EditorPcmBytes);
}
