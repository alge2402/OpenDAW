#include <iostream>
#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/ArrangerView.h>
#include <opendaw/ui/ChannelColours.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
#include <cmath>

namespace opendaw::ui
{
ArrangerView::ArrangerView(control::CommandService& commands) : commands_(commands)
{
    setWantsKeyboardFocus(true);
    setTitle("Arranger");
    addAndMakeVisible(automationViewport_);automationViewport_.setInterceptsMouseClicks(false,true);
    addAndMakeVisible(masterAutomation_);masterAutomation_.onClick=[this]{if(onMasterAutomation)onMasterAutomation();};
#if JUCE_MAC
    setDescription("Audio files: drop on audio tracks or use the track context menu. Drag clips to move, Command-drag to copy. Audio: drag either edge to trim. Beat snap.");
#else
    setDescription("Audio files: drop on audio tracks or use the track context menu. Drag clips to move, Control-drag to copy. Audio: drag either edge to trim. Beat snap.");
#endif
    for (auto* component : std::initializer_list<juce::Component*>
         { &inputLabel_,&inputStatus_,&inputChoice_,&monitor_,&arm_, &addAudio_, &addMidi_, &addCluster_, &trackName_, &rename_, &deleteTrack_, &addClip_, &copyClip_, &deleteClip_, &vertical_, &horizontal_ })
        addAndMakeVisible(component);
    trackName_.setTextToShowWhenEmpty(l10n::tr("arranger.name_hint"), theme::muted);
    trackName_.setTitle("Selected track name");
    trackName_.setInputRestrictions(128);
    arm_.setTooltip(juce::String::fromUTF8("Ausgewählte Audio- oder MIDI-Spur aufnahmebereit schalten. Audiogerät: Optionen > Audio. Phase A: eine Aufnahmespur."));
    inputLabel_.setText(l10n::tr("arranger.input"),juce::dontSendNotification);
    inputChoice_.setTooltip(juce::String::fromUTF8("Aktive Eingangskanäle aus Optionen > Audio; Mono oder Stereo für diese Audiospur."));
    inputChoice_.onChange=[this]
    {
        const auto id=inputChoice_.getSelectedId();if(id<=0)return;
        const auto r=commands_.configureAudioRecording(selectedTrack_,static_cast<unsigned>(id>=1001?id-1001:id-1),id>=1001?2u:1u,monitor_.getToggleState());
        if(!r.ok())inputStatus_.setText(l10n::errorText(r.error),juce::dontSendNotification);
    };
    monitor_.setTooltip(juce::String::fromUTF8("Software-Monitoring ist anfangs aus. Nur mit Kopfhörern einschalten, um Rückkopplung zu vermeiden. Pegelmessung und Aufnahme funktionieren ohne Monitoring."));
    monitor_.onClick=[this]{if(inputChoice_.onChange)inputChoice_.onChange();};
    arm_.onClick=[this]{if(onRecordArm)onRecordArm(selectedTrack_);};
    addAudio_.onClick = [this] { addTrackToSelection(model::TrackKind::audio, "Audio " + std::to_string(tracks_.size() + 1)); };
    addMidi_.setTooltip("MIDI-Spur erstellen; Rechtsklick auf Spurkopf: Submix-Gruppe erstellen");
    addMidi_.onClick = [this] { addTrackToSelection(model::TrackKind::midi, "MIDI " + std::to_string(tracks_.size() + 1)); };
    addCluster_.setTitle(l10n::tr("cluster.arranger.host"));
    addCluster_.setTooltip(l10n::tr("cluster.arranger.host"));
    addCluster_.onClick=[this]
    {
        std::size_t number=1;
        auto name=[&]{return "Cluster "+std::to_string(number);};
        while(std::any_of(tracks_.begin(),tracks_.end(),[&](const auto& t){return t.info.name==name();}))++number;
        const auto result=send(control::AddTrack{model::TrackKind::clusterHost,name()});
        if(result.ok())selectTrack(result.id);
    };
    rename_.onClick = [this] { send(control::RenameTrack { selectedTrack_, trackName_.getText().toStdString() }); };
    trackName_.onReturnKey = [this] { rename_.onClick(); };
    deleteTrack_.onClick = [this] { send(control::DeleteTrack { selectedTrack_ }); };
    addClip_.onClick = [this] { addClipAt(selectedTrack_, snap(static_cast<model::Tick>(viewStart_))); };
    copyClip_.onClick = [this] { copySelectedClip(); };
    deleteClip_.onClick = [this] { if (selectedClip_) deleteSelection(); };
    addClip_.setTooltip("Create one bar at the visible timeline start, or double-click an empty MIDI lane");
#if JUCE_MAC
    copyClip_.setTooltip("Duplicate selected clip after its end (Cmd+D); Command-drag copies to a chosen position");
#else
    copyClip_.setTooltip("Duplicate selected clip after its end (Ctrl+D); Ctrl-drag copies to a chosen position");
#endif
    vertical_.addListener(this);
    horizontal_.addListener(this);
    refresh();
    startTimerHz(20);
}

control::Result ArrangerView::addTrackToSelection(model::TrackKind kind,const std::string& name)
{
    model::ObjectId parent{};
    if(const auto* selected=selectedTrack())
    {
        const auto& t=selected->info;
        parent=t.kind==model::TrackKind::submix || t.kind==model::TrackKind::clusterHost?t.id:t.submixId?t.submixId:t.clusterHostId;
    }
    const auto result=send(control::AddTrack{kind,name,parent});
    if(result.ok())selectTrack(result.id);
    return result;
}
control::Result ArrangerView::send(const control::Command& command)
{
    if(follow)follow->manual(commands_.engineTelemetry().playing);
    if (onCommand) return onCommand(command);
    const auto result = commands_.execute(command, revision_);
    refresh();
    return result;
}

void ArrangerView::refresh()
{
    const auto state = commands_.snapshot();
    const auto project=commands_.clusterProject();
    std::vector<DisplayTrack> replacement;
    std::unordered_map<model::ObjectId,model::PatternInstance> instances;std::unordered_set<model::ObjectId> audioIds;
    std::unordered_map<model::ObjectId,model::AudioClip> audioClips;
    std::size_t offset = 0;
    do
    {
        auto page = commands_.tracks(offset, control::CommandService::maxPageSize, state.revision);
        if (!page.result.ok()) return;
        for (auto& info : page.items)
        {
            info.colour=groupColour(*project,info.id).getARGB();
            DisplayTrack display { std::move(info), {} };
            std::size_t clipOffset = 0;
            do
            {
                auto clips = commands_.clips(display.info.id, clipOffset, control::CommandService::maxPageSize, state.revision);
                if (!clips.result.ok()) return;
                for (auto& clip : clips.items) display.clips.push_back(std::move(clip));
                if (!clips.nextOffset) break;
                clipOffset = *clips.nextOffset;
            } while (true);
            for(std::size_t at=0;;)
            {
                auto page=commands_.audioClips(display.info.id,at,control::CommandService::maxPageSize,state.revision);if(!page.result.ok())return;
                for(const auto& clip:page.items){display.clips.push_back({clip.id,clip.name,clip.position,clip.lengthTicks,0});audioIds.insert(clip.id);audioClips.emplace(clip.id,clip);}
                if(!page.nextOffset)break;at=*page.nextOffset;
            }
            for(std::size_t at=0;;)
            {
                auto page=commands_.patternInstances(display.info.id,at,128,state.revision);if(!page.result.ok())return;
                for(const auto& v:page.items)
                {
                    std::string name="Pattern";for(std::size_t p=0;;){auto patterns=commands_.patterns(p,128,state.revision);for(const auto& a:patterns.items)if(a.id==v.patternId)name=a.name;if(!patterns.nextOffset)break;p=*patterns.nextOffset;}
                    display.clips.push_back({v.id,"PAT: "+name,v.position,v.lengthTicks,0});instances.emplace(v.id,v);
                }
                if(!page.nextOffset)break;at=*page.nextOffset;
            }
            std::stable_sort(display.clips.begin(),display.clips.end(),[&](const auto& a,const auto& b){const auto x=model::toTicks(a.position,state.project.timeSignature),y=model::toTicks(b.position,state.project.timeSignature);return x!=y?x<y:a.id<b.id;});
            replacement.push_back(std::move(display));
        }
        if (!page.nextOffset) break;
        offset = *page.nextOffset;
    } while (true);
    std::vector<DisplayTrack> ordered;
    std::unordered_set<model::ObjectId> visited;
    const auto parent=[&](const DisplayTrack& row)
    {
        const auto exists=[&](model::ObjectId id){return id && std::any_of(replacement.begin(),replacement.end(),[&](const auto& t){return t.info.id==id;});};
        return exists(row.info.submixId)?row.info.submixId:exists(row.info.clusterHostId)?row.info.clusterHostId:model::ObjectId{};
    };
    const auto append=[&](const auto& self,const DisplayTrack& row)->void
    {
        if(!visited.insert(row.info.id).second)return;
        ordered.push_back(row);if(row.info.submixCollapsed)return;
        for(const auto& child:replacement)if(parent(child)==row.info.id)self(self,child);
    };
    for(const auto& root:replacement)if(!parent(root))append(append,root);
    replacement=std::move(ordered);
    draggedTrack_=0;trackDropRow_=-1;
    tracks_.swap(replacement);audioIds_.swap(audioIds);audioClips_.swap(audioClips);instances_.swap(instances);
    markers_.clear();for(std::size_t at=0;;){auto page=commands_.markers(at,128,state.revision);if(!page.result.ok())break;markers_.insert(markers_.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;at=*page.nextOffset;}
    dragMarker_.reset();
    meter_ = state.project.timeSignature;
    revision_ = state.revision;
    if (!selectedTrack()) selectedTrack_ = tracks_.empty() ? 0 : tracks_.front().info.id;
    if (!selectedClip()) selectedClip_ = 0;auto selectedIds=commands_.clipSelection();commands_.selectClips(selectedIds);
    if(selectedIds.empty()){selectedClip_=0;selectionAnchor_=0;}
    if(!selectedIds.empty() && std::find(selectedIds.begin(),selectedIds.end(),selectedClip_)==selectedIds.end())selectedClip_=selectedIds.back();
    if(selectedClip_)for(const auto& t:tracks_)for(const auto& c:t.clips)if(c.id==selectedClip_)selectedTrack_=t.info.id;
    dragging_ = false;
    updateClusterJobs();
    updateControls();
    updateScrollbars();
    repaint();
}

const ArrangerView::DisplayTrack* ArrangerView::selectedTrack() const
{
    for (const auto& track : tracks_) if (track.info.id == selectedTrack_) return &track;
    return nullptr;
}
const model::MidiClipSummary* ArrangerView::selectedClip() const
{
    for (const auto& track : tracks_)
        for (const auto& clip : track.clips) if (clip.id == selectedClip_) return &clip;
    return nullptr;
}
void ArrangerView::selectTrack(model::ObjectId id)
{
    selectedTrack_ = id;
    selectedClip_ = 0;commands_.selectClips({});
    updateControls();
    for (std::size_t row = 0; row < tracks_.size(); ++row)
        if (tracks_[row].info.id == id)
        {
            const auto top = static_cast<double>(trackTop(row));
            if (top < scrollY_ || top + rowHeight > scrollY_ + timeline().getHeight())
                vertical_.setCurrentRangeStart(top);
        }
    if(onSelectionChanged)onSelectionChanged();
    repaint();
}
void ArrangerView::selectClip(model::ObjectId id)
{
    selectedClip_ = id;commands_.selectClips({id});selectionAnchor_=id;
    for (const auto& track : tracks_)
        for (const auto& clip : track.clips)
            if (clip.id == id) selectedTrack_ = track.info.id;
    updateControls();
    if(onSelectionChanged)onSelectionChanged();
    repaint();
}
void ArrangerView::updateControls()
{
    const auto* track = selectedTrack();
    trackName_.setEnabled(track != nullptr);
    trackName_.setText(track ? juce::String::fromUTF8(track->info.name.c_str()) : juce::String(), false);
    rename_.setEnabled(track != nullptr);
    deleteTrack_.setEnabled(track != nullptr);
    addClip_.setEnabled(track && track->info.kind == model::TrackKind::midi);
    const auto recording=commands_.midiRecordingStatus();
    const auto audio=commands_.audioRecordingStatus();
    const auto armed=selectedTrack_ && (recording.armedTrack==selectedTrack_ || audio.armedTrack==selectedTrack_);
    arm_.setEnabled(track && (track->info.kind==model::TrackKind::audio || track->info.kind==model::TrackKind::midi) && !recording.recording && !audio.busy);
    arm_.setButtonText(armed?"Disarm":track && track->info.kind==model::TrackKind::audio?"Arm Audio":l10n::tr("arranger.arm"));
    arm_.setColour(l10n::TextButton::buttonColourId,armed?juce::Colours::darkred:theme::header);
    updateAudioRecordingControls();
    copyClip_.setEnabled(selectedClip()!=nullptr);
    deleteClip_.setEnabled(selectedClip() != nullptr);
}
void ArrangerView::updateAudioRecordingControls()
{
    const auto s=commands_.audioRecordingStatus();const auto* track=selectedTrack();const bool audio=track && track->info.kind==model::TrackKind::audio;
    const auto count=commands_.engineTelemetry().prepared?commands_.deviceState():nullptr;
    const auto channels=count?count->activeInputs.size():std::size_t{};
    const int expected=static_cast<int>(channels+(channels>1?channels-1:0));
    if(inputChoice_.getNumItems()!=expected)
    {
        inputChoice_.clear(juce::dontSendNotification);
        if(count)for(std::size_t c=0;c<channels;++c)inputChoice_.addItem("Mono: "+juce::String::fromUTF8(count->activeInputs[c].c_str()),static_cast<int>(c)+1);
        if(count)for(std::size_t c=0;c+1<channels;++c)inputChoice_.addItem("Stereo: "+juce::String::fromUTF8(count->activeInputs[c].c_str())+" + "+juce::String::fromUTF8(count->activeInputs[c+1].c_str()),1001+static_cast<int>(c));
    }
    inputChoice_.setSelectedId(static_cast<int>(s.first)+(s.channels==2?1001:1),juce::dontSendNotification);
    inputChoice_.setEnabled(audio && !s.busy && channels>0);monitor_.setEnabled(audio && channels>0 && (!s.busy || s.targetTrack==selectedTrack_));
    monitor_.setToggleState(s.targetTrack==selectedTrack_ && s.monitor,juce::dontSendNotification);
    juce::String message;
    if(s.busy)message=juce::String::fromUTF8(s.message.c_str())+" | "+juce::String(s.capture.sampleRate>0?s.capture.capturedFrames/s.capture.sampleRate:0,2)+" s";
    else if(!s.result.ok())message=juce::String::fromUTF8(s.message.c_str());
    else if(audio)message=channels==0?"Eingang unter Optionen > Audio aktivieren":s.armedTrack==selectedTrack_?(s.ready?"Aufnahme bereit":juce::String::fromUTF8("Warte auf Audiogerät / Arranger-Graph")):"Spur mit Arm Audio scharfschalten";
    inputStatus_.setText(message,juce::dontSendNotification);
    inputStatus_.setColour(l10n::Label::textColourId,!s.result.ok() || s.capture.error!=engine::RecordingError::none?juce::Colours::orange:s.busy?juce::Colours::red:theme::muted);
}

juce::Rectangle<int> ArrangerView::timeline() const
{
    return { trackWidth, headerHeight + rulerHeight,
             std::max(1, getWidth() - trackWidth - scrollbarSize),
             std::max(1, getHeight() - headerHeight - rulerHeight - scrollbarSize) };
}
int ArrangerView::rowAt(int y) const
{
    if (y < timeline().getY() || y >= timeline().getBottom()) return -1;
    const int at=y-timeline().getY()+juce::roundToInt(scrollY_);
    const auto found=std::upper_bound(rowOffsets_.begin(),rowOffsets_.end(),at);
    const int row=int(found-rowOffsets_.begin())-1;
    return row>=0 && row<int(tracks_.size()) && at<trackTop(std::size_t(row))+rowHeight?row:-1;
}
model::Tick ArrangerView::tickAt(int x) const
{
    return std::clamp(static_cast<model::Tick>(viewStart_ + (x - trackWidth) / pixelsPerTick()),
                      model::Tick {0}, model::maxTimelineTicks);
}
model::Tick ArrangerView::snap(model::Tick tick) const
{
    const auto point=commands_.musicalPosition(tick);const auto unit=model::ticksPerBeat(commands_.musicalMeter(tick));
    return std::clamp(tick-point.tick+(point.tick>=unit/2?unit:0),model::Tick{0},model::maxTimelineTicks);
}
juce::Rectangle<int> ArrangerView::clipBounds(std::size_t row, const model::MidiClipSummary& clip) const
{
    const auto start = *model::toTicks(clip.position, meter_);
    // Clip against the visible viewport before converting to pixel integers.
    const auto left = std::clamp(trackWidth + (static_cast<double>(start) - viewStart_) * pixelsPerTick(),
                                 -1000.0, static_cast<double>(getWidth() + 1000));
    const auto right = std::clamp(trackWidth + (static_cast<double>(start + clip.lengthTicks) - viewStart_) * pixelsPerTick(),
                                  -1000.0, static_cast<double>(getWidth() + 1000));
    return { juce::roundToInt(left), timeline().getY() + trackTop(row) - juce::roundToInt(scrollY_) + 6,
             std::max(2, juce::roundToInt(right - left)), rowHeight - 12 };
}
void ArrangerView::updateScrollbars()
{
    prepareAutomationIdentity();
    auto end = model::ticksPerBar(meter_) * 16;
    end=std::max(end,commands_.loopRegion().out);
    if(!markers_.empty())end=std::max(end,markers_.back().tick+model::ticksPerBar(meter_));
    for (const auto& track : tracks_)
        for (const auto& clip : track.clips)
            end = std::max(end, *model::toTicks(clip.position, meter_) + clip.lengthTicks + model::ticksPerBar(meter_) * 4);
    const auto visibleTicks = timeline().getWidth() / pixelsPerTick();
    // Include the current range so shrinking/Undo never strands the scrollbar.
    horizontal_.setRangeLimits(0.0, std::max({static_cast<double>(end), visibleTicks, viewStart_ + visibleTicks}), juce::dontSendNotification);
    horizontal_.setCurrentRange(viewStart_, visibleTicks, juce::dontSendNotification);
    rowOffsets_.clear();int total=0;for(const auto& t:tracks_){rowOffsets_.push_back(total);total+=rowHeight;if(automationExpanded(t.info.id)){const auto h=automationPreferences_[automationKey(t.info.id)]["height"];total+=h.isInt()?std::clamp(int(h),200,900):280;}}
    vertical_.setRangeLimits(0.0, std::max(static_cast<double>(total), static_cast<double>(timeline().getHeight())), juce::dontSendNotification);
    vertical_.setCurrentRange(scrollY_, timeline().getHeight(), juce::dontSendNotification);
    viewStart_ = horizontal_.getCurrentRangeStart();
    scrollY_ = vertical_.getCurrentRangeStart();
    updateClusterControls();
    updateAutomationPanels();
    if(onTimelineChanged)onTimelineChanged(viewStart_);
}
void ArrangerView::resized()
{
    const bool compact=getWidth()<1080;
    headerHeight=compact?132:98;
    auto row = getLocalBounds().removeFromTop(40).reduced(8,6);
    for (auto* button : { &addAudio_, &addMidi_, &addCluster_ }) button->setBounds(row.removeFromLeft(84).reduced(2,0));
    trackName_.setBounds(row.removeFromLeft(compact?std::clamp(getWidth()-444,80,164):164).reduced(4,0));
    rename_.setBounds(row.removeFromLeft(72).reduced(2,0));
    deleteTrack_.setBounds(row.removeFromLeft(86).reduced(2,0));
    if(compact)row=getLocalBounds().withY(74).withHeight(28).reduced(8,0);else row.removeFromLeft(16);
    addClip_.setBounds(row.removeFromLeft(76).reduced(2,0));
    copyClip_.setBounds(row.removeFromLeft(66).reduced(2,0));
    deleteClip_.setBounds(row.removeFromLeft(78).reduced(2,0));
    arm_.setBounds(row.removeFromLeft(90).reduced(2,0));
    masterAutomation_.setBounds(row.removeFromLeft(160).reduced(2,0));
    auto inputRow=getLocalBounds().withY(40).withHeight(34).reduced(8,3);
    inputLabel_.setBounds(inputRow.removeFromLeft(100));inputChoice_.setBounds(inputRow.removeFromLeft(250).reduced(2,0));
    monitor_.setBounds(inputRow.removeFromLeft(130));inputStatus_.setBounds(inputRow);
    vertical_.setBounds(getWidth() - scrollbarSize, headerHeight + rulerHeight, scrollbarSize, timeline().getHeight());
    horizontal_.setBounds(trackWidth, getHeight() - scrollbarSize, timeline().getWidth(), scrollbarSize);
    updateScrollbars();
}
void ArrangerView::scrollBarMoved(juce::ScrollBar* bar, double start)
{
    if(follow)follow->manual(commands_.engineTelemetry().playing);
    if (bar == &vertical_) scrollY_ = start; else viewStart_ = start;
    updateClusterControls();
    updateAutomationPanels();
    if(onTimelineChanged)onTimelineChanged(viewStart_);
    repaint();
}

void ArrangerView::paint(juce::Graphics& g)
{
    g.fillAll(theme::background);
    g.setColour(theme::header);
    g.fillRect(0,0,getWidth(),headerHeight + rulerHeight);
    g.setColour(theme::muted);
    g.setFont(juce::FontOptions(12.0f));
    {
        juce::Graphics::ScopedSaveState saved(g);g.addTransform(juce::AffineTransform::translation(0,float(headerHeight-98)));g.reduceClipRegion(trackWidth,74,timeline().getWidth(),24);
        const auto region=regionDrag_?regionPreview_:commands_.loopRegion();
        const auto x=[&](model::Tick t){return trackWidth+juce::roundToInt(std::clamp((t-viewStart_)*pixelsPerTick(),-1000.0,double(getWidth()+1000)));};
        if(region.out>region.in){g.setColour(theme::accent.withAlpha(.13f));g.fillRect(x(region.in),74,std::max(0,x(region.out)-x(region.in)),24);}
        for(auto flag:{std::pair{region.in,true},std::pair{region.out,false}})
        {
            if(!flag.second && !region.out)continue;const auto px=x(flag.first);
            g.setColour(flag.second?juce::Colours::lightgreen:juce::Colours::orange);
            juce::Path shape;shape.startNewSubPath(float(px),97);shape.lineTo(float(px),75);shape.lineTo(float(px+(flag.second?38:-38)),75);shape.lineTo(float(px+(flag.second?38:-38)),91);shape.lineTo(float(px),91);g.fillPath(shape);
            g.setColour(juce::Colours::black);g.drawText(flag.second?"IN":"OUT",flag.second?px+2:px-37,75,35,17,juce::Justification::centred);
        }
    }
    g.setColour(theme::muted);g.drawText("IN / OUT",10,headerHeight-24,trackWidth-12,24,juce::Justification::centredLeft);
    g.drawText("MARKER",10,headerHeight,trackWidth-12,markerHeight,juce::Justification::centredLeft);
    g.drawText(importMessage_.isEmpty()?juce::String("TRACKS / ARRANGER"):importMessage_, 10,headerHeight+markerHeight,trackWidth - 12,rulerHeight-markerHeight,juce::Justification::centredLeft);
    const auto barTicks = model::ticksPerBar(meter_);
    const auto beatTicks = model::ticksPerBeat(meter_);
    const auto end = viewStart_ + timeline().getWidth() / pixelsPerTick();
    {
        juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(trackWidth,headerHeight,timeline().getWidth(),getHeight()-headerHeight-scrollbarSize);
        auto first=static_cast<model::Tick>(viewStart_);first-=commands_.musicalPosition(first).tick;
        for(auto tick=first;tick<=end;)
        {
            const auto point=commands_.musicalPosition(tick);const auto x=trackWidth+juce::roundToInt((tick-viewStart_)*pixelsPerTick());
            g.setColour(point.beat==1?theme::line.brighter(0.25f):theme::line.withAlpha(0.45f));g.drawVerticalLine(x,float(headerHeight),float(timeline().getBottom()));
            if(point.beat==1){g.setColour(theme::text);g.drawText(juce::String(point.bar),x+5,headerHeight+markerHeight,70,rulerHeight-markerHeight,juce::Justification::centredLeft);}
            auto next=tick+model::ticksPerBeat(commands_.musicalMeter(tick));if(auto change=commands_.nextMeterChange(tick);change && *change<next)next=*change;tick=next;
        }
    }
    {
        juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(trackWidth,headerHeight,timeline().getWidth(),markerHeight);
        auto first=std::lower_bound(markers_.begin(),markers_.end(),viewStart_-160/pixelsPerTick(),[](const auto& m,double tick){return m.tick<tick;});
        for(auto it=first;it!=markers_.end() && it->tick<=end;++it)
        {
            auto marker=*it;if(dragMarker_ && marker.id==dragMarker_->id)marker.tick=markerPreview_;
            const auto bounds=markerBounds(marker);g.setColour(juce::Colour(marker.colour));g.fillRoundedRectangle(bounds.toFloat(),3);
            g.setColour(juce::Colours::black);g.drawText(juce::String::fromUTF8(marker.name.c_str()),bounds.reduced(5,0),juce::Justification::centredLeft,true);
        }
    }
    {
        juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(0,timeline().getY(),getWidth()-scrollbarSize,timeline().getHeight());
        for (std::size_t row=0; row<tracks_.size(); ++row)
        {
            const auto y = timeline().getY() + trackTop(row) - juce::roundToInt(scrollY_);
            if (y + rowHeight < timeline().getY() || y > timeline().getBottom()) continue;
            const auto& track = tracks_[row];
            const auto selected = track.info.id == selectedTrack_;
            g.setColour(selected ? theme::header.brighter(0.12f) : theme::panel);
            g.fillRect(0,y,trackWidth,rowHeight);
            g.setColour(channelColour(track.info.id,track.info.colour));
            g.fillRect(0,y,4,rowHeight);
            g.setColour(theme::text);
            g.setFont(juce::FontOptions(14.0f,selected ? juce::Font::bold : juce::Font::plain));
            const auto indent=(track.info.submixId || track.info.clusterHostId)?28:(track.info.kind==model::TrackKind::submix || track.info.kind==model::TrackKind::clusterHost)?26:10;
            if(track.info.submixId){g.setColour(channelColour(track.info.id,track.info.colour));g.fillRect(14,y,3,rowHeight);g.setColour(theme::text);}
            if(track.info.kind==model::TrackKind::submix || track.info.kind==model::TrackKind::clusterHost)g.drawText(track.info.submixCollapsed?">":"v",6,y+8,20,24,juce::Justification::centred);
            g.drawFittedText(juce::String::fromUTF8(track.info.name.c_str()),indent,y+1,trackWidth-indent-31,20,juce::Justification::centredLeft,1);
            if(draggedTrack_ && trackDropRow_==int(row)){g.setColour(theme::accent);g.drawRect(0,y,getWidth()-scrollbarSize,rowHeight,2);}
            g.setColour(theme::muted);
            g.setFont(juce::FontOptions(11.0f));
            const auto recording=commands_.midiRecordingStatus();
            const auto audio=commands_.audioRecordingStatus();
            const auto armed=recording.armedTrack==track.info.id || audio.armedTrack==track.info.id;
            if(armed)g.setColour(juce::Colours::red);
            if(track.info.kind==model::TrackKind::clusterHost || track.info.clusterWorkerBus)
            {
                g.drawFittedText(clusterTrackState(track.info),trackWidth+8,y+48,std::max(0,timeline().getWidth()-180),12,juce::Justification::centredLeft,1);
                drawClusterJobs(g,track.info,{trackWidth,y,timeline().getWidth(),rowHeight});
            }
            else if(track.info.kind!=model::TrackKind::submix)g.drawText(armed?(track.info.kind==model::TrackKind::audio?(audio.busy?"REC AUDIO":audio.ready?"ARM AUDIO - bereit":"ARM AUDIO - Eingang?"):(recording.recording?"REC MIDI":"ARM MIDI")):(track.info.kind == model::TrackKind::midi ? "MIDI" : "AUDIO"),10,y+34,170,18,juce::Justification::centredLeft);
            if(audio.targetTrack==track.info.id)
            {
                g.setColour(theme::line);g.fillRect(10,y+55,160,5);
                const auto peak=std::max(audio.peaks[0],audio.peaks[1]);g.setColour(peak>=1?juce::Colours::red:theme::accent);
                g.fillRect(10,y+55,static_cast<int>(160*std::clamp(peak,0.0f,1.0f)),5);
            }
            g.setColour(theme::line);
            g.drawHorizontalLine(y+rowHeight-1,0.0f,static_cast<float>(getWidth()));
            juce::Graphics::ScopedSaveState clipped(g);
            g.reduceClipRegion(timeline());
            auto drawClip = [&](const model::MidiClipSummary& clip, bool preview)
            {
                const auto selectedIds=commands_.clipSelection();const bool picked=std::find(selectedIds.begin(),selectedIds.end(),clip.id)!=selectedIds.end();
                const auto bounds = clipBounds(row,clip);
                if (!bounds.intersects(timeline())) return;
                g.setColour((audioIds_.contains(clip.id)?juce::Colour(0xff83b5f8):instances_.contains(clip.id)?juce::Colour(0xffc4a0ed):theme::accent).withAlpha(preview ? 0.35f : picked ? 0.85f : 0.55f));
                g.fillRoundedRectangle(bounds.toFloat(),4.0f);
                if(audioIds_.contains(clip.id))drawAudioWaveform(g,clip,bounds);
                g.setColour(picked ? theme::text : theme::accent);
                g.drawRoundedRectangle(bounds.toFloat().reduced(0.5f),4.0f,1.0f);
                g.setColour(theme::background);
                g.setFont(juce::FontOptions(12.0f,juce::Font::bold));
                g.drawText(juce::String::fromUTF8(clip.name.c_str()),bounds.reduced(7,4).withHeight(18),juce::Justification::centredLeft);
                const auto actualRight = trackWidth + (*model::toTicks(clip.position,meter_) + clip.lengthTicks - viewStart_) * pixelsPerTick();
                if (actualRight >= trackWidth && actualRight < timeline().getRight())
                    g.fillRect(juce::roundToInt(actualRight)-5,bounds.getY()+10,2,bounds.getHeight()-20);
            };
            for (const auto& clip : track.clips) drawClip(clip,false);
            {const auto chosen=commands_.clipSelection();for(const auto& c:track.clips)if(std::find(chosen.begin(),chosen.end(),c.id)!=chosen.end()){g.setColour(theme::text);g.drawRoundedRectangle(clipBounds(row,c).toFloat().reduced(.5f),4,2);}}
            if(dragging_ && groupGesture_){for(const auto& change:groupPreview_)if((change.kind==control::ClipChangeKind::resize?selectedTrack_:change.track)==track.info.id)for(const auto& source:tracks_)for(const auto& c:source.clips)if(c.id==change.id){auto shown=c;shown.position=model::fromTicks(std::max(model::Tick{0},change.tick),meter_);if(change.length>0)shown.lengthTicks=change.length;else if(audioIds_.contains(c.id)){const auto& audio=audioClips_.at(c.id);if(auto duration=commands_.audioDuration(shown.position,model::audioClipFrames(audio),audio.sourceSampleRate))shown.lengthTicks=*duration;}drawClip(shown,true);}}
            else if (dragging_ && previewTrack_ == track.info.id) drawClip(preview_,true);
        }
        if (tracks_.empty())
        {
            g.setColour(theme::muted);
            g.setFont(juce::FontOptions(16.0f));
            g.drawFittedText(emptyMessage_.isEmpty()?l10n::tr("h3.arranger.empty").render():emptyMessage_,timeline().reduced(24),juce::Justification::centred,3);
        }
    }
    if(playhead_>=viewStart_ && playhead_<end)
    {
        g.setColour(juce::Colours::orange);g.drawVerticalLine(trackWidth+juce::roundToInt((playhead_-viewStart_)*pixelsPerTick()),headerHeight,static_cast<float>(timeline().getBottom()));
    }
}

juce::Rectangle<int> ArrangerView::markerBounds(const model::SongMarker& m) const
{return {trackWidth+juce::roundToInt((m.tick-viewStart_)*pixelsPerTick()),headerHeight+2,150,markerHeight-4};}
bool ArrangerView::runMarkerSmokeTest()
{
    const auto result=send(control::AddMarker{960,"Drag QA"});if(!result.ok())return false;
    const auto found=std::find_if(markers_.begin(),markers_.end(),[&](const auto& m){return m.id==result.id;});if(found==markers_.end())return false;
    const auto from=markerBounds(*found).getCentre(),to=from.translated(56,0);
    auto event=[this](juce::Point<int> p,juce::Point<int> down,bool dragged){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p.toFloat(),juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),down.toFloat(),juce::Time::getCurrentTime(),1,dragged);};
    mouseDown(event(from,from,false));const auto revision=commands_.snapshot().revision;
    mouseDrag(event(to,from,true));if(commands_.snapshot().revision!=revision)return false;
    mouseUp(event(to,from,true));for(const auto& m:commands_.markers().items)if(m.id==result.id)return m.tick==2880 && markerBounds(m).getY()+markerHeight<=timeline().getY()+2;
    return false;
}
void ArrangerView::mouseDown(const juce::MouseEvent& event)
{
    grabKeyboardFocus();
    if(follow)follow->manual(commands_.engineTelemetry().playing);
    regionDrag_=0;
    if(event.y>=headerHeight-24 && event.y<headerHeight && event.x>=trackWidth)
    {
        regionPreview_=commands_.loopRegion();const auto x=[&](model::Tick t){return trackWidth+(t-viewStart_)*pixelsPerTick();};
        if(std::abs(event.x-x(regionPreview_.in))<=18)regionDrag_=1;
        else if(regionPreview_.out && std::abs(event.x-x(regionPreview_.out))<=38)regionDrag_=2;
        return;
    }
    dragging_ = false;
    dragMarker_.reset();
    if(event.y>=headerHeight && event.y<headerHeight+markerHeight && event.x>=trackWidth)
    {
        for(auto it=markers_.rbegin();it!=markers_.rend();++it)if(markerBounds(*it).contains(event.getPosition()))
        {auto chosen=*it;send(control::Seek{chosen.tick});dragMarker_=chosen;markerPreview_=chosen.tick;dragStartX_=event.x;return;}
        send(control::Seek{snap(tickAt(event.x))});return;
    }
    if(event.y>=headerHeight && event.y<headerHeight+rulerHeight && event.x>=trackWidth){send(control::Seek{snap(tickAt(event.x))});return;}
    const auto row = rowAt(event.y);
    if (row < 0){if(event.mods.isPopupMenu())showTrackMenu(0);return;}
    if(event.x<trackWidth)
    {
        const auto info=tracks_[static_cast<std::size_t>(row)].info;selectTrack(info.id);
        if(event.mods.isPopupMenu()){showTrackMenu(info.id);return;}
        if((info.kind==model::TrackKind::submix || info.kind==model::TrackKind::clusterHost) && event.x<28){send(control::MixerTransaction{{control::SetSubmixCollapsed{info.id,!info.submixCollapsed}}});return;}
        draggedTrack_=info.id;trackDropRow_=-1;return;
    }

    if (event.x < trackWidth || !timeline().contains(event.getPosition())) return;
    const auto& clips = tracks_[static_cast<std::size_t>(row)].clips;
    for (auto clip = clips.rbegin(); clip != clips.rend(); ++clip)
    {
        const auto bounds = clipBounds(static_cast<std::size_t>(row),*clip);
        if (!bounds.contains(event.getPosition())) continue;
        auto selected=commands_.clipSelection();const bool existed=std::find(selected.begin(),selected.end(),clip->id)!=selected.end();toggleSelection_=false;
        if(event.mods.isShiftDown() && selectionAnchor_){std::vector<model::ObjectId> order;for(const auto& t:tracks_)for(const auto& c:t.clips)order.push_back(c.id);auto a=std::find(order.begin(),order.end(),selectionAnchor_),b=std::find(order.begin(),order.end(),clip->id);if(a!=order.end() && b!=order.end()){if(a>b)std::swap(a,b);selected.assign(a,b+1);}}
        else if(event.mods.isCtrlDown() || event.mods.isCommandDown()){if(!existed)selected.push_back(clip->id);else toggleSelection_=true;}
        else if(!existed)selected={clip->id};
        selectedClip_=clip->id;selectedTrack_=tracks_[static_cast<std::size_t>(row)].info.id;commands_.selectClips(selected);if(!event.mods.isShiftDown())selectionAnchor_=clip->id;
        updateControls();if(onSelectionChanged)onSelectionChanged();
        if(event.mods.isPopupMenu()){showClipMenu(event.getPosition());repaint();return;}

        dragOriginal_ = preview_ = *clip;
        previewTrack_ = selectedTrack_;
        dragStartX_ = event.x;
        dragAudio_=audioIds_.contains(clip->id);
        copying_ = event.mods.isCtrlDown() || event.mods.isCommandDown();
        const auto endX = trackWidth + (*model::toTicks(clip->position,meter_) + clip->lengthTicks - viewStart_) * pixelsPerTick();
        const auto startX=trackWidth+(*model::toTicks(clip->position,meter_)-viewStart_)*pixelsPerTick();
        leftTrim_=!copying_ && std::abs(event.x-startX)<=6.0 && std::abs(event.x-startX)<std::abs(event.x-endX);
        resizing_ = !copying_ && (leftTrim_ || std::abs(event.x - endX) <= 8.0);
        if(dragAudio_){dragSource_=audioClips_.at(clip->id);previewOffset_=dragSource_.sourceOffsetFrames;previewFrames_=model::audioClipFrames(dragSource_);}
        dragging_ = true;dragIds_=commands_.clipSelection();groupGesture_=!instances_.contains(clip->id);groupPreview_.clear();

        break;
    }
    if(!dragging_){selectTrack(tracks_[static_cast<std::size_t>(row)].info.id);if(event.mods.isPopupMenu()){if(tracks_[static_cast<std::size_t>(row)].info.kind==model::TrackKind::clusterHost)showClusterMenu(selectedTrack_);else if(tracks_[static_cast<std::size_t>(row)].info.kind==model::TrackKind::audio)showAudioMenu(selectedTrack_,snap(tickAt(event.x)));else showClipMenu(event.getPosition());}}
}
bool ArrangerView::runSubmixSmokeTest()
{
    const auto strings=send(control::AddTrack{model::TrackKind::submix,"STRINGS"});
    if(!strings.ok())return false;
    std::vector<model::ObjectId> ids;
    for(const auto* name:{"Violinen","Cello","Kontrabass"}){const auto r=send(control::AddTrack{model::TrackKind::midi,name});if(!r.ok())return false;ids.push_back(r.id);}
    auto point=[&](model::ObjectId id,int x){for(std::size_t n=0;n<tracks_.size();++n)if(tracks_[n].info.id==id)return juce::Point<int>{x,timeline().getY()+int(n)*rowHeight+24-int(scrollY_)};return juce::Point<int>{-1,-1};};
    const auto event=[this](juce::Point<int> at,juce::Point<int> down,bool dragged){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),at.toFloat(),juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),down.toFloat(),juce::Time::getCurrentTime(),1,dragged);};
    const auto drop=[&](model::ObjectId id,model::ObjectId destination,int x){const auto from=point(id,70),to=point(destination,x);if(from.y<0 || to.y<0)return false;mouseDown(event(from,from,false));const auto before=commands_.snapshot().revision;mouseDrag(event(to,from,true));if(commands_.snapshot().revision!=before)return false;mouseUp(event(to,from,true));return commands_.snapshot().revision==before+1;};
    for(auto id:ids)if(!drop(id,strings.id,70))return false;
    {const auto from=point(ids[0],70),to=from.translated(1,1);mouseDown(event(from,from,false));const auto revision=commands_.snapshot().revision;mouseDrag(event(to,from,true));mouseUp(event(to,from,true));if(commands_.snapshot().revision!=revision)return false;}
    for(auto id:ids){bool found=false;for(const auto& t:commands_.tracks().items)if(t.id==id)found=t.submixId==strings.id;if(!found)return false;}
    const auto clip=send(control::AddMidiClip{ids[0],{},3840,"Violin notes"});if(!clip.ok() || !send(control::CreateNotes{clip.id,{{60,0,960,100,1}}}).ok())return false;
    const auto content=commands_.clips(ids[0]).items;
    auto fold=point(strings.id,12);mouseDown(event(fold,fold,false));
    if(point(ids[0],70).y>=0 || commands_.clips(ids[0]).items.size()!=content.size())return false;
    fold=point(strings.id,12);mouseDown(event(fold,fold,false));if(point(ids[0],70).y<0)return false;
    bool opened=false;onOpenMidiClip=[&](model::ObjectId id){opened=id==clip.id;};
    const auto midi=point(ids[0],trackWidth+20);mouseDoubleClick(event(midi,midi,false));onOpenMidiClip={};if(!opened)return false;
    if(!drop(ids[1],strings.id,8))return false;
    for(const auto& t:commands_.tracks().items)if(t.id==ids[1] && t.submixId)return false;
    return send(control::Undo{}).ok() && send(control::Redo{}).ok();
}
void ArrangerView::showTrackMenu(model::ObjectId id)
{
    for(const auto& t:tracks_)if(t.info.id==id && t.info.kind==model::TrackKind::clusterHost){showClusterMenu(id);return;}
    juce::PopupMenu menu;menu.addItem(1,"Submix-Gruppe erstellen");menu.addItem(2,"Aus Gruppe herausnehmen");
    menu.addItem(6,l10n::tr("cluster.sync.automation"));
    juce::PopupMenu colours;for(unsigned n=0;n<8;++n)colours.addItem(20+int(n),juce::String(n+1));menu.addSubMenu(l10n::tr("cluster.sync.colour"),colours,id!=0);
    menu.addItem(3,juce::String::fromUTF8("Gruppe auflösen (Unterspuren behalten)"));menu.addItem(4,"Audio importieren...");
    if(std::any_of(tracks_.begin(),tracks_.end(),[&](const auto& t){return t.info.id==id && (t.info.kind==model::TrackKind::audio || t.info.kind==model::TrackKind::midi || t.info.kind==model::TrackKind::submix);}))menu.addItem(5,l10n::tr("cluster.arranger.link"));
    std::vector<model::ObjectId> groups;for(std::size_t at=0;;){auto page=commands_.tracks(at);for(const auto& t:page.items)if(t.kind==model::TrackKind::submix && t.id!=id){groups.push_back(t.id);menu.addItem(100+int(groups.size()),"Zu Gruppe: "+juce::String::fromUTF8(t.name.c_str()));}if(!page.nextOffset)break;at=*page.nextOffset;}
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(this),[safe=juce::Component::SafePointer<ArrangerView>(this),id,groups](int choice)
    {
        if(!safe)return;
        if(choice==1)safe->createSubmix();
        else if(choice==2)safe->send(control::MixerTransaction{{control::SetSubmixParent{id,0}}});
        else if(choice==3){for(const auto& t:safe->tracks_)if(t.info.id==id && t.info.kind==model::TrackKind::submix){safe->send(control::DeleteTrack{id});break;}}
        else if(choice==4)safe->showAudioMenu(id,model::Tick(safe->playhead_));
        else if(choice==5)safe->showClusterLinkMenu(id);
        else if(choice==6){if(safe->onClusterAutomation)safe->onClusterAutomation(id);}
        else if(choice>=20 && choice<28){const std::uint32_t palette[]{0xff83b5f8,0xffc4a0ed,0xff86c995,0xffe2ac72,0xffdf8191,0xff70c4c5,0xffc8c56f,0xffa5aab5};safe->send(control::MixerTransaction{{control::SetChannelColour{colourGroup(*safe->commands_.clusterProject(),id),palette[choice-20]}}});}
        else if(choice>100 && std::size_t(choice-101)<groups.size())safe->send(control::MixerTransaction{{control::SetSubmixParent{id,groups[std::size_t(choice-101)]}}});
    });
}
void ArrangerView::addClipAt(model::ObjectId trackId, model::Tick tick)
{
    send(control::AddMidiClip{trackId,model::fromTicks(tick,meter_),model::ticksPerBar(meter_)});
}
void ArrangerView::mouseDoubleClick(const juce::MouseEvent& event)
{
    if(const auto id=clusterMidiHit(event.getPosition())){selectClip(id);if(onOpenMidiClip)onOpenMidiClip(id);return;}
    if(event.y>=headerHeight && event.y<headerHeight+markerHeight && event.x>=trackWidth)
    {
        dragMarker_.reset();for(auto it=markers_.rbegin();it!=markers_.rend();++it)if(markerBounds(*it).contains(event.getPosition())){if(onEditMarker)onEditMarker(it->id);return;}
        const auto result=send(control::AddMarker{snap(tickAt(event.x))});if(result.ok() && onEditMarker)onEditMarker(result.id);return;
    }
    dragging_ = false;
    const auto row = rowAt(event.y);
    if (row < 0 || !timeline().contains(event.getPosition())) return;
    for(auto it=tracks_[static_cast<std::size_t>(row)].clips.rbegin();it!=tracks_[static_cast<std::size_t>(row)].clips.rend();++it)
        if (const auto& clip=*it;clipBounds(static_cast<std::size_t>(row),clip).contains(event.getPosition()))
        {
            const auto id=clip.id;selectClip(id);
            if(!audioIds_.contains(id) && onOpenMidiClip)onOpenMidiClip(sequenceForClip(id));
            return;
        }
    if(tracks_[static_cast<std::size_t>(row)].info.kind==model::TrackKind::midi)addClipAt(tracks_[static_cast<std::size_t>(row)].info.id,snap(tickAt(event.x)));
}
void ArrangerView::mouseDrag(const juce::MouseEvent& event)
{
    if(draggedTrack_){trackDropRow_=rowAt(event.y);repaint();return;}
    if(regionDrag_)
    {
        auto value=snap(tickAt(event.x));
        if(event.mods.isShiftDown()){auto p=commands_.musicalPosition(value);p.beat=1;p.tick=0;value=commands_.musicalTick(p).value_or(value);}
        if(regionDrag_==1)regionPreview_.in=std::clamp(value,model::Tick{0},std::max(model::Tick{0},regionPreview_.out-1));
        else regionPreview_.out=std::clamp(value,regionPreview_.in+1,model::maxTimelineTicks);
        repaint();return;
    }
    if(dragMarker_){markerPreview_=snap(std::clamp(dragMarker_->tick+static_cast<model::Tick>((event.x-dragStartX_)/pixelsPerTick()),model::Tick{0},model::maxTimelineTicks));repaint();return;}
    if (!dragging_ || !event.mouseWasDraggedSinceMouseDown()) return;
    const auto snapped=[&](model::Tick t){return event.mods.isAltDown()?t:snap(t);};
    const auto delta = static_cast<model::Tick>((event.x - dragStartX_) / pixelsPerTick());
    const auto originalTick = *model::toTicks(dragOriginal_.position,meter_);
    if(dragAudio_ && resizing_)
    {
        const auto count=model::audioClipFrames(dragSource_);
        if(leftTrim_)
        {
            const auto start=snapped(std::max(model::Tick{0},originalTick+delta));
            const auto frames=static_cast<std::int64_t>(std::llround((commands_.songSeconds(start)-commands_.songSeconds(originalTick))*dragSource_.sourceSampleRate));
            const auto change=std::clamp(frames,-static_cast<std::int64_t>(dragSource_.sourceOffsetFrames),static_cast<std::int64_t>(count-1));
            // If a source boundary clamps the gesture, retain the corresponding physical start.
            previewOffset_=static_cast<std::uint64_t>(static_cast<std::int64_t>(dragSource_.sourceOffsetFrames)+change);previewFrames_=static_cast<std::uint64_t>(static_cast<std::int64_t>(count)-change);
            const auto moved=change==frames?start:static_cast<model::Tick>(std::llround(commands_.songTickAtSeconds(commands_.songSeconds(originalTick)+double(change)/dragSource_.sourceSampleRate)));
            preview_.position=model::fromTicks(std::max(model::Tick{0},moved),meter_);
        }
        else
        {
            const auto end=std::clamp(snapped(std::max(originalTick+1,originalTick+dragOriginal_.lengthTicks+delta)),originalTick+1,model::maxTimelineTicks);
            const auto frames=std::llround((commands_.songSeconds(end)-commands_.songSeconds(originalTick))*dragSource_.sourceSampleRate);
            previewFrames_=static_cast<std::uint64_t>(std::clamp<std::int64_t>(frames,1,static_cast<std::int64_t>(dragSource_.sourceFrames-dragSource_.sourceOffsetFrames)));
        }
        if(const auto length=commands_.audioDuration(preview_.position,previewFrames_,dragSource_.sourceSampleRate))preview_.lengthTicks=*length;
    }
    else if(resizing_){
        if(leftTrim_){const auto minimum=std::max(model::Tick{0},originalTick-dragOriginal_.sourceOffsetTicks);const auto start=std::clamp(snapped(originalTick+delta),minimum,originalTick+dragOriginal_.lengthTicks-1);preview_.sourceOffsetTicks=dragOriginal_.sourceOffsetTicks+start-originalTick;preview_.position=model::fromTicks(start,meter_);preview_.lengthTicks=originalTick+dragOriginal_.lengthTicks-start;}
        else preview_.lengthTicks=std::clamp(snapped(std::max(model::Tick{1},dragOriginal_.lengthTicks+delta)),model::Tick{1},model::maxTimelineTicks-originalTick);
    }
    else
    {
        auto start = std::min(snapped(std::max(model::Tick{0},originalTick + delta)),model::maxTimelineTicks - dragOriginal_.lengthTicks);
        preview_.position = model::fromTicks(start,meter_);
        const auto row = rowAt(event.y);
        if (row >= 0) previewTrack_ = tracks_[static_cast<std::size_t>(row)].info.id;
    }
    if(groupGesture_){groupPreview_.clear();if(resizing_){control::ClipChange c{control::ClipChangeKind::resize,dragOriginal_.id,0,model::toTicks(preview_.position,meter_).value_or(0),preview_.lengthTicks};if(dragAudio_){c.offsetFrames=previewOffset_;c.frames=previewFrames_;}else c.sourceOffset=preview_.sourceOffsetTicks;groupPreview_.push_back(c);}else{
        int sourceRow=-1,destRow=-1;for(std::size_t i=0;i<tracks_.size();++i){if(tracks_[i].info.id==selectedTrack_)sourceRow=int(i);if(tracks_[i].info.id==previewTrack_)destRow=int(i);}
        model::Tick first=model::maxTimelineTicks,last=0;for(const auto& t:tracks_)for(const auto& c:t.clips)if(std::find(dragIds_.begin(),dragIds_.end(),c.id)!=dragIds_.end()){const auto tick=model::toTicks(c.position,meter_).value_or(0);first=std::min(first,tick);last=std::max(last,tick+c.lengthTicks);}
        const auto delta=std::clamp(model::toTicks(preview_.position,meter_).value_or(0)-originalTick,-first,model::maxTimelineTicks-last);preview_.position=model::fromTicks(originalTick+delta,meter_);
        for(std::size_t i=0;i<tracks_.size();++i)for(const auto& c:tracks_[i].clips)if(std::find(dragIds_.begin(),dragIds_.end(),c.id)!=dragIds_.end()){
            const int row=int(i)+destRow-sourceRow;groupPreview_.push_back({control::ClipChangeKind::move,c.id,row>=0 && row<int(tracks_.size())?tracks_[std::size_t(row)].info.id:0,model::toTicks(c.position,meter_).value_or(0)+delta});}
    }}
    repaint();
}
void ArrangerView::mouseUp(const juce::MouseEvent& event)
{
    if(draggedTrack_)
    {
        const auto id=draggedTrack_;draggedTrack_=0;const auto row=trackDropRow_;trackDropRow_=-1;
        if(row>=0 && row<int(tracks_.size()) && tracks_[std::size_t(row)].info.id==id){repaint();return;}
        if(event.mouseWasDraggedSinceMouseDown())
        {
            model::ObjectId group=0;std::size_t index=0;bool found=false;model::TrackKind kind=model::TrackKind::midi;
            for(const auto& t:tracks_)if(t.info.id==id)kind=t.info.kind;
            if(row>=0 && row<int(tracks_.size()))
            {
                const auto& target=tracks_[std::size_t(row)].info;
                group=target.kind==model::TrackKind::submix || target.kind==model::TrackKind::clusterHost?target.id:target.submixId;
                // Left edge explicitly removes group membership; child indentation keeps it.
                if(event.x<28 || kind==model::TrackKind::clusterHost)group=0;
                for(std::size_t at=0;;){auto page=commands_.tracks(at);for(const auto& t:page.items)if(t.submixId==group && t.id!=id){if(t.id==target.id)found=true;if(!found)++index;}if(!page.nextOffset)break;at=*page.nextOffset;}
            }
            else for(std::size_t at=0;;){auto page=commands_.tracks(at);for(const auto& t:page.items)if(!t.submixId && t.id!=id)++index;if(!page.nextOffset)break;at=*page.nextOffset;}
            control::MixerTransaction tx;if(kind!=model::TrackKind::clusterHost)tx.edits.push_back(control::SetSubmixParent{id,group});tx.edits.push_back(control::MoveTrack{id,index});send(tx);
        }
        repaint();return;
    }
    if(regionDrag_){regionDrag_=0;if(event.mouseWasDraggedSinceMouseDown() && regionPreview_.out>regionPreview_.in)send(control::SetLoopRegion{regionPreview_.in,regionPreview_.out});repaint();return;}
    if(dragMarker_){auto marker=*dragMarker_;dragMarker_.reset();if(event.mouseWasDraggedSinceMouseDown()){marker.tick=markerPreview_;send(control::UpdateMarker{marker});}repaint();return;}
    if (!dragging_) return;
    dragging_ = false;
    if (!event.mouseWasDraggedSinceMouseDown()) {if(toggleSelection_){auto ids=commands_.clipSelection();std::erase(ids,dragOriginal_.id);selectedClip_=ids.empty()?0:ids.back();commands_.selectClips(std::move(ids));updateControls();if(onSelectionChanged)onSelectionChanged();}repaint();return;}
    if(groupGesture_){finishGroupDrag();repaint();return;}
    if(instances_.contains(dragOriginal_.id))
    {
        control::PatternEdit command=control::MovePatternInstance{dragOriginal_.id,previewTrack_,preview_.position};
        if(resizing_)command=control::ResizePatternInstance{dragOriginal_.id,preview_.lengthTicks};
        else if(copying_)command=control::CopyPatternInstance{dragOriginal_.id,previewTrack_,preview_.position,false};
        send(control::PatternTransaction{{std::move(command)}});
    }
    else if(dragAudio_)
    {
        if(resizing_)send(control::TrimAudioClip{dragOriginal_.id,preview_.position,previewOffset_,previewFrames_});
        else if(copying_)send(control::CopyAudioClip{dragOriginal_.id,previewTrack_,preview_.position});
        else send(control::MoveAudioClip{dragOriginal_.id,previewTrack_,preview_.position});
    }
    else if (resizing_) send(control::ResizeMidiClip{dragOriginal_.id,preview_.lengthTicks});
    else if (copying_) send(control::CopyMidiClip{dragOriginal_.id,previewTrack_,preview_.position});
    else send(control::MoveMidiClip{dragOriginal_.id,previewTrack_,preview_.position});
    repaint();
}
void ArrangerView::copySelectedClip()
{
    if(selectedClip_ && !instances_.contains(selectedClip_)){send(control::ClipClipboard{control::ClipClipboardKind::duplicate,commands_.clipSelection()});return;}
    if(const auto* c=selectedClip();c && audioIds_.contains(c->id))
    {send(control::CopyAudioClip{c->id,selectedTrack_,model::fromTicks(*model::toTicks(c->position,meter_)+c->lengthTicks,meter_)});return;}
    if(const auto c=selectedClipData())
    {
        const auto pos=model::fromTicks(*model::toTicks(c->position,meter_)+c->lengthTicks,meter_);
        if(instances_.contains(c->id))send(control::PatternTransaction{{control::CopyPatternInstance{c->id,selectedTrack_,pos,false}}});
        else send(control::CopyMidiClip{c->id,selectedTrack_,pos});
    }
}
void ArrangerView::moveSelectedClipBy(model::Tick delta)
{
    if(const auto* c=selectedClip();c && audioIds_.contains(c->id))
    {send(control::MoveAudioClip{c->id,selectedTrack_,model::fromTicks(*model::toTicks(c->position,meter_)+delta,meter_)});return;}
    if(auto c=selectedClipData())
    {
        const auto pos=model::fromTicks(*model::toTicks(c->position,meter_)+delta,meter_);
        if(instances_.contains(c->id))send(control::PatternTransaction{{control::MovePatternInstance{c->id,selectedTrack_,pos}}});
        else send(control::MoveMidiClip{c->id,selectedTrack_,pos});
    }
}
void ArrangerView::resizeSelectedClipBy(model::Tick delta)
{
    if(const auto* c=selectedClip();c && audioIds_.contains(c->id))
    {
        const auto& source=audioClips_.at(c->id);const auto start=*model::toTicks(c->position,meter_);const auto end=start+c->lengthTicks+delta;
        if(end<=start || end>model::maxTimelineTicks)return;
        const auto frames=static_cast<std::uint64_t>(std::max(1.0,std::round((commands_.songSeconds(end)-commands_.songSeconds(start))*source.sourceSampleRate)));
        send(control::TrimAudioClip{c->id,c->position,source.sourceOffsetFrames,std::min(frames,source.sourceFrames-source.sourceOffsetFrames)});return;
    }
    if(auto c=selectedClipData())
    {if(instances_.contains(c->id))send(control::PatternTransaction{{control::ResizePatternInstance{c->id,c->lengthTicks+delta}}});else send(control::ResizeMidiClip{c->id,c->lengthTicks+delta});}
}
void ArrangerView::deleteSelection()
{
    if(selectedClip_ && !instances_.contains(selectedClip_)){control::ClipTransaction tx;for(auto id:commands_.clipSelection())tx.changes.push_back({control::ClipChangeKind::remove,id});if(!tx.changes.empty())send(tx);return;}
    if(instances_.contains(selectedClip_))send(control::PatternTransaction{{control::DeletePatternInstance{selectedClip_}}});
    else if(selectedClip_ && audioIds_.contains(selectedClip_))send(control::DeleteAudioClip{selectedClip_});
    else if(selectedClip_)send(control::DeleteMidiClip{selectedClip_});
    else if(selectedTrack_)send(control::DeleteTrack{selectedTrack_});
}
model::ObjectId ArrangerView::sequenceForClip(model::ObjectId key) const
{
    const auto found=instances_.find(key);if(found==instances_.end())return key;
    const auto lanes=commands_.patternLanes(found->second.patternId,0,16,revision_);for(const auto& lane:lanes.items)if(lane.trackId==selectedTrack_)return lane.sequenceId;return lanes.items.empty()?0:lanes.items[0].sequenceId;
}
void ArrangerView::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    if(follow)follow->manual(commands_.engineTelemetry().playing);
    if(event.mods.isCtrlDown() || event.mods.isCommandDown())
    {
        const auto anchor=std::clamp(event.x-trackWidth,0,timeline().getWidth());const auto tick=viewStart_+anchor/pixelsPerTick();
        pixelsPerQuarter=std::clamp(pixelsPerQuarter*std::exp2(wheel.deltaY*2),7.0,224.0);viewStart_=std::max(0.0,tick-anchor/pixelsPerTick());updateScrollbars();repaint();return;
    }
    if (event.mods.isShiftDown() || std::abs(wheel.deltaX) > std::abs(wheel.deltaY))
        horizontal_.setCurrentRangeStart(viewStart_ - (wheel.deltaX != 0 ? wheel.deltaX : wheel.deltaY) * model::ticksPerBar(meter_) * 3);
    else vertical_.setCurrentRangeStart(scrollY_ - wheel.deltaY * rowHeight * 5);
}

bool ArrangerView::runInteractionSmokeTest()
{
    const auto failed=[](int line){std::cerr<<"ARRANGER_SMOKE_ASSERT line="<<line<<std::endl;return false;};
    const auto midi = send(control::AddTrack{model::TrackKind::midi,"Smoke MIDI"});
    const auto second = send(control::AddTrack{model::TrackKind::midi,"Smoke MIDI 2"});
    const auto audio = send(control::AddTrack{model::TrackKind::audio,"Smoke Audio"});
    if (!midi.ok() || !second.ok() || !audio.ok()) return failed(__LINE__);
    selectTrack(midi.id);
    const auto makeEvent = [this](juce::Point<int> point, juce::Point<int> down, bool dragged, bool copy = false)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point.toFloat(),
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | (copy ? juce::ModifierKeys::commandModifier : 0)),
            1.0f,0.0f,0.0f,0.0f,0.0f,this,this,juce::Time::getCurrentTime(),down.toFloat(),juce::Time::getCurrentTime(),1,dragged);
    };
    const auto firstY = timeline().getY() + rowHeight/2;
    const juce::Point<int> create {trackWidth+56,firstY};
    mouseDoubleClick(makeEvent(create,create,false));
    auto page = commands_.clips(midi.id);
    if (!page.result.ok() || page.items.size() != 1) return failed(__LINE__);
    const auto id = page.items[0].id;
    if (model::toTicks(page.items[0].position,meter_) != 1920) return failed(__LINE__);
    auto drag = [&](juce::Point<int> from, juce::Point<int> to, bool copy)
    {
        mouseDown(makeEvent(from,from,false,copy));
        const auto before = commands_.snapshot().revision;
        mouseDrag(makeEvent(to,from,true,copy));
        if (commands_.snapshot().revision != before) return failed(__LINE__); // Preview is view-only.
        mouseUp(makeEvent(to,from,true,copy));
        if(commands_.snapshot().revision != before+1)
            std::cerr<<"ARRANGER_SMOKE_GESTURE from="<<from.toString()<<" to="<<to.toString()
                     <<" timeline="<<timeline().toString()<<" source_row="<<rowAt(from.y)<<" target_row="<<rowAt(to.y)
                     <<" selection="<<commands_.clipSelection().size()<<" before="<<before<<" after="<<commands_.snapshot().revision<<std::endl;
        return commands_.snapshot().revision == before+1;
    };
    if (!drag({trackWidth+70,firstY},{trackWidth+126,firstY},false)) return failed(__LINE__);
    page = commands_.clips(midi.id);
    if (page.items[0].id != id || model::toTicks(page.items[0].position,meter_) != 3840) return failed(__LINE__);
    if (!drag({trackWidth+126,firstY},{trackWidth+238,firstY},true)) return failed(__LINE__);
    page = commands_.clips(midi.id);
    if (page.items.size() != 2 || page.items[1].id == id || model::toTicks(page.items[1].position,meter_) != 7680) return failed(__LINE__);
    const auto copiedId = page.items[1].id;
    // Right edge at tick 11520 = 336 px. One gesture adds two beats to its length.
    if (!drag({trackWidth+334,firstY},{trackWidth+390,firstY},false)) return failed(__LINE__);
    page = commands_.clips(midi.id);
    if (page.items[1].lengthTicks != 5760) return failed(__LINE__);
    if (!send(control::Undo{}).ok() || commands_.clips(midi.id).items[1].lengthTicks != 3840) return failed(__LINE__);
    if (!send(control::Redo{}).ok() || commands_.clips(midi.id).items[1].id != copiedId) return failed(__LINE__);
    // Redo restores the duplicate's selection. This gesture explicitly tests
    // moving the original alone; multi-clip moves have their own smoke case.
    selectClip(id);
    if (!drag({trackWidth+126,firstY},{trackWidth+126,firstY+rowHeight},false)) return failed(__LINE__);
    if (commands_.clips(second.id).items.size() != 1 || commands_.clips(second.id).items[0].id != id) return failed(__LINE__);
    selectClip(copiedId);
    copySelectedClip(); // Toolbar / Ctrl+D path.
    if (commands_.clips(midi.id).items.size() != 2) return failed(__LINE__);
    deleteSelection();
    return commands_.clips(midi.id).items.size() == 1 && commands_.snapshot().clipCount == 2;
}
bool ArrangerView::runOpenClipSmokeTest()
{
    for(std::size_t row=0;row<tracks_.size();++row)for(const auto& clip:tracks_[row].clips)
        if(clip.id==selectedClip_)
        {
            const auto point=clipBounds(row,clip).getIntersection(timeline()).getCentre().toFloat();
            mouseDoubleClick(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point,
                juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),point,juce::Time::getCurrentTime(),2,false));
            return true;
        }
    return false;
}
bool ArrangerView::runPatternSmokeTest(model::ObjectId id)
{
    selectClip(id);if(!selectedPatternInstance() || !selectedClipData())return false;
    const auto original=*selectedPatternInstance();moveSelectedClipBy(960);if(selectedPatternInstance()->position==original.position)return false;
    resizeSelectedClipBy(960);if(selectedPatternInstance()->lengthTicks!=original.lengthTicks+960)return false;
    if(!send(control::Undo{}).ok() || !send(control::Undo{}).ok())return false;
    selectClip(id);const auto before=commands_.patternInstances(selectedTrack_).items.size();copySelectedClip();if(commands_.patternInstances(selectedTrack_).items.size()!=before+1)return false;
    if(!send(control::Undo{}).ok())return false;selectClip(id);return sequenceForClip(id)!=id;
}

}

