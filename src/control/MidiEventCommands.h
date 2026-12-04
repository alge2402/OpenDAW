#pragma once
#include <opendaw/control/CommandService.h>
namespace opendaw::control
{
Result applyMidiEventCommand(model::ProjectState&,const Command&);
Result mergeMidiImport(model::ProjectState&,model::ProjectState,const ImportMidiFile&,midi::FileReport&);
}
