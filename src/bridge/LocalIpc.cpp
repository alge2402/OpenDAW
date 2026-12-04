#include <opendaw/bridge/LocalIpc.h>
#include <array>
#include <atomic>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#include <sddl.h>
#endif
namespace opendaw::bridge
{
#if JUCE_WINDOWS
namespace
{
struct Handle{HANDLE h{INVALID_HANDLE_VALUE};Handle()=default;explicit Handle(HANDLE v):h(v){}~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}operator HANDLE()const{return h;}Handle(const Handle&)=delete;};
juce::String sid()
{
    HANDLE raw{};if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&raw))return {};Handle token(raw);DWORD size{};GetTokenInformation(token,TokenUser,nullptr,0,&size);std::vector<std::byte> bytes(size);
    if(!GetTokenInformation(token,TokenUser,bytes.data(),size,&size))return {};LPWSTR text{};if(!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(bytes.data())->User.Sid,&text))return {};juce::String result(text);LocalFree(text);return result;
}
bool waitIo(HANDLE pipe,OVERLAPPED& ov,HANDLE stop,unsigned timeout)
{
    HANDLE events[]{ov.hEvent,stop};const DWORD result=WaitForMultipleObjects(stop?2:1,events,FALSE,timeout);
    if(result==WAIT_OBJECT_0)return true;
    CancelIoEx(pipe,&ov);DWORD ignored{};GetOverlappedResult(pipe,&ov,&ignored,TRUE);return false;
}
bool transfer(HANDLE pipe,void* data,DWORD bytes,bool write,HANDLE stop,unsigned timeout)
{
    DWORD offset{};while(offset<bytes)
    {
        Handle event(CreateEventW(nullptr,TRUE,FALSE,nullptr));if(!event.h)return false;OVERLAPPED ov{};ov.hEvent=event;
        DWORD done{};BOOL ok=write?WriteFile(pipe,static_cast<char*>(data)+offset,bytes-offset,&done,&ov):ReadFile(pipe,static_cast<char*>(data)+offset,bytes-offset,&done,&ov);
        if(!ok){if(GetLastError()!=ERROR_IO_PENDING||!waitIo(pipe,ov,stop,timeout)||!GetOverlappedResult(pipe,&ov,&done,FALSE))return false;}
        if(!done)return false;offset+=done;
    }return true;
}
bool send(HANDLE pipe,const Json& v,HANDLE stop,unsigned timeout,std::size_t limit=maxMessageBytes)
{
    const auto text=encode(v);const auto bytes=text.getNumBytesAsUTF8();if(bytes>limit)return false;
    std::uint32_t count=static_cast<std::uint32_t>(bytes);return transfer(pipe,&count,4,true,stop,timeout)&&transfer(pipe,const_cast<char*>(text.toRawUTF8()),count,true,stop,timeout);
}
bool receive(HANDLE pipe,Json& v,HANDLE stop,unsigned timeout,std::size_t limit=maxMessageBytes)
{
    std::uint32_t count{};if(!transfer(pipe,&count,4,false,stop,timeout)||!count||count>limit)return false;
    std::vector<char> bytes(count+1);if(!transfer(pipe,bytes.data(),count,false,stop,timeout)||!juce::CharPointer_UTF8::isValidString(bytes.data(),static_cast<int>(count)))return false;
    return decode(juce::String::fromUTF8(bytes.data(),static_cast<int>(count)),v,limit);
}
HANDLE createPipe(bool first, LocalChannel channel)
{
    const auto owner=sid();if(owner.isEmpty())return INVALID_HANDLE_VALUE;
    PSECURITY_DESCRIPTOR descriptor{};const auto sddl="D:P(A;;GA;;;"+owner+")";
    if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.toWideCharPointer(),SDDL_REVISION_1,&descriptor,nullptr))return INVALID_HANDLE_VALUE;
    SECURITY_ATTRIBUTES attrs{sizeof(SECURITY_ATTRIBUTES),descriptor,FALSE};
    const auto pipe=CreateNamedPipeW(localEndpoint(channel).toWideCharPointer(),PIPE_ACCESS_DUPLEX|FILE_FLAG_OVERLAPPED|(first?FILE_FLAG_FIRST_PIPE_INSTANCE:0),PIPE_TYPE_BYTE|PIPE_READMODE_BYTE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS,4,65536,65536,1000,&attrs);
    LocalFree(descriptor);return pipe;
}
}
juce::String localEndpoint(LocalChannel channel){const auto suffix=juce::SystemStats::getEnvironmentVariable("OPENDAW_AI_PIPE_SUFFIX",{});return (channel == LocalChannel::accessPing ? "\\\\.\\pipe\\OpenDAW.Access.v1." : "\\\\.\\pipe\\OpenDAW.AI.v1.")+sid()+(suffix.isNotEmpty() && suffix.length()<=64 && suffix.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")?"."+suffix:juce::String{});}
struct LocalServer::Impl
{
    Handler handler;Handle stopEvent{CreateEventW(nullptr,TRUE,FALSE,nullptr)};std::vector<std::thread> threads;std::atomic<bool> active{};
    LocalChannel channel{LocalChannel::bridge};
    void run(HANDLE initial)
    {
        auto current=initial;
        for(;;)
        {
            Handle pipe(current);if(pipe.h==INVALID_HANDLE_VALUE)break;
            if(WaitForSingleObject(stopEvent,0)==WAIT_OBJECT_0)break;
            Handle event(CreateEventW(nullptr,TRUE,FALSE,nullptr));OVERLAPPED ov{};ov.hEvent=event;
            const BOOL ok=ConnectNamedPipe(pipe,&ov);const auto error=ok?ERROR_SUCCESS:GetLastError();
            const bool connected=ok||error==ERROR_PIPE_CONNECTED||(error==ERROR_IO_PENDING&&waitIo(pipe,ov,stopEvent,INFINITE));
            if(connected)
            {
                Json request;
                if(receive(pipe,request,stopEvent,3000))
                {
                    Json result;try{ULONG peerPid{};if(!GetNamedPipeClientProcessId(pipe,&peerPid))peerPid=0;result=handler(request,std::uint64_t(peerPid));}catch(...){result=failure("internal_error","IPC request failed");}
                    // DisconnectNamedPipe discards unread buffered bytes. A bounded
                    // acknowledgement proves the client consumed the full frame;
                    // FlushFileBuffers would allow an unresponsive client to hang us.
                    if(send(pipe,result,stopEvent,3000,localReplyLimit(request["command"].toString()))){unsigned char ack{};(void)transfer(pipe,&ack,1,false,stopEvent,1000);}
                }
                DisconnectNamedPipe(pipe);
            }
            if(WaitForSingleObject(stopEvent,0)==WAIT_OBJECT_0)break;
            CloseHandle(pipe.h);pipe.h=INVALID_HANDLE_VALUE;
            current=createPipe(false, channel);
        }
    }
};
LocalServer::LocalServer():impl_(std::make_unique<Impl>()){}
LocalServer::~LocalServer(){stop();}
bool LocalServer::start(Handler handler, LocalChannel channel)
{
    if(impl_->active)return true;std::array<HANDLE,4> handles{};
    for(std::size_t i=0;i<handles.size();++i){handles[i]=createPipe(i==0, channel);if(handles[i]==INVALID_HANDLE_VALUE){for(std::size_t k=0;k<i;++k)CloseHandle(handles[k]);return false;}}
    ResetEvent(impl_->stopEvent);impl_->channel=channel;impl_->handler=std::move(handler);impl_->active=true;
    std::size_t started{};try{impl_->threads.reserve(4);for(auto pipe:handles){impl_->threads.emplace_back([this,pipe]{impl_->run(pipe);});++started;}}
    catch(...){SetEvent(impl_->stopEvent);for(auto& thread:impl_->threads)if(thread.joinable())thread.join();impl_->threads.clear();for(auto i=started;i<handles.size();++i)CloseHandle(handles[i]);impl_->active=false;return false;}return true;
}
void LocalServer::stop(){if(!impl_->active.exchange(false))return;SetEvent(impl_->stopEvent);for(auto& t:impl_->threads)if(t.joinable())t.join();impl_->threads.clear();impl_->handler={};}
bool LocalServer::running()const{return impl_->active;}
Json localExchange(const Json& request, unsigned timeout, LocalChannel channel)
{
    const auto endpoint=localEndpoint(channel);if(!WaitNamedPipeW(endpoint.toWideCharPointer(),std::min(timeout,200u)))return failure("daw_unavailable","OpenDAW is not running, AI Bridge is disabled, or all local slots are busy");
    Handle pipe(CreateFileW(endpoint.toWideCharPointer(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr));
    if(pipe.h==INVALID_HANDLE_VALUE)return failure("daw_unavailable","Cannot connect to the current user's DAW pipe");
    if(!send(pipe,request,nullptr,timeout))return failure("outcome_unknown","IPC write interrupted. No automatic retry; retain the request ID");
    Json response;if(!receive(pipe,response,nullptr,timeout,localReplyLimit(request["command"].toString())))return failure("outcome_unknown","IPC response interrupted. No automatic retry; retain the request ID");unsigned char ack=0xac;(void)transfer(pipe,&ack,1,true,nullptr,500);return response;
}
#elif ! JUCE_LINUX && ! JUCE_MAC
struct LocalServer::Impl{};
LocalServer::LocalServer():impl_(std::make_unique<Impl>()){}LocalServer::~LocalServer()=default;
bool LocalServer::start(Handler, LocalChannel){return false;}void LocalServer::stop(){}bool LocalServer::running()const{return false;}
juce::String localEndpoint(LocalChannel){return {};}
Json localExchange(const Json&, unsigned, LocalChannel){return failure("platform_unavailable","The phase-1 local IPC backend is Windows named pipes");}
#endif
}
