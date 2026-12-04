#include <opendaw/model/ProjectState.h>
#include <algorithm>
namespace opendaw::model
{
bool validSongRegion(const SongRegion& r) noexcept
{return r.in>=0 && r.out<=maxTimelineTicks && ((r.out>r.in) || (r.in==0 && r.out==0 && !r.loop));}
Tick songContentEnd(const ProjectState& p) noexcept
{
    Tick end=0;
    for(const auto& t:p.tracks)
    {
        auto clips=[&](const auto& list){for(const auto& c:list)if(auto start=toTicks(c.position,p.timeSignature))end=std::max(end,*start+c.lengthTicks);};
        clips(t.clips);clips(t.audioClips);clips(t.instances);
        if(t.kind==TrackKind::clusterHost && t.clusterPlayback.mode==ClusterPlaybackMode::render && t.clusterPlayback.rendered)
        {const auto& r=*t.clusterPlayback.rendered;if(const auto length=audioDurationTicks(p,{},r.frames,r.sampleRate))end=std::max(end,*length);}
    }
    return end;
}
SongRegion effectiveSongRegion(const ProjectState& p) noexcept
{return p.songRegion.out?p.songRegion:SongRegion{0,songContentEnd(p),false};}
}
