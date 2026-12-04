#pragma once

namespace opendaw::bridge
{
inline constexpr int defaultMcpIdleMinutes = 5;
inline constexpr int minMcpIdleMinutes = 1;
inline constexpr int maxMcpIdleMinutes = 60;
inline constexpr auto mcpIdlePolicyCommand = "mcp_idle_policy";
}
