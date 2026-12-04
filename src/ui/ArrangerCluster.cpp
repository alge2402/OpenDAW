#include <opendaw/ui/ArrangerView.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/ChannelColours.h>
#include <opendaw/bridge/Bridge.h>
#include <opendaw/bridge/ClusterAudio.h>
#include <algorithm>
#include <cmath>

namespace opendaw::ui
{
namespace
{
juce::String text(const char* key){return l10n::Localization::instance().translate(key);}
juce::String stateText(const juce::String& state)
{
    for(const auto* name:{"Queued","Preparing","Transferring","Running","Completed","Failed","Cancelled","WorkerLost"})
        if(state==name)return l10n::Localization::instance().translate("cluster.arranger.state"+state);
    return state;
}
juce::String workerState(const juce::var& node)
{
    auto value=text(bool(node["online"])?"cluster.arranger.connected":"cluster.arranger.offline");
    if(!bool(node["online"]))return value;
    if(node["computeState"].toString()=="Incompatible")return value+" | "+text("cluster.arranger.incompatible");
    if(!bool(node["computeCompatible"]))return value+" | "+text("cluster.arranger.capabilitiesPending");
    value+=" | "+text("cluster.arranger.authenticated");
    if(bool(node["masterSyncReady"]))value+=" | "+text("cluster.arranger.syncReady");
    return value;
}
}
bool ArrangerView::clusterWorkerAvailable(const juce::var& node)
{
    return bool(node["registered"]) && bool(node["trusted"]) && node["pairingState"].toString()=="Trusted"
        && node["authorizedRole"].toString()=="worker" && node["authenticatedRole"].toString()=="worker"
        && node["authenticatedNodeId"].toString()==node["nodeId"].toString()
        && bool(node["online"]) && bool(node["computeCompatible"]);
}
std::vector<ArrangerView::ClusterChoice> ArrangerView::clusterChoices(const juce::var& status)
{
    std::vector<ClusterChoice> choices;const auto nodes=status["nodes"];
    if(nodes.isArray())for(const auto& node:*nodes.getArray())
    {
        if(!bool(node["registered"]) || !bool(node["trusted"]) || node["pairingState"].toString()!="Trusted" || node["authorizedRole"].toString()!="worker")continue;
        const auto id=node["nodeId"].toString(),name=node["name"].toString();
        const bool available=clusterWorkerAvailable(node);
        const auto os=node["capabilities"]["os"].toString();
        choices.push_back({id,name,name+" | "+os+" | "+text("cluster.arranger.worker")+" | "+workerState(node)+" | "+id,available});
    }
    return choices;
}
std::vector<ArrangerView::ClusterChoice> ArrangerView::clusterChoices() const
{return clusterBridge_?clusterChoices(clusterBridge_->clusterStatus()):std::vector<ClusterChoice>{};}

juce::String ArrangerView::clusterTrackState(const control::TrackSummary& track) const
{
    if(clusterStateLabel){const auto label=clusterStateLabel(track);if(label.isNotEmpty())return label;}
    const auto project=commands_.clusterProject();const auto at=std::find_if(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.id==track.id;});
    const auto& assignment=track.cluster;
    if(!track.clusterWorkerBus && assignment.mode==model::ClusterExecution::automatic)return text("cluster.arranger.automatic");
    if(!track.clusterWorkerBus && assignment.mode==model::ClusterExecution::local)return text("cluster.arranger.local");
    const auto peer=track.clusterWorkerBus && at!=project->tracks.end()?juce::String(at->clusterMaster.masterNode):juce::String(assignment.nodeId);
    auto label=juce::String::fromUTF8((assignment.displayName.empty()?assignment.nodeId:assignment.displayName).c_str());
    juce::String connection=text(clusterBridge_?"hotfix.binding.unauthorized":"cluster.arranger.offline"),binding;
    const bool saved=at!=project->tracks.end() && !at->clusterMaster.id.empty();bool online{};
    if(clusterBridge_)
    {
        const auto nodes=clusterBridge_->clusterStatus()["nodes"];
        if(nodes.isArray())for(const auto& node:*nodes.getArray())if(node["nodeId"].toString()==peer)
        {
            label=node["name"].toString();online=bool(node["online"]);connection=text(online?"cluster.arranger.connected":"cluster.arranger.offline");if(online)connection+=" | "+text(node["authenticatedNodeId"].toString()==peer?"cluster.arranger.authenticated":"cluster.arranger.capabilitiesPending");
            if(!bool(node["trusted"]) || !bool(node["connectionEnabled"]) || !bool(node["allowlistAllowed"]))connection=text("cluster.multi.notAllowed");
            if(node["lastError"].toString().isNotEmpty())connection+=" | "+node["lastError"].toString();
        }
        const auto state=clusterBridge_->clusterMasterChannelState(track.id);
        binding=state=="inactive"?text(saved?"hotfix.binding.pending":"hotfix.binding.none"):text(("cluster.sync."+state).toRawUTF8());
    }
    if(!online && saved)binding=text("hotfix.binding.offline");
    const auto mode=at==project->tracks.end()?model::ClusterPlaybackMode::disabled:at->clusterPlayback.mode;
    return label+" | "+connection+" | "+binding+" | "+text(mode==model::ClusterPlaybackMode::live?"cluster.playback.live":mode==model::ClusterPlaybackMode::render?"cluster.playback.render":"cluster.playback.off");
}
void ArrangerView::updateClusterControls()
{
    const auto project=commands_.clusterProject();
    const auto prune=[&](auto& controls){std::erase_if(controls,[&](const auto& item){return std::none_of(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.id==item.first;});});};
    prune(clusterFaders_);prune(groupPans_);prune(groupAutomation_);prune(clusterModes_);prune(clusterRenderButtons_);
    for(auto& [id,slider]:clusterFaders_)slider->setVisible(false);
    for(auto& [id,slider]:groupPans_)slider->setVisible(false);
    for(auto& [id,button]:groupAutomation_)button->setVisible(false);
    for(auto& [id,combo]:clusterModes_)combo->setVisible(false);
    for(auto& [id,button]:clusterRenderButtons_)button->setVisible(false);
    for(std::size_t row=0;row<tracks_.size();++row)
    {
        const auto& t=tracks_[row].info;if(t.kind!=model::TrackKind::clusterHost && t.kind!=model::TrackKind::submix)continue;
        auto& slider=clusterFaders_[t.id];
        if(!slider)
        {
            slider=std::make_unique<l10n::Slider>();slider->setRange(0,2,.0001);slider->setSkewFactorFromMidPoint(.25);
            slider->setSliderStyle(juce::Slider::LinearHorizontal);slider->setTextBoxStyle(juce::Slider::TextBoxRight,false,64,20);slider->setDoubleClickReturnValue(true,1);
            slider->textFromValueFunction=[](double v){return v<=0?juce::String("-inf dB"):juce::String(20*std::log10(v),1)+" dB";};
            slider->valueFromTextFunction=[](const juce::String& v){return v.containsIgnoreCase("inf")?0.0:std::pow(10.,v.getDoubleValue()/20);};
            const auto id=t.id;auto* ptr=slider.get();
            slider->onDragStart=[this,id]{selectTrack(id);};
            slider->onValueChange=[this,id,ptr]{if(!ptr->isMouseButtonDown())send(control::SetTrackMixerParameter{id,model::MixerParameter::volume,ptr->getValue()});};
            slider->onDragEnd=[this,id,ptr]{send(control::SetTrackMixerParameter{id,model::MixerParameter::volume,ptr->getValue()});};
            addAndMakeVisible(*slider);
        }
        if(!slider->isMouseButtonDown())slider->setValue(t.mixer.volume,juce::dontSendNotification);
        slider->setTooltip(text("cluster.sync.fader"));
        const auto y=timeline().getY()+trackTop(row)-juce::roundToInt(scrollY_)+rowHeight-23;
        slider->setBounds(8,y,trackWidth-16,21);slider->setVisible(y>=timeline().getY() && y+21<=timeline().getBottom());
        auto& pan=groupPans_[t.id];auto& automation=groupAutomation_[t.id];
        if(!pan)
        {
            pan=std::make_unique<l10n::Slider>();
            pan->textFromValueFunction=[](double value){return std::abs(value)<.0001?juce::String("C"):juce::String(juce::roundToInt(std::abs(value)*100))+(value<0?"L":"R");};
            pan->valueFromTextFunction=[](const juce::String& value){return value.containsIgnoreCase("C")?0.:std::abs(value.getDoubleValue())/100*(value.containsIgnoreCase("L") || value.trim().startsWithChar('-')?-1:1);};
            pan->setRange(-1,1,.0001);pan->setDoubleClickReturnValue(true,0);
            pan->setSliderStyle(juce::Slider::LinearHorizontal);pan->setTextBoxStyle(juce::Slider::TextBoxRight,false,32,18);pan->setTooltip("Pan");
            const auto id=t.id;auto* pointer=pan.get();pan->onDragStart=[this,id]{selectTrack(id);};
            pan->onValueChange=[this,id,pointer]{if(!pointer->isMouseButtonDown())send(control::SetTrackMixerParameter{id,model::MixerParameter::pan,pointer->getValue()});};
            pan->onDragEnd=[this,id,pointer]{send(control::SetTrackMixerParameter{id,model::MixerParameter::pan,pointer->getValue()});};addAndMakeVisible(*pan);
            automation=std::make_unique<l10n::TextButton>();automation->setButtonText("Auto");automation->setTooltip(text("cluster.sync.automation"));
            automation->onClick=[this,id]{selectTrack(id);if(onClusterAutomation)onClusterAutomation(id);};addAndMakeVisible(*automation);
        }
        if(!pan->isMouseButtonDown())pan->setValue(t.mixer.pan,juce::dontSendNotification);
        pan->setBounds(8,y-21,104,19);pan->setVisible(slider->isVisible());
        automation->setBounds(116,y-21,trackWidth-124,19);automation->setVisible(slider->isVisible());
        if(t.kind!=model::TrackKind::clusterHost && !t.clusterWorkerBus)continue;
        const auto root=std::find_if(project->tracks.begin(),project->tracks.end(),[&](const auto& r){return r.id==t.id;});if(root==project->tracks.end())continue;
        auto& mode=clusterModes_[t.id];auto& render=clusterRenderButtons_[t.id];
        if(!mode)
        {
            mode=std::make_unique<juce::ComboBox>();const auto id=t.id;auto* combo=mode.get();
            mode->onChange=[this,id,combo]{if(!clusterBridge_)return;const auto error=clusterBridge_->clusterMasterSync().setPlayback(id,static_cast<model::ClusterPlaybackMode>(combo->getSelectedId()-1));if(error.isNotEmpty()){combo->getProperties().remove("confirmedClusterPlayback");showClusterError(text(("cluster.sync."+error).toRawUTF8()));}refresh();};addAndMakeVisible(*mode);
            render=std::make_unique<l10n::TextButton>();render->onClick=[this,id]{if(!clusterBridge_)return;const auto error=clusterBridge_->clusterMasterSync().render(id);if(error.isNotEmpty())showClusterError(text(("cluster.sync."+error).toRawUTF8()));refresh();};addAndMakeVisible(*render);
        }
        if(!mode->getNumItems()){mode->addItem(text("cluster.playback.off"),1);mode->addItem(text("cluster.playback.live"),2);mode->addItem(text("cluster.playback.render"),3);}
        else{mode->changeItemText(1,text("cluster.playback.off"));mode->changeItemText(2,text("cluster.playback.live"));mode->changeItemText(3,text("cluster.playback.render"));}
        // Popup selections notify asynchronously. Re-applying the unchanged
        // model value here would erase the user's choice before onChange runs.
        const int confirmed=int(root->clusterPlayback.mode)+1;
        if(int(mode->getProperties().getWithDefault("confirmedClusterPlayback",-1))!=confirmed)
        {mode->setSelectedId(confirmed,juce::dontSendNotification);mode->getProperties().set("confirmedClusterPlayback",confirmed);}
        const auto top=y-rowHeight+23;const auto right=timeline().getRight();mode->setBounds(right-172,top+3,92,20);mode->setVisible(slider->isVisible());mode->setTooltip(text("cluster.playback.mode")+" | "+clusterTrackState(t));
        render->setButtonText(text("cluster.playback.render"));render->setBounds(right-76,top+3,70,20);render->setVisible(slider->isVisible() && root->clusterPlayback.mode==model::ClusterPlaybackMode::render);
        bool supported{},busy{};if(clusterBridge_){const auto channels=clusterBridge_->clusterMasterSync().status()["channels"];if(channels.isArray())for(const auto& c:*channels.getArray())if(c["track"].toString()==juce::String(t.id)){supported=bool(c["performance"]);busy=bool(c["rendering"]);}}
        mode->setEnabled(supported || root->clusterPlayback.mode!=model::ClusterPlaybackMode::disabled || root->clusterPlayback.rendered.has_value());render->setEnabled(supported && !busy);
    }
}
void ArrangerView::showClusterError(const juce::String& message)
{
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::WarningIcon).withTitle(text("cluster.arranger.host")).withMessage(message).withButton(text("cluster.arranger.close")),[](int){});
}
bool ArrangerView::setClusterWorker(model::ObjectId host,model::ClusterExecution mode,const juce::String& nodeId)
{
    model::ClusterAssignment assignment;assignment.mode=mode;
    if(mode==model::ClusterExecution::worker)
    {
        const auto choices=clusterChoices();const auto at=std::find_if(choices.begin(),choices.end(),[&](const auto& c){return c.nodeId==nodeId;});
        if(at==choices.end()){showClusterError(text("cluster.arranger.unavailable"));return false;}
        assignment.nodeId=nodeId.toStdString();
        assignment.displayName=at->name.substring(0,64).toStdString();
        while(assignment.displayName.size()>model::maxNameBytes)assignment.displayName=juce::String::fromUTF8(assignment.displayName.c_str()).dropLastCharacters(1).toStdString();
    }
    const auto previous=commands_.clusterMasterTrack(host);
    const bool changed=previous && (previous->cluster.mode!=mode || previous->cluster.nodeId!=assignment.nodeId);
    if(!send(control::ConfigureClusterTrack{host,assignment,{}}).ok())return false;
    if(changed && clusterBridge_)clusterBridge_->clusterMasterSync().pump();
    if(mode==model::ClusterExecution::worker && clusterBridge_ && clusterBridge_->clusterHostSettings().role==bridge::cluster::HostRole::master)
    {
        const auto error=clusterBridge_->clusterMasterSync().offer(host);
        if(error.isNotEmpty() && error!="unavailable")showClusterError(text(("cluster.sync."+error).toRawUTF8()));
    }
    refresh();return true;
}
juce::String ArrangerView::clusterExecutionWorker(model::ObjectId host,bool localOverride,bool& fallback)
{
    fallback=false;
    if(!clusterBridge_ || clusterBridge_->clusterHostSettings().role==bridge::cluster::HostRole::worker)
    {showClusterError(text("cluster.arranger.masterOnly"));return {};}
    if(localOverride || !host)return "local";
    const auto at=std::find_if(tracks_.begin(),tracks_.end(),[&](const auto& t){return t.info.id==host && t.info.kind==model::TrackKind::clusterHost;});
    if(at==tracks_.end()){showClusterError(text("cluster.arranger.stale"));return {};}
    const auto& assignment=at->info.cluster;
    if(assignment.mode==model::ClusterExecution::local)return "local";
    const auto status=clusterBridge_->clusterStatus();const auto nodes=status["nodes"];
    if(assignment.mode==model::ClusterExecution::worker)
    {
        if(nodes.isArray())for(const auto& node:*nodes.getArray())if(node["nodeId"].toString().toStdString()==assignment.nodeId && clusterWorkerAvailable(node))return assignment.nodeId;
        showClusterError(text("cluster.arranger.unavailable"));return {};
    }
    // Match C3.2 automatic selection and its existing explicit local-fallback policy.
    fallback=true;
    if(nodes.isArray())for(const auto& node:*nodes.getArray())if(clusterWorkerAvailable(node) && int(node["freeWorkerSlots"])>0)return node["nodeId"].toString();
    return "local";
}
juce::String ArrangerView::submitClusterAnalysis(model::ObjectId clip,bool localOverride)
{
    updateClusterJobs();
    const auto source=audioClips_.find(clip);if(source==audioClips_.end())return {};
    model::ObjectId host{};
    for(const auto& track:tracks_)for(const auto& c:track.clips)if(c.id==clip)host=track.info.clusterHostId;
    bool fallback{};const auto worker=clusterExecutionWorker(host,localOverride,fallback);if(worker.isEmpty())return {};
    bridge::cluster::JobRequest request;request.type="analysis";request.worker=worker;request.localFallback=fallback;
    request.parameters=bridge::object({{"pitch",false}});request.inputs={std::filesystem::u8path(source->second.sourcePath)};
    request.projectRevision=commands_.snapshot().revision;
    try
    {
        const auto id=clusterBridge_->clusterJobs().submit(std::move(request));
        if(id.isEmpty()){showClusterError(text("cluster.arranger.rejected"));return {};}
        clusterJobLinks_.push_back({id,host,clip,commands_.projectGeneration(),source->second});
        repaint();return id;
    }
    catch(const std::exception&){showClusterError(text("cluster.arranger.rejected"));return {};}
}
void ArrangerView::submitClusterRender(model::ObjectId host)
{
    if(clusterRenderChooser_)return;
    const auto generation=commands_.projectGeneration();
    clusterRenderChooser_=std::make_unique<juce::FileChooser>(text("cluster.arranger.render"),juce::File{},"*.opendaw");
    clusterRenderChooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
        [safe=juce::Component::SafePointer<ArrangerView>(this),host,generation](const juce::FileChooser& chooser)
        {
            if(!safe)return;const auto selected=chooser.getResult();
            juce::MessageManager::callAsync([safe]{if(safe)safe->clusterRenderChooser_.reset();});
            if(selected==juce::File{} || safe->commands_.projectGeneration()!=generation)return;
            bool fallback{};const auto worker=safe->clusterExecutionWorker(host,false,fallback);if(worker.isEmpty())return;
            const auto path=std::filesystem::u8path(selected.getFullPathName().toStdString());
            bridge::cluster::JobRequest request;request.type="render";request.worker=worker;request.localFallback=fallback;
            request.inputs={path};request.projectRevision=safe->commands_.snapshot().revision;
            request.parameters=bridge::object({{"format","WAV"},{"encoding","float32"},{"sampleRate",48000},{"channels",2},{"region",false},{"tailSeconds",0.0}});
            request.prepare=[path,worker,options=request.parameters.clone()](auto& target)
            {auto expanded=bridge::cluster::renderJobRequest(path,worker,options.clone());target.inputs=std::move(expanded.inputs);target.parameters=std::move(expanded.parameters);};
            try
            {
                const auto id=safe->clusterBridge_->clusterJobs().submit(std::move(request));
                if(id.isEmpty())safe->showClusterError(text("cluster.arranger.rejected"));
                else safe->clusterJobLinks_.push_back({id,host,0,generation,{}});
            }
            catch(const std::exception&){safe->showClusterError(text("cluster.arranger.rejected"));}
        });
}
void ArrangerView::updateClusterJobs()
{
    if(clusterGeneration_!=commands_.projectGeneration())
    {clusterJobLinks_.clear();clusterGeneration_=commands_.projectGeneration();}
    if(!clusterBridge_)return;
    // Bounded presentation associations, no second job engine or network-state cache.
    const auto jobs=clusterBridge_->clusterJobsStatus()["jobs"];
    if(clusterJobLinks_.size()>bridge::cluster::maxRetainedJobs)
        std::erase_if(clusterJobLinks_,[&](const auto& link){if(jobs.isArray())for(const auto& j:*jobs.getArray())if(j["jobId"].toString()==link.id)return false;return true;});
    if(!clusterJobLinks_.empty() || std::any_of(tracks_.begin(),tracks_.end(),[](const auto& t){return t.info.kind==model::TrackKind::clusterHost;}))repaint();
}
juce::String ArrangerView::clusterJobText(const ClusterJobLink& link,bool result) const
{
    if(!clusterBridge_)return {};
    const auto rows=clusterBridge_->clusterJobsStatus()["jobs"];juce::var job;
    if(rows.isArray())for(const auto& row:*rows.getArray())if(row["jobId"].toString()==link.id){job=row;break;}
    if(!job.isObject())return link.id+" | "+text("cluster.arranger.stateQueued");
    auto worker=job["workerId"].toString();
    if(bool(job["local"]))worker=text("cluster.arranger.local");
    else for(const auto& choice:clusterChoices())if(choice.nodeId==worker){worker=choice.name+" ["+worker+"]";break;}
    juce::String description=text(job["jobType"].toString()=="analysis"?"cluster.arranger.analysis":"cluster.arranger.render")
        +" | "+worker+" | "+stateText(job["state"].toString())+" | "+juce::String(int(std::clamp(double(job["progress"]),0.0,1.0)*100))+"% | "+link.id;
    if(job["error"].toString().isNotEmpty())description+=" | "+text("cluster.arranger.error")+": "+job["error"].toString();
    if(link.clip)description+=" | Clip "+juce::String(link.clip);
    if(result && job["state"].toString()=="Completed")
    {
        const auto found=audioClips_.find(link.clip);
        const bool current=link.generation==commands_.projectGeneration() && (!link.source || (found!=audioClips_.end() && found->second==*link.source));
        description+="\n\n"+text(current?"cluster.arranger.validated":"cluster.arranger.staleResult")+"\n"+bridge::encode(job["result"]).substring(0,12000);
    }
    return description;
}
void ArrangerView::drawClusterJobs(juce::Graphics& g,const control::TrackSummary& track,juce::Rectangle<int> bounds)
{
    juce::Graphics::ScopedSaveState save(g);g.reduceClipRegion(bounds.getIntersection(timeline()));
    const auto project=commands_.clusterProject();const auto root=std::find_if(project->tracks.begin(),project->tracks.end(),[&](const auto& r){return r.id==track.id;});
    if(root!=project->tracks.end() && root->clusterPlayback.mode!=model::ClusterPlaybackMode::disabled)
    {
        const auto& playback=root->clusterPlayback;juce::String status=text(playback.mode==model::ClusterPlaybackMode::live?"cluster.playback.live":"cluster.playback.render");
        if(playback.rendered && playback.rendered->stale)status+=" | "+text("cluster.playback.stale");
        if(clusterBridge_)
        {
            const auto state=clusterBridge_->clusterMasterSync().status();const auto channels=state["channels"];
            if(channels.isArray())for(const auto& c:*channels.getArray())if(c["track"].toString()==juce::String(track.id))
            {const auto syncState=c["state"].toString();
             status+=" | "+(syncState=="audioStartFailed"?text("cluster.playback.unavailable"):text(("cluster.sync."+syncState).toRawUTF8()));
             if(bool(c["rendering"]))status+=" | "+text("cluster.playback.rendering").replace("{progress}",juce::String(int(double(c["renderProgress"])*100)));if(playback.mode==model::ClusterPlaybackMode::render && c["renderError"].toString().isNotEmpty())status+=" | "+text("cluster.playback.failed");}
            if(playback.mode==model::ClusterPlaybackMode::live)
            {
                const auto returns=state["liveAudio"]["returns"];
                if(const auto* rows=returns.getArray())for(const auto& audio:*rows)
                    if(audio["track"].toString()==juce::String(track.id))
                    {
                        const auto phase=audio["state"].toString();
                        if(phase=="offline")status+=" | "+text("cluster.playback.unavailable");
                        if(phase=="buffering")status+=" | "+text("cluster.sync.syncing");
                        break;
                    }
                const auto transport=state["transport"];
                const auto error=transport["error"].toString();
                const auto operation=transport["audioStart"];
                if(const auto* rows=operation["tracks"].getArray())for(const auto& audio:*rows)
                    if(audio["track"].toString()==juce::String(track.id) && !bool(audio["pcmReady"]))
                    {
                        if(error=="clusterAudioStartTimeout" || error=="clusterAudioStartFailed" || error=="clusterAudioWorkerDisconnected")
                            status+=" | "+text("cluster.playback.unavailable");
                        break;
                    }
                const auto telemetry=commands_.clusterAudioEngine().telemetry();
                status+=" | "+text("cluster.playback.buffer").replace("{milliseconds}",juce::String(telemetry.sampleRate>0?int(int(state["latencyFrames"])*1000/telemetry.sampleRate):0));
            }
        }
        g.setFont(juce::FontOptions(10));g.setColour(theme::muted);g.drawText(status,bounds.reduced(6,0).withHeight(14),juce::Justification::centredLeft);
        const auto midi=bounds.withTrimmedTop(15).withHeight(20),audio=bounds.withTrimmedTop(38).withHeight(23);
        g.setColour(theme::line.withAlpha(.5f));g.fillRect(midi);g.fillRect(audio);unsigned noteBudget=2048;
        for(const auto& t:project->tracks)if(root->kind==model::TrackKind::clusterHost?t.clusterHostId==track.id:model::trackDescendsFrom(*project,t.id,track.id))for(const auto& clip:t.clips)
        {
            const auto tick=model::toTicks(clip.position,project->timeSignature).value_or(0);const auto x=double(bounds.getX())+(double(tick)-viewStart_)*pixelsPerTick();const auto width=clip.lengthTicks*pixelsPerTick();
            if(x+width<midi.getX() || x>midi.getRight())continue;
            auto area=juce::Rectangle<float>(float(x),float(midi.getY()),float(width),float(midi.getHeight())).getIntersection(midi.toFloat());g.setColour(theme::accent.withAlpha(.3f));g.fillRoundedRectangle(area,2);
            g.setColour(theme::accent);for(const auto& n:clip.notes)if(noteBudget){--noteBudget;const auto nx=x+(n.startTick-clip.sourceOffsetTicks)*pixelsPerTick();const auto ny=midi.getBottom()-2-n.pitch*16.f/127;g.fillRect(juce::Rectangle<float>(float(nx),ny,float(std::max(1.,n.lengthTicks*pixelsPerTick())),1).getIntersection(area));}else break;
        }
        g.setColour(theme::muted);g.setFont(juce::FontOptions(9));g.drawText(text("cluster.playback.midi"),midi.reduced(4,0),juce::Justification::centredLeft);
        if(playback.rendered)
        {
            const auto& r=*playback.rendered;const engine::AudioClipInfo* info=nullptr;if(audioStatus_)for(const auto& a:audioStatus_->audioClips)if(a.clipId==r.id)info=&a;
            const auto length=model::audioDurationTicks(*project,{},r.frames,r.sampleRate).value_or(0);const auto start=bounds.getX()-viewStart_*pixelsPerTick(),width=length*pixelsPerTick();
            if(info && width>0){g.setColour(juce::Colour(0xff83b5f8).withAlpha(r.stale?.4f:.85f));for(int x=std::max(audio.getX(),int(start));x<std::min(audio.getRight(),int(start+width));++x){const auto bin=std::clamp(int((x-start)*512/width),0,511);const auto peak=info->peaks[512+bin];g.drawVerticalLine(x,audio.getCentreY()-std::clamp(peak[1],0.f,1.f)*10,audio.getCentreY()-std::clamp(peak[0],-1.f,0.f)*10);}}
        }
        g.setColour(theme::muted);g.drawText(text("cluster.playback.audio"),audio.reduced(4,0),juce::Justification::centredLeft);return;
    }
    int count{};juce::StringArray descriptions;
    for(const auto& link:clusterJobLinks_)if(link.host==track.id){++count;descriptions.add(clusterJobText(link));}
    g.setColour(theme::muted);g.setFont(juce::FontOptions(11.0f));
    const auto sync=clusterBridge_?clusterBridge_->clusterMasterChannelState(track.id):juce::String("inactive");
    g.drawText(text("cluster.sync.renderMode")+" | "+text(("cluster.sync."+sync).toRawUTF8()),bounds.reduced(8,0).withY(bounds.getY()+2).withHeight(14),juce::Justification::centredLeft);
    if(count==0)g.drawText(text("cluster.arranger.noJobs"),bounds.reduced(8,0).withY(bounds.getY()+24).withHeight(18),juce::Justification::centredLeft);
    else
    {
        g.drawText(text("cluster.arranger.jobs")+" ("+juce::String(count)+")",bounds.reduced(8,0).withY(bounds.getY()+18).withHeight(12),juce::Justification::centredLeft);
        for(int i=0;i<std::min(count,2);++i)g.drawText(descriptions[count-1-i],bounds.reduced(8,0).withY(bounds.getY()+32+i*14).withHeight(12),juce::Justification::centredLeft);
    }
}
model::ObjectId ArrangerView::clusterMidiHit(juce::Point<int> point) const
{
    const auto row=rowAt(point.y);if(row<0 || !timeline().contains(point))return 0;const auto id=tracks_[std::size_t(row)].info.id;
    const auto project=commands_.clusterProject();const auto root=std::find_if(project->tracks.begin(),project->tracks.end(),[&](const auto& r){return r.id==id;});if(root==project->tracks.end() || root->clusterPlayback.mode==model::ClusterPlaybackMode::disabled)return 0;
    const auto top=timeline().getY()+trackTop(std::size_t(row))-juce::roundToInt(scrollY_);if(point.y<top+15 || point.y>=top+35)return 0;
    const auto tick=tickAt(point.x);for(const auto& t:project->tracks)if(root->kind==model::TrackKind::clusterHost?t.clusterHostId==id:model::trackDescendsFrom(*project,t.id,id))for(const auto& clip:t.clips){const auto start=model::toTicks(clip.position,project->timeSignature).value_or(0);if(tick>=start && tick<start+clip.lengthTicks)return clip.id;}return 0;
}
void ArrangerView::showClusterJob(const juce::String& id)
{
    for(const auto& link:clusterJobLinks_)if(link.id==id)
    {juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::InfoIcon).withTitle(text("cluster.arranger.jobs")).withMessage(clusterJobText(link,true)).withButton(text("cluster.arranger.close")),[](int){});return;}
}
void ArrangerView::showClipClusterJobs(model::ObjectId clip)
{
    const auto generation=commands_.projectGeneration();std::vector<juce::String> ids;juce::PopupMenu menu;
    for(const auto& link:clusterJobLinks_)if(link.clip==clip){ids.push_back(link.id);menu.addItem(int(ids.size()),clusterJobText(link));}
    if(ids.empty()){showClusterError(text("cluster.arranger.noJobs"));return;}
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),[safe=juce::Component::SafePointer<ArrangerView>(this),generation,ids](int choice)
    {if(safe && safe->commands_.projectGeneration()==generation && choice>0 && std::size_t(choice)<=ids.size())safe->showClusterJob(ids[std::size_t(choice-1)]);});
}
void ArrangerView::showClusterMenu(model::ObjectId host)
{
    const auto choices=clusterChoices();const auto generation=commands_.projectGeneration();
    const auto at=std::find_if(tracks_.begin(),tracks_.end(),[&](const auto& t){return t.info.id==host;});if(at==tracks_.end())return;
    const auto assignment=at->info.cluster;
    juce::PopupMenu menu;menu.addSectionHeader(text("cluster.arranger.selectWorker"));
    menu.addItem(1,text("cluster.arranger.automatic"),true,assignment.mode==model::ClusterExecution::automatic);
    menu.addItem(2,text("cluster.arranger.local")+" | "+juce::SystemStats::getComputerName(),true,assignment.mode==model::ClusterExecution::local);
    for(std::size_t i=0;i<choices.size();++i)menu.addItem(100+int(i),choices[i].label,true,assignment.mode==model::ClusterExecution::worker && assignment.nodeId==choices[i].nodeId.toStdString());
    if(assignment.mode==model::ClusterExecution::worker)menu.addSectionHeader(clusterTrackState(at->info));
    menu.addSeparator();menu.addItem(3,text("cluster.arranger.render"));menu.addItem(4,text("cluster.arranger.details"));
    menu.addSeparator();menu.addItem(5,text("cluster.sync.offer"),clusterBridge_ && clusterBridge_->clusterHostSettings().role==bridge::cluster::HostRole::master && assignment.mode==model::ClusterExecution::worker);
    menu.addItem(6,text("cluster.sync.detach"));menu.addItem(7,text("cluster.sync.automation"));
    menu.addItem(8,text("cluster.sync.collapse"),true,at->info.submixCollapsed);
    juce::PopupMenu colours;for(unsigned n=0;n<8;++n)colours.addItem(20+int(n),juce::String(n+1));menu.addSubMenu(text("cluster.sync.colour"),colours);
    if(clusterBridge_)menu.addSectionHeader(text(("cluster.sync."+clusterBridge_->clusterMasterChannelState(host)).toRawUTF8()));
    std::vector<juce::String> ids;juce::PopupMenu jobs;
    for(const auto& link:clusterJobLinks_)if(link.host==host){ids.push_back(link.id);jobs.addItem(1000+int(ids.size()-1),clusterJobText(link));}
    menu.addSubMenu(text("cluster.arranger.jobs"),jobs,!ids.empty());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),[safe=juce::Component::SafePointer<ArrangerView>(this),host,generation,choices,ids](int choice)
    {
        if(!safe || safe->commands_.projectGeneration()!=generation)return;
        if(choice==1 || choice==2)safe->setClusterWorker(host,choice==1?model::ClusterExecution::automatic:model::ClusterExecution::local);
        else if(choice==3)safe->submitClusterRender(host);
        else if(choice==4){if(safe->onClusterDetails)safe->onClusterDetails();}
        else if(choice==5 && safe->clusterBridge_){const auto error=safe->clusterBridge_->clusterMasterSync().offer(host);if(error.isNotEmpty())safe->showClusterError(text(("cluster.sync."+error).toRawUTF8()));safe->refresh();}
        else if(choice==6 && safe->clusterBridge_){safe->clusterBridge_->clusterMasterSync().detach(host);safe->refresh();}
        else if(choice==7){if(safe->onClusterAutomation)safe->onClusterAutomation(host);}
        else if(choice==8){for(const auto& t:safe->tracks_)if(t.info.id==host){safe->send(control::MixerTransaction{{control::SetSubmixCollapsed{host,!t.info.submixCollapsed}}});break;}}
        else if(choice>=20 && choice<28){const std::uint32_t palette[]{0xff83b5f8,0xffc4a0ed,0xff86c995,0xffe2ac72,0xffdf8191,0xff70c4c5,0xffc8c56f,0xffa5aab5};safe->send(control::MixerTransaction{{control::SetChannelColour{host,palette[choice-20]}}});}
        else if(choice>=1000 && std::size_t(choice-1000)<ids.size())safe->showClusterJob(ids[std::size_t(choice-1000)]);
        else if(choice>=100 && std::size_t(choice-100)<choices.size())safe->setClusterWorker(host,model::ClusterExecution::worker,choices[std::size_t(choice-100)].nodeId);
    });
}
void ArrangerView::showClusterLinkMenu(model::ObjectId id)
{
    const auto generation=commands_.projectGeneration();std::vector<model::ObjectId> ids{0};
    juce::PopupMenu menu;menu.addItem(1,text("cluster.arranger.noHost"));
    for(const auto& track:tracks_)if(track.info.kind==model::TrackKind::clusterHost)
    {ids.push_back(track.info.id);menu.addItem(int(ids.size()),juce::String::fromUTF8(track.info.name.c_str())+" | "+clusterTrackState(track.info));}
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),[safe=juce::Component::SafePointer<ArrangerView>(this),id,generation,ids](int choice)
    {if(safe && safe->commands_.projectGeneration()==generation && choice>0 && std::size_t(choice)<=ids.size())safe->send(control::ConfigureClusterTrack{id,{},ids[std::size_t(choice-1)]});});
}
}
