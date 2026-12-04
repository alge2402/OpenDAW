#pragma once
#include <opendaw/model/ProjectState.h>
#include <opendaw/control/Result.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace opendaw::control
{
inline const char* editorInputReason(Error error) noexcept
{
    switch(error)
    {
        case Error::editorWindowNotAuthorized: return "window_not_authorized";
        case Error::editorWindowClosed: return "window_closed";
        case Error::editorWindowHandleInvalid: return "window_handle_invalid";
        case Error::editorTargetNotFocused: return "target_window_not_focused";
        case Error::editorModalDialogBlocking: return "modal_dialog_blocking";
        case Error::editorInputQueueFull: return "input_queue_full";
        case Error::editorHostSessionMismatch: return "host_session_mismatch";
        case Error::staleRevision: return "stale_frame";
        case Error::invalidPosition: return "invalid_coordinates";
        case Error::invalidPluginParameter: return "invalid_input";
        default: return "native_input_rejected";
    }
}
enum class EditorInputKind {move,down,up,wheel,keyDown,keyUp,release};
struct EditorInput
{
    EditorInputKind kind{};double x{},y{},wheelX{},wheelY{};int button{},key{},modifiers{},width{},height{};
    std::string text;std::uint64_t sequence{},frame{};
    int clicks{1};
};
struct EditorFrame
{
    std::uint64_t sequence{},inputSequence{};int width{},height{},logicalWidth{},logicalHeight{};
    double capturedMs{},captureCostMs{},encodeCostMs{};std::vector<std::uint8_t> jpeg;
    double receivedMs{}; // Time on the host that serves the frame to its viewer.
};
// Check JPEG dimensions before invoking a decoder on untrusted peer data.
inline bool editorJpegSize(const std::vector<std::uint8_t>& bytes,int width,int height)
{
    if(bytes.size()<4 || bytes[0]!=0xff || bytes[1]!=0xd8)return false;
    std::size_t at=2;
    while(at+3<bytes.size())
    {
        if(bytes[at++]!=0xff)return false;while(at<bytes.size() && bytes[at]==0xff)++at;if(at>=bytes.size())return false;
        const auto marker=bytes[at++];if(marker==0xda || marker==0xd9)return false;if(marker==0x01 || (marker>=0xd0 && marker<=0xd7))continue;
        if(at+2>bytes.size())return false;const auto length=std::size_t(bytes[at])*256+bytes[at+1];if(length<2 || at+length>bytes.size())return false;
        if((marker>=0xc0 && marker<=0xc3) || (marker>=0xc5 && marker<=0xc7) || (marker>=0xc9 && marker<=0xcb) || (marker>=0xcd && marker<=0xcf))
        {if(length<8)return false;return int(bytes[at+3])*256+bytes[at+4]==height && int(bytes[at+5])*256+bytes[at+6]==width && width>0 && width<=1200 && height>0 && height<=900;}
        at+=length;
    }
    return false;
}
struct EditorRequester
{
    std::string hostName;
    std::function<bool()> stillAuthorized;
};
struct EditorStatus
{
    std::string state{"unsupported"},request,token,error,backend,name,approval,host;
    model::ObjectId slot{};int width{},height{};
    std::uint64_t captured{},encoded{},dropped{},inputs{},inputSequence{};double captureCostMs{},encodeCostMs{};
};
}
