#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/model/ExclusiveOutput.h>
#include <opendaw/engine/DjPlaylistFile.h>
#include <opendaw/model/Diagnostics.h>
#include <juce_core/juce_core.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <opendaw/model/FilePublication.h>

namespace opendaw::engine
{
namespace
{
juce::String pathText(const std::filesystem::path& path)
{const auto value=path.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(value.data()),int(value.size()));}
bool safePath(const std::filesystem::path& file)
{
    if(file.empty() || !file.is_absolute() || file.u8string().size()>4096 || file.native().find(std::filesystem::path::value_type{})!=file.native().npos || file.extension()!=L".odplaylist")return false;
    for(auto at=file;!at.empty();)
    {
       #ifdef _WIN32
        const auto attributes=GetFileAttributesW(at.c_str());
        if(attributes!=INVALID_FILE_ATTRIBUTES && attributes&FILE_ATTRIBUTE_REPARSE_POINT)return false;
       #else
        std::error_code error;const auto status=std::filesystem::symlink_status(at,error);
        if(std::filesystem::is_symlink(status)||(error&&error!=std::errc::no_such_file_or_directory))return false;
       #endif
        const auto parent=at.parent_path();if(parent==at)break;at=parent;
    }
    return true;
}
bool word(std::istream& input,const char* expected)
{char value[40]{};input>>std::setw(40)>>value;return input && std::string_view(value)==expected;}
bool quoted(std::istream& input,std::string& value,std::size_t maximum)
{
    value.clear();input>>std::ws;if(input.get()!='"')return false;
    for(char c;input.get(c);)
    {
        if(c=='"')return value.find('\0')==std::string::npos && juce::CharPointer_UTF8::isValidString(value.data(),int(value.size()));
        if(c=='\\' && (!input.get(c) || (c!='"' && c!='\\')))return false;
        if(value.size()>=maximum)return false;value+=c;
    }
    return false;
}
bool validate(const DjPlaylist& playlist,std::string& error)
{DjCollections c;c.playlists={playlist};c.activePlaylist=playlist.id;return validateDjCollections(c,error);}
std::optional<std::string> bytes(const std::filesystem::path& file)
{
    if(diagnostics::isRealtimeThread() || !safePath(file))return {};
    const auto sourcePin=model::DirectoryAccess::pinRead(file);
    std::ifstream input(file,std::ios::binary|std::ios::ate);if(!input)return {};const auto size=input.tellg();if(size<=0 || size>maxDjPlaylistFileBytes)return {};
    std::string data(std::size_t(size),'\0');input.seekg(0);input.read(data.data(),size);if(!input)return {};return data;
}
std::uint64_t fingerprint(std::string_view data)
{std::uint64_t result=1469598103934665603ull;for(const auto c:data){result^=static_cast<unsigned char>(c);result*=1099511628211ull;}return result;}
}
std::optional<std::uint64_t> djPlaylistFileFingerprint(const std::filesystem::path& file)
{try{if(const auto data=bytes(file))return fingerprint(*data);}catch(...){}return {};}
std::optional<DjPlaylist> readDjPlaylistFile(const std::filesystem::path& file,std::string& error,std::stop_token stop,std::uint64_t* loadedFingerprint)
{
    try
    {
        if(stop.stop_requested()){error="dj_job_cancelled";return {};}
        const auto data=bytes(file);if(!data){error="dj_playlist_read";return {};}
        if(data->find('\0')!=std::string::npos || !juce::CharPointer_UTF8::isValidString(data->data(),int(data->size()))){error="dj_playlist_invalid";return {};}
        std::istringstream input(*data);input.imbue(std::locale::classic());unsigned version{};std::size_t count{};DjPlaylist playlist;playlist.id=1;
        if(!word(input,"OPENDAW_DJ_PLAYLIST") || !(input>>version)){error="dj_playlist_invalid";return {};}
        if(version!=1){error="dj_playlist_version";return {};}
        if(!word(input,"NAME") || !quoted(input,playlist.name,256) || !word(input,"TRACKS") || !(input>>count) || count>DjCollections::maxEntries){error="dj_playlist_invalid";return {};}
        for(std::size_t n=0;n<count;++n)
        {
            if(stop.stop_requested()){error="dj_job_cancelled";return {};}
            std::string path;DjListEntry entry;entry.id=n+2;
            if(!word(input,"TRACK") || !quoted(input,path,4096) || !(input>>entry.mixIn>>entry.mixOut)){error="dj_playlist_invalid";return {};}
            entry.path=std::filesystem::u8path(path);playlist.tracks.push_back(std::move(entry));
        }
        if(!word(input,"END_PLAYLIST") || !validate(playlist,error)){error="dj_playlist_invalid";return {};}
        input>>std::ws;if(!input.eof()){error="dj_playlist_invalid";return {};}
        if(loadedFingerprint)*loadedFingerprint=fingerprint(*data);error.clear();return playlist;
    }
    catch(...){error="dj_playlist_read";return {};}
}
bool writeDjPlaylistFile(const std::filesystem::path& destination,const DjPlaylist& playlist,bool overwrite,std::string& error,std::stop_token stop,std::optional<std::uint64_t> expected,std::uint64_t* publishedFingerprint)
{
    try
    {
        if(stop.stop_requested()){error="dj_job_cancelled";return false;}
        if(diagnostics::isRealtimeThread() || !safePath(destination) || !validate(playlist,error)){error="dj_playlist_invalid";return false;}
        const juce::File file(pathText(destination));if(!file.getParentDirectory().isDirectory() || file.isDirectory()){error="dj_playlist_path";return false;}
        for(const auto& entry:playlist.tracks)if(file==juce::File(pathText(entry.path))){error="dj_playlist_source";return false;}
        if(!overwrite && file.exists()){error="dj_playlist_exists";return false;}
        if(expected && djPlaylistFileFingerprint(destination)!=expected){error="dj_playlist_external_change";return false;}
        std::ostringstream output;output.imbue(std::locale::classic());output<<"OPENDAW_DJ_PLAYLIST 1\nNAME "<<std::quoted(playlist.name)<<"\nTRACKS "<<playlist.tracks.size()<<'\n'<<std::setprecision(17);
        for(const auto& entry:playlist.tracks){const auto path=entry.path.u8string();output<<"TRACK "<<std::quoted(std::string(path.begin(),path.end()))<<' '<<entry.mixIn<<' '<<entry.mixOut<<'\n';}output<<"END_PLAYLIST\n";
        const auto encoded=output.str();if(encoded.size()>maxDjPlaylistFileBytes){error="dj_playlist_limit";return false;}
        model::DirectoryAccess::require(destination);juce::TemporaryFile temporary(file);{
            model::ExclusiveOutput stream(std::filesystem::u8path(temporary.getFile().getFullPathName().toStdString()));stream.write(encoded.data(),std::streamsize(encoded.size()));stream.close();if(!stream){error="dj_playlist_write";return false;}
        }
        if(stop.stop_requested()){error="dj_job_cancelled";return false;}
        if(!safePath(destination) || expected && djPlaylistFileFingerprint(destination)!=expected){error="dj_playlist_external_change";return false;}
        if(overwrite && file.existsAsFile()){const auto backup=file.getSiblingFile(file.getFileName()+".backup-"+juce::Uuid().toString());const auto pin=model::DirectoryAccess::pinRead(destination);if(!model::copyFileExclusive(destination,std::filesystem::u8path(backup.getFullPathName().toStdString()))){error="dj_playlist_backup";return false;}}
        auto publication=model::DirectoryAccess::publication(destination);
        const bool published=model::publishStagedFile(std::filesystem::u8path(temporary.getFile().getFullPathName().toStdString()),destination,overwrite);
        if(!published){error="dj_playlist_publish";return false;}if(publishedFingerprint)*publishedFingerprint=fingerprint(encoded);error.clear();return true;
    }
    catch(...){error="dj_playlist_write";return false;}
}
}
