#pragma once
#include <opendaw/engine/AudioExportFormat.h>
#include <functional>
#include <stop_token>
namespace opendaw::engine
{
// Converts the completed, actual master WAV. Exclusive destination publication;
// bounded worker buffers, no re-render and no media/source modification.
AudioExportResult exportDjMix(const std::filesystem::path& source,
    const AudioExportOptions&,std::stop_token={},const std::function<void(double)>& progress={});
}
