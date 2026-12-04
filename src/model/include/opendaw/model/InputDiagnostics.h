#pragma once
#include <cstdint>
#include <memory>
#include <string_view>

namespace opendaw::diagnostics
{
enum class InputWindowRole { unknown, main, browser, editor, qaExternal, midi };
// Read-only observations. HWND identities are process-local diagnostics; no
// window titles, text, key codes, absolute pointer positions or paths are kept.
struct InputSnapshot
{
    bool cursorQuery{},guiQuery{},clipQuery{},visible{},suppressed{},nullCursor{},waitCursor{},clipRestricted{};
    bool pointOwned{},foregroundOwned{},captureOwned{};
    std::uintptr_t underPointer{},parent{},owner{},foreground{},focus{},active{},capture{},cursor{};
    std::uint32_t pointerThread{},guiThread{};
    InputWindowRole role{InputWindowRole::unknown};
    std::uint64_t heartbeatAgeMs{};
};
const char* inputWindowRoleName(InputWindowRole) noexcept;
InputSnapshot inputSnapshot(std::uint32_t guiThread,std::uint64_t lastPulseUs=0) noexcept;
// Numeric-only detail for the existing bounded JSONL writer.
void recordInputSnapshot(std::string_view code,const InputSnapshot&,std::string_view boundary={}) noexcept;
class InputWindowRegistration
{
public:
    InputWindowRegistration()=default;
    ~InputWindowRegistration();
    void set(std::uintptr_t nativeWindow,InputWindowRole);
    InputWindowRegistration(const InputWindowRegistration&)=delete;
    InputWindowRegistration& operator=(const InputWindowRegistration&)=delete;
private:std::uintptr_t window_{};
};
// One per GUI thread. Hooks observe only that thread, never replace a window
// procedure and never modify/consume a message. A worker samples at 10 Hz even
// while the GUI is blocked. Hooks only increment counters; they never log.
class InputMonitor
{
public:
    InputMonitor();
    ~InputMonitor();
    void pulse() noexcept;
    InputMonitor(const InputMonitor&)=delete;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
// Explicit native-call boundaries, on the calling thread, without any cursor
// repair: foreign cursor, capture, clipping and ShowCursor counts stay intact.
void inputCheckpoint(std::string_view boundary) noexcept;
}
