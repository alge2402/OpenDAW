#pragma once
#include <opendaw/bridge/Cluster.h>
#include <opendaw/control/ClusterTracks.h>
namespace opendaw::bridge::cluster
{
using AssetEncoder=std::function<Json(const model::AudioClip&)>;
using AssetDecoder=std::function<std::string(const Json&)>;
Json trackPayload(const model::ProjectState&,model::ObjectId,bool contents=false,const AssetEncoder& assets={},const model::ProjectState* musicalClock=nullptr);
bool parseTracks(const Json&,control::ReplaceClusterTracks&,model::TimeSignature={},const AssetDecoder& assets={},const model::ProjectState* localClock=nullptr);
}
