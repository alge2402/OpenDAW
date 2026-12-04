#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdint>
#include <opendaw/model/ProjectState.h>
namespace opendaw::ui
{
inline juce::Colour channelColour(std::uint64_t id,std::uint32_t stored=0)
{
    constexpr std::uint32_t palette[]{0xff56b6c2,0xffad92db,0xffd9ad64,0xff83bd87,0xffdb818c,0xff7699d9,0xffb7c76c,0xffcc8ab3};
    return juce::Colour(stored?stored:palette[id%8]);
}
inline model::ObjectId colourGroup(const model::ProjectState& project,model::ObjectId id)
{
    const model::Track* root=nullptr;
    for(const auto& t:project.tracks)if(t.id==id){root=&t;break;}
    if(!root)return id;
    for(std::size_t depth=0;depth<project.tracks.size();++depth)
    {
        const auto parent=root->clusterHostId?root->clusterHostId:root->submixId;
        if(!parent)break;
        const model::Track* next=nullptr;for(const auto& t:project.tracks)if(t.id==parent){next=&t;break;}
        if(!next)break;root=next;
    }
    return root->id;
}
inline juce::Colour groupColour(const model::ProjectState& project,model::ObjectId id)
{
    const auto group=colourGroup(project,id);
    for(const auto& t:project.tracks)if(t.id==group)return channelColour(t.clusterMaster.masterTrack?t.clusterMaster.masterTrack:t.id,t.colour);
    return channelColour(id);
}
}
