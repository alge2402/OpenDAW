#pragma once
#include <opendaw/control/MixerCommands.h>
#include <functional>
namespace opendaw::control
{
std::vector<model::ObjectId> clusterTrackIds(const model::ProjectState&,model::ObjectId);
void visitClusterObjects(const model::Track&,const std::function<void(model::ObjectId)>&);
Result registerClusterObjects(model::ProjectState&,model::ObjectId,const std::string&);
Result applyClusterTracks(model::ProjectState&,const ReplaceClusterTracks&);
void retainClusterLedgers(model::ProjectState&,const model::ProjectState&);
bool sameClusterRenderSource(const model::ProjectState&,const model::ProjectState&,model::ObjectId);
void invalidateClusterRenders(model::ProjectState&,const model::ProjectState&);
}
