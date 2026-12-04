#include <opendaw/control/CommandService.h>
#include <algorithm>
#include <limits>
#include <numeric>

namespace opendaw::control
{
namespace
{
bool trackUsedBySong(const model::ProjectState& project, model::ObjectId id)
{
    const auto track=std::find_if(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return t.id==id;});
    if(track!=project.tracks.end() && (!track->clips.empty() || !track->audioClips.empty() || !track->instances.empty()))return true;
    for(const auto& pattern:project.patterns)for(const auto& lane:pattern.lanes)if(lane.trackId==id)return true;
    for(const auto& group:project.groups)for(const auto& slot:group.slots)if(slot.trackId==id)return true;
    for(const auto& scene:project.scenes)for(const auto& slot:scene.slots)if(slot.trackId==id)return true;
    return false;
}
}

// Candidate-only edit: CommandService owns validation, history and graph submission.
Result applyArrangerPartsEdit(model::ProjectState& project,const ArrangerPartsEdit& edit,PluginController* plugins)
{
    using A=ArrangerPartsEdit::Action;
    auto& cfg=project.arranger;
    if(cfg.style.id.empty() || !model::validArrangerStyle(cfg.style))return {Error::invalidProject};
    const auto count=cfg.style.parts.size();
    if(edit.action!=A::add && (edit.part<0 || edit.part>=int(count)))return {Error::invalidPosition};
    if(edit.action==A::update)
    {
        if(cfg.style.parts[edit.part]==edit.value && cfg.parts[edit.part].volume==edit.value.volume && cfg.parts[edit.part].pan==edit.value.pan && cfg.parts[edit.part].enabled==edit.value.enabled)return {};
        cfg.style=model::editableStyle(std::move(cfg.style));cfg.style.version=3;
        cfg.style.parts[edit.part]=edit.value;
        cfg.parts[edit.part].volume=edit.value.volume;cfg.parts[edit.part].pan=edit.value.pan;cfg.parts[edit.part].enabled=edit.value.enabled;
        for(auto& track:project.tracks)if(track.id==cfg.parts[edit.part].trackId)
        {track.name=edit.value.name;track.mixer.volume=edit.value.volume*cfg.volume;track.mixer.pan=edit.value.pan;}
        return {model::validArrangerStyle(cfg.style)?Error::none:Error::invalidPattern};
    }
    if(edit.action==A::move && (edit.destination<0 || edit.destination>=int(count)))return {Error::invalidPosition};
    if(edit.action==A::move && edit.part==edit.destination)return {};
    if((edit.action==A::add || edit.action==A::duplicate) && (count>=model::maxArrangerParts || project.tracks.size()>=model::maxTracks))return {Error::limitExceeded};
    if(edit.action==A::remove && count<=1)return {Error::limitExceeded};
    cfg.style=model::editableStyle(std::move(cfg.style));cfg.style.version=3;
    if(edit.action==A::add || edit.action==A::duplicate)
    {
        auto part=edit.action==A::duplicate?cfg.style.parts[edit.part]:edit.value;
        if(edit.action==A::duplicate){part.volume=cfg.parts[edit.part].volume;part.pan=cfg.parts[edit.part].pan;part.enabled=cfg.parts[edit.part].enabled;}
        if(!edit.name.empty())part.name=edit.name;
        else if(edit.action==A::duplicate)part.name+=" Copy";
        else if(part.name.empty())part.name="Part "+std::to_string(count+1);
        if(!model::validName(part.name))return {Error::invalidName};
        if(project.nextId>=std::numeric_limits<model::ObjectId>::max()-model::maxPluginSlots-2)return {Error::idExhausted};
        model::Track fresh;fresh.id=project.nextId++;fresh.name=part.name;
        if(edit.action==A::duplicate)
        {
            const auto sourceId=cfg.parts[edit.part].trackId;
            const auto source=std::find_if(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return t.id==sourceId;});
            if(source!=project.tracks.end()){fresh.instrument=source->instrument;fresh.midiTranspose=source->midiTranspose;}
            std::vector<model::PluginSlot> cloned;
            for(auto slot:project.plugins)if(slot.instrument && slot.channel==sourceId)
            {
                if(!plugins)return {Error::pluginUnavailable};
                const auto captured=plugins->capturePresetState(slot.id,slot.state);if(!captured.ok())return captured;
                slot.stateCrc=model::pluginStateCrc(slot.state);slot.id=project.nextId++;slot.channel=fresh.id;
                for(auto& parameter:slot.parameters)parameter.automation={};
                cloned.push_back(std::move(slot));
            }
            if(project.plugins.size()+cloned.size()>model::maxPluginSlots)return {Error::limitExceeded};
            project.plugins.insert(project.plugins.end(),cloned.begin(),cloned.end());
        }
        fresh.mixer.volume=part.volume*cfg.volume;fresh.mixer.pan=part.pan;
        cfg.parts[count]={fresh.id,part.volume,part.pan,part.enabled};project.tracks.push_back(std::move(fresh));
        cfg.style.parts.push_back(part);
        std::uint64_t eventId=1;for(const auto& section:cfg.style.sections)for(const auto& event:section.events)eventId=std::max(eventId,event.id+1);
        for(auto& section:cfg.style.sections)
        {
            section.parts[count]=edit.action==A::duplicate?section.parts[edit.part]:model::StyleSectionPart{};
            if(edit.action==A::duplicate)
            {
                if(section.parts[count].target==edit.part)section.parts[count].target=int(count);
                const auto original=section.events;
                for(auto event:original)if(event.part==edit.part){event.part=int(count);event.id=eventId++;section.events.push_back(event);}
                std::stable_sort(section.events.begin(),section.events.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});
            }
        }
        if(!model::validArrangerStyle(cfg.style))return {Error::limitExceeded};
        return {Error::none,cfg.parts[count].trackId};
    }
    std::vector<int> order(count);std::iota(order.begin(),order.end(),0);
    model::ObjectId removed{};
    if(edit.action==A::remove){removed=cfg.parts[edit.part].trackId;order.erase(order.begin()+edit.part);}
    else if(edit.action==A::move){const int from=order[edit.part];order.erase(order.begin()+edit.part);order.insert(order.begin()+edit.destination,from);}
    else return {Error::invalidPosition};
    std::array<int,model::maxArrangerParts> mapping;mapping.fill(-1);
    for(std::size_t n=0;n<order.size();++n)mapping[order[n]]=int(n);
    const auto oldStyle=cfg.style.parts;const auto oldRoutes=cfg.parts;
    cfg.style.parts.clear();cfg.parts={};
    for(std::size_t n=0;n<order.size();++n){cfg.style.parts.push_back(oldStyle[order[n]]);cfg.parts[n]=oldRoutes[order[n]];}
    for(auto& section:cfg.style.sections)
    {
        const auto old=section.parts;section.parts={};
        for(std::size_t n=0;n<order.size();++n){section.parts[n]=old[order[n]];auto& target=section.parts[n].target;if(target>=0)target=mapping[target];}
        std::erase_if(section.events,[&](const auto& event){return mapping[event.part]<0;});
        for(auto& event:section.events)event.part=mapping[event.part];
    }
    if(removed && !trackUsedBySong(project,removed))
    {
        std::erase_if(project.tracks,[&](const auto& track){return track.id==removed;});
        std::erase_if(project.plugins,[&](const auto& slot){return slot.channel==removed;});
    }
    return {model::validArrangerStyle(cfg.style)?Error::none:Error::invalidProject};
}
}
