#include <opendaw/control/CommandService.h>
#include <algorithm>
#include <cmath>
namespace opendaw::control
{
Page<AutomationSegment> CommandService::automationSegments(model::ObjectId channel,model::AutomationTarget target,model::ObjectId slot,const std::string& parameter,std::size_t offset,std::size_t limit,std::optional<std::uint64_t> expected) const
{
    Page<AutomationSegment> out;out.revision=revision_;
    if(expected && *expected!=revision_){out.result.error=Error::staleRevision;return out;}
    if(!limit || limit>maxPageSize){out.result.error=Error::invalidPage;return out;}
    std::vector<model::AutomationPoint> points;
    for(std::size_t at=0;;)
    {
        auto p=slot?pluginPoints(slot,parameter,at,128,expected):automationPoints(channel,target,at,128,expected);
        if(!p.result.ok()){out.result=p.result;return out;}points.insert(points.end(),p.items.begin(),p.items.end());if(!p.nextOffset)break;at=*p.nextOffset;
    }
    const auto count=points.empty()?0:points.size()-1;if(offset>count){out.result.error=Error::invalidPage;return out;}
    const auto end=offset+std::min(limit,count-offset);for(auto i=offset;i<end;++i)out.items.push_back({points[i],points[i+1]});if(end<count)out.nextOffset=end;return out;
}

namespace
{
template<class T> Page<T> pageOf(const std::vector<T>& list,std::size_t at,std::size_t size,std::uint64_t revision)
{
    Page<T> p;p.revision=revision;if(!size || size>128 || at>list.size()){p.result.error=Error::invalidPage;return p;}
    const auto end=std::min(at+size,list.size());try{p.items.insert(p.items.end(),list.begin()+at,list.begin()+end);if(end<list.size())p.nextOffset=end;}catch(const std::bad_alloc&){p.result.error=Error::allocationFailure;}return p;
}
}
ChannelInfoResult CommandService::channelAutomation(model::ObjectId id,std::optional<std::uint64_t> expected) const
{
    ChannelInfoResult r;r.revision=revision_;r.info.id=id;if(expected && *expected!=revision_){r.result.error=Error::staleRevision;return r;}
    if(!id){const auto& m=history_.current()->master;r.info.mode=m.automationMode;r.info.effectCount=m.effects.size();for(unsigned i=0;i<2;++i){r.info.enabled[i]=m.automation[i].enabled;r.info.visible[i]=m.automation[i].visible;r.info.pointCount[i]=m.automation[i].points.size();}return r;}
    for(const auto& t:history_.current()->tracks)if(t.id==id){r.info.mode=t.automationMode;r.info.colour=t.colour;r.info.effectCount=t.effects.size();for(unsigned i=0;i<3;++i){r.info.enabled[i]=t.automation[i].enabled;r.info.visible[i]=t.automation[i].visible;r.info.pointCount[i]=t.automation[i].points.size();}return r;}
    r.result.error=Error::trackNotFound;return r;
}
Page<model::AutomationPoint> CommandService::automationPoints(model::ObjectId id,model::AutomationTarget target,std::size_t at,std::size_t size,std::optional<std::uint64_t> expected) const
{
    Page<model::AutomationPoint> p;p.revision=revision_;if(expected && *expected!=revision_){p.result.error=Error::staleRevision;return p;}
    const auto n=static_cast<unsigned>(target);if(n>=(id?3u:2u)){p.result.error=Error::invalidAutomationPoint;return p;}
    if(!id)return pageOf(history_.current()->master.automation[n].points,at,size,revision_);
    for(const auto& t:history_.current()->tracks)if(t.id==id)return pageOf(t.automation[n].points,at,size,revision_);
    p.result.error=Error::trackNotFound;return p;
}
Page<model::EffectSlot> CommandService::channelEffects(model::ObjectId id,std::size_t at,std::size_t size,std::optional<std::uint64_t> expected) const
{
    Page<model::EffectSlot> p;p.revision=revision_;if(expected && *expected!=revision_){p.result.error=Error::staleRevision;return p;}
    if(!id)return pageOf(history_.current()->master.effects,at,size,revision_);
    for(const auto& t:history_.current()->tracks)if(t.id==id)return pageOf(t.effects,at,size,revision_);
    p.result.error=Error::trackNotFound;return p;
}
Page<engine::MixerChannelState> CommandService::mixerChannels(std::size_t at,std::size_t size,std::optional<std::uint64_t> expected,std::optional<std::uint64_t> generation) const
{
    Page<engine::MixerChannelState> p;p.revision=revision_;p.runtimeGeneration=engine_.mixerGeneration();
    if(remoteView_)
    {
        if(expected && *expected!=revision_){p.result.error=Error::staleRevision;return p;}
        const auto& project=*history_.current();const auto count=project.tracks.size()+1;
        if(!size || size>128 || at>count){p.result.error=Error::invalidPage;return p;}
        const auto end=std::min(at+size,count);
        for(auto i=at;i<end;++i)
        {
            engine::MixerChannelState state;state.revision=revision_;
            if(i<project.tracks.size()){const auto& t=project.tracks[i];state.id=t.id;state.volume=t.mixer.volume;state.pan=t.mixer.pan;state.mute=t.mixer.mute;state.mode=t.automationMode;}
            else{state.volume=project.master.volume;state.pan=project.master.pan;state.mode=project.master.automationMode;}
            if(remoteChannelProvider_)if(auto actual=remoteChannelProvider_(state.id)){state=*actual;state.revision=revision_;}
            p.items.push_back(state);
        }
        if(end<count)p.nextOffset=end;return p;
    }
    if(expected && *expected!=revision_){p.result.error=Error::staleRevision;return p;}
    if((p.runtimeGeneration&1) || (generation && *generation!=p.runtimeGeneration)){p.result.error=Error::busy;return p;}
    const auto count=engine_.mixerChannelCount();if(!size || size>128 || at>count){p.result.error=Error::invalidPage;return p;}
    const auto end=std::min(at+size,count);try{p.items.reserve(end-at);for(auto i=at;i<end;++i){engine::MixerChannelState c;if(!engine_.mixerChannel(i,c) || c.revision!=revision_){p.items.clear();p.result.error=Error::busy;return p;}p.items.push_back(c);}}catch(const std::bad_alloc&){p.items.clear();p.result.error=Error::allocationFailure;return p;}
    if(p.runtimeGeneration!=engine_.mixerGeneration()){p.items.clear();p.result.error=Error::busy;return p;}
    for(auto& c:p.items)for(const auto& t:history_.current()->tracks)if(t.id==c.id && t.kind==model::TrackKind::midi && t.clusterHostId)
    {
        const auto& tracks=history_.current()->tracks;
        if(std::any_of(tracks.begin(),tracks.end(),[&](const auto& root){return root.id==t.clusterHostId && root.clusterPlayback.mode!=model::ClusterPlaybackMode::disabled;}))
            c.meter=clusterMeterProvider_?clusterMeterProvider_(c.id):engine::StereoMeter{};
        break;
    }
    if(end<count)p.nextOffset=end;return p;
}
void CommandService::cancelAutomationCapture(Error error)
{
    if(!writeCapture_)return;
    engine_.cancelAutomationThrough(writeCapture_->token);writeStatus_={writeCapture_->token,AutomationWritePhase::cancelled,{error}};writeCapture_.reset();
}
bool CommandService::mixerRuntimeCommand(const Command& command,Result& result)
{
    using engine::WritePhase;
    // Existing numeric/base-value controls participate in Write as a deliberate
    // single-point gesture; the strip drag path uses explicit begin/update/end.
    std::optional<BeginAutomationWrite> pulse;
    if(const auto* p=std::get_if<SetTrackMixerParameter>(&command);p && p->parameter!=model::MixerParameter::solo)
        pulse=BeginAutomationWrite{p->trackId,static_cast<model::AutomationTarget>(p->parameter),p->value};
    if(const auto* p=std::get_if<SetMasterParameter>(&command))pulse=BeginAutomationWrite{0,static_cast<model::AutomationTarget>(p->parameter),p->value};
    if(pulse && engine_.isPlaying())
    {
        const auto info=channelAutomation(pulse->channel);
        if(info.result.ok() && info.info.mode==model::AutomationMode::write)
        {
            mixerRuntimeCommand(Command{*pulse},result);
            if(result.ok()){Result end;const auto token=result.id;mixerRuntimeCommand(Command{EndAutomationWrite{token,true}},end);if(!end.ok()){cancelAutomationCapture(end.error);result=end;}}
            return true;
        }
    }
    if(const auto* b=std::get_if<BeginAutomationWrite>(&command))
    {
        if(writeCapture_){result.error=Error::busy;return true;}
        const auto info=channelAutomation(b->channel);if(!info.result.ok()){result=info.result;return true;}
        if(info.info.mode!=model::AutomationMode::write || static_cast<unsigned>(b->target)>=(b->channel?3u:2u) || !model::validAutomationValue(b->target,b->value)){result.error=Error::invalidAutomationPoint;return true;}
        if(!info.info.enabled[static_cast<unsigned>(b->target)]){result.error=Error::invalidAutomationPoint;return true;}
        const auto audio=engine_.telemetry();if(!audio.prepared || !audio.playing){result.error=Error::engineUnavailable;return true;}if(audio.activeRevision!=revision_){result.error=Error::busy;return true;}
        WriteCapture capture{nextWriteToken_++,revision_,0,engine_.droppedAutomationWrites(),b->channel,b->target,{}};capture.points.reserve(model::maxAutomationPointsPerCurve);
        if(!engine_.mixerGesture({capture.token,revision_,b->channel,b->target,b->value,WritePhase::begin})){result.error=Error::busy;return true;}
        result.id=capture.token;writeStatus_={capture.token,AutomationWritePhase::recording,{}};writeCapture_=std::move(capture);return true;
    }
    if(const auto* v=std::get_if<UpdateAutomationWrite>(&command))
    {
        if(!writeCapture_ || writeCapture_->token!=v->token){result.error=Error::staleRevision;return true;}
        if(writeStatus_.phase==AutomationWritePhase::finishing){result.error=Error::busy;return true;}
        if(!model::validAutomationValue(writeCapture_->target,v->value)){result.error=Error::invalidAutomationPoint;return true;}
        if(!engine_.mixerGesture({v->token,revision_,writeCapture_->channel,writeCapture_->target,v->value,WritePhase::update}))result.error=Error::busy;return true;
    }
    if(const auto* e=std::get_if<EndAutomationWrite>(&command))
    {
        if(!writeCapture_)return true;if(e->token!=writeCapture_->token){result.error=Error::staleRevision;return true;}
        if(!engine_.mixerGesture({e->token,revision_,writeCapture_->channel,writeCapture_->target,e->holdUntilCommit?1.0:0.0,WritePhase::end}))result.error=Error::busy;else writeStatus_.phase=AutomationWritePhase::finishing;return true;
    }
    if(std::holds_alternative<CancelAutomationWrite>(command)){cancelAutomationCapture();return true;}
    if(const auto* r=std::get_if<ResetMeterClipping>(&command)){const auto info=channelAutomation(r->channel);if(!info.result.ok())result=info.result;else if(!engine_.mixerGesture({0,revision_,r->channel,{},0,WritePhase::clearClip}))result.error=Error::busy;return true;}
    return false;
}
bool CommandService::pollAutomationWrites()
{
    std::array<engine::AutomationWriteRecord,128> records;const auto count=engine_.drainAutomationWrites(records);bool changed=false;
    if(writeCapture_ && engine_.droppedAutomationWrites()!=writeCapture_->dropped){cancelAutomationCapture(Error::limitExceeded);return true;}
    for(std::size_t i=0;i<count;++i)
    {
        const auto& r=records[i];if(!writeCapture_ || r.token!=writeCapture_->token)continue;
        if(r.phase==engine::WritePhase::cancel || revision_!=writeCapture_->revision){cancelAutomationCapture(Error::staleRevision);changed=true;continue;}
        auto& c=*writeCapture_;const auto tick=static_cast<model::Tick>(std::clamp(std::llround(r.tick),0LL,static_cast<long long>(model::maxTimelineTicks)));
        auto& points=c.points;
        if(!points.empty() && tick<points.back().tick){cancelAutomationCapture(Error::invalidPosition);changed=true;continue;}
        const bool end=r.phase==engine::WritePhase::end;
        const auto interval=static_cast<std::uint64_t>(std::max(1.0,engine_.telemetry().sampleRate*.02));
        if(points.empty() || end || tick==points.back().tick || r.sampleFrame-c.lastFrame>=interval || c.target==model::AutomationTarget::mute)
        {
            if(!points.empty() && tick==points.back().tick)points.back().value=r.value;
            else
            {
                if(points.size()>=model::maxAutomationPointsPerCurve){cancelAutomationCapture(Error::limitExceeded);changed=true;continue;}
                points.push_back({tick,r.value});
                if(points.size()>=3 && c.target!=model::AutomationTarget::mute){const auto n=points.size();const auto& a=points[n-3];const auto& b=points[n-2];const auto& d=points[n-1];const auto interpolated=a.value+(d.value-a.value)*double(b.tick-a.tick)/double(d.tick-a.tick);if(std::abs(interpolated-b.value)<1e-4)points.erase(points.end()-2);}
            }
            c.lastFrame=r.sampleFrame;
        }
        if(end)
        {
            const auto token=c.token;const auto channel=c.channel;const auto target=c.target;
            auto captured=std::move(c.points);writeCapture_.reset();
            const auto first=captured.front().tick,last=captured.back().tick;
            Result result;try{result=execute(MixerTransaction{{ReplaceAutomationRange{channel,target,first,last,std::move(captured),target!=model::AutomationTarget::mute && first!=last}}});}catch(const std::bad_alloc&){result.error=Error::allocationFailure;}
            if(!result.ok())engine_.cancelAutomationThrough(token);
            writeStatus_={token,result.ok()?AutomationWritePhase::committed:AutomationWritePhase::cancelled,result};changed=true;
        }
    }
    return changed;
}
}
