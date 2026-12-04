#include <opendaw/bridge/LocalIpc.h>
#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/model/ExclusiveOutput.h>
#include <opendaw/model/FilePublication.h>
#include <sys/socket.h>
#if JUCE_MAC
#ifndef SOCK_CLOEXEC
#define SOCK_CLOEXEC 0
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#endif
#include <sys/un.h>
#include <sys/stat.h>
#include <poll.h>
#include <unistd.h>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <thread>
using namespace opendaw::bridge;
namespace
{
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Fixture
{
    std::filesystem::path root=
       #if JUCE_MAC
        // Darwin's per-user TMPDIR is too long for sockaddr_un, and /tmp is
        // a system symlink. Use its canonical short path for this private fixture.
        std::filesystem::canonical("/tmp")
       #else
        std::filesystem::temp_directory_path()
       #endif
        /("odaw-ipc-"+std::to_string(getpid())+"-"+juce::Uuid().toString().substring(0,8).toStdString());
    std::string oldRuntime,oldSuffix;bool hadRuntime{},hadSuffix{};
    Fixture(){if(const auto* p=std::getenv("XDG_RUNTIME_DIR")){oldRuntime=p;hadRuntime=true;}if(const auto* p=std::getenv("OPENDAW_AI_PIPE_SUFFIX")){oldSuffix=p;hadSuffix=true;}check(std::filesystem::create_directory(root),"Fresh owned fixture directory");check(chmod(root.c_str(),0700)==0,"Private fixture mode");setenv("XDG_RUNTIME_DIR",root.c_str(),1);setenv("OPENDAW_AI_PIPE_SUFFIX","native-ipc",1);}
    ~Fixture(){if(hadRuntime)setenv("XDG_RUNTIME_DIR",oldRuntime.c_str(),1);else unsetenv("XDG_RUNTIME_DIR");if(hadSuffix)setenv("OPENDAW_AI_PIPE_SUFFIX",oldSuffix.c_str(),1);else unsetenv("OPENDAW_AI_PIPE_SUFFIX");std::filesystem::remove_all(root);}
};
int connectRaw()
{
    const int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);check(fd>=0,"Create raw fixture socket");sockaddr_un address{};address.sun_family=AF_UNIX;const auto path=localEndpoint().toStdString();check(path.size()<sizeof(address.sun_path),"Bounded fixture path");std::memcpy(address.sun_path,path.c_str(),path.size()+1);check(connect(fd,reinterpret_cast<sockaddr*>(&address),sizeof(address))==0,"Raw local connect");return fd;
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==2,"IPC case required");const std::string mode=argv[1];Fixture fixture;std::atomic<int> calls{};
        if(mode=="publication")
        {
            const auto staging=fixture.root/"staging",target=fixture.root/"target",backup=fixture.root/"backup";
            {std::ofstream file(target);file<<"original";}
            {opendaw::model::ExclusiveOutput existing(target);check(!existing,"Exclusive output never truncates existing file");}
            {opendaw::model::ExclusiveOutput file(staging);file<<"replacement";file.close();check(bool(file),"Exclusive staging is fully flushed");}
            struct stat info{};check(stat(staging.c_str(),&info)==0&&(info.st_mode&0777)==0600,"Private staging permissions");
            check(!opendaw::model::publishStagedFile(staging,target,false),"No-overwrite publication is atomic and rejects existing target");
            check(opendaw::model::copyFileExclusive(target,backup)&&!opendaw::model::copyFileExclusive(target,backup),"Backup creation is exclusive");
            check(opendaw::model::publishStagedFile(staging,target,true)&&!std::filesystem::exists(staging),"Explicit overwrite publishes staged bytes");
            std::ifstream in(target),saved(backup);std::string a,b;in>>a;saved>>b;check(a=="replacement"&&b=="original","Replacement and backup contents retained");
            const auto link=fixture.root/"symlink";std::filesystem::create_symlink(target,link);opendaw::model::ExclusiveOutput denied(link);check(!denied,"Exclusive output never follows symlink");
            std::cout<<"PASS linux.ipc.publication\n";return 0;
        }
        if(mode=="directories")
        {
            using Access=opendaw::model::DirectoryAccess;const auto root=fixture.root/"grant";std::filesystem::create_directory(root);
            {std::ofstream file(root/"safe");file<<"fixture";}{std::ofstream file(fixture.root/"outside");file<<"outside";}
            auto access=std::make_shared<Access>(std::vector<std::filesystem::path>{root});
            check(access->allows(root/"safe")&&!access->allows(fixture.root/"outside"),"Exact approved-root boundary");
            std::filesystem::create_symlink(fixture.root/"outside",root/"link");check(!access->allows(root/"link"),"Symlink denied");
            std::filesystem::create_hard_link(fixture.root/"outside",root/"hard");check(!access->allows(root/"hard"),"Hard link denied");
            {Access::Scope scope(access);check(bool(Access::pinRead(root/"safe")),"Source fd retained while scoped read runs");}
            std::filesystem::rename(root,fixture.root/"moved");std::filesystem::create_directory(root);check(!access->allows(root/"replacement"),"Replaced directory inode invalidates grant");access->revoke();check(!access->allows(fixture.root/"moved/safe"),"Revocation remains effective");
            std::cout<<"PASS linux.ipc.directories\n";return 0;
        }
        auto handler=[&](const Json& r,std::uint64_t){++calls;if(r["value"].toString()=="oversized-response")return object({{"ok",true},{"echo",juce::String::repeatedString("x",70000)}});return object({{"ok",true},{"echo",r["value"]}});};
        const auto endpoint=localEndpoint().toStdString();LocalServer server;
        if(mode=="symlink")
        {const auto target=fixture.root/"untouched";{std::ofstream out(target);out<<"keep";}std::filesystem::create_symlink(target,endpoint);check(!server.start(handler),"Symlink endpoint rejected");std::ifstream in(target);std::string value;in>>value;check(value=="keep"&&std::filesystem::is_symlink(endpoint),"Untrusted endpoint and target preserved");}
        else
        {
            if(mode=="stale")
            {const int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);sockaddr_un address{};address.sun_family=AF_UNIX;std::memcpy(address.sun_path,endpoint.c_str(),endpoint.size()+1);check(bind(fd,reinterpret_cast<sockaddr*>(&address),sizeof(address))==0,"Create stale owned socket");close(fd);check(chmod(endpoint.c_str(),0600)==0,"Private stale socket");}
            check(server.start(handler)&&server.running(),"Current-user server starts");
            auto roundtrip=[&](juce::String value){const auto reply=localExchange(object({{"value",value}}));check(bool(reply["ok"])&&reply["echo"].toString()==value,"Framed same-user roundtrip");};
            if(mode=="roundtrip"||mode=="stale"){for(int n=0;n<12;++n)roundtrip("MIDI-\xc3\xa4-"+juce::String(n));}
            else if(mode=="permissions"){struct stat s{},parent{};check(lstat(endpoint.c_str(),&s)==0&&S_ISSOCK(s.st_mode)&&s.st_uid==geteuid()&&(s.st_mode&0777)==0600,"Socket owned by current user, exact 0600");check(lstat(fixture.root.c_str(),&parent)==0&&(parent.st_mode&0777)==0700,"Private runtime directory");roundtrip("protected");}
            else if(mode=="collision"){LocalServer other;check(!other.start(handler),"Second server cannot replace active endpoint");roundtrip("original still alive");}
            else if(mode=="large"){roundtrip(juce::String::repeatedString("x",60000));}
            else if(mode=="outgoing_limit"){const auto result=localExchange(object({{"value","oversized-response"}}),1000);check(result["code"].toString()=="outcome_unknown","Oversized response rejected without silent retry");roundtrip("after rejected response");}
            else if(mode=="malformed"||mode=="oversized")
            {const int fd=connectRaw();std::uint32_t size=mode=="oversized"?65537u:1u;check(send(fd,&size,4,MSG_NOSIGNAL)==4,"Send invalid header");if(mode=="malformed")check(send(fd,"{",1,MSG_NOSIGNAL)==1,"Send malformed body");pollfd p{fd,POLLIN,0};check(poll(&p,1,1500)>0,"Invalid frame closes promptly");char byte{};check(recv(fd,&byte,1,0)<=0,"No handler response for invalid frame");close(fd);check(calls==0,"Malformed request never dispatched");roundtrip("after malformed request");}
            else if(mode=="stalled_shutdown")
            {const int fd=connectRaw();std::this_thread::sleep_for(std::chrono::milliseconds(50));const auto start=std::chrono::steady_clock::now();server.stop();check(std::chrono::steady_clock::now()-start<std::chrono::seconds(1),"Stop cancels stalled reads immediately");close(fd);check(!std::filesystem::exists(endpoint),"Owned socket removed on shutdown");}
            else if(mode=="restart")
            {roundtrip("before");server.stop();check(!std::filesystem::exists(endpoint),"Socket removed after stop");check(localExchange(object({}),100)["code"].toString()=="daw_unavailable","Clean unavailable error after stop");check(server.start(handler),"Same service restarts");roundtrip("after");}
            else if(mode=="suffix")
            {setenv("OPENDAW_AI_PIPE_SUFFIX","other",1);LocalServer other;check(other.start([](const Json&,std::uint64_t){return object({{"ok",true},{"echo","second"}});}),"Independent suffix endpoint");check(localExchange(object({}))["echo"].toString()=="second","Second endpoint selected");setenv("OPENDAW_AI_PIPE_SUFFIX","native-ipc",1);roundtrip("first endpoint retained");}
            else throw std::runtime_error("Unknown IPC case");
            server.stop();check(!server.running()&&!std::filesystem::exists(endpoint),"Clean bounded shutdown and endpoint cleanup");
        }
        std::cout<<"PASS linux.ipc."<<mode<<'\n';return 0;
    }
    catch(const std::exception& error){std::cerr<<"FAIL linux IPC: "<<error.what()<<'\n';return 1;}
}
