#pragma once
#include <opendaw/model/ProjectState.h>
#include <opendaw/control/Result.h>
namespace opendaw::control
{
struct KeyboardCommand
{
    enum class Action {mode,create,update,remove,split,rename};
    Action action{Action::mode};
    model::KeyboardZone zone;
    bool enabled{};
    int split{60};
    std::string name;
};
struct PerformancePreset
{
    enum class Action {save,load,rename,duplicate};
    Action action{Action::save};std::string name,other;
};
Result applyKeyboardCommand(model::ProjectState&,const KeyboardCommand&);
}
