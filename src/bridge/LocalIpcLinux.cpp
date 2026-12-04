#include <opendaw/bridge/LocalIpc.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <climits>
#include <atomic>
#include <chrono>
#include <thread>

namespace opendaw::bridge
{
namespace
{
using Clock=std::chrono::steady_clock;
struct Fd
{
    int value{-1};
    Fd()=default;explicit Fd(int fd):value(fd){}
    ~Fd(){reset();}Fd(const Fd&)=delete;Fd& operator=(const Fd&)=delete;
    void reset(int fd=-1){if(value>=0)::close(value);value=fd;}
};
bool privateDirectory(const std::string& path)
{
    struct stat s{};return ::lstat(path.c_str(),&s)==0&&S_ISDIR(s.st_mode)&&s.st_uid==::geteuid()&&(s.st_mode&077)==0;
}
std::string directory()
{
    const auto runtime=juce::SystemStats::getEnvironmentVariable("XDG_RUNTIME_DIR",{}).toStdString();
    if(!runtime.empty()&&runtime.front()=='/'&&privateDirectory(runtime))return runtime;
    const auto standard=std::string("/run/user/")+std::to_string(::geteuid());
    if(privateDirectory(standard))return standard;
    return std::string("/tmp/opendaw-ai-")+std::to_string(::geteuid());
}
bool sameUser(int fd)
{
   #if JUCE_MAC
    uid_t user{};gid_t group{};return ::getpeereid(fd,&user,&group)==0&&user==::geteuid();
   #else
    struct ucred credentials{};socklen_t bytes=sizeof(credentials);
    return ::getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&credentials,&bytes)==0&&bytes==sizeof(credentials)&&credentials.uid==::geteuid();
   #endif
}
std::uint64_t peerProcess(int fd)
{
   #if JUCE_MAC
    pid_t pid{};socklen_t bytes=sizeof(pid);
    return ::getsockopt(fd,SOL_LOCAL,LOCAL_PEERPID,&pid,&bytes)==0 && bytes==sizeof(pid) && pid>0?std::uint64_t(pid):0;
   #else
    struct ucred credentials{};socklen_t bytes=sizeof(credentials);
    return ::getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&credentials,&bytes)==0 && bytes==sizeof(credentials) && credentials.uid==::geteuid() && credentials.pid>0?std::uint64_t(credentials.pid):0;
   #endif
}
int configureSocket(int fd)
{
   #if JUCE_MAC
    if(fd>=0){int one=1;if(fcntl(fd,F_SETFD,FD_CLOEXEC)<0||fcntl(fd,F_SETFL,O_NONBLOCK)<0||setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&one,sizeof(one))<0){::close(fd);return -1;}}
   #endif
    return fd;
}
int newSocket()
{
   #if JUCE_MAC
    return configureSocket(::socket(AF_UNIX,SOCK_STREAM,0));
   #else
    return ::socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
   #endif
}
int acceptSocket(int fd)
{
   #if JUCE_MAC
    return configureSocket(::accept(fd,nullptr,nullptr));
   #else
    return ::accept4(fd,nullptr,nullptr,SOCK_CLOEXEC|SOCK_NONBLOCK);
   #endif
}
int stopPipe(int* descriptors)
{
   #if JUCE_MAC
    if(::pipe(descriptors))return -1;
    for(int i=0;i<2;++i)if(fcntl(descriptors[i],F_SETFD,FD_CLOEXEC)<0||fcntl(descriptors[i],F_SETFL,O_NONBLOCK)<0){::close(descriptors[0]);::close(descriptors[1]);return -1;}return 0;
   #else
    return ::pipe2(descriptors,O_CLOEXEC|O_NONBLOCK);
   #endif
}
bool waitFd(int fd,short events,int stop,Clock::time_point deadline)
{
    for(;;)
    {
        const auto remaining=std::chrono::duration_cast<std::chrono::milliseconds>(deadline-Clock::now()).count();
        if(remaining<0)return false;
        pollfd descriptors[]={{fd,events,0},{stop,POLLIN,0}};
        const auto count=::poll(descriptors,stop>=0?2:1,int(std::min<std::int64_t>(remaining+1,INT_MAX)));
        if(count<0&&errno==EINTR)continue;
        if(count<=0||(stop>=0&&descriptors[1].revents))return false;
        return (descriptors[0].revents&(events|POLLHUP|POLLERR))!=0;
    }
}
bool transfer(int fd,void* data,std::size_t count,bool writing,int stop,Clock::time_point deadline)
{
    std::size_t done{};while(done<count)
    {
        if(!waitFd(fd,writing?POLLOUT:POLLIN,stop,deadline))return false;
        const auto result=writing?::send(fd,static_cast<char*>(data)+done,count-done,
           #if JUCE_MAC
            0
           #else
            MSG_NOSIGNAL
           #endif
            ): ::recv(fd,static_cast<char*>(data)+done,count-done,0);
        if(result<0&&(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK))continue;
        if(result<=0)return false;done+=std::size_t(result);
    }return true;
}
bool sendJson(int fd,const Json& json,int stop,unsigned timeout,std::size_t limit=maxMessageBytes)
{
    const auto text=encode(json);const auto size=text.getNumBytesAsUTF8();if(!size||size>limit)return false;
    auto count=std::uint32_t(size);const auto deadline=Clock::now()+std::chrono::milliseconds(timeout);
    return transfer(fd,&count,4,true,stop,deadline)&&transfer(fd,const_cast<char*>(text.toRawUTF8()),count,true,stop,deadline);
}
bool receiveJson(int fd,Json& json,int stop,unsigned timeout,std::size_t limit=maxMessageBytes)
{
    std::uint32_t size{};const auto deadline=Clock::now()+std::chrono::milliseconds(timeout);
    if(!transfer(fd,&size,4,false,stop,deadline)||!size||size>limit)return false;
    std::vector<char> bytes(std::size_t(size)+1);
    return transfer(fd,bytes.data(),size,false,stop,deadline)&&!std::memchr(bytes.data(),0,size)&&juce::CharPointer_UTF8::isValidString(bytes.data(),int(size))&&decode(juce::String::fromUTF8(bytes.data(),int(size)),json,limit);
}
bool endpointAddress(const juce::String& endpoint,sockaddr_un& address)
{
    const auto path=endpoint.toStdString();if(path.empty()||path.size()>=sizeof(address.sun_path))return false;
    address.sun_family=AF_UNIX;std::memcpy(address.sun_path,path.c_str(),path.size()+1);return true;
}
}
juce::String localEndpoint(LocalChannel channel)
{
    const auto suffix=juce::SystemStats::getEnvironmentVariable("OPENDAW_AI_PIPE_SUFFIX",{});
    if(suffix.isNotEmpty()&&(suffix.length()>64||!suffix.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")))return {};
    const auto tag=suffix.isEmpty()?juce::String("default"):juce::String::toHexString(suffix.hashCode64());
    return juce::String(directory())+(channel == LocalChannel::accessPing ? "/opendaw-ui-v1-" : "/opendaw-ai-v1-")+tag+".sock";
}
struct LocalServer::Impl
{
    Handler handler;Fd listener,stopRead,stopWrite,lock;
    std::vector<std::thread> threads;std::atomic<bool> active{};
    std::string path;dev_t device{};ino_t inode{};bool bound{};
    void cleanup()
    {
        listener.reset();stopRead.reset();stopWrite.reset();
        if(bound){struct stat s{};if(::lstat(path.c_str(),&s)==0&&s.st_dev==device&&s.st_ino==inode&&S_ISSOCK(s.st_mode)&&s.st_uid==::geteuid())::unlink(path.c_str());}
        bound=false;lock.reset();handler={};
    }
    void run()
    {
        while(active)
        {
            if(!waitFd(listener.value,POLLIN,stopRead.value,Clock::now()+std::chrono::milliseconds(200)))continue;
            Fd client(acceptSocket(listener.value));
            if(client.value<0||!sameUser(client.value))continue;
            Json request;if(!receiveJson(client.value,request,stopRead.value,3000))continue;
            Json response;try{response=handler(request,peerProcess(client.value));}catch(...){response=failure("internal_error","IPC request failed");}
            if(sendJson(client.value,response,stopRead.value,3000,localReplyLimit(request["command"].toString())))
            {unsigned char ack{};(void)transfer(client.value,&ack,1,false,stopRead.value,Clock::now()+std::chrono::milliseconds(1000));}
        }
    }
};
LocalServer::LocalServer():impl_(std::make_unique<Impl>()){}
LocalServer::~LocalServer(){stop();}
bool LocalServer::start(Handler handler, LocalChannel channel)
{
    if(impl_->active)return true;
    try
    {
        const auto dir=directory();if(::mkdir(dir.c_str(),0700)!=0&&errno!=EEXIST)return false;
        if(!privateDirectory(dir))return false;
        const auto endpoint = localEndpoint(channel);
        impl_->path = endpoint.toStdString();
        sockaddr_un address{};
        if (!endpointAddress(endpoint, address)) return false;
        impl_->lock.reset(::open((impl_->path+".lock").c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600));
        struct stat lockInfo{};
        if(impl_->lock.value<0||::fstat(impl_->lock.value,&lockInfo)!=0||!S_ISREG(lockInfo.st_mode)||lockInfo.st_uid!=::geteuid()||(lockInfo.st_mode&077)!=0||::flock(impl_->lock.value,LOCK_EX|LOCK_NB)!=0){impl_->cleanup();return false;}
        struct stat previous{};
        if(::lstat(impl_->path.c_str(),&previous)==0)
        {
            if(!S_ISSOCK(previous.st_mode)||previous.st_uid!=::geteuid()||(previous.st_mode&077)!=0){impl_->cleanup();return false;}
            Fd probe(newSocket());
            if(probe.value<0){impl_->cleanup();return false;}
            const auto result=::connect(probe.value,reinterpret_cast<sockaddr*>(&address),sizeof(address));
            if(result==0||errno!=ECONNREFUSED){impl_->cleanup();return false;}
            if(::unlink(impl_->path.c_str())!=0){impl_->cleanup();return false;}
        }
        else if(errno!=ENOENT){impl_->cleanup();return false;}
        impl_->listener.reset(newSocket());
        if(impl_->listener.value<0||::bind(impl_->listener.value,reinterpret_cast<sockaddr*>(&address),sizeof(address))!=0){impl_->cleanup();return false;}
        impl_->bound=true;struct stat socketInfo{};
        if(::lstat(impl_->path.c_str(),&socketInfo)!=0){impl_->cleanup();return false;}
        impl_->device=socketInfo.st_dev;impl_->inode=socketInfo.st_ino;
        if(::chmod(impl_->path.c_str(),0600)!=0||::listen(impl_->listener.value,4)!=0){impl_->cleanup();return false;}
        int stopDescriptors[2]{};if(stopPipe(stopDescriptors)!=0){impl_->cleanup();return false;}
        impl_->stopRead.reset(stopDescriptors[0]);impl_->stopWrite.reset(stopDescriptors[1]);impl_->handler=std::move(handler);impl_->active=true;
        try{for(int i=0;i<4;++i)impl_->threads.emplace_back([this]{impl_->run();});}
        catch(...){stop();return false;}
        return true;
    }
    catch(...){impl_->cleanup();return false;}
}
void LocalServer::stop()
{
    if(!impl_->active.exchange(false))return;
    const unsigned char stop=1;(void)::write(impl_->stopWrite.value,&stop,1);
    for(auto& thread:impl_->threads)if(thread.joinable())thread.join();impl_->threads.clear();impl_->cleanup();
}
bool LocalServer::running()const{return impl_->active;}
Json localExchange(const Json& request, unsigned timeout, LocalChannel channel)
{
    const auto endpoint=localEndpoint(channel);const auto dir=directory();struct stat info{};
    if(!privateDirectory(dir)||::lstat(endpoint.toRawUTF8(),&info)!=0||!S_ISSOCK(info.st_mode)||info.st_uid!=::geteuid()||(info.st_mode&077)!=0)return failure("daw_unavailable","No protected current-user DAW socket; enable AI Bridge in OpenDAW");
    sockaddr_un address{};if(!endpointAddress(endpoint,address))return failure("daw_unavailable","Invalid local DAW endpoint");
    Fd client(newSocket());if(client.value<0)return failure("daw_unavailable","Cannot create local DAW connection");
    const auto connected=::connect(client.value,reinterpret_cast<sockaddr*>(&address),sizeof(address));
    if(connected!=0)
    {
        if(errno!=EINPROGRESS||!waitFd(client.value,POLLOUT,-1,Clock::now()+std::chrono::milliseconds(std::min(timeout,200u))))return failure("daw_unavailable","DAW socket unavailable or busy");
        int error{};socklen_t size=sizeof(error);if(::getsockopt(client.value,SOL_SOCKET,SO_ERROR,&error,&size)!=0||error)return failure("daw_unavailable","Cannot connect to current-user DAW socket");
    }
    if(!sameUser(client.value))return failure("daw_unavailable","DAW socket peer is not the current user");
    if(!sendJson(client.value,request,-1,timeout))return failure("outcome_unknown","IPC write interrupted. No automatic retry; retain the request ID");
    Json response;if(!receiveJson(client.value,response,-1,timeout,localReplyLimit(request["command"].toString())))return failure("outcome_unknown","IPC response interrupted. No automatic retry; retain the request ID");
    unsigned char ack=0xac;(void)transfer(client.value,&ack,1,true,-1,Clock::now()+std::chrono::milliseconds(500));return response;
}
}
