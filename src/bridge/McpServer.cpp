#include <opendaw/bridge/LocalIpc.h>
#include <opendaw/bridge/McpIdleTimeout.h>
#include <opendaw/UpdateGate.h>
#include <array>
#include <condition_variable>
#include <deque>
#include <iostream>
#include <mutex>
#include <set>
#include <thread>
#if JUCE_WINDOWS
#include <winsock2.h>
#include <windows.h>
#elif JUCE_LINUX
#include <cerrno>
#include <poll.h>
#include <unistd.h>
#endif
#if OPENDAW_MCP_HTTPS
#include "McpHttpServer.h"
#include <mbedtls/entropy.h>
#endif

namespace opendaw::bridge
{
namespace
{
class StdioInput
{
public:
    bool get(char& ch)
    {
        while(next_==size_)
        {
            if(update::pending())return false;
#if JUCE_WINDOWS
            const auto input=GetStdHandle(STD_INPUT_HANDLE);
            if(GetFileType(input)==FILE_TYPE_CHAR)return bool(std::cin.get(ch));
            DWORD available=static_cast<DWORD>(bytes_.size()),count{};
            if(GetFileType(input)==FILE_TYPE_PIPE && !PeekNamedPipe(input,nullptr,0,nullptr,&available,nullptr))
                return false;
            if(!available){std::this_thread::sleep_for(std::chrono::milliseconds(25));continue;}
            if(!ReadFile(input,bytes_.data(),juce::jmin(available,static_cast<DWORD>(bytes_.size())),&count,nullptr) || !count)
                return false;
#elif JUCE_LINUX
            pollfd input{STDIN_FILENO,POLLIN,0};
            const auto ready=poll(&input,1,100);
            if(!ready || (ready<0 && errno==EINTR))continue;
            if(ready<0)return false;
            const auto count=::read(STDIN_FILENO,bytes_.data(),bytes_.size());
            if(count<0 && errno==EINTR)continue;
            if(count<=0)return false;
#else
            return bool(std::cin.get(ch));
#endif
#if JUCE_WINDOWS || JUCE_LINUX
            next_=0;size_=static_cast<std::size_t>(count);
#endif
        }
        ch=bytes_[next_++];return true;
    }
private:
    std::array<char,4096> bytes_{};
    std::size_t next_{},size_{};
};

Json rpcError(const Json& id,int code,const juce::String& message,Json data={}){auto e=object({{"code",code},{"message",message}});if(!data.isVoid())e.getDynamicObject()->setProperty("data",data);return object({{"jsonrpc","2.0"},{"id",id},{"error",e}});}
Json rpcResult(const Json& id,Json value){return object({{"jsonrpc","2.0"},{"id",id},{"result",value}});}
Json serverInfo(){return object({{"name","OpenDAW-MCP-Server"},{"version",OPENDAW_VERSION}});}
Json versions(){auto a=array();for(const auto* s:{"2026-07-28","2025-11-25","2025-06-18","2024-11-05"})a.append(s);return a;}
Json resources(){auto a=array();for(const auto* key:{"project","tracks","markers","tempo","soundfont","api"})a.append(object({{"uri",juce::String("opendaw://")+key},{"name",juce::String("OpenDAW ")+key},{"mimeType","application/json"}}));return a;}
struct Server
{
    juce::String clientId=juce::Uuid().toString(),legacyVersion,clientName="MCP client",sessionToken=juce::Uuid().toString().removeCharacters("-")+juce::Uuid().toString().removeCharacters("-");bool initialized{},ready{};
    bool remote{},allowWrites{},usedBridge{};
    juce::String httpTransport, stdioCredential;
    Json httpAuthorization;
    Json localCommand(const juce::String& name, const Json& args, const juce::String& requestId,
                      bool transportReadOnly, unsigned timeout = 5000)
    {
        Request request;
        request.clientId=clientId;
        request.name=name;
        request.arguments=args;
        request.session=object({{"token",sessionToken},{"name",clientName},{"readOnly",transportReadOnly}});
        if(remote)
        {
            request.session.getDynamicObject()->setProperty("name","MCP: "+clientName.substring(0,89));
            request.session.getDynamicObject()->setProperty("remote",true);
            request.session.getDynamicObject()->setProperty("httpTransport",httpTransport);
            if (!transportReadOnly && httpAuthorization.isObject())
                request.session.getDynamicObject()->setProperty("httpAuthorization",httpAuthorization);
        }
        if (!remote && stdioCredential.isNotEmpty())
            request.session.getDynamicObject()->setProperty("stdioCredential",stdioCredential);
        request.requestId=requestId;
        usedBridge=true;
        return localExchange(requestJson(request),timeout);
    }

    Json command(juce::String name,Json args)
    {
        const auto* definition=tool(name);const auto problem=definition?validate(*definition,args):"Unknown tool";
        if(problem.isNotEmpty())return failure("invalid_parameters",problem);
        const bool transportReadOnly=(remote&&!allowWrites) ||
            juce::SystemStats::getEnvironmentVariable("OPENDAW_MCP_READ_ONLY",{})=="1";
        if((definition->access || name==getEditorFrameTool) && transportReadOnly)
        {
            (void)command("get_application_info",object({}));
            auto response=failure("permission_denied","This MCP connection is configured read-only; start a separate writable connection, then authorize it in DAW Options > KI / MCP");response.getDynamicObject()->setProperty("reason","transport_read_only");return response;
        }
        // Retired published commands are inert even when no DAW is connected.
        if(retiredLightGuideTool(name))return object({{"ok",false},{"code","not_supported"},{"status","not_supported"},{"supported",false},{"message","S61 MK2 Light Guide wurde eingestellt; keine LED-/HID-Steuerung. MIDI-Keyboard, Performance, Arranger und Style-Editor bleiben verfuegbar."}});
        auto reply = localCommand(name,args,definition->access?args["request_id"].toString():juce::Uuid().toString(),transportReadOnly);
        if (!remote && name == mcpAccessPingTool && reply["code"].toString() == "daw_unavailable")
            return localExchange(object({{"command", mcpAccessPingTool}}), 2000, LocalChannel::accessPing);
        return reply;
    }
    Json process(const Json& request)
    {
        const auto requestId=request["id"];const auto method=request["method"].toString();const auto params=request.hasProperty("params")?request["params"]:object({});
        if(request["jsonrpc"].toString()!="2.0"||!request["method"].isString()||!params.isObject()||!(requestId.isString()||requestId.isInt()||requestId.isInt64()))return rpcError(requestId,-32600,"Invalid JSON-RPC request");
        const auto metadata=params["_meta"];const auto protocol=metadata["io.modelcontextprotocol/protocolVersion"].toString();const bool modern=protocol.isNotEmpty();
        if(modern)
        {
            if(protocol!="2026-07-28")return rpcError(requestId,-32022,"Unsupported protocol version",object({{"supported",versions()},{"requested",protocol}}));
            const auto info=metadata["io.modelcontextprotocol/clientInfo"];
            if(!info.isObject()||!info["name"].isString()||!info["version"].isString()||!metadata["io.modelcontextprotocol/clientCapabilities"].isObject())return rpcError(requestId,-32602,"Missing required modern MCP metadata");
        }
        if(modern)clientName=metadata["io.modelcontextprotocol/clientInfo"]["name"].toString().substring(0,96);
        if(method=="initialize")
        {
            if(modern)return rpcError(requestId,-32601,"Modern MCP uses server/discover and per-request metadata");
            if(initialized)return rpcError(requestId,-32600,"Already initialized");
            if(!params["protocolVersion"].isString()||!params["clientInfo"].isObject()||!params["capabilities"].isObject())return rpcError(requestId,-32602,"Invalid initialize parameters");
            legacyVersion=params["protocolVersion"].toString();if(legacyVersion!="2025-11-25"&&legacyVersion!="2025-06-18"&&(remote||legacyVersion!="2024-11-05"))legacyVersion="2025-11-25";
            clientName=params["clientInfo"]["name"].toString().substring(0,96);initialized=true;return rpcResult(requestId,object({{"protocolVersion",legacyVersion},{"capabilities",object({{"tools",object({})},{"resources",object({})}})},{"serverInfo",serverInfo()},{"instructions","Enable AI Bridge and grant permissions in OpenDAW Options > KI / MCP. Read project revision and bridge_epoch before edits. Writes require a unique request_id; never blindly retry interrupted writes. File operations return operation_id for get_operation."}}));
        }
        if(method=="server/discover")
        {
            if(!modern)return rpcError(requestId,-32602,"server/discover requires modern per-request metadata");
            return rpcResult(requestId,object({{"resultType","complete"},{"supportedVersions",versions()},{"capabilities",object({{"tools",object({})},{"resources",object({})}})},{"_meta",object({{"io.modelcontextprotocol/serverInfo",serverInfo()}})},{"ttlMs",3600000},{"cacheScope","public"}}));
        }
        if(!modern&&(!initialized||!ready))return rpcError(requestId,-32600,"Initialize and send notifications/initialized first");
        auto finish=[&](Json value,bool cache=false){if(modern){value.getDynamicObject()->setProperty("resultType","complete");if(cache){value.getDynamicObject()->setProperty("ttlMs",0);value.getDynamicObject()->setProperty("cacheScope","private");}}return rpcResult(requestId,value);};
        if(method=="ping")return finish(object({}));
        if(method=="tools/list")
        {
            std::uint64_t offset=0;if(params.hasProperty("cursor")&&(!unsignedId(params["cursor"],offset)||offset>=tools().size()))return rpcError(requestId,-32602,"Invalid tool cursor");std::size_t next=0;auto page=object({{"tools",toolList(std::size_t(offset),&next)}});if(next)page.getDynamicObject()->setProperty("nextCursor",id(next));return finish(page,true);
        }
        if(method=="tools/call")
        {
            const auto name=params["name"].toString();const auto* definition=tool(name);if(!definition)return rpcError(requestId,-32602,"Unknown tool");
            const auto args=params.hasProperty("arguments")?params["arguments"]:object({});const auto invalid=validate(*definition,args);if(invalid.isNotEmpty())return rpcError(requestId,-32602,invalid);
            auto value=command(name,args);Json image;
            if(name==getEditorFrameTool && bool(value["ok"]))
            {
                const auto jpeg=value["_editor_jpeg"];
                value.getDynamicObject()->removeProperty("_editor_jpeg");
                if(jpeg.isString() && jpeg.toString().isNotEmpty() && jpeg.toString().length()<=int(maxEditorBase64Bytes))
                    image=object({{"type","image"},{"mimeType","image/jpeg"},{"data",jpeg}});
                else value=failure("invalid_frame","DAW did not return a bounded JPEG");
            }
            auto content=array();content.append(object({{"type","text"},{"text",encode(value)}}));
            if(image.isObject())content.append(image);
            auto valueResult=object({{"content",content},{"isError",!bool(value["ok"])}});
            if(modern||legacyVersion!="2024-11-05")valueResult.getDynamicObject()->setProperty("structuredContent",value);return finish(valueResult);
        }
        if(method=="resources/list")return finish(object({{"resources",resources()}}),true);
        if(method=="resources/templates/list")return finish(object({{"resourceTemplates",array()}}),true);
        if(method=="resources/read")
        {
            const auto uri=params["uri"].toString();Json value;
            if(uri=="opendaw://api")value=object({{"api_version",apiVersion},{"tools",toolList()},{"tool_count",int(tools().size())},{"tool_discovery","Use tools/list and follow nextCursor for the complete bounded catalog"},{"transport",
                remote ? "Streamable HTTP (" + httpTransport + ") to protected current-user IPC" :
               #if JUCE_LINUX
                "stdio MCP to protected current-user Unix-domain socket; no TCP"
               #else
                "stdio MCP to current-user Windows named pipe; no TCP"
               #endif
            }});
            else
            {
                juce::String name;if(uri=="opendaw://project")name="get_project_info";else if(uri=="opendaw://tracks")name="list_tracks";else if(uri=="opendaw://markers")name="list_markers";else if(uri=="opendaw://tempo")name="get_tempo_map";else if(uri=="opendaw://soundfont")name="get_default_soundfont_status";else return rpcError(requestId,-32602,"Unknown resource URI");
                value=command(name,object({}));if(!bool(value["ok"]))return rpcError(requestId,1001,value["message"].toString());
            }
            auto contents=array();
            auto content=[&]{return object({{"uri",uri},{"mimeType","application/json"},{"text",encode(value)}});};
            if(uri=="opendaw://api"){
                auto* definitions=value["tools"].getArray();
                while(definitions&&!definitions->isEmpty()&&encode(content()).getNumBytesAsUTF8()>maxMessageBytes-2048)definitions->removeLast();
                if(definitions&&std::size_t(definitions->size())<tools().size())value.getDynamicObject()->setProperty("next_tool_cursor",id(std::size_t(definitions->size())));
            }
            contents.append(content());return finish(object({{"contents",contents}}),true);
        }
        return rpcError(requestId,-32601,"Method not found");
    }
};

#if OPENDAW_MCP_HTTPS
juce::String secureSessionToken()
{
    unsigned char bytes[32]{};
    mbedtls_entropy_context entropy;
    mbedtls_entropy_init(&entropy);
    const auto status=mbedtls_entropy_func(&entropy,bytes,sizeof(bytes));
    mbedtls_entropy_free(&entropy);
    if(status!=0)throw std::runtime_error("MCP session randomness is unavailable");
    return juce::String::toHexString(bytes,sizeof(bytes),0);
}

McpHttpResponse jsonResponse(int status,const Json& value)
{
    return {status,encode(value).toStdString()};
}

bool accepts(const std::string& header,std::string_view media)
{
    const auto values=juce::StringArray::fromTokens(juce::String(header),",","");
    for(const auto& value:values)
    {
        if(!value.upToFirstOccurrenceOf(";",false,false).trim().equalsIgnoreCase(juce::String(media.data(),media.size())))continue;
        const auto parameters=juce::StringArray::fromTokens(value.fromFirstOccurrenceOf(";",false,false),";","");
        bool allowed=true;
        for(const auto& param:parameters)
            if(param.trimStart().startsWithIgnoreCase("q="))allowed=param.trimStart().substring(2).getDoubleValue()>0.0;
        if(allowed)return true;
    }
    return false;
}

class RemoteSessions
{
    using Clock=std::chrono::steady_clock;
    struct Session
    {
        Server server;
        std::mutex mutex;
        Clock::time_point lastUse;
        bool closed{};
        ~Session()
        {
            if(server.usedBridge)
            {
                try { (void)server.localCommand(closeRemoteMcp,object({}),juce::Uuid().toString(),!server.allowWrites,500); }
                catch(...) {}
            }
        }
    };

public:
    McpHttpResponse dispatch(const McpHttpRequest& http,McpHttpPolicy access)
    {
        if(http.method!="POST" && http.method!="GET" && http.method!="DELETE")
            return {405,{},"Allow: POST, DELETE\r\n"};
        Json request;
        bool initialize{};
        if(http.method=="POST")
        {
            const auto accept=http.header("accept");
            if(!accepts(accept,"application/json") || !accepts(accept,"text/event-stream"))return {406};
            const auto n=static_cast<int>(http.body.size());
            if(n==0 || http.body.find('\0')!=http.body.npos ||
                !juce::CharPointer_UTF8::isValidString(http.body.data(),n) ||
                !decode(juce::String::fromUTF8(http.body.data(),n),request))
                return jsonResponse(400,rpcError({},-32700,"Invalid UTF-8/JSON object or nesting limit"));
            if(request["jsonrpc"].toString()!="2.0" || !request["method"].isString() ||
                (request.hasProperty("params") && !request["params"].isObject()) ||
                (request.hasProperty("id") && !(request["id"].isString() || request["id"].isInt() || request["id"].isInt64())))
                return jsonResponse(400,rpcError({},-32600,"Invalid JSON-RPC message"));
            if(request["params"]["_meta"]["io.modelcontextprotocol/protocolVersion"].isString())
                return jsonResponse(400,rpcError(request["id"],-32600,"Streamable HTTP uses MCP initialize (2025-11-25 or 2025-06-18)"));
            initialize=request["method"].toString()=="initialize";
        }

        const auto id=http.header("mcp-session-id");
        const auto protocol=http.header("mcp-protocol-version");
        if(!protocol.empty() && protocol!="2025-11-25" && protocol!="2025-06-18")return {400};
        if(initialize)
        {
            if(!id.empty() || !request.hasProperty("id"))return {400};
            auto session=std::make_shared<Session>();
            session->server.remote=true;
            session->server.allowWrites=access.allowWrites;
            if (!access.verifier.empty())
                session->server.httpAuthorization = object({{"verifier",juce::String(access.verifier)},
                    {"reference",juce::String(access.reference)},{"proof",juce::String(access.bridgeProof)}});
            switch (access.transport)
            {
                case McpHttpTransport::https: session->server.httpTransport="https"; break;
                case McpHttpTransport::lanHttp: session->server.httpTransport="lan-http"; break;
                case McpHttpTransport::loopbackToken: session->server.httpTransport="loopback-http-token"; break;
                case McpHttpTransport::loopbackSession: session->server.httpTransport="loopback-http-session"; break;
            }
            session->server.sessionToken=secureSessionToken();
            const auto result=session->server.process(request);
            if(!session->server.initialized)return jsonResponse(200,result);
            const auto newId=secureSessionToken().toStdString();
            std::vector<std::shared_ptr<Session>> expired;
            {
                std::lock_guard lock(mutex_);
                prune(expired);
                if(sessions_.size()>=16)return {503};
                session->lastUse=Clock::now();
                if(!sessions_.emplace(newId,session).second)return {503};
            }
            auto response=jsonResponse(200,result);
            response.headers="Mcp-Session-Id: "+newId+"\r\n";
            return response;
        }
        if(id.empty())return {400};
        if(id.size()!=64 || id.find_first_not_of("0123456789abcdef")!=id.npos)return {404};
        std::shared_ptr<Session> session;
        std::vector<std::shared_ptr<Session>> expired;
        {
            std::lock_guard lock(mutex_);
            prune(expired);
            const auto found=sessions_.find(id);
            if(found==sessions_.end())return {404};
            session=found->second;
            if (session->server.httpAuthorization["verifier"].toString().toStdString() != access.verifier)
                return {403};
            session->lastUse=Clock::now();
        }
        // Keep per-session calls ordered and bound the queue via the TLS worker pool.
        std::lock_guard lock(session->mutex);
        if(session->closed)return {404};
        auto& server=session->server;
        if(!protocol.empty() && protocol!=server.legacyVersion.toStdString())return {400};
        if(http.method=="GET")return {405,{},"Allow: POST, DELETE\r\n"};
        if(http.method=="DELETE")
        {
            session->closed=true;
            std::lock_guard registryLock(mutex_);
            sessions_.erase(id);
            return {204};
        }
        if(!request.hasProperty("id"))
        {
            const auto method=request["method"].toString();
            if(!method.startsWith("notifications/"))return {400};
            if (method=="notifications/initialized" && !server.ready)
            {
                server.ready=true;
                (void)server.command("get_application_info",object({}));
            }
            return {202};
        }
        return jsonResponse(200,server.process(request));
    }

private:
    void prune(std::vector<std::shared_ptr<Session>>& expired)
    {
        const auto now=Clock::now();
        if (now >= nextIdlePolicyCheck_)
        {
            const auto reply = localExchange(object({{"command", mcpIdlePolicyCommand}}), 100, LocalChannel::accessPing);
            const auto minutes = int(reply["data"]["minutes"]);
            if (bool(reply["ok"]) && minutes >= minMcpIdleMinutes && minutes <= maxMcpIdleMinutes)
                idleTimeout_ = std::chrono::minutes(minutes);
            nextIdlePolicyCheck_ = Clock::now() + std::chrono::seconds(1);
        }
        std::erase_if(sessions_,[&](const auto& entry)
        {
            if(now-entry.second->lastUse<idleTimeout_)return false;
            expired.push_back(entry.second);
            return true;
        });
    }
    std::mutex mutex_;
    std::map<std::string,std::shared_ptr<Session>> sessions_;
    std::chrono::minutes idleTimeout_{defaultMcpIdleMinutes};
    Clock::time_point nextIdlePolicyCheck_{};
};

int runHttps(int argc,char** argv, bool managed = false)
{
    RemoteSessions sessions;
    const auto handler = [&](const McpHttpRequest& request, McpHttpPolicy access)
    {
        return sessions.dispatch(request, access);
    };
    return managed ? runManagedMcp(handler) : runMcpHttps(argc, argv, handler);
}
#endif
}
int run()
{
    Server server;
    const auto key = juce::SystemStats::getEnvironmentVariable(stdioMcpKeyVariable,{});
    if (key.isNotEmpty())
        server.stdioCredential = key.length() == 64 && key.containsOnly("0123456789abcdef") ? key : "invalid";
    std::mutex mutex,output;std::condition_variable cv;std::deque<Json> queue;std::set<juce::String> cancelled;bool eof=false;
    auto emit=[&](const Json& value){std::lock_guard lock(output);std::cout<<encode(value).toStdString()<<'\n'<<std::flush;};
    std::thread worker([&]
    {
        for(;;)
        {
            Json request;bool cancel=false;{std::unique_lock lock(mutex);cv.wait(lock,[&]{return eof||!queue.empty();});if(queue.empty())break;request=std::move(queue.front());queue.pop_front();cancel=cancelled.erase(encode(request["id"]))>0;}
            if(!request.hasProperty("id")){if(request["method"].toString()=="notifications/initialized"&&server.initialized)server.ready=true;continue;}
            if(cancel)continue;
            try{emit(server.process(request));}catch(...){emit(rpcError(request["id"],-32603,"Internal server error"));}
        }
    });
    std::string line;line.reserve(maxMessageBytes);bool oversized=false;char ch{};
    StdioInput input;
    while(input.get(ch))
    {
        if(ch!='\n'){if(line.size()<maxMessageBytes)line.push_back(ch);else oversized=true;continue;}
        if(oversized){emit(rpcError({},-32700,"Message exceeds 65536 bytes"));line.clear();oversized=false;continue;}
        if(!line.empty()&&line.back()=='\r')line.pop_back();Json request;
        if(!juce::CharPointer_UTF8::isValidString(line.data(),static_cast<int>(line.size()))||!decode(juce::String::fromUTF8(line.data(),static_cast<int>(line.size())),request)){emit(rpcError({},-32700,"Invalid UTF-8/JSON object or nesting limit"));line.clear();continue;}
        line.clear();bool full=false;
        if(request["jsonrpc"].toString()!="2.0"||!request["method"].isString()||(request.hasProperty("params")&&!request["params"].isObject())){emit(rpcError(request["id"],-32600,"Invalid JSON-RPC request"));continue;}
        {std::lock_guard lock(mutex);
            if(!request.hasProperty("id")&&request["method"].toString()=="notifications/cancelled"){const auto key=encode(request["params"]["requestId"]);if(cancelled.size()<64&&std::any_of(queue.begin(),queue.end(),[&](const auto& queued){return queued.hasProperty("id")&&encode(queued["id"])==key;}))cancelled.insert(key);continue;}
            if(queue.size()>=32)full=true;else queue.push_back(std::move(request));
        }
        if(full&&request.hasProperty("id"))emit(rpcError(request["id"],1002,"Bounded MCP request queue is full"));cv.notify_one();
    }
    {std::lock_guard lock(mutex);eof=true;if(update::pending())queue.clear();}cv.notify_all();worker.join();
    if (server.usedBridge)
        (void)server.localCommand(closeLocalMcp,object({}),juce::Uuid().toString(),false,500);
    return 0;
}
}
int main(int argc,char** argv)
{
    if(opendaw::update::pending()){std::cerr<<"OpenDAW installation is being updated.\n";return 75;}
    if(argc==2&&std::string_view(argv[1])=="--version")
    {
        std::cerr<<"OpenDAW-MCP-Server "<<OPENDAW_VERSION<<"; MCP 2026-07-28 + legacy\n";
        return 0;
    }
    #if OPENDAW_MCP_HTTPS
    if(argc==2&&std::string_view(argv[1])=="--managed")return opendaw::bridge::runHttps(argc,argv,true);
    if(argc>=2&&std::string_view(argv[1])=="--https")return opendaw::bridge::runHttps(argc,argv);
    #endif
    if(argc!=1)
    {
        std::cerr<<"Usage: OpenDAW-MCP-Server (MCP stdio)\n";
        #if OPENDAW_MCP_HTTPS
        std::cerr<<"   or: OpenDAW-MCP-Server --https --port PORT --path PATH --cert PEM --key PEM"
                    " [--bind IPv4] [--host HOST] [--allow-writes]\n";
        #endif
        return 2;
    }
    return opendaw::bridge::run();
}
