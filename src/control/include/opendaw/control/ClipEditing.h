#pragma once
#include <opendaw/model/ProjectState.h>
#include <variant>
namespace opendaw::control {
enum class ClipChangeKind {move,resize,remove};
struct ClipChange {ClipChangeKind kind{};model::ObjectId id{},track{};model::Tick tick{-1},length{-1};std::optional<model::Tick> sourceOffset;std::optional<std::uint64_t> offsetFrames,frames;};
struct ClipCopy {model::ObjectId track{};std::size_t row{};std::variant<model::MidiClip,model::AudioClip> data;model::Tick sourceTick{};};
struct ClipInsert {ClipCopy source;model::ObjectId track{};model::Tick tick{};};
struct ClipTransaction {std::vector<ClipChange> changes;std::vector<ClipInsert> insertions;};
enum class ClipClipboardKind {copy,cut,paste,duplicate};
struct ClipClipboard {ClipClipboardKind kind{};std::vector<model::ObjectId> ids;model::Tick tick{-1};model::ObjectId track{};};
inline constexpr std::size_t maxClipEditBatch=64;
}
