#pragma once
#include <opendaw/control/Result.h>
#include <opendaw/model/ProjectState.h>
#include <filesystem>

namespace opendaw::control
{
inline constexpr unsigned projectFormatVersion = 33; // Host/hash SoundFont identity; reads 1..33.
inline constexpr unsigned projectBaseFormatVersion = 9;
// Plugin states occupy two hex digits per byte. Preserve 16 MiB for the rest
// of the project when the full plugin-state budget is used.
inline constexpr std::uintmax_t maxProjectFileBytes = 2 * model::maxSongPluginStateBytes + 16 * 1024 * 1024;
// Streaming, bounded parser. Caller owns the non-realtime/control thread.
[[nodiscard]] Result readProjectFile(const std::filesystem::path&, model::ProjectState& destination, std::string* diagnostic=nullptr);
[[nodiscard]] Result writeProjectFile(const std::filesystem::path&, const model::ProjectState&, model::ObjectId nextId);
}
