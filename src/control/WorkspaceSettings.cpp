#include <opendaw/control/WorkspaceSettings.h>
#include <opendaw/model/Diagnostics.h>
#include <fstream>
#include <atomic>
#include <chrono>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace opendaw::control
{
WorkspacePreference readWorkspacePreference(const std::filesystem::path& path)
{
    if(path.empty())return {};
    try
    {
        std::error_code ec;
        if(!std::filesystem::exists(path,ec))return {ec?Result{Error::ioFailure}:Result{},Workspace::classic};
        if(std::filesystem::file_size(path)>128)return {{Error::invalidProject},Workspace::classic};
        std::ifstream f(path);std::string key;int version=-1,value=-1,octave=4,height=220;
        if(!(f>>key>>version>>value) || key!="OPENDAW_WORKSPACE" || version<1 || version>3 || value<0 || value>3)return {{Error::invalidProject},Workspace::classic};
        if(version>=2 && (!(f>>octave) || (octave!=3 && octave!=4)))return {{Error::invalidProject},Workspace::classic};
        if(version>=3 && (!(f>>height) || height<140 || height>900))return {{Error::invalidProject},Workspace::classic};
        f>>std::ws;if(!f.eof())return {{Error::invalidProject},Workspace::classic};
        return {{},static_cast<Workspace>(value),octave,height};
    }
    catch(...){return {{Error::ioFailure},Workspace::classic};}
}
Result writeWorkspacePreference(const std::filesystem::path& path,Workspace view,int middleCOctave,int automationHeight)
{
    if(view!=Workspace::classic && view!=Workspace::pattern && view!=Workspace::groups && view!=Workspace::session)return {Error::invalidPattern};if(middleCOctave!=3 && middleCOctave!=4)return {Error::invalidNote};if(automationHeight<140 || automationHeight>900)return {Error::invalidPage};if(path.empty())return {};
    std::filesystem::path stage;
    struct Cleanup {std::filesystem::path& p;~Cleanup(){if(!p.empty()){std::error_code ec;std::filesystem::remove(p/"workspace.tmp",ec);std::filesystem::remove(p,ec);}}} cleanup{stage};
    try
    {
        if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path());static std::atomic<unsigned> sequence{};
        for(int n=0;n<8 && stage.empty();++n){auto candidate=path;candidate+=".saving-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(sequence++);if(std::filesystem::create_directory(candidate))stage=std::move(candidate);}if(stage.empty())return {Error::ioFailure};
        auto tmp=stage/"workspace.tmp";std::ofstream file(tmp,std::ios::binary);file<<"OPENDAW_WORKSPACE 3 "<<static_cast<int>(view)<<' '<<middleCOctave<<' '<<automationHeight<<'\n';file.close();if(!file)return {Error::ioFailure};
#ifdef _WIN32
        if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        {
            const auto error=GetLastError();
            diagnostics::record("preferences","PREFERENCE_REPLACE_FAILED","win32_error="+std::to_string(error));
            return {Error::ioFailure};
        }
#else
        std::filesystem::rename(tmp,path);
#endif
        return {};
    }
    catch(...){return {Error::ioFailure};}
}
}
