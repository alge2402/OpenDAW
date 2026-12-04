#pragma once
#include <opendaw/model/ProjectState.h>
#include <filesystem>
namespace opendaw::control {
struct StyleLibrary {
    enum class Action {begin,create,open,save,saveAs,duplicate,rename};Action action{Action::begin};
    std::filesystem::path path;std::string name;bool overwrite{};
};
struct StylePattern {
    enum class Action {replace,add,update,remove,clear,duplicate,importClip,quantize};Action action{Action::add};
    int section{1},part{},sourceSection{1},sourcePart{},grid{240},referenceMidi{36};model::ChordType referenceType{model::ChordType::major};
    model::ObjectId clip{};std::uint64_t noteId{};model::StyleEvent note;std::vector<model::StyleEvent> notes;bool allowChromatic{};
};
struct StylePreview {bool play{true};int section{1},root{};model::ChordType chord{model::ChordType::major};};
}
