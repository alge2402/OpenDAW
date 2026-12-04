#include <opendaw/control/DawViewPreferences.h>
#include <atomic>
#include <chrono>
#include <fstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace opendaw::control
{
bool validDawViewPreferences(const DawViewPreferences& p) noexcept
{
    return p.view>=DawView::arranger && p.view<=DawView::combined && p.mixerHeight>=180 && p.mixerHeight<=900
        && p.channelWidth>=112 && p.channelWidth<=260 && p.mixerScroll>=0 && p.mixerScroll<=100000
        && p.noteRowHeight>=8 && p.noteRowHeight<=40 && p.auditionVelocity>=1 && p.auditionVelocity<=127;
}
Result readDawViewPreferences(const std::filesystem::path& path,DawViewPreferences& out)
{
    if(path.empty())return {};
    try
    {
        std::error_code ec;if(!std::filesystem::exists(path,ec))return {ec?Error::ioFailure:Error::none};
        if(std::filesystem::file_size(path)>1024)return {Error::invalidProject};
        std::ifstream f(path);std::string key;int version{},overrideLayout{},view{},expanded{},audition{},create{},move{},select{};DawViewPreferences p;
        if(!(f>>key>>version>>overrideLayout>>view>>p.mixerHeight>>p.channelWidth>>p.mixerScroll>>p.noteRowHeight
             >>expanded>>audition>>create>>move>>select>>p.auditionVelocity) || key!="OPENDAW_DAW_VIEW" || version!=1)return {Error::invalidProject};
        for(auto b:{overrideLayout,expanded,audition,create,move,select})if(b<0 || b>1)return {Error::invalidProject};
        p.overrideLayout=overrideLayout!=0;p.view=static_cast<DawView>(view);p.expanded=expanded!=0;p.audition=audition!=0;
        p.auditionCreate=create!=0;p.auditionMove=move!=0;p.auditionSelect=select!=0;
        f>>std::ws;if(!f.eof() || !validDawViewPreferences(p))return {Error::invalidProject};out=p;return {};
    }
    catch(...){return {Error::ioFailure};}
}
Result writeDawViewPreferences(const std::filesystem::path& path,const DawViewPreferences& p)
{
    if(!validDawViewPreferences(p))return {Error::invalidProject};if(path.empty())return {};
    std::filesystem::path stage;
    struct Cleanup{std::filesystem::path& p;~Cleanup(){if(!p.empty()){std::error_code ec;std::filesystem::remove(p/"view.tmp",ec);std::filesystem::remove(p,ec);}}} cleanup{stage};
    try
    {
        if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path());static std::atomic<unsigned> sequence{};
        for(int n=0;n<8 && stage.empty();++n){auto candidate=path;candidate+=".saving-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(sequence++);if(std::filesystem::create_directory(candidate))stage=std::move(candidate);}
        if(stage.empty())return {Error::ioFailure};auto tmp=stage/"view.tmp";
        std::ofstream f(tmp,std::ios::binary);f<<"OPENDAW_DAW_VIEW 1 "<<p.overrideLayout<<' '<<static_cast<int>(p.view)<<' '<<p.mixerHeight<<' '<<p.channelWidth<<' '<<p.mixerScroll<<' '<<p.noteRowHeight<<' '<<p.expanded<<' '<<p.audition<<' '<<p.auditionCreate<<' '<<p.auditionMove<<' '<<p.auditionSelect<<' '<<p.auditionVelocity<<'\n';f.close();if(!f)return {Error::ioFailure};
#ifdef _WIN32
        if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return {Error::ioFailure};
#else
        std::filesystem::rename(tmp,path);
#endif
        return {};
    }
    catch(...){return {Error::ioFailure};}
}
}
