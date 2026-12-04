#pragma once
#include <cstdint>

namespace opendaw::plugins
{
// Linux message-loop diagnostics; no audio-thread dispatch or logging.
std::uint64_t staleLinuxFdCallbacksDropped() noexcept;
}
