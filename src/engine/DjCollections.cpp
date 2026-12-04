#include <opendaw/engine/DjCollections.h>
#include <juce_core/juce_core.h>
#include <cmath>
#include <algorithm>
#include <limits>
#include <set>
namespace opendaw::engine
{
bool validateDjCollections(const DjCollections& c,std::string& error)
{
    const auto& a=c.automix;
    bool ok=c.playlists.size()<=DjCollections::maxPlaylists && c.queueCursor<=c.queue.size()
        && a.profile>=DjTransitionProfile::simpleFade && a.profile<=DjTransitionProfile::energy
        && (a.beats==4 || a.beats==8 || a.beats==16 || a.beats==32)
        && std::isfinite(a.seconds) && a.seconds>=.1 && a.seconds<=120
        && std::isfinite(a.tempoLimit) && a.tempoLimit>=0 && a.tempoLimit<=.25;
    std::set<std::uint64_t> ids;
    const auto list=[&](const std::vector<DjListEntry>& entries)
    {
        bool valid=entries.size()<=DjCollections::maxEntries;
        for(const auto& e:entries){const auto p=e.path.u8string();valid &= e.id>0 && e.id<std::numeric_limits<std::uint64_t>::max() && ids.insert(e.id).second && e.path.is_absolute() && p.size()<=4096 && p.find(u8'\0')==std::u8string::npos && std::isfinite(e.mixIn) && std::isfinite(e.mixOut) && e.mixIn>=-1 && e.mixIn<=86400 && e.mixOut>=-1 && e.mixOut<=86400 && (e.mixOut<0 || e.mixIn<0 || e.mixOut>e.mixIn);}return valid;
    };
    bool active=c.activePlaylist==0;
    for(const auto& p:c.playlists){ok &= p.id>0 && p.id<std::numeric_limits<std::uint64_t>::max() && ids.insert(p.id).second && !p.name.empty() && p.name.size()<=256 && p.name.find('\0')==std::string::npos && juce::CharPointer_UTF8::isValidString(p.name.data(),int(p.name.size()));ok &= list(p.tracks);active |= p.id==c.activePlaylist;}
    ok &= active && list(c.preparation) && list(c.queue) && list(c.history);
    error=ok?"":"dj_collection_invalid";return ok;
}
std::uint64_t nextDjCollectionId(const DjCollections& c) noexcept
{
    std::uint64_t value=0;const auto scan=[&](const auto& list){for(const auto& e:list)value=std::max(value,e.id);};
    for(const auto& p:c.playlists){value=std::max(value,p.id);scan(p.tracks);}scan(c.preparation);scan(c.queue);scan(c.history);return value+1;
}
bool addDjTracks(DjCollections& c,std::vector<DjListEntry>& target,const std::vector<std::filesystem::path>& paths)
{
    if(paths.empty() || paths.size()>DjCollections::maxEntries-target.size())return false;
    auto id=nextDjCollectionId(c);for(const auto& path:paths)target.push_back({id++,path});return true;
}
bool moveDjTrack(std::vector<DjListEntry>& entries,unsigned from,unsigned to)
{
    if(from>=entries.size() || to>=entries.size())return false;
    if(from<to)std::rotate(entries.begin()+from,entries.begin()+from+1,entries.begin()+to+1);
    else if(from>to)std::rotate(entries.begin()+to,entries.begin()+from,entries.begin()+from+1);
    return true;
}
}
