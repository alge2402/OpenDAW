#include "GraphSession.h"
#include "GraphMidi.h"
#include <opendaw/model/MidiPitch.h>
#include <algorithm>
#include <map>
#include <tuple>
namespace opendaw::engine
{
void compileSession(RenderGraph& graph,const model::ProjectState& p)
{
    graph.meters=p.meterMap;graph.baseMeter=p.timeSignature;
    if(p.scenes.empty())return;for(const auto& s:p.scenes)graph.sceneIds.push_back(s.id);
    auto base=p;base.patterns.clear();base.groups.clear();base.scenes.clear();base.tempoMap.clear();base.meterMap.clear();
    for(auto& t:base.tracks){t.clips.clear();t.audioClips.clear();t.instances.clear();}
    std::map<std::pair<model::ObjectId,model::ObjectId>,std::uint32_t> sources;
    for(const auto& scene:p.scenes)for(const auto& cell:scene.slots)
    {
        const auto key=std::pair{cell.patternId,cell.trackId};auto found=sources.find(key);
        const auto track=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==cell.trackId;});const auto t=static_cast<std::size_t>(track-p.tracks.begin());
        if(found==sources.end())
        {
            const auto a=std::find_if(p.patterns.begin(),p.patterns.end(),[&](const auto& a){return a.id==cell.patternId;});const auto l=std::find_if(a->lanes.begin(),a->lanes.end(),[&](const auto& l){return l.trackId==cell.trackId;});
            SessionSource source;source.patternId=a->id;source.trackId=cell.trackId;source.length=a->lengthTicks;source.data=std::make_unique<RenderGraph>();auto& out=*source.data;
            const auto transpose=model::effectiveMidiTranspose(p,*track);
            const auto& c=l->sequence;for(const auto& n:c.notes){const auto pitch=model::transposedMidiPitch(n.pitch,transpose);if(pitch>=0)out.notes.push_back({n.id,n.startTick,n.startTick+n.lengthTicks,static_cast<std::uint16_t>(t),static_cast<std::uint8_t>(pitch),static_cast<std::uint8_t>(n.velocity),static_cast<std::uint8_t>(n.channel),n.onOrder,n.startTick+n.lengthTicks==source.length?0:n.offOrder,static_cast<std::uint8_t>(n.releaseVelocity),n.zeroVelocityOff});}
            std::sort(out.notes.begin(),out.notes.end(),[](const auto& x,const auto& y){return std::tie(x.start,x.id)<std::tie(y.start,y.id);});base.tracks[t].clips={c};compileMidiGraph(out,base);base.tracks[t].clips.clear();
            auto h=std::uint64_t(1469598103934665603ull);auto hash=[&](auto n){for(unsigned i=0;i<sizeof(n);++i){h^=static_cast<std::uint8_t>(static_cast<std::uint64_t>(n)>>(i*8));h*=1099511628211ull;}};
            hash(transpose);hash(a->lengthTicks);for(const auto& n:c.notes){hash(n.id);hash(n.startTick);hash(n.lengthTicks);hash(n.pitch);hash(n.velocity);hash(n.channel);hash(n.onOrder);hash(n.offOrder);hash(n.releaseVelocity);hash(n.zeroVelocityOff);}
            for(const auto& e:c.events){hash(e.id);hash(e.tick);hash(static_cast<unsigned>(e.kind));hash(e.channel);hash(e.number);hash(e.value);hash(e.order);for(auto b:e.payload)hash(b);}source.fingerprint=h;for(const auto& route:out.channels)if(std::find(graph.channels.begin(),graph.channels.end(),route)==graph.channels.end())graph.channels.push_back(route);
            const auto index=static_cast<std::uint32_t>(graph.sessionSources.size());graph.sessionSources.push_back(std::move(source));found=sources.emplace(key,index).first;
        }
        graph.sessionCells.push_back({cell.id,scene.id,cell.trackId,found->second,static_cast<std::uint16_t>(t)});
    }
}
}
