#pragma once
#include <opendaw/bridge/Protocol.h>
#include <opendaw/control/CommandService.h>

namespace opendaw::bridge
{
// Private, versioned GUI protocol. This does not add or alter any MCP tool.
Json encodeRemoteUiCommand(const control::Command&);
std::optional<control::Command> decodeRemoteUiCommand(const Json&);
unsigned remoteUiCommandGroups(const control::Command&);
}
