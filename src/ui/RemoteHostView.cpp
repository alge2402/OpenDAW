#include <opendaw/ui/Localization.h>
#include <opendaw/ui/RemoteHostView.h>
#include <opendaw/bridge/Bridge.h>
#include <opendaw/ui/ArrangerView.h>
#include <opendaw/ui/MixerView.h>
#include <opendaw/ui/AutomationDockLayout.h>
#include <opendaw/ui/PianoRollView.h>
#include <opendaw/ui/TrackAutomationView.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/TransportBar.h>
#include <opendaw/ui/RemotePlayhead.h>
#include <opendaw/ui/HostResourceView.h>
#include <opendaw/ui/PluginUtilityWindow.h>
#include "../bridge/RemoteUiCommands.h"

namespace opendaw::ui
{
struct RemoteHostView::Impl
{
    RemoteHostView& owner;bridge::Bridge& bridge;juce::String peer,label,localError;
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();
    control::CommandService commands{*audio};
    juce::String transportView;FollowPlayhead follow;RemotePlayhead playhead;TransportBar transport{commands};
    ArrangerView arranger{commands};MixerView mixer{commands};
    PianoRollView piano{commands};TrackAutomationView automation{commands};MixerResizeHandle automationGrip;
    AutomationDockPreference dock;
    void saveAutomationLayout(){dock.height=automationHeight;dock.open=automationOpen;dock.save();}
    int automationHeight{260},automationResizeStart{};
    l10n::Label status;l10n::TextButton reload{l10n::tr("remote.reload")},undo{l10n::tr("common.undo")},redo{l10n::tr("common.redo")},arrangerButton{l10n::tr("remote.arrangement")};
    l10n::TextButton instruments{l10n::tr("remote.instruments")},plugins{"VST3"},save{l10n::tr("common.save")},open{l10n::tr("common.open")};
    juce::Component::SafePointer<juce::DialogWindow> resourceWindow;
    juce::String pendingRequest;bool createdTrack{},createdClip{};
    std::optional<control::AttachAudioClip> importedAudio;
    std::shared_ptr<const model::ProjectState> beforeImport;
    bool pianoOpen{},automationOpen{},importing{},draft{};
    std::uint64_t serial{UINT64_MAX},ownSerial{},revision{};
    bool coordinatedFile(bool load)
    {
        const auto& project=*commands.clusterProject();if(project.identity.type!=model::ProjectType::cluster)return false;
        const auto actual=bridge.clusterMasterSyncStatus()["projectLifecycle"]["actual"];
        // A participating controller may use the existing coordinated lifecycle
        // only for the exact same distributed song. Never save a different local song.
        if(int(actual["type"])!=int(model::ProjectType::cluster) || actual["songId"].toString()!=juce::String(project.identity.songId)
            || actual["songGeneration"].toString()!=juce::String(project.identity.songGeneration) || actual["coordinator"].toString()!=juce::String(project.identity.coordinator))
        {localError="Gemeinsame Dateioperation erfordert dieselbe lokale Cluster-Songgeneration";return true;}
        localError=load?bridge.clusterMasterSync().openClusterProject():bridge.clusterMasterSync().saveClusterProject();return true;
    }
    Impl(RemoteHostView& o,bridge::Bridge& b,juce::String p,juce::String l):owner(o),bridge(b),peer(std::move(p)),label(std::move(l))
    {
        commands.enableRemoteView();
        arranger.follow=piano.follow=transport.follow=&follow;
        owner.addAndMakeVisible(transport);transport.onCommand=[this](const auto& c){return send(c);};
        owner.addAndMakeVisible(automationGrip);
        automationGrip.onBegin=[this]{automationResizeStart=automation.getHeight();};
        automationGrip.onResize=[this](int delta,bool end){automationHeight=std::clamp(automationResizeStart+delta,140,900);owner.resized();if(end)saveAutomationLayout();};
        mixer.setHostLabel("Cluster: "+label);mixer.onChooseHost=[this]{if(owner.onChooseHost)owner.onChooseHost();};
        commands.setRemoteChannelProvider([this](model::ObjectId id){return bridge.clusterMasterSync().remoteChannel(id);});
        arranger.clusterStateLabel=[this](const control::TrackSummary& track)->juce::String
        {
            const auto project=commands.clusterProject();
            const auto row=std::find_if(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.id==track.id;});
            if(row==project->tracks.end() || row->clusterMaster.id.empty())return {};
            const auto remote=bridge.clusterMasterSync().remoteStatus();
            const bool current=remote["peer"].toString()==peer && bool(remote["ready"]);
            juce::String state="inactive";const auto channels=bridge.clusterMasterSyncStatus()["channels"];
            if(channels.isArray())for(const auto& channel:*channels.getArray())
                if(channel["link"].toString()==juce::String(row->clusterMaster.id))state=channel["state"].toString();
            return label+" | "+l10n::tr(current?"cluster.arranger.connected":"cluster.arranger.offline").render()+" | "+
                l10n::tr(current?"cluster.arranger.authenticated":"hotfix.binding.offline").render()+" | "+
                l10n::tr(("cluster.sync."+state).toRawUTF8()).render();
        };
        for(auto* component:std::initializer_list<juce::Component*>{&arranger,&mixer,&piano,&automation,&status,&reload,&undo,&redo,&arrangerButton,&instruments,&plugins,&save,&open})owner.addAndMakeVisible(component);
        const auto resources=[this](const char* type)
        {delete resourceWindow.getComponent();auto content=std::make_unique<HostResourceView>(bridge,commands,type);content->selectHost(peer);content->setSize(1050,700);resourceWindow=new PluginUtilityWindow(l10n::Text("Cluster: "+label),std::move(content),owner,true);};
        instruments.onClick=[resources]{resources("soundfonts");};plugins.onClick=[resources]{resources("plugins");};
        save.onClick=[this]{const auto state=bridge.clusterMasterSync().remoteStatus();if(!(int(state["ownerContext"]["ui_groups"])&32)){localError="Speichern auf dem Zielhost nicht freigegeben";return;}if(coordinatedFile(false))return;pendingRequest=bridge.clusterMasterSync().submitRemoteFile(false);if(pendingRequest.isEmpty())localError=u8"Speichern auf dem Zielhost derzeit nicht verfügbar";else draft=true;};
        open.onClick=[this]{const auto state=bridge.clusterMasterSync().remoteStatus();if(!(int(state["ownerContext"]["ui_groups"])&32) || !bool(state["ownerContext"]["ui_critical_allowed"])){localError="Projektwechsel auf dem Zielhost nicht freigegeben";return;}if(coordinatedFile(true))return;pendingRequest=bridge.clusterMasterSync().submitRemoteFile(true);if(pendingRequest.isEmpty())localError=u8"Öffnen auf dem Zielhost derzeit nicht verfügbar";else draft=true;};
        open.setTooltip(u8"Projekt auf dem ausgewählten Owner öffnen; Dateiauswahl und Bestätigung erfolgen dort");
        const auto dispatch=[this](const control::Command& c){return send(c);};
        arranger.onCommand=mixer.onCommand=piano.onCommand=automation.onCommand=dispatch;
        arranger.onRecordArm=mixer.onRecordArm=[this](model::ObjectId track){const auto state=bridge.clusterMasterSync().remoteStatus()["ownerContext"];std::uint64_t armed{};bridge::unsignedId(state["midi_armed_track"],armed);send(control::SetRecordArm{armed==track?0:track,1});};
        arranger.audioImportReady=[this]{std::uint64_t actual{};const auto state=bridge.clusterMasterSync().remoteStatus();return !importing && !draft && localError.isEmpty() && bool(state["ready"]) && bridge::unsignedId(state["revision"],actual) && actual==revision;};
        arranger.onOpenMidiClip=[this](model::ObjectId id){if(piano.openClip(id)){pianoOpen=true;owner.resized();}};
        piano.onClose=[this]{pianoOpen=false;owner.resized();};
        mixer.onChannelSelected=[this](model::ObjectId id){if(id)arranger.selectTrack(id);else mixer.selectChannel(0);};
        mixer.onAutomationRequested=[this](model::ObjectId id){if(id)arranger.setAutomationExpanded(id,true);else{automation.configureInline(0,{true,true,false},false);automationOpen=true;saveAutomationLayout();}pianoOpen=false;owner.resized();};
        arranger.onMasterAutomation=[this]{automation.configureInline(0,{true,true,false},false);automationOpen=!automationOpen;saveAutomationLayout();owner.resized();};
        arranger.onClusterAutomation=mixer.onAutomationRequested;
        arranger.onTimelineChanged=[this](double start){if(!pianoOpen){automation.setTimelineScale(arranger.timelineZoom());automation.setTimeline(start);}};
        piano.onTimelineChanged=[this]{if(pianoOpen)automation.timelineChanged();};
        automation.onWheel=[this](const auto& event,const auto& wheel){if(!pianoOpen)arranger.mouseWheelMove(event.getEventRelativeTo(&arranger),wheel);};
        automation.onClose=[this]{automationOpen=false;saveAutomationLayout();owner.resized();};
        undo.onClick=[this]{send(control::Undo{});};redo.onClick=[this]{send(control::Redo{});};
        arrangerButton.onClick=[this]{pianoOpen=false;owner.resized();};
        reload.onClick=[this]{localError=bridge.clusterMasterSync().selectRemoteHost(peer);draft=importing=false;serial=UINT64_MAX;};
        status.setColour(juce::Label::textColourId,theme::text);status.setFont(juce::FontOptions(13));
        piano.setReturnLabel("Remote-Arrangement");owner.setWantsKeyboardFocus(true);
    }
    ~Impl(){delete resourceWindow.getComponent();}
    control::Result send(const control::Command& c)
    {
        auto& sync=bridge.clusterMasterSync();const auto remote=sync.remoteStatus();std::uint64_t actual{};
        if(importing || draft || importedAudio || !bool(remote["ready"]) || !bridge::unsignedId(remote["revision"],actual) || actual!=revision)return {control::Error::busy};
        localError.clear();
        const auto required=bridge::remoteUiCommandGroups(c);const auto rights=unsigned(int(remote["ownerContext"]["ui_groups"]));
        if((rights&(required&191u))!=(required&191u) || (required&64u) && !bool(remote["ownerContext"]["ui_critical_allowed"]))
        {localError=(required&64u)?"Kritische Aktion auf dem Zielhost nicht freigegeben":"Nur Lesezugriff: Bearbeitungsrecht auf dem Zielhost fehlt";return {control::Error::busy};}
        if(std::holds_alternative<control::ImportWav>(c))
        {
            beforeImport=commands.clusterProject();const auto result=commands.execute(c);if(result.ok())importing=true;return result;
        }
        pendingRequest=sync.submitRemoteUiCommand(c,revision);
        if(pendingRequest.isEmpty()){localError=juce::String::fromUTF8("Diese Aktion ist im aktuellen Remote-Kontext nicht verfügbar");return {control::Error::busy};}
        createdTrack=std::holds_alternative<control::AddTrack>(c) || std::holds_alternative<control::DuplicateTrack>(c);
        createdClip=std::holds_alternative<control::AddMidiClip>(c) || std::holds_alternative<control::CopyMidiClip>(c);
        draft=true;return {};
    }
    void refresh(){arranger.refresh();mixer.refresh();automation.refresh();piano.refresh();}
    void poll()
    {
        auto& sync=bridge.clusterMasterSync();const auto state=sync.remoteStatus();std::uint64_t next{},own{};
        if(transportView!=state["view"].toString()){transportView=state["view"].toString();playhead.reset();}
        bridge::unsignedId(state["serial"],next);bridge::unsignedId(state["ownSerial"],own);
        if(importing && commands.pollImports())
        {
            importing=false;
            for(const auto& t:commands.clusterProject()->tracks)for(const auto& clip:t.audioClips)
                if(std::none_of(beforeImport->tracks.begin(),beforeImport->tracks.end(),[&](const auto& old){return std::any_of(old.audioClips.begin(),old.audioClips.end(),[&](const auto& c){return c==clip;});}))importedAudio=control::AttachAudioClip{t.id,clip};
            if(beforeImport)commands.installRemoteView(beforeImport);beforeImport.reset();
        }
        if(importedAudio && bool(state["ready"]))
        {pendingRequest=sync.submitRemoteUiCommand(*importedAudio,revision);if(pendingRequest.isNotEmpty()){draft=true;importedAudio.reset();}}
        const bool selected=state["peer"].toString()==peer;
        if(pendingRequest.isNotEmpty() && state["interrupted_request"].toString()==pendingRequest)
        {localError="Verbindung unterbrochen: Befehlsausgang unbekannt; aktueller Owner-Zustand wird neu geladen";pendingRequest.clear();}
        if(selected && next!=serial && !importing && !importedAudio && (!draft || own!=ownSerial))
        {
            if(auto project=sync.remoteProject())
            {
                const auto result=commands.installRemoteView(project,own!=ownSerial);
                if(result.ok())
                {
                    serial=next;ownSerial=own;bridge::unsignedId(state["revision"],revision);draft=false;refresh();owner.resized();
                    control::MidiRecordingStatus midi;control::AudioRecordingStatus audio;const auto context=state["ownerContext"];
                    bridge::unsignedId(context["midi_armed_track"],midi.armedTrack);midi.source=std::uint8_t(int(context["midi_record_source"]));midi.ready=bool(context["midi_record_ready"]);
                    bridge::unsignedId(context["audio_armed_track"],audio.armedTrack);audio.ready=bool(context["audio_record_ready"]);commands.setRemoteRecordingStatus(midi,audio);refresh();
                    const auto result=state["commandResult"];
                    if(pendingRequest.isNotEmpty() && result["request"].toString()==pendingRequest)
                    {const auto reply=result["reply"];if(!bool(reply["ok"]))localError=reply["code"].toString()+": "+reply["message"].toString();else{localError.clear();std::uint64_t id{};if(bridge::unsignedId(reply["data"]["id"],id) && id){if(createdTrack)arranger.selectTrack(id);if(createdClip)arranger.selectClip(id);}}pendingRequest.clear();}
                }
            }
        }
        auto position=commands.engineTelemetry();auto clock=state["transport"].clone();
        const bool valid=selected && bool(state["ready"]) && clock.isObject() && double(state["transportAgeMs"])<500;
        position.playing=valid && bool(clock["playing"]);
        std::uint64_t sequence{},epoch{},generation{};bridge::unsignedId(clock["sequence"],sequence);bridge::unsignedId(clock["discontinuity"],epoch);bridge::unsignedId(clock["generation"],generation);
        playhead.recording=bool(clock["recording"]);
        position.positionTicks=valid?playhead.position(*commands.clusterProject(),double(clock["positionTicks"]),position.playing,sequence,epoch,generation,double(state["transportAgeMs"])*.001):playhead.lastPosition();
        if(clock.isObject()){clock.getDynamicObject()->setProperty("state",valid?"synchronized":"offline");clock.getDynamicObject()->setProperty("positionTicks",position.positionTicks);clock.getDynamicObject()->setProperty("playing",position.playing);}
        transport.setSynchronization(clock);transport.refresh();transport.setEnabled(valid && !draft);

        if(pianoOpen)piano.updateTransport(position.positionTicks,position.playing);else arranger.updateTransport(position.positionTicks,position.playing);
        automation.setPlayhead(position.positionTicks);
        const bool editable=selected && bool(state["ready"]) && !draft && !importing && !importedAudio;
        for(auto* c:std::initializer_list<juce::Component*>{&arranger,&mixer,&piano,&automation})c->setEnabled(editable);
        undo.setEnabled(editable && bool(state["ownerContext"]["can_undo"]));redo.setEnabled(editable && bool(state["ownerContext"]["can_redo"]));
        const auto error=localError.isNotEmpty()?localError:state["error"].toString();
        arranger.setEmptyMessage(l10n::tr(editable?"h3.remote.empty":"h3.remote.waiting").render());
        status.setTooltip(l10n::tr("h3.remote.scope").render());
        const bool writable=int(state["ownerContext"]["ui_groups"])!=0;
        status.setText("Cluster: "+label+" | "+(error.isNotEmpty()?l10n::tr("plugins.error").render()+": "+error:editable?(writable?l10n::tr("common.active").render():l10n::tr("remote.readonly").render()):state["state"].toString()=="offline"?l10n::tr("remote.offline_readonly").render():l10n::tr("remote.wait_approval").render()),juce::dontSendNotification);
        status.setTooltip(state["snapshot_detail"].toString());
        reload.setEnabled(state["state"].toString()!="offline" && !bool(state["busy"]) && !importing);
    }
};
RemoteHostView::RemoteHostView(bridge::Bridge& b,juce::String p,juce::String l):impl_(std::make_unique<Impl>(*this,b,std::move(p),std::move(l)))
{startTimerHz(30);impl_->poll();}
RemoteHostView::~RemoteHostView(){stopTimer();}
juce::String RemoteHostView::hostId() const{return impl_->peer;}
void RemoteHostView::setAutomationPreference(std::filesystem::path path)
{
    auto& s=*impl_;s.arranger.setAutomationPreference(path);if(path.empty())return;
    auto followPath=path;followPath+=".follow";s.follow.configurePreference(followPath);
    path+=".master";s.dock.load(path);s.automationHeight=s.dock.height;s.automationOpen=s.dock.open;s.automation.configureInline(0,{true,true,false},false);resized();
}
void RemoteHostView::timerCallback(){impl_->poll();}
void RemoteHostView::paint(juce::Graphics& g){g.fillAll(theme::background);}
void RemoteHostView::resized()
{
    auto& s=*impl_;auto r=getLocalBounds();s.transport.setBounds(r.removeFromTop(104));auto top=r.removeFromTop(34);auto tools=r.removeFromTop(32);
    s.instruments.setBounds(tools.removeFromLeft(110).reduced(2));s.plugins.setBounds(tools.removeFromLeft(75).reduced(2));s.save.setBounds(tools.removeFromLeft(100).reduced(2));s.open.setBounds(tools.removeFromLeft(90).reduced(2));
    s.reload.setBounds(top.removeFromRight(100).reduced(2));s.redo.setBounds(top.removeFromRight(65).reduced(2));s.undo.setBounds(top.removeFromRight(65).reduced(2));
    s.arrangerButton.setBounds(top.removeFromRight(115).reduced(2));s.status.setBounds(top);
    const auto layout=AutomationDockLayout::arrange(r,s.automationOpen,true,s.automationHeight,480,300,false);
    s.mixer.setBounds(layout.mixer);s.automation.setBounds(layout.automation);s.automationGrip.setBounds(layout.automationGrip);
    s.automationGrip.setVisible(s.automationOpen);r=layout.editor;
    s.piano.setTimelineGutter(s.pianoOpen && s.automationOpen?184:64);
    s.automation.bindTimeline(s.pianoOpen?&s.piano.timeline():nullptr);
    if(!s.pianoOpen){s.automation.setTimelineScale(s.arranger.timelineZoom());s.automation.setTimeline(s.arranger.viewStartTick());}
    s.arranger.setVisible(!s.pianoOpen);s.piano.setVisible(s.pianoOpen);s.automation.setVisible(s.automationOpen);
    if(s.pianoOpen)s.piano.setBounds(r);else s.arranger.setBounds(r);
}
bool RemoteHostView::keyPressed(const juce::KeyPress& key)
{
    auto& s=*impl_;const auto modified=key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown();
    if(modified && key.getKeyCode()=='Z'){s.send(key.getModifiers().isShiftDown()?control::Command{control::Redo{}}:control::Command{control::Undo{}});return true;}
    if(s.automationOpen && s.automation.hasKeyboardFocus(true) && s.automation.keyPressed(key))return true;
    if(s.pianoOpen)return s.piano.keyPressed(key);return s.arranger.keyPressed(key);
}
}
