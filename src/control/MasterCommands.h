#pragma once
#include <opendaw/control/CommandService.h>
namespace opendaw::control
{
Result applyMasterCommand(model::ProjectState&, const Command&);
}
