#include "MasterCommands.h"
#include <algorithm>
#include <limits>
#include <type_traits>

namespace opendaw::control
{
Result applyMasterCommand(model::ProjectState& project, const Command& command)
{
    return std::visit([&](const auto& value) -> Result
    {
        using T = std::decay_t<decltype(value)>;
        auto& master = project.master;
        if constexpr (std::is_same_v<T,SetTrackMixerParameter>)
        {
            auto track = std::find_if(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return t.id == value.trackId;});
            if (track == project.tracks.end()) return {Error::trackNotFound};
            // Shadow tracks can be edited in the authenticated view of their owner.
            // Solo on the host strip itself belongs to this mix.
            if(track->clusterHostId && value.parameter==model::MixerParameter::solo)return {Error::invalidMixerParameter};
            auto& mixer = track->mixer;
            switch (value.parameter)
            {
                case model::MixerParameter::volume:
                    if (!model::validMasterValue(model::MasterParameter::volume,value.value)) return {Error::invalidMixerParameter};
                    mixer.volume = value.value; break;
                case model::MixerParameter::pan:
                    if (!model::validMasterValue(model::MasterParameter::pan,value.value)) return {Error::invalidMixerParameter};
                    mixer.pan = value.value; break;
                case model::MixerParameter::mute: case model::MixerParameter::solo:
                    if (value.value != 0.0 && value.value != 1.0) return {Error::invalidMixerParameter};
                    if (value.parameter == model::MixerParameter::mute) mixer.mute = value.value == 1.0;
                    else mixer.solo = value.value == 1.0;
                    break;
                default: return {Error::invalidMixerParameter};
            }
            return {Error::none,value.trackId};
        }
        else if constexpr (std::is_same_v<T,SetMasterParameter>)
        {
            if (!model::validMasterValue(value.parameter,value.value)) return {Error::invalidMixerParameter};
            (value.parameter == model::MasterParameter::volume ? master.volume : master.pan) = value.value;
        }
        else if constexpr (std::is_same_v<T,SetMasterTrackVisible>) master.arrangerVisible = value.visible;
        else if constexpr (std::is_same_v<T,SetMasterAutomationEnabled> || std::is_same_v<T,AddMasterAutomationPoint>
                           || std::is_same_v<T,EditMasterAutomationPoint> || std::is_same_v<T,DeleteMasterAutomationPoint>)
        {
            if (!model::validMasterParameter(value.parameter)) return {Error::invalidAutomationPoint};
            auto& curve = master.automation[static_cast<std::size_t>(value.parameter)];
            if constexpr (std::is_same_v<T,SetMasterAutomationEnabled>) curve.enabled = value.enabled;
            else
            {
                auto& points = curve.points;
                if constexpr (!std::is_same_v<T,DeleteMasterAutomationPoint>)
                    if (value.tick < 0 || value.tick > model::maxTimelineTicks || !model::validMasterValue(value.parameter,value.value))
                        return {Error::invalidAutomationPoint};
                if constexpr (std::is_same_v<T,AddMasterAutomationPoint>)
                {
                    if (points.size() >= model::maxAutomationPointsPerCurve) return {Error::limitExceeded};
                    if (std::any_of(points.begin(),points.end(),[&](const auto& p){return p.tick == value.tick;})) return {Error::automationConflict};
                    if (project.nextId == std::numeric_limits<model::ObjectId>::max()) return {Error::idExhausted};
                    const auto id = project.nextId++;
                    points.push_back(model::automationPointForInsert(points,id,value.tick,value.value));
                    std::sort(points.begin(),points.end(),[](const auto& a,const auto& b){return a.tick < b.tick;});
                    return {Error::none,id};
                }
                else
                {
                    auto point = std::find_if(points.begin(),points.end(),[&](const auto& p){return p.id == value.pointId;});
                    if (point == points.end()) return {Error::pointNotFound};
                    if constexpr (std::is_same_v<T,DeleteMasterAutomationPoint>) points.erase(point);
                    else
                    {
                        if (std::any_of(points.begin(),points.end(),[&](const auto& p){return p.id != value.pointId && p.tick == value.tick;}))
                            return {Error::automationConflict};
                        point->tick = value.tick; point->value = value.value;
                        std::sort(points.begin(),points.end(),[](const auto& a,const auto& b){return a.tick < b.tick;});
                    }
                    return {Error::none,value.pointId};
                }
            }
        }
        else if constexpr (std::is_same_v<T,AddMasterEffect>)
        {
            if (!model::validName(value.name) || !model::validName(value.identifier)) return {Error::invalidName};
            if (master.effects.size() >= model::maxMasterEffects) return {Error::limitExceeded};
            if (project.nextId == std::numeric_limits<model::ObjectId>::max()) return {Error::idExhausted};
            const auto id = project.nextId++;
            master.effects.push_back({id,value.name,value.identifier,false});
            return {Error::none,id};
        }
        else if constexpr (std::is_same_v<T,EditMasterEffect> || std::is_same_v<T,MoveMasterEffect> || std::is_same_v<T,DeleteMasterEffect>)
        {
            auto& effects = master.effects;
            const auto effect = std::find_if(effects.begin(),effects.end(),[&](const auto& e){return e.id == value.effectId;});
            if (effect == effects.end()) return {Error::effectNotFound};
            if constexpr (std::is_same_v<T,DeleteMasterEffect>) effects.erase(effect);
            else if constexpr (std::is_same_v<T,EditMasterEffect>)
            {
                if (!model::validName(value.name) || !model::validName(value.identifier)) return {Error::invalidName};
                effect->name = value.name; effect->identifier = value.identifier; effect->bypassed = value.bypassed;
                for(auto& slot:project.plugins)if(slot.id==value.effectId)slot.enabled=!value.bypassed;
            }
            else
            {
                if (value.index >= effects.size()) return {Error::invalidPage};
                auto moved = *effect;
                effects.erase(effect);
                effects.insert(effects.begin()+static_cast<std::ptrdiff_t>(value.index),std::move(moved));
            }
            return {Error::none,value.effectId};
        }
        return {};
    },command);
}
}
