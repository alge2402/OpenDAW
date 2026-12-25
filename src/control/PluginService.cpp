#include <opendaw/control/CommandService.h>
#include <algorithm>
#include <cmath>
namespace opendaw::control
{
namespace
{
template<class T> Page<T> page(const std::vector<T>& source,std::size_t offset,std::size_t limit,std::uint64_t rev,std::optional<std::uint64_t> expected,std::size_t cap=128)
{Page<T> p;p.revision=rev;if(expected && *expected!=rev){p.result.error=Error::staleRevision;return p;}if(!limit || limit>cap || offset>source.size()){p.result.error=Error::invalidPage;return p;}const auto end=offset+std::min(limit,source.size()-offset);p.items.assign(source.begin()+offset,source.begin()+end);if(end<source.size())p.nextOffset=end;return p;}
Page<model::PluginSlot> slotPage(const std::vector<model::PluginSlot>& source,std::size_t offset,
                                std::size_t limit,std::uint64_t revision)
{
    Page<model::PluginSlot> result;
    result.revision=revision;
    const auto end=offset+std::min(limit,source.size()-offset);
    result.items.reserve(end-offset);
    for(auto i=offset;i<end;++i)
    {
        const auto& slot=source[i];
        model::PluginSlot copy;
        copy.id=slot.id;copy.channel=slot.channel;copy.instrument=slot.instrument;copy.enabled=slot.enabled;
        copy.description=slot.description;copy.inputs=slot.inputs;copy.outputs=slot.outputs;
        copy.stateCrc=slot.stateCrc;copy.midiTranspose=slot.midiTranspose;copy.classId=slot.classId;
        copy.parameters.reserve(slot.parameters.size());
        for(const auto& parameter:slot.parameters)
        {
            model::PluginParameter metadata;
            metadata.id=parameter.id;metadata.name=parameter.name;metadata.value=parameter.value;
            metadata.automation.enabled=parameter.automation.enabled;metadata.automation.visible=parameter.automation.visible;
            copy.parameters.push_back(std::move(metadata));
        }
        result.items.push_back(std::move(copy));
    }
    if(end<source.size()) result.nextOffset=end;
    return result;
}
}
Page<PluginEntry> CommandService::pluginCatalog(std::size_t o,std::size_t n,std::optional<std::uint64_t> expected) const
{if(!plugins_){Page<PluginEntry> p;p.result.error=Error::pluginUnavailable;return p;}const auto g=plugins_->generation();const auto view=plugins_->catalogSnapshot();auto p=view?page(*view,o,n,g,expected):page(plugins_->catalog(),o,n,g,expected);p.runtimeGeneration=g;if(g!=plugins_->generation()){p.items.clear();p.nextOffset.reset();p.result.error=Error::busy;}return p;}
Page<model::PluginSlot> CommandService::pluginSlots() const
{
    const auto& slots=history_.current()->plugins;
    return slotPage(slots,0,slots.size(),revision_);
}
Page<model::PluginSlot> CommandService::pluginSlots(std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    Page<model::PluginSlot> result;
    result.revision=revision_;
    if(expected && *expected!=revision_){result.result.error=Error::staleRevision;return result;}
    const auto& slots=history_.current()->plugins;
    if(!limit || limit>maxPageSize || offset>slots.size()){result.result.error=Error::invalidPage;return result;}
    return slotPage(slots,offset,limit,revision_);
}
Page<PluginParameterInfo> CommandService::pluginParameters(model::ObjectId id,std::size_t o,std::size_t n,std::optional<std::uint64_t> expected) const
{
    Page<PluginParameterInfo> p;p.revision=revision_;
    if(!plugins_){p.result.error=Error::pluginUnavailable;return p;}
    if(expected && *expected!=revision_){p.result.error=Error::staleRevision;return p;}
    const auto count=plugins_->parameterCount(id);
    if(!n || n>maxPageSize || o>count){p.result.error=Error::invalidPage;return p;}
    p.items=plugins_->parameters(id,o,n);if(o+p.items.size()<count)p.nextOffset=o+p.items.size();return p;
}
Page<model::AutomationPoint> CommandService::pluginPoints(model::ObjectId id,const std::string& param,std::size_t o,std::size_t n,std::optional<std::uint64_t> expected) const
{for(const auto& s:history_.current()->plugins)if(s.id==id)for(const auto& a:s.parameters)if(a.id==param)return page(a.automation.points,o,n,revision_,expected);Page<model::AutomationPoint> p;p.revision=revision_;p.result.error=expected && *expected!=revision_?Error::staleRevision:Error::invalidPluginParameter;return p;}
Page<std::uint8_t> CommandService::pluginState(model::ObjectId id,std::size_t o,std::size_t n,std::optional<std::uint64_t> expected) const
{for(const auto& s:history_.current()->plugins)if(s.id==id)return page(s.state,o,n,revision_,expected,4096);Page<std::uint8_t> p;p.revision=revision_;p.result.error=Error::pluginNotFound;return p;}
bool CommandService::pollPluginWrites()
{
    if(!plugins_)return false;bool changed=false;
    for(const auto& write:plugins_->pollWrites())
    {
        if(write.cancelled || write.overflow || write.revision!=revision_ || write.points.empty())continue;
        const auto source=history_.current();const auto s=std::find_if(source->plugins.begin(),source->plugins.end(),[&](const auto& s){return s.id==write.slot;});if(s==source->plugins.end())continue;
        const auto a=std::find_if(s->parameters.begin(),s->parameters.end(),[&](const auto& a){return a.id==write.parameter;});
        const auto info=plugins_->parameterInfo(s->id,write.parameter);if(!info)continue;
        auto points=a==s->parameters.end()?std::vector<model::AutomationPoint>{}:a->automation.points;
        const auto first=static_cast<model::Tick>(std::llround(write.points.front().tick)),last=static_cast<model::Tick>(std::llround(write.points.back().tick));
        const auto restore=a==s->parameters.end()?info->value:model::automationValue(a->automation,model::AutomationTarget::volume,double(last+1),a->value);
        std::erase_if(points,[&](const auto& p){return p.tick>=first && p.tick<=last;});
        for(const auto& p:write.points){const auto tick=static_cast<model::Tick>(std::llround(p.tick));if(!points.empty() && points.back().tick==tick)points.back().value=p.value;else points.push_back({0,tick,p.value});}
        if(last<model::maxTimelineTicks && std::none_of(points.begin(),points.end(),[&](const auto& p){return p.tick==last+1;}))points.push_back({0,last+1,restore});
        std::sort(points.begin(),points.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});
        PluginTransaction tx;if(a==s->parameters.end())tx.edits.push_back(SetPluginParameter{s->id,info->id,info->name,info->value});tx.edits.push_back(SetPluginCurve{s->id,info->id,true,true,std::move(points)});
        changed=execute(tx,write.revision).ok() || changed;
    }
    return changed;
}
}
