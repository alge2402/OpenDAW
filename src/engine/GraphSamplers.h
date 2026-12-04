#pragma once
#include <opendaw/engine/RenderGraph.h>
#include <unordered_set>
namespace opendaw::engine
{
void compileSamplers(RenderGraph&,const model::ProjectState&,AssetCache&,std::unordered_set<const WaveData*>&,std::size_t&,std::stop_token,const PreparedAsset&);
}
