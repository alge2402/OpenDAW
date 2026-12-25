#pragma once
#include <juce_core/juce_core.h>
#include <cstdint>
#include <vector>
#include <optional>

namespace opendaw::bridge
{
using Json=juce::var;
inline constexpr int apiVersion=1;
inline constexpr std::size_t maxMessageBytes=65536,maxPageSize=64,maxQueueSize=64;
enum Access : unsigned {read=0,edit=1,destructive=2,external=4};
struct Tool {juce::String name,description;unsigned access{};Json schema;};
Json object(std::initializer_list<std::pair<juce::String,Json>>);
Json array();
Json id(std::uint64_t);
bool unsignedId(const Json&,std::uint64_t&);
juce::String encode(const Json&);
bool decode(const juce::String&,Json&,std::size_t limit=maxMessageBytes);
inline constexpr auto getEditorFrameTool="plugin_remote_window_get_frame";
inline constexpr auto mcpAccessPingTool = "mcp_access_ping";
inline constexpr std::size_t maxEditorJpegBytes=64*1024;
inline constexpr std::size_t maxEditorBase64Bytes=4*((maxEditorJpegBytes+2)/3);
inline std::size_t localReplyLimit(const juce::String& command)
{return command==getEditorFrameTool?maxEditorBase64Bytes+4096:maxMessageBytes;}
Json failure(const juce::String& code,const juce::String& message);
const std::vector<Tool>& tools();
const Tool* tool(const juce::String&);
unsigned effectiveToolAccess(const Tool&,const Json& arguments,bool instrumentEditing=false);
bool soundFontAssignment(const juce::String& name);
inline bool djTool(const juce::String& name){return name.startsWith("dj_") || name.startsWith("get_dj_") || name.startsWith("list_dj_") || name=="set_dj_mode" || name=="load_dj_deck";}
// Published LED names remain as inert compatibility entries; there is no LED service.
inline bool dspWriteTool(const juce::String& name)
{
    return name=="set_dsp_processing_mode" || name=="set_dsp_worker_count" ||
        name=="set_dsp_category_enabled" || name=="set_dsp_settings" || name=="reset_dsp_performance_counters";
}
inline bool dspTool(const juce::String& name)
{
    return name=="get_cpu_topology" || name.startsWith("get_dsp_") || dspWriteTool(name);
}
inline bool retiredLightGuideTool(const juce::String& name)
{
    return name=="get_light_guide_status" || name=="get_light_guide_colors" ||
           name=="set_light_guide_enabled" || name=="set_light_guide_zone_colors";
}
juce::String validate(const Tool&,const Json&);
Json toolList(std::size_t offset=0,std::size_t* next=nullptr);
struct Request {juce::String clientId,requestId,name,epoch;Json arguments;std::optional<std::uint64_t> revision;Json session;std::uint64_t peerPid{};bool durableIdentity{},instrumentEditing{},cleanProjectSwitch{},projectDiscardApproved{},dspApproved{};};
inline bool remoteMcp(const Request& request)
{return request.session["remote"].isBool() && bool(request.session["remote"]);}
inline constexpr auto closeLocalMcp = "internal_close_local_mcp_session";
inline constexpr auto stdioMcpKeyVariable = "OPENDAW_MCP_STDIO_CLIENT_KEY";
inline constexpr auto closeRemoteMcp = "internal_close_remote_mcp_session";
// Validation produces a bounded, typed envelope before any DAW command is constructed.
bool parseRequest(const Json&,Request&,juce::String& error);
Json requestJson(const Request&);
}
