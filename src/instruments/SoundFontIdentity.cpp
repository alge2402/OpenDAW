#include <opendaw/instruments/SoundFont.h>
#include <juce_cryptography/juce_cryptography.h>
#include <map>
#include <mutex>
#include <stdexcept>

namespace opendaw::instruments
{
namespace
{
std::mutex mutex;
std::map<std::pair<std::string,std::string>,std::string> locations;
}
std::string soundFontContentHash(const std::filesystem::path& path)
{
    if(!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path)>maxFontFileBytes)throw std::runtime_error("SoundFont nicht lesbar oder zu groß");
    const auto name=path.u8string();juce::FileInputStream stream(juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(name.c_str()))));
    if(!stream.openedOk())throw std::runtime_error("SoundFont nicht lesbar");
    const auto hash=juce::SHA256(stream).toHexString().toStdString();
    if(stream.getStatus().failed())throw std::runtime_error("SoundFont-Hash konnte nicht gelesen werden");
    return hash;
}
void registerSoundFontLocations(const std::string& host,const std::map<std::string,std::string>& paths)
{
    std::lock_guard lock(mutex);std::erase_if(locations,[&](const auto& p){return p.first.first==host;});
    for(const auto& [hash,path]:paths)locations[{host,hash}]=path;
}
std::string soundFontLocation(const std::string& host,const std::string& hash)
{std::lock_guard lock(mutex);const auto at=locations.find({host,hash});return at==locations.end()?std::string{}:at->second;}
}
