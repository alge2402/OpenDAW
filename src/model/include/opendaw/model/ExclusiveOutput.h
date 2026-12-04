#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <filesystem>
#include <ostream>
#include <streambuf>
namespace opendaw::model
{
// A newly created private staging file, never a path-following truncating open.
class ExclusiveOutput final:public std::ostream
{
    class Buffer final:public std::streambuf
    {
    public:
        explicit Buffer(const std::filesystem::path& path)
        {
            handle_=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            setp(bytes_.data(),bytes_.data()+bytes_.size());
        }
        ~Buffer()override{close();}
        bool valid()const{return handle_!=INVALID_HANDLE_VALUE;}
        bool close()
        {
            if(!valid())return true;
            const bool ok=sync()==0 && FlushFileBuffers(handle_);const bool closed=CloseHandle(handle_);handle_=INVALID_HANDLE_VALUE;return ok && closed;
        }
    private:
        std::array<char,65536> bytes_{};HANDLE handle_{INVALID_HANDLE_VALUE};
        int sync()override
        {
            const auto count=static_cast<DWORD>(pptr()-pbase());DWORD written{};
            if(!valid() || (count && (!WriteFile(handle_,pbase(),count,&written,nullptr) || written!=count)))return -1;
            setp(bytes_.data(),bytes_.data()+bytes_.size());return 0;
        }
        int_type overflow(int_type c)override
        {
            if(sync()!=0)return traits_type::eof();
            if(!traits_type::eq_int_type(c,traits_type::eof())){*pptr()=traits_type::to_char_type(c);pbump(1);}
            return traits_type::not_eof(c);
        }
    };
public:
    explicit ExclusiveOutput(const std::filesystem::path& path):std::ostream(nullptr),buffer_(path){rdbuf(&buffer_);if(!buffer_.valid())setstate(std::ios::badbit);}
    void close(){if(!buffer_.close())setstate(std::ios::badbit);}
private:Buffer buffer_;
};
}
#else
#include <array>
#include <filesystem>
#include <ostream>
#include <streambuf>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
namespace opendaw::model
{
class ExclusiveOutput final:public std::ostream
{
    class Buffer final:public std::streambuf
    {
    public:
        explicit Buffer(const std::filesystem::path& path):fd_(::open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600)){setp(bytes_.data(),bytes_.data()+bytes_.size());}
        ~Buffer()override{close();}
        bool valid()const{return fd_>=0;}
        bool close(){if(!valid())return true;const bool flushed=sync()==0;const bool synced=::fsync(fd_)==0;const bool closed=::close(fd_)==0;fd_=-1;return flushed&&synced&&closed;}
    private:
        std::array<char,65536> bytes_{};int fd_{-1};
        int sync()override
        {
            if(!valid())return -1;const auto count=std::size_t(pptr()-pbase());std::size_t written{};
            while(written<count){const auto result=::write(fd_,pbase()+written,count-written);if(result<0&&errno==EINTR)continue;if(result<=0)return -1;written+=std::size_t(result);}
            setp(bytes_.data(),bytes_.data()+bytes_.size());return 0;
        }
        int_type overflow(int_type c)override{if(sync()!=0)return traits_type::eof();if(!traits_type::eq_int_type(c,traits_type::eof())){*pptr()=traits_type::to_char_type(c);pbump(1);}return traits_type::not_eof(c);}
    };
public:
    explicit ExclusiveOutput(const std::filesystem::path& path):std::ostream(nullptr),buffer_(path){rdbuf(&buffer_);if(!buffer_.valid())setstate(std::ios::badbit);}
    void close(){if(!buffer_.close())setstate(std::ios::badbit);}
private:Buffer buffer_;
};
}
#endif
