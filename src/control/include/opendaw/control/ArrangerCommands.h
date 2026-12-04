#pragma once
#include <opendaw/model/ProjectState.h>
#include <opendaw/control/Result.h>
#include <opendaw/engine/KeyboardArranger.h>
#include <filesystem>
namespace opendaw::control
{
struct LoadArrangerStyle {std::filesystem::path path;bool newParts{};};
struct ArrangerEdit {model::ArrangerSettings settings;};
struct ArrangerPartsEdit
{
    enum class Action {add,remove,duplicate,move,update};Action action{Action::add};
    int part{},destination{};model::StylePart value;std::string name;
};
class PluginController;
Result applyArrangerPartsEdit(model::ProjectState&,const ArrangerPartsEdit&,PluginController*);
struct ArrangerAction {engine::ArrangerOperation operation{};int data{};};
struct CommitArrangerToMidi {};
struct ArrangerCommitInfo {std::size_t clips{},generatedNotes{},inputNotes{},controllerEvents{},keyboardNotes{};};
struct ArrangerStyleEntry {std::string id,name,category;double tempo{};std::filesystem::path path;};
}
