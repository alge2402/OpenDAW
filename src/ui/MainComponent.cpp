#include <iostream>
#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/ManagedMcp.h>
#include <opendaw/ui/DjView.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/ui/Theme.h>
#if JUCE_WINDOWS || JUCE_LINUX
#include <opendaw/ui/StyleEditorView.h>
#endif
#include <opendaw/ui/AudioSettings.h>
#include <opendaw/ui/DspMonitor.h>
#include <opendaw/ui/PluginUtilityWindow.h>
#include <opendaw/ui/SamplerEditor.h>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/control/SoundFontEditor.h>
#include <opendaw/instruments/SoundFont.h>
#include <opendaw/ui/MarkerList.h>
#include <opendaw/ui/RemoteHostView.h>
#include <thread>
#include <atomic>

namespace opendaw::ui
{
struct MainComponent::FileJob
{
    std::atomic<bool> done{},cancelled{};bool saving{};control::Result result;
    std::filesystem::path path;control::ProjectSaveSnapshot save;
    std::shared_ptr<model::ProjectState> loaded;std::uint64_t revision{};
    std::string parent;int testDelayMs{};std::function<bool()> remoteGuard;std::function<void(control::Result)> remoteCompletion;
};
MainComponent::MainComponent(control::CommandService& commands,std::filesystem::path preference)
    : commands_(commands),aiBridge_(commands,preference.empty()?std::filesystem::path{}:preference.parent_path()/"cluster-node-id"), pluginProgress_(commands,false), transport_(commands), arranger_(commands),mixer_(commands),automationView_(commands),pianoRoll_(commands),patternWorkspace_(commands),sessionView_(commands),workspacePreference_(std::move(preference))
{
    for (auto* component : std::initializer_list<juce::Component*>
         { &clusterTransfers_,&pluginProgress_,&menuBar_,&transport_, &arranger_, &automationView_, &automationResize_, &mixerResize_, &mixer_, &pianoRoll_, &patternWorkspace_, &sessionView_, &footer_, &dspIndicator_, &load_, &save_, &saveAs_, &undo_, &redo_, &songTitle_, &hints_ })
        addAndMakeVisible(component);
    dspIndicator_.setComponentID("dsp.indicator");
    dspIndicator_.setTooltip(l10n::tr("dsp.monitor"));
    dspIndicator_.onClick=[this]{showDspMonitor();};
    refreshDspIndicator();
    arranger_.setClusterBridge(&aiBridge_);
    addAndMakeVisible(clusterNavigate_);addAndMakeVisible(homeNavigate_);addAndMakeVisible(hostContext_);addAndMakeVisible(instrumentNavigate_);
    instrumentNavigate_.onClick=[this]{showInstrumentBrowser();};
    instrumentNavigate_.setButtonText(l10n::tr("remote.instruments").render());pluginNavigate_.setButtonText("VST3");
    addAndMakeVisible(pluginNavigate_);pluginNavigate_.onClick=[this]{menuItemSelected(pluginBrowserAction,0);};
    hostContext_.setText("Home: "+juce::SystemStats::getComputerName(),juce::dontSendNotification);homeNavigate_.setEnabled(false);
    clusterNavigate_.onClick=[this]{chooseClusterHost();};
    arranger_.setAutomationPreference(workspacePreference_.empty()?std::filesystem::path{}:workspacePreference_.parent_path()/"arranger-automation.json");
    arranger_.onMasterAutomation=[this]{toggleMasterAutomation();};
    mixer_.setHostLabel(juce::SystemStats::getComputerName());mixer_.onChooseHost=[this]{chooseClusterHost();};
    homeNavigate_.onClick=[this]{aiBridge_.clusterMasterSync().home();remoteView_.reset();menuBar_.setEnabled(true);homeNavigate_.setEnabled(false);hostContext_.setText("Home: "+juce::SystemStats::getComputerName(),juce::dontSendNotification);refresh();resized();};
    configureManagedMcp();
    arranger_.onClusterDetails=[this]{menuItemSelected(clusterSettingsAction,0);};
    midiInput_=std::make_unique<MidiInputRouter>(commands_);
    midiInput_->onTransportStop=[this]{dispatch(control::Stop{});};
    keyboardView_=std::make_unique<KeyboardPerformanceView>(commands_,*midiInput_);addChildComponent(*keyboardView_);addAndMakeVisible(keyboardMode_);
    keyboardMode_.onClick=[this]{setKeyboardMode(!commands_.keyboardPerformance().enabled);};keyboardView_->onDaw=[this]{setKeyboardMode(false);};
    keyboardView_->onInstrument=[this](model::ObjectId track){showInstrumentBrowser();if(instrumentWindow_)if(auto* browser=dynamic_cast<InstrumentBrowser*>(instrumentWindow_->getContentComponent()))browser->selectTarget(track);};
    keyboardView_->onSampler=[this](model::ObjectId track)
    {
        model::InstrumentState sampler;sampler.kind=model::InstrumentKind::sampler;bool assigned=false,plugin=false;
        for(std::size_t at=0;;){auto page=commands_.tracks(at,128);for(const auto& t:page.items)if(t.id==track && t.instrument.kind==model::InstrumentKind::sampler){sampler=t.instrument;assigned=true;}if(!page.nextOffset)break;at=*page.nextOffset;}
        for(const auto& s:commands_.pluginSlots().items)if(s.channel==track && s.instrument)plugin=true;
        if((!assigned || plugin) && !dispatch(control::SessionTransaction{{control::AssignInstrument{track,sampler}}}).ok())return;
        showSamplerEditor(track);
    };
    keyboardView_->onVst=[this](model::ObjectId track){midiInput_->setTrack(track);arranger_.selectTrack(track);menuItemSelected(pluginBrowserAction,0);if(pluginWindow_)if(auto* browser=dynamic_cast<PluginBrowser*>(pluginWindow_->getContentComponent()))browser->selectInstrumentTarget(track);};
    keyboardArrangerView_=std::make_unique<KeyboardArrangerView>(commands_,*midiInput_);addChildComponent(*keyboardArrangerView_);
    keyboardArrangerView_->onInstrument=keyboardView_->onInstrument;keyboardArrangerView_->onSampler=keyboardView_->onSampler;keyboardArrangerView_->onVst=keyboardView_->onVst;
    keyboardArrangerView_->onStyleEditor=[this]{showStyleEditor();};
    keyboardArrangerView_->onDaw=[this]{setKeyboardMode(false);};keyboardArrangerView_->onPerformance=[this]{setKeyboardMode(true);};
    pluginProgress_.setVisible(pluginProgress_.showsGlobalMessage());
    clusterTransfers_.setVisible(clusterTransfers_.showing());
    arranger_.follow=pianoRoll_.follow=transport_.follow=&follow_;
    if(!workspacePreference_.empty())commands_.configureMetronomePreference(workspacePreference_.parent_path()/"metronome.txt");
    if(!workspacePreference_.empty()){auto path=workspacePreference_;path+=".follow";follow_.configurePreference(path);}
    transport_.onFollowChanged=[this]{menuItemsChanged();};
    arranger_.addMouseListener(this,true);pianoRoll_.addMouseListener(this,true);
    setWantsKeyboardFocus(true);
    for (auto* label : {&footer_, &songTitle_, &hints_})
    {
        label->setColour(l10n::Label::textColourId, theme::muted);
        label->setFont(juce::FontOptions(12.0f));
    }
    songTitle_.setMinimumHorizontalScale(1.0f);
    arranger_.onRecordArm=[this](model::ObjectId track)
    {
        for(const auto& t:commands_.tracks().items)if(t.id==track && t.kind==model::TrackKind::audio)
        {const auto s=commands_.audioRecordingStatus();(void)dispatch(control::SetRecordArm{s.armedTrack==track?0:track});return;}
        if(!midiInput_)midiInput_=std::make_unique<MidiInputRouter>(commands_);
        const auto status=commands_.midiRecordingStatus();
        if(status.armedTrack!=track)midiInput_->setTrack(track);
        (void)dispatch(control::SetRecordArm{status.armedTrack==track?0:track,status.source});
    };
    mixer_.onRecordArm=arranger_.onRecordArm;
    transport_.onCommand = arranger_.onCommand = [this](const control::Command& command) { return dispatch(command); };
    mixer_.onCommand=automationView_.onCommand=transport_.onCommand;
    mixer_.onExpandedChanged=[this](bool expanded){auto p=editableViewPreferences();p.expanded=expanded;applyViewPreferences(p);};
    mixer_.onWidthChanged=[this](int width){auto p=editableViewPreferences();p.channelWidth=width;applyViewPreferences(p);};
    mixer_.onScrollChanged=[this](int scroll){auto p=editableViewPreferences();p.mixerScroll=scroll;applyViewPreferences(p);};
    addAndMakeVisible(dawView_);dawView_.addItem(l10n::tr("view.arranger_only"),1);dawView_.addItem(l10n::tr("view.mixer_only"),2);dawView_.addItem(l10n::tr("view.combined"),3);
    dawView_.onChange=[this]{if(dawView_.getSelectedId())setDawView(static_cast<control::DawView>(dawView_.getSelectedId()-1));};
    mixer_.onAutomationRequested=[this](model::ObjectId id){showChannelAutomation(id);};
    arranger_.onClusterAutomation=[this](model::ObjectId id){showChannelAutomation(id);};
    automationView_.onClose=[this]{showAutomation_=false;masterDock_.open=false;masterDock_.save();refresh();};
    mixerResize_.onBegin=[this]{resizeStartHeight_=mixer_.getHeight();};
    mixerResize_.onResize=[this](int delta,bool end){const auto h=juce::jlimit(180,900,resizeStartHeight_+delta);mixerHeightPreview_=h;if(end){auto p=editableViewPreferences();p.mixerHeight=h;mixerHeightPreview_.reset();applyViewPreferences(p);}else resized();};
    automationView_.addMouseListener(this,true);
    pianoRoll_.onTimelineChanged=[this]{if(pianoActive_)automationView_.timelineChanged();};
    automationResize_.onBegin=[this]{automationResizeStart_=automationView_.getHeight();};
    automationResize_.onResize=[this](int delta,bool end){automationHeight_=juce::jlimit(140,900,automationResizeStart_+delta);resized();if(end){saveViewPreference();masterDock_.height=automationHeight_;masterDock_.save();}};
    pianoRoll_.onCommand=transport_.onCommand;
    pianoRoll_.onViewPreferences=[this](const control::DawViewPreferences& p){applyViewPreferences(p);};
    pianoRoll_.onLayoutRequirementsChanged=[this]{resized();};
    transport_.onUseSelection=[this]{if(auto clip=arranger_.selectedTimelineClipData()){const auto start=model::toTicks(clip->position,commands_.snapshot().project.timeSignature);if(start)dispatch(control::SetLoopRegion{*start,*start+clip->lengthTicks});}};
    transport_.onOpenMarkers=[this]{showMarkers();};arranger_.onEditMarker=[this](model::ObjectId id){showMarkers(id);};
    transport_.onTimeDisplay=[this](int format){return aiBridge_.clusterMasterSync().setTimeDisplay(format);};
    patternWorkspace_.onCommand=transport_.onCommand;sessionView_.onCommand=transport_.onCommand;
    patternWorkspace_.onOpenSequence=[this](model::ObjectId id){openPiano(id);};
    pianoRoll_.onActivated=[this]{masterSelected_=false;menuItemsChanged();};
    pianoRoll_.onClose=[this]{showArranger();};
    arranger_.onOpenMidiClip=[this](model::ObjectId id){openPiano(id);};
    arranger_.onTimelineChanged=[this](double start){if(pianoActive_)return;automationView_.setTimelineScale(arranger_.timelineZoom());automationView_.setTimeline(start);};
    arranger_.onSelectionChanged=[this]{masterSelected_=false;mixer_.selectChannel(arranger_.selectedTrackId());if(showAutomation_ && automationView_.channel()!=0 && pianoActive_)automationView_.setChannel(arranger_.selectedTrackId());menuItemsChanged();};
    mixer_.onChannelSelected=[this](model::ObjectId id)
    {
        if(id)arranger_.selectTrack(id);
        else selectMasterChannel();
        menuItemsChanged();
    };
    undo_.onClick = [this] { dispatch(control::Undo{}); };
    redo_.onClick = [this] { dispatch(control::Redo{}); };
    load_.onClick = [this] { chooseLoad(); };
    save_.onClick = [this] { chooseSave(); };
    saveAs_.onClick = [this] { chooseSaveAs(); };
    undo_.setTooltip("Undo song edit (Ctrl+Z / Cmd+Z)");
    redo_.setTooltip("Redo song edit (Ctrl+Y / Cmd+Shift+Z)");
    hints_.setText("Double-click: MIDI clip   |   Drag: move   |   Ctrl-drag: copy   |   Audio edges: trim   |   Snap: beat",
                    juce::dontSendNotification);
    pianoRoll_.setVisible(false);
    setSize(1280,1000);
    const auto preferenceState=control::readWorkspacePreference(workspacePreference_);
    automationHeight_=preferenceState.automationHeight;
    masterDock_.height=automationHeight_;
    masterDock_.load(workspacePreference_.empty()?std::filesystem::path{}:workspacePreference_.parent_path()/"arranger-automation.json.master");
    automationHeight_=masterDock_.height;showAutomation_=masterDock_.open;
    automationView_.configureInline(0,{true,true,false},false);
    automationView_.onWheel=[this](const auto& event,const auto& wheel){if(!pianoActive_)arranger_.mouseWheelMove(event.getEventRelativeTo(&arranger_),wheel);};
    commands_.setMiddleCOctave(preferenceState.middleCOctave);
    auto dawPreferences=commands_.dawViewPreferences();const auto dawPreferenceResult=control::readDawViewPreferences(dawViewPreferencePath(),dawPreferences);if(dawPreferenceResult.ok())applyViewPreferences(dawPreferences,false);
    setWorkspace(preferenceState.workspace,false);
    mixer_.onMidiLearnRequested=[this](const control::ControlTarget& target){showMidiLearn(target);};
    (void)aiBridge_.startMcpAccessPingListener();
    refresh(preferenceState.result);startTimerHz(30);
    l10n::Localization::instance().addChangeListener(this);

}
MainComponent::~MainComponent(){l10n::Localization::instance().removeChangeListener(this);delete languageWindow_.getComponent();delete dspMonitorWindow_.getComponent();delete aboutWindow_.getComponent();stopTimer();remoteView_.reset();flushDawViewPreference();delete sampleBrowserWindow_.getComponent();delete soundFontWindow_.getComponent();delete analyzerWindow_.getComponent();delete signalWindow_.getComponent();delete styleEditorWindow_.getComponent();keyboardArrangerView_.reset();keyboardView_.reset();commands_.cancelAudioExport();delete exportWindow_.getComponent();delete songMetadataWindow_.getComponent();delete mcpServerWindow_.getComponent();if(managedMcp_)managedMcp_->prepareShutdown();aiBridge_.shutdown();managedMcp_.reset();delete clusterWindow_.getComponent();delete aiWindow_.getComponent();delete midiInformationWindow_.getComponent();delete markersWindow_.getComponent();if(fileJob_)fileJob_->cancelled.store(true);delete samplerWindow_.getComponent();delete settingsWindow_.getComponent();delete instrumentWindow_.getComponent();delete pluginWindow_.getComponent();delete diagnosticsWindow_.getComponent();delete midiWindow_.getComponent();midiInput_.reset();}
void MainComponent::changeListenerCallback(juce::ChangeBroadcaster*)
{
    instrumentNavigate_.setButtonText(l10n::tr("remote.instruments").render());
    menuItemsChanged();repaint();
    if(languageWindow_)languageWindow_->setName(l10n::tr("language.settings"));
    if(settingsWindow_)settingsWindow_->setName(l10n::tr("window.audio"));
    if(diagnosticsWindow_)diagnosticsWindow_->setName(l10n::tr("window.diagnostics"));
    if(styleEditorWindow_)styleEditorWindow_->setName(l10n::tr("window.style"));
    auto& desktop=juce::Desktop::getInstance();
    for(int i=0;i<desktop.getNumComponents();++i)desktop.getComponent(i)->repaint();
}
void MainComponent::mouseDown(const juce::MouseEvent&)
{follow_.manual(commands_.engineTelemetry().playing);menuItemsChanged();}
void MainComponent::timerCallback()
{
    diagnostics::GuiOperation operation("MAIN_COMPONENT_TIMER");
    refreshDspIndicator();
    if(displayedViewGeneration_!=commands_.viewGeneration())applyViewPreferences(commands_.dawViewPreferences());
    if(dawViewSavePending_ && juce::Time::getMillisecondCounterHiRes()>=dawViewSaveAfter_)flushDawViewPreference();
#if JUCE_MAC
    operation.phase("MAIN_TIMER_CLUSTER_PUMP");
#endif
    aiBridge_.pump();
    if (const auto session = aiBridge_.takeMcpAccessPing())
        showAiSettings(*session);
    refreshManagedMcp();
    if(!workspacePreference_.empty())aiBridge_.clusterMasterSync().setRemoteFileHandler([this](bool open,auto guard,auto completion){beginRemoteFile(open,std::move(guard),std::move(completion));});
    // MCP and GUI share one selected owner. Follow that owner explicitly so a
    // worker label can never keep displaying a previous host's empty replica.
#if JUCE_MAC
    operation.phase("MAIN_TIMER_HOST_CONTEXT");
#endif
    const auto selectedHost=aiBridge_.clusterSelectedPeer();
    if(selectedHost.isEmpty() && remoteView_)homeNavigate_.onClick();
    else if(selectedHost.isNotEmpty() && (!remoteView_ || remoteView_->hostId()!=selectedHost))
    {
        juce::String label=selectedHost;const auto hosts=aiBridge_.clusterStatus()["nodes"];
        if(hosts.isArray())for(const auto& host:*hosts.getArray())if(host["nodeId"].toString()==selectedHost)label=host["name"].toString();
        (void)activateClusterHostContext(selectedHost,label);
    }
#if JUCE_MAC
    operation.phase("MAIN_TIMER_TRANSFERS_AND_LIFECYCLE");
#endif
    clusterTransfers_.poll();if(clusterTransfers_.isVisible()!=clusterTransfers_.showing()){clusterTransfers_.setVisible(clusterTransfers_.showing());resized();}
    pollProjectLifecycle();
#if JUCE_MAC
    operation.phase("MAIN_TIMER_LOCAL_REFRESH");
#endif
    if(auto* editor=commands_.soundFontEditorIfCreated();editor && !soundFontWindow_)editor->poll();
    if(auto* workspace=commands_.djWorkspaceIfCreated())workspace->tick();
    if(auto* dj=commands_.djIfCreated();dj && ((djView_ && djView_->isVisible()!=dj->active()) || (!djView_ && dj->active())))setDjMode(dj->active());
    if(pluginProgress_.isVisible()!=pluginProgress_.showsGlobalMessage()){pluginProgress_.setVisible(pluginProgress_.showsGlobalMessage());resized();}
    closeInvalidSamplerEditor();
    const auto standard=commands_.defaultSoundFont();
    if(pendingDefaultMidi_ && standard.phase!=control::DefaultFontPhase::loading)
    {
        auto request=std::move(*pendingDefaultMidi_);pendingDefaultMidi_.reset();
        if(commands_.snapshot().revision==pendingDefaultRevision_)dispatch(request);
        else footer_.setText(juce::String::fromUTF8("MIDI-Import verworfen: Song wurde während der SoundFont-Vorbereitung bearbeitet. Bitte erneut importieren."),juce::dontSendNotification);
    }
    const auto recorded=commands_.pollMidiRecording();
    const auto audioRecorded=commands_.pollAudioRecording();
    if(audioRecorded){refresh();const auto id=commands_.audioRecordingStatus().clipId;if(id){pianoActive_=false;arranger_.selectClip(id);resized();}}
    if(recorded){refresh();const auto id=commands_.midiRecordingStatus().clipId;if(id){arranger_.selectClip(id);if(pianoRoll_.openClip(id)){pianoActive_=true;resized();}}}
    const auto samplerPresetsChanged=commands_.pollSamplerPresets();const auto presetsChanged=commands_.pollInstrumentPresets();const auto pluginsChanged=commands_.pollPluginWrites();if(commands_.pollImports() || commands_.pollAutomationWrites() || pluginsChanged || presetsChanged || samplerPresetsChanged)refresh();
    {const auto state=commands_.snapshot();if(displayedRevision_!=state.revision || displayedFilePath_!=state.filePath || displayedDirty_!=state.dirty)refresh();}
    auto sharedTransport=aiBridge_.clusterTransportStatus();
    if(commands_.projectLifecycleLocked())sharedTransport=bridge::object({{"state","project-generation-unresolved"},{"playing",false},{"positionTicks",0.0}});
    transport_.setSynchronization(sharedTransport);transport_.refresh();auto position=commands_.engineTelemetry();
    if(sharedTransport["state"].toString().isNotEmpty() && sharedTransport["state"].toString()!="inactive")
    {position.positionTicks=double(sharedTransport["positionTicks"]);position.playing=bool(sharedTransport["playing"]);}
    if(arranger_.isShowing())arranger_.updateTransport(position.positionTicks,position.playing);
    if(pianoRoll_.isShowing())pianoRoll_.updateTransport(position.positionTicks,position.playing);
    automationView_.setPlayhead(position.positionTicks);
    pollFileOperation();continueNewSong();
    if(fileJob_){footer_.setText(fileJob_->saving?"Projekt wird im Hintergrund gespeichert...":"Projekt wird im Hintergrund geladen...",juce::dontSendNotification);return;}
    if(commands_.projectLifecycleLocked())return;
    const auto build=commands_.audioBuildStatus();
    const auto write=commands_.automationWriteStatus();
    if(write.phase==control::AutomationWritePhase::cancelled && !write.result.ok()){footer_.setText(juce::String("Automation-Write abgebrochen: ")+l10n::errorText(write.result.error),juce::dontSendNotification);return;}
    if(!build->error.empty())footer_.setText(juce::String::fromUTF8(build->error.c_str()),juce::dontSendNotification);
    else if(build->building)footer_.setText("Audioplan wird vorbereitet...",juce::dontSendNotification);
    else if(build->pluginsPending)footer_.setText(juce::String(u8"Plugins werden geprüft und geladen..."),juce::dontSendNotification);
    else if(!build->warnings.empty())footer_.setText(juce::String::fromUTF8(build->warnings[0].c_str()),juce::dontSendNotification);
    else if(auto description=arranger_.selectedAudioDescription();description.isNotEmpty())footer_.setText(description,juce::dontSendNotification);
    else if(commands_.engineTelemetry().fontFallbackStarts)footer_.setText(juce::String::fromUTF8("Ein nicht verfügbares SoundFont-Preset wurde durch den Sinus-Fallback ersetzt."),juce::dontSendNotification);
    else if(build->midiWithoutSynthEffect)footer_.setText("MIDI: "+juce::String(static_cast<int>(build->midiWithoutSynthEffect))+" Events ohne Instrument-Wirkung (erhalten/exportierbar; MIDI-Nachrichten am Sink). Siehe MIDI-Dokumentation.",juce::dontSendNotification);
    else if(standard.phase==control::DefaultFontPhase::loading || standard.phase==control::DefaultFontPhase::failed)footer_.setText(juce::String::fromUTF8(standard.message.c_str())+(pendingDefaultMidi_?" MIDI-Import wartet.":""),juce::dontSendNotification);
    else if(standard.phase==control::DefaultFontPhase::ready)footer_.setText(juce::String::fromUTF8(standard.message.c_str()),juce::dontSendNotification);
    else if(footer_.getText().startsWith("Standard-SoundFont:") || footer_.getText().startsWith("Standard-SoundFont bereit:"))footer_.setText("Keine Standard-SoundFont",juce::dontSendNotification);
}
void MainComponent::chooseImport()
{
    const auto track=arranger_.selectedTrackId();if(!track || arranger_.selectedTrackIsMidi())return;
    arranger_.chooseAudioImport(track,static_cast<model::Tick>(commands_.engineTelemetry().positionTicks));
}

void MainComponent::showChannelAutomation(model::ObjectId id)
{
    auto info=commands_.channelAutomation(id);if(!info.result.ok())return;
    if(id && !pianoActive_){arranger_.setAutomationExpanded(id,true);arranger_.selectTrack(id);resized();return;}
    showAutomation_=true;
    if(!id){automationView_.configureInline(0,{true,true,false},false);masterDock_.open=true;masterDock_.save();}
    else automationView_.configureStandalone(id);
    refresh();
}
void MainComponent::toggleMasterAutomation()
{
    if(showAutomation_ && automationView_.channel()==0){showAutomation_=false;masterDock_.open=false;masterDock_.save();resized();return;}
    showChannelAutomation(0);
}
void MainComponent::selectMasterChannel()
{
    arranger_.selectTrack(0);masterSelected_=true;mixer_.selectChannel(0);menuItemsChanged();
}
void MainComponent::showInstrumentBrowser()
{
    if(instrumentWindow_)
    {
        if(auto* browser=dynamic_cast<InstrumentBrowser*>(instrumentWindow_->getContentComponent()))
        {
            browser->selectTarget(arranger_.selectedTrackId());
            if(!workspacePreference_.empty())browser->setClusterBridge(aiBridge_,aiBridge_.clusterMasterSync().remoteStatus()["peer"].toString());
        }
        instrumentWindow_->setMinimised(false);instrumentWindow_->toFront(true);return;
    }
    auto browser=std::make_unique<InstrumentBrowser>(commands_);
    // Embedded/local-only MainComponents have no persistent host identity.
    // Keep their local browser usable without constructing a cluster service
    // whose persistent-settings precondition intentionally rejects that mode.
    if(!workspacePreference_.empty())browser->setClusterBridge(aiBridge_,aiBridge_.clusterMasterSync().remoteStatus()["peer"].toString());
    juce::Component::SafePointer<MainComponent> safe(this);
    browser->onCommand=[safe](const control::Command& c){return safe?safe->dispatch(c):control::Result{control::Error::staleRevision};};
    browser->onOpenSampler=[safe](model::ObjectId track){if(safe)safe->showSamplerEditor(track);};
    browser->selectTarget(arranger_.selectedTrackId());
    // launchAsync enters JUCE modal state, even though it returns immediately.
    // Like the VST3 browser, this browser opens independent editor windows.
    instrumentWindow_=new PluginUtilityWindow(l10n::tr("window.instruments"),std::move(browser),*this,true);
}
void MainComponent::showSamplerEditor(model::ObjectId track)
{
    closeInvalidSamplerEditor();
    if(samplerWindow_ && samplerTrack_!=track)delete samplerWindow_.getComponent();
    if(!samplerWindow_)
    {
        auto editor=std::make_unique<SamplerEditor>(commands_,track);
        juce::Component::SafePointer<MainComponent> safe(this);
        editor->onCommand=[safe](const control::Command& c){return safe?safe->dispatch(c):control::Result{control::Error::staleRevision};};
        samplerTrack_=track;samplerRevision_=~std::uint64_t{};
        samplerWindow_=new PluginUtilityWindow("OpenDAW Sampler",std::move(editor),*this,true);
    }
    if(auto* editor=dynamic_cast<SamplerEditor*>(samplerWindow_->getContentComponent()))editor->focusFileSelection();
}
void MainComponent::closeInvalidSamplerEditor()
{
    const auto revision=commands_.snapshot().revision;
    if(!samplerWindow_ || samplerRevision_==revision)return;
    samplerRevision_=revision;bool valid=false;
    for(std::size_t at=0;;){const auto page=commands_.tracks(at,128);for(const auto& t:page.items)if(t.id==samplerTrack_)valid=t.instrument.kind==model::InstrumentKind::sampler;if(!page.nextOffset)break;at=*page.nextOffset;}
    for(std::size_t at=0;valid;){const auto page=commands_.pluginSlots(at,128);for(const auto& s:page.items)if(s.channel==samplerTrack_ && s.instrument)valid=false;if(!page.nextOffset)break;at=*page.nextOffset;}
    if(!valid){delete samplerWindow_.getComponent();samplerTrack_=0;}
}
void MainComponent::chooseMidiImport()
{
    chooser_=std::make_unique<juce::FileChooser>(u8"MIDI-Datei importieren",juce::File::getCurrentWorkingDirectory(),"*.mid;*.midi");
    juce::Component::SafePointer<MainComponent> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe](const juce::FileChooser& chooser)
    {
        if(!safe || chooser.getResult()==juce::File())return;
        const auto path=std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString());
        const auto state=safe->commands_.snapshot();
        if(!state.trackCount && state.project.tempoBpm==120 && state.project.timeSignature==model::TimeSignature{}
           && safe->commands_.tempoMap().items.empty() && safe->commands_.meterMap().items.empty())
        {safe->dispatch(control::ImportMidiFile{path});return;}
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon)
            .withTitle(u8"MIDI zum Projekt hinzufügen")
            .withMessage(u8"Alle vorhandenen Spuren und Instrumente bleiben erhalten. Neue MIDI-Spuren beginnen bei Songposition 1.\n\nTempo und Taktart aus der MIDI-Datei übernehmen? Das verändert auch die Zeitbasis vorhandener Spuren. Bei gleichen Positionen haben die Importwerte Vorrang. Der gesamte Import ist ein Undo-Schritt.")
            .withButton(u8"Mit Tempo und Taktart").withButton(u8"Projekttempo behalten").withButton(l10n::tr("common.cancel")),
            [safe,path,revision=state.revision](int choice)
            {
                // AlertWindow uses 1/2 for the first two buttons, 0 for Cancel.
                if(!safe || (choice!=1 && choice!=2))return;
                if(safe->commands_.snapshot().revision!=revision)
                {juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"MIDI-Import",u8"Das Projekt wurde während der Auswahl geändert. Bitte den Import erneut starten.");return;}
                safe->dispatch(control::ImportMidiFile{path,false,0,choice==1});
            });
    });
}
void MainComponent::chooseMidiExport(unsigned format)
{
    chooser_=std::make_unique<juce::FileChooser>("Standard-MIDI exportieren (960 PPQ)",juce::File::getCurrentWorkingDirectory().getChildFile("Song.mid"),"*.mid");
    juce::Component::SafePointer<MainComponent> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[safe,format](const juce::FileChooser& chooser)
    {if(!safe || chooser.getResult()==juce::File())return;auto file=chooser.getResult();if(file.getFileExtension().isEmpty())file=file.withFileExtension("mid");safe->dispatch(control::ExportMidiFile{std::filesystem::u8path(file.getFullPathName().toStdString()),format,960});});
}

control::Result MainComponent::dispatch(const control::Command& command)
{
    if(remoteView_)return {control::Error::busy};
    if(pendingNewChoice_ && !std::holds_alternative<control::Stop>(command))return {control::Error::busy};
    diagnostics::GuiOperation operation("UI_COMMAND_DISPATCH",0,{},true);
    diagnostics::record("gui","UI_COMMAND_DISPATCH","command_index="+std::to_string(command.index()));
    if(std::holds_alternative<control::SaveProject>(command) || std::holds_alternative<control::LoadProject>(command))return beginFileOperation(command);
    if(const auto* request=std::get_if<control::ImportMidiFile>(&command))
    {
        const auto standard=commands_.defaultSoundFont();
        if(standard.settings.automatic && standard.phase==control::DefaultFontPhase::loading)
        {pendingDefaultMidi_=*request;pendingDefaultRevision_=commands_.snapshot().revision;footer_.setText(juce::String::fromUTF8("MIDI-Import wartet auf die Standard-SoundFont; Oberfläche bleibt bedienbar."),juce::dontSendNotification);return {control::Error::busy};}
    }
    const auto wasRecording=commands_.midiRecordingStatus().recording;
    const auto result = commands_.execute(command);
    if(std::holds_alternative<control::BeginAutomationWrite>(command) || std::holds_alternative<control::UpdateAutomationWrite>(command) || std::holds_alternative<control::EndAutomationWrite>(command) || std::holds_alternative<control::CancelAutomationWrite>(command) || std::holds_alternative<control::ResetMeterClipping>(command))
    {if(!result.ok())footer_.setText(l10n::errorText(result),juce::dontSendNotification);return result;}
    if(result.ok() && std::holds_alternative<control::LoadProject>(command)){pianoRoll_.clearClip();pianoActive_=false;}
    refresh(result);
    if(result.ok() && std::holds_alternative<control::ImportMidiFile>(command))showMidiInformation();
    else if(std::holds_alternative<control::ImportMidiFile>(command) || std::holds_alternative<control::ExportMidiFile>(command))
    {
        const auto& report=commands_.midiFileReport();juce::String text=(result.ok()?juce::String():juce::String(l10n::errorText(result.error))+": ")+juce::String::fromUTF8(report.message.c_str());
        for(const auto& warning:report.warnings)text+="\n\n"+juce::String::fromUTF8(warning.c_str());
        for(const auto& hint:report.programs)
        {
            text+="\n"+juce::String::fromUTF8(hint.track.c_str())+" | Kanal "+juce::String(hint.channel)
                +" | Bank "+juce::String(hint.bankMsb)+"/"+juce::String(hint.bankLsb);
            text+=hint.channel==10?" | GM Drums":hint.program>=0?" | GM "+juce::String(hint.program+1)+": "+juce::String::fromUTF8(instruments::gmName(hint.program)):"";
        }
        if(!report.programs.empty())text+=u8"\nAutomatische SoundFont-Zuordnung und konkrete Presets stehen im Importbericht. Manuelle Änderungen sind im Instrumentbrowser möglich.";
        juce::AlertWindow::showMessageBoxAsync(result.ok()?juce::MessageBoxIconType::InfoIcon:juce::MessageBoxIconType::WarningIcon,"Standard MIDI",text);
    }
    if (result.ok())
    {
        if(const auto* tx=std::get_if<control::PatternTransaction>(&command);tx && !tx->edits.empty() && (std::holds_alternative<control::PlacePattern>(tx->edits.back()) || std::holds_alternative<control::CopyPatternInstance>(tx->edits.back()) || std::holds_alternative<control::MovePatternInstance>(tx->edits.back())))arranger_.selectClip(result.id);
        if(wasRecording && std::holds_alternative<control::Stop>(command))
        {
            const auto id=commands_.midiRecordingStatus().clipId;
            if(id && commands_.clip(id).result.ok()){arranger_.selectClip(id);if(pianoRoll_.openClip(id)){pianoActive_=true;resized();}}
        }
        if (std::holds_alternative<control::AddTrack>(command)) arranger_.selectTrack(result.id);
        if (std::holds_alternative<control::AddMidiClip>(command) || std::holds_alternative<control::CopyMidiClip>(command)
            || std::holds_alternative<control::MoveMidiClip>(command)) arranger_.selectClip(result.id);
    }
    return result;
}
control::Result MainComponent::beginFileOperation(const control::Command& command)
{
    if(fileJob_)return {control::Error::busy};
    if(std::holds_alternative<control::SaveProject>(command) && commands_.clusterProject()->identity.type==model::ProjectType::cluster)
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Projekt",juce::String::fromUTF8("Eine sichere gemeinsame Speicherung ist noch nicht verfügbar. Der Song wurde nicht gespeichert."));
        return {control::Error::busy};
    }
    try
    {
        auto job=std::make_shared<FileJob>();job->parent=diagnostics::Operation::currentId();job->testDelayMs=fileIoTestDelayMs_;
        job->revision=commands_.snapshot().revision;
        if(const auto* save=std::get_if<control::SaveProject>(&command))
        {
            job->saving=true;job->path=save->path;
            const auto prepared=commands_.prepareProjectSave(job->save);
            if(!prepared.ok()){refresh(prepared);return prepared;}
        }
        else {job->path=std::get<control::LoadProject>(command).path;job->loaded=std::make_shared<model::ProjectState>();}
        // The worker owns its data, never CommandService or a GUI pointer. Closing
        // the window discards completion without joining a filesystem operation.
        std::thread([job]
        {
            diagnostics::Operation operation("project_io",{},job->parent);operation.phase(job->saving?"PROJECT_WRITE_BEGIN":"PROJECT_READ_BEGIN");
            try
            {
                if(job->testDelayMs)std::this_thread::sleep_for(std::chrono::milliseconds(job->testDelayMs));
                if(job->cancelled.load())job->result={control::Error::busy};
                else job->result=job->saving?control::writeProjectFile(job->path,*job->save.project,job->save.nextId):control::readProjectFile(job->path,*job->loaded);
            }
            catch(const std::bad_alloc&){job->result={control::Error::allocationFailure};}catch(...){job->result={control::Error::ioFailure};}
            operation.phase(job->result.ok()?"PROJECT_IO_COMPLETED":"PROJECT_IO_FAILED");job->done.store(true,std::memory_order_release);
        }).detach();
        commands_.setProjectFileBusy(true);fileJob_=std::move(job);load_.setEnabled(false);save_.setEnabled(false);saveAs_.setEnabled(false);
        footer_.setText("Projektdatei wird im Hintergrund verarbeitet...",juce::dontSendNotification);return {};
    }
    catch(const std::bad_alloc&){return {control::Error::allocationFailure};}catch(...){return {control::Error::internalFailure};}
}
void MainComponent::beginRemoteFile(bool open,std::function<bool()> guard,std::function<void(control::Result)> completion)
{
    if(fileJob_ || remoteFilePending_ || pendingNewChoice_ || commands_.projectLifecycleLocked() || commands_.clusterProject()->identity.type!=model::ProjectType::singleHost || !guard())
    {completion({control::Error::busy});return;}
    remoteFilePending_=true;juce::Component::SafePointer<MainComponent> safe(this);
    const auto finish=[safe,completion](control::Result result){if(safe)safe->remoteFilePending_=false;completion(result);};
    const auto start=[safe,guard,finish,open](std::filesystem::path path)
    {
        if(!safe)return;
        if(path.empty() || !guard()){finish({control::Error::busy});return;}
        const auto result=safe->beginFileOperation(open?control::Command(control::LoadProject{path}):control::Command(control::SaveProject{path}));
        if(!result.ok()){finish(result);return;}
        safe->fileJob_->remoteGuard=guard;safe->fileJob_->remoteCompletion=finish;
    };
    const auto current=commands_.snapshot().filePath;
    if(!open && !current.empty()){start(current);return;}
    const auto choose=[safe,open,start,finish,guard]
    {
        if(!safe)return;if(!guard()){finish({control::Error::busy});return;}
        if(safe->externalLifecycleDecisionsForTest_){safe->remoteFileChoiceForTest_=start;return;}
        safe->remoteFileChooser_=std::make_unique<juce::FileChooser>(open?u8"Remote: Projekt auf diesem Host öffnen":u8"Remote: Projekt auf diesem Host speichern",juce::File::getCurrentWorkingDirectory(),"*.opendaw");
        const int flags=open?juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles:juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting;
        safe->remoteFileChooser_->launchAsync(flags,[safe,open,start,finish](const juce::FileChooser& chooser)
        {if(!safe)return;auto file=chooser.getResult();if(file==juce::File()){finish({control::Error::busy});return;}if(!open && file.getFileExtension().isEmpty())file=file.withFileExtension("opendaw");start(std::filesystem::u8path(file.getFullPathName().toStdString()));});
    };
    if(open && commands_.snapshot().dirty && !externalLifecycleDecisionsForTest_)
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withAssociatedComponent(this).withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(u8"Remote: Projekt öffnen").withMessage(u8"Dieser Host hat ungespeicherte Änderungen.").withButton(u8"Verwerfen und öffnen").withButton("Abbrechen"),[safe,choose,finish](int answer){if(!safe)return;if(answer==1)choose();else finish({control::Error::busy});});
    else choose();
}
void MainComponent::pollFileOperation()
{
    if(!fileJob_ || !fileJob_->done.load(std::memory_order_acquire))return;
    const auto job=std::exchange(fileJob_,{});commands_.setProjectFileBusy(false);auto result=job->result;
    if(job->cancelled.load() || !job->saving && job->remoteGuard && !job->remoteGuard())result={control::Error::busy};
    if(!job->cancelled.load() && result.ok())
    {
        try
        {
            if(!job->saving && job->remoteCompletion && job->loaded->identity.type==model::ProjectType::cluster)result={control::Error::busy};
            else if(!job->saving && job->loaded->identity.type==model::ProjectType::cluster)
            {
                const bool worker=bool(aiBridge_.clusterMasterSync().status()["projectLifecycle"]["worker"]);
                const auto error=aiBridge_.clusterMasterSync().openClusterProject(worker?std::filesystem::path{}:job->path);
                result=error.isEmpty()?control::Result{}:control::Result{control::Error::busy};
                if(error.isNotEmpty())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Projekt",error);
            }
            else result=job->saving?commands_.finishProjectSave(job->path,job->save):commands_.installLoadedProject(job->path,job->loaded,job->revision);
        }
        catch(...){result={control::Error::internalFailure};}
    }
    load_.setEnabled(true);save_.setEnabled(true);saveAs_.setEnabled(true);
    if(!job->saving && result.ok()){pianoRoll_.clearClip();pianoActive_=false;}
    refresh(result);
    if(job->remoteCompletion)job->remoteCompletion(result);
    if(job->saving && saveThenNew_){saveThenNew_=false;if(result.ok() && !commands_.snapshot().dirty)performNewSong();}
}
bool MainComponent::runFileIoRegression(const std::filesystem::path& directory)
{
    fileIoTestDelayMs_=180;const auto path=directory/"async-project.opendaw";
    auto wait=[&]{const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(fileJob_ && std::chrono::steady_clock::now()<end)juce::MessageManager::getInstance()->runDispatchLoopUntil(5);return !fileJob_;};
    if(!dispatch(control::SaveProject{path}).ok() || !fileJob_ || !wait() || commands_.snapshot().dirty)return false;
    if(!commands_.execute(control::SetTempo{143}).ok())return false;
    if(!dispatch(control::LoadProject{path}).ok())return false;
    // Intervening edits invalidate a late read instead of being overwritten.
    if(!commands_.execute(control::SetTempo{147}).ok() || !wait() || commands_.snapshot().project.tempoBpm!=147)return false;
    if(!dispatch(control::LoadProject{path}).ok() || !wait() || commands_.snapshot().project.tempoBpm==147)return false;
    if(!dispatch(control::LoadProject{directory/"missing.opendaw"}).ok() || !wait())return false;
    if(!dispatch(control::SaveProject{path}).ok())return false;
    fileJob_->cancelled.store(true);if(!wait())return false;
    fileIoTestDelayMs_=0;return true;
}
void MainComponent::refresh(const control::Result& result)
{
    displayedRevision_=commands_.snapshot().revision;
    diagnostics::GuiOperation operation("MAIN_COMPONENT_REFRESH");
    const auto state = commands_.snapshot();
    displayedFilePath_=state.filePath;displayedDirty_=state.dirty;
    if(commands_.keyboardPerformance().enabled && midiInput_ && !midiInput_->routeCurrent() && !commands_.midiRecordingStatus().recording)
        midiInput_->setTrack(commands_.keyboardPerformance().zones.empty()?0:commands_.keyboardPerformance().zones.front().trackId);
    transport_.refresh();
    arranger_.refresh();
    mixer_.refresh();automationView_.refresh();
    pianoRoll_.refresh();patternWorkspace_.refresh();sessionView_.refresh();
    if(masterSelected_)selectMasterChannel();
    menuItemsChanged();resized();
    undo_.setEnabled(state.canUndo);
    redo_.setEnabled(state.canRedo);
    songTitle_.setText("Projekt: " + (state.filePath.empty() && state.project.name=="Untitled"?juce::String("Unbenannt"):juce::String::fromUTF8(state.projectDisplayName().c_str())) + (state.dirty ? " *" : ""),juce::dontSendNotification);
    const auto projectPath=state.filePath.u8string();songTitle_.setTooltip(juce::String::fromUTF8(reinterpret_cast<const char*>(projectPath.c_str())));
    footer_.setColour(l10n::Label::textColourId,result.ok() ? theme::muted : juce::Colour(0xffffa6a6));
    footer_.setText(result.ok()
        ? "OpenDAW " OPENDAW_VERSION "   |   Tracks: " + juce::String(static_cast<int>(state.trackCount)) + "   |   Clips: "
          + juce::String(static_cast<int>(state.clipCount)) + "   |   Noten: "+juce::String(static_cast<int>(state.noteCount))+juce::String::fromUTF8("   |   960 PPQ   |   Audio: Optionen > Audiogeräte")
        : juce::String("Error: ") + l10n::errorText(result),juce::dontSendNotification);
    if(auto status=commands_.importStatus();status && status->phase!=control::ImportPhase::complete)
        footer_.setText(status->message.empty()?juce::String(l10n::errorText(status->result.error)):juce::String::fromUTF8(status->message.c_str()),juce::dontSendNotification);
    if(result.error==control::Error::busy && commands_.midiRecordingStatus().recording)
        footer_.setText(juce::String::fromUTF8("MIDI-Aufnahme aktiv. Vor dieser Aktion Stop drücken."),juce::dontSendNotification);
    if(result.error==control::Error::busy && commands_.audioRecordingStatus().busy)
        footer_.setText(juce::String::fromUTF8("Audioaufnahme aktiv oder WAV wird abgeschlossen. Stop drücken und Clipabschluss abwarten."),juce::dontSendNotification);
    if (onProjectChanged) onProjectChanged();
}
void MainComponent::chooseSaveAs()
{
    if(fileJob_){refresh({control::Error::busy});return;}
    const auto type=commands_.clusterProject()->identity.type;
    if(type==model::ProjectType::cluster){chooseSaveFile(type);return;}
    juce::Component::SafePointer<MainComponent> safe(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withAssociatedComponent(this)
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Speichern unter")
        .withMessage(juce::String::fromUTF8("Projekttyp wählen. Cluster-Projekte werden gemeinsam vom Master gespeichert."))
        .withButton("Single-Host").withButton("Als Cluster-Projekt speichern").withButton(l10n::tr("common.cancel")),
        [safe](int choice){if(safe && (choice==1 || choice==2))safe->chooseSaveFile(choice==1?model::ProjectType::singleHost:model::ProjectType::cluster);else if(safe)safe->saveThenNew_=false;});
}
void MainComponent::chooseSaveFile(model::ProjectType type)
{
    if(type==model::ProjectType::cluster)
    {
        const auto error=aiBridge_.clusterMasterSync().saveClusterProject({},true);
        if(error.isNotEmpty())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Projekt",error);
        return;
    }
    if(type!=commands_.clusterProject()->identity.type)
    {
        saveThenNew_=false;
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Speicherung",juce::String::fromUTF8("Eine vollständige gemeinsame Speicherung ist noch nicht verfügbar. Es wurde keine Datei als Cluster-Projekt gespeichert."));return;
    }
    chooser_.reset();const auto current=commands_.snapshot().filePath;
    const auto initial=current.empty()?juce::File::getCurrentWorkingDirectory().getChildFile(model::projectFileName(type))
        :juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(current.u8string().c_str())));
    chooser_=std::make_unique<juce::FileChooser>(l10n::tr("file.save_dialog"),initial,"*.opendaw");
    juce::Component::SafePointer<MainComponent> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [safe](const juce::FileChooser& chooser)
        {
            if(!safe)return;auto file=chooser.getResult();if(file==juce::File()){safe->saveThenNew_=false;return;}
            if(file.getFileExtension().isEmpty())file=file.withFileExtension("opendaw");
            if(!safe->dispatch(control::SaveProject{std::filesystem::u8path(file.getFullPathName().toStdString())}).ok())safe->saveThenNew_=false;
        });
}
void MainComponent::chooseSave()
{
    if(commands_.clusterProject()->identity.type==model::ProjectType::cluster)
    {
        const auto error=aiBridge_.clusterMasterSync().saveClusterProject();
        if(error.isNotEmpty())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Projekt",error);return;
    }
    const auto path = commands_.snapshot().filePath;
    if (path.empty()) saveAs_.onClick();
    else if(!dispatch(control::SaveProject{path}).ok())saveThenNew_=false;
}
void MainComponent::chooseLoad()
{
    if(!bool(aiBridge_.clusterMasterSync().status()["projectLifecycle"]["worker"])){chooseLocalLoad();return;}
    juce::Component::SafePointer<MainComponent> safe(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withAssociatedComponent(this).withIconType(juce::MessageBoxIconType::QuestionIcon)
        .withTitle(juce::String::fromUTF8("Song öffnen")).withMessage(juce::String::fromUTF8("Eine lokale Datei öffnen oder die zentrale Cluster-Datei auf dem Master auswählen."))
        .withButton("Lokale Datei").withButton("Cluster-Datei auf dem Master").withButton(l10n::tr("common.cancel")),
        [safe](int choice)
        {
            if(!safe)return;if(choice==1)safe->chooseLocalLoad();
            if(choice==2){const auto error=safe->aiBridge_.clusterMasterSync().openClusterProject();if(error.isNotEmpty())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Projekt",error);}
        });
}
void MainComponent::chooseLocalLoad()
{
    juce::Component::SafePointer<MainComponent> closing(this);if(resolveStyleEditorClose([closing]{if(closing)closing->chooseLocalLoad();}))return;
    if (commands_.snapshot().dirty)
    {
        juce::Component::SafePointer<MainComponent> safe(this);
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon)
            .withTitle("Open another song?").withMessage("The current song has unsaved changes.")
            .withButton("Discard and open").withButton("Cancel"),
            [safe](int result) { if (safe && result == 1) safe->chooseLoadFile(); });
        return;
    }
    chooseLoadFile();
}
void MainComponent::chooseLoadFile()
{
    chooser_ = std::make_unique<juce::FileChooser>(l10n::tr("file.open_dialog"),juce::File::getCurrentWorkingDirectory(),"*.opendaw");
    juce::Component::SafePointer<MainComponent> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& chooser)
        {
            if (!safe || chooser.getResult() == juce::File()) return;
            safe->dispatch(control::LoadProject{std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString())});
        });
}
bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    if(remoteView_)return remoteView_->keyPressed(key);
    if(auto* dj=commands_.djIfCreated();dj && dj->active())return false;
    if(showAutomation_ && automationView_.hasKeyboardFocus(true) && automationView_.keyPressed(key))return true;
    if(pianoActive_ && !masterSelected_ && pianoRoll_.hasKeyboardFocus(true) && pianoRoll_.keyPressed(key))return true;
    if(!pianoActive_ && !masterSelected_ && workspace_==control::Workspace::classic && arranger_.keyPressed(key))return true;
    if(key.getKeyCode()==juce::KeyPress::spaceKey && !key.getModifiers().isAnyModifierKeyDown())
    {
        const auto playing=commands_.snapshot().playing || commands_.midiRecordingStatus().recording || commands_.audioRecordingStatus().busy;
        dispatch(playing?control::Command{control::Stop{}}:control::Command{control::Play{}});
        return true;
    }
    const auto command = key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown();
    const auto letter = juce::CharacterFunctions::toLowerCase(static_cast<juce::juce_wchar>(key.getKeyCode()));
    if (command && letter == 'z') { dispatch(key.getModifiers().isShiftDown() ? control::Command(control::Redo{}) : control::Command(control::Undo{})); return true; }
    if (command && letter == 'y') { dispatch(control::Redo{}); return true; }
    if (command && letter == 's') { chooseSave(); return true; }
    if (command && letter == 'o') { chooseLoad(); return true; }
    if (command && letter == 'n') { chooseNewSong(); return true; }
    if (command && letter == 'd' && !masterSelected_ && !pianoActive_ && workspace_==control::Workspace::classic) { arranger_.copySelectedClip(); return true; }
    if (key.getKeyCode() == juce::KeyPress::deleteKey || key.getKeyCode() == juce::KeyPress::backspaceKey)
    { if(!masterSelected_ && workspace_==control::Workspace::classic && !pianoActive_)arranger_.deleteSelection(); return true; }
    return false;
}
void MainComponent::refreshDspIndicator()
{
    const auto now=engine::AudioEngine::transportMicroseconds();
    if (now<nextDspIndicatorUs_)
        return;
    nextDspIndicatorUs_=now+200000;
    const auto callbacks=commands_.deviceCallbackStats();
    const auto dsp=commands_.dspMonitorSnapshot();
    const auto engineState=commands_.engineTelemetry();
    const auto load=engineState.prepared && callbacks.budgetUs ? double(callbacks.lastUs)/double(callbacks.budgetUs) : 0.;
    const auto fault=engineState.fault;
    const bool critical=(fault!=engine::RenderFault::none && fault!=engine::RenderFault::dspDeadline) ||
        dsp.status.change==engine::DspChangeState::awaitingWorker || dsp.status.change==engine::DspChangeState::poolUnavailable ||
        dsp.status.change==engine::DspChangeState::suspended;
    const bool late=callbacks.deadlineMisses>dspIndicatorDeviceMisses_ ||
        (dsp.poolId==dspIndicatorPool_ && dsp.deadlineMisses>dspIndicatorMisses_);
    const auto state=critical?"dsp.health.critical":late?"dsp.health.deadline":
        load>=.8?"dsp.health.high":"dsp.health.normal";
    dspIndicatorPool_=dsp.poolId;
    dspIndicatorMisses_=dsp.deadlineMisses;
    dspIndicatorDeviceMisses_=callbacks.deadlineMisses;
    const auto text=l10n::tr("dsp.indicator",{{"mode",dspModeName(dsp.status.appliedMode)},
        {"workers",juce::String(dsp.status.effectiveWorkers)},
        {"load",engineState.prepared && callbacks.budgetUs?juce::String(load*100.,0)+" %":juce::String::fromUTF8("—")},
        {"state",l10n::tr(state).render()}});
    if (dspIndicator_.getButtonText()!=text.render())
        dspIndicator_.setButtonText(text);
    const auto ink=critical?juce::Colour(0xff802f46):late?juce::Colour(0xff855524):
        load>=.8?juce::Colour(0xff655525):juce::Colour(0xff20574f);
    dspIndicator_.setColour(juce::TextButton::buttonColourId,ink);
    dspIndicator_.setColour(juce::TextButton::textColourOffId,ink.contrasting());
}

void MainComponent::paint(juce::Graphics& g) { g.fillAll(theme::background); }
void MainComponent::resized()
{
    auto area = getLocalBounds();
    menuBar_.setBounds(area.removeFromTop(26));
    auto navigation=area.removeFromTop(32).reduced(8,2);clusterNavigate_.setBounds(navigation.removeFromLeft(85).reduced(2,0));homeNavigate_.setBounds(navigation.removeFromLeft(75).reduced(2,0));pluginNavigate_.setBounds(navigation.removeFromRight(145).reduced(2,0));instrumentNavigate_.setBounds(navigation.removeFromRight(175).reduced(2,0));hostContext_.setBounds(navigation);
    if(remoteView_)
    {
        for(auto* c:std::initializer_list<juce::Component*>{&transport_,&load_,&save_,&saveAs_,&undo_,&redo_,&songTitle_,&keyboardMode_,&dawView_,&footer_,&dspIndicator_,&hints_,&mixer_,&mixerResize_,&automationResize_,&automationView_,&arranger_,&pianoRoll_,&patternWorkspace_,&sessionView_,keyboardView_.get(),keyboardArrangerView_.get(),&pluginProgress_})if(c)c->setVisible(false);
        if(djView_)djView_->setVisible(false);
        if(managedMcp_)layoutManagedMcp(area.removeFromBottom(28),false);
        if(clusterTransfers_.isVisible())clusterTransfers_.setBounds(area.removeFromBottom(60).reduced(10,2));
        menuBar_.setEnabled(true);remoteView_->setBounds(area);remoteView_->toFront(false);return;
    }
    const bool dj=commands_.djIfCreated() && commands_.djIfCreated()->active();
    for(auto* c:std::initializer_list<juce::Component*>{&transport_,&load_,&save_,&saveAs_,&undo_,&redo_,&songTitle_,&keyboardMode_,&dawView_,&footer_,&dspIndicator_,&hints_})c->setVisible(!dj);
    if(djView_)djView_->setVisible(dj);
    if(dj && djView_)
    {
        for(auto* c:std::initializer_list<juce::Component*>{&mixer_,&mixerResize_,&automationResize_,&automationView_,&arranger_,&pianoRoll_,&patternWorkspace_,&sessionView_,keyboardView_.get(),keyboardArrangerView_.get(),&pluginProgress_})c->setVisible(false);
        if(managedMcp_)layoutManagedMcp(area.removeFromBottom(28),false);
        djView_->setBounds(area);return;
    }
    transport_.setBounds(area.removeFromTop(104));
    auto tools = area.removeFromTop(36).reduced(8,3);
    for (auto* button : {&load_, &save_, &saveAs_, &undo_, &redo_}) button->setBounds(tools.removeFromLeft(80).reduced(2,0));
    keyboardMode_.setBounds(tools.removeFromRight(130));dawView_.setBounds(tools.removeFromRight(std::min(180,tools.getWidth())).reduced(2,0));songTitle_.setBounds(tools);
    layoutManagedMcp(area.removeFromBottom(28),true);
    hints_.setBounds(area.removeFromBottom(22).reduced(10,0));
    if(pluginProgress_.isVisible())pluginProgress_.setBounds(area.removeFromBottom(68).reduced(10,2));
    if(clusterTransfers_.isVisible())clusterTransfers_.setBounds(area.removeFromBottom(60).reduced(10,2));
    area.reduce(8,8);
    const bool keyboard=commands_.keyboardPerformance().enabled,keyboardArranger=commands_.arrangerSettings().enabled;dawView_.setVisible(!keyboard);keyboardView_->setVisible(keyboard&&!keyboardArranger);keyboardArrangerView_->setVisible(keyboardArranger);
    if(keyboard)
    {
        for(auto* c:std::initializer_list<juce::Component*>{&mixer_,&mixerResize_,&automationResize_,&automationView_,&arranger_,&pianoRoll_,&patternWorkspace_,&sessionView_})c->setVisible(false);
        if(keyboardArranger)keyboardArrangerView_->setBounds(area);else keyboardView_->setBounds(area);return;
    }
    const auto layout=effectiveMixerLayout();const auto& prefs=commands_.dawViewPreferences();
    const bool mixerOnly=prefs.overrideLayout && prefs.view==control::DawView::mixer;
    dawView_.setVisible(!keyboard);dawView_.setSelectedId(mixerOnly?2:layout.visible?3:1,juce::dontSendNotification);
    if(mixerOnly)
    {
        for(auto* c:std::initializer_list<juce::Component*>{&mixerResize_,&arranger_,&pianoRoll_,&patternWorkspace_,&sessionView_})c->setVisible(false);
        automationView_.setVisible(showAutomation_);automationResize_.setVisible(showAutomation_);
        const auto dockLayout=AutomationDockLayout::arrange(area,showAutomation_,true,automationHeight_,area.getHeight(),0,false);
        automationView_.setBounds(dockLayout.automation);automationResize_.setBounds(dockLayout.automationGrip);
        automationView_.bindTimeline(nullptr);automationView_.setTimelineScale(arranger_.timelineZoom());automationView_.setTimeline(arranger_.viewStartTick());
        mixer_.setVisible(true);mixer_.setBounds(dockLayout.mixer);return;
    }
    automationView_.setVisible(showAutomation_);automationResize_.setVisible(showAutomation_);
    const int minEditor=pianoActive_?std::max(pianoRoll_.minimumEditorHeight(),showAutomation_?270:430):(workspace_==control::Workspace::classic?300:240);
    const auto dockLayout=AutomationDockLayout::arrange(area,showAutomation_,layout.visible,automationHeight_,testingArranger_?100:mixerHeightPreview_.value_or(layout.height),minEditor);
    mixer_.setVisible(layout.visible);mixerResize_.setVisible(layout.visible);
    mixer_.setBounds(dockLayout.mixer);mixerResize_.setBounds(dockLayout.mixerGrip);
    automationView_.setBounds(dockLayout.automation);automationResize_.setBounds(dockLayout.automationGrip);area=dockLayout.editor;
    const bool classic=workspace_==control::Workspace::classic;
    arranger_.setVisible(!pianoActive_ && classic);pianoRoll_.setVisible(pianoActive_);patternWorkspace_.setVisible(!pianoActive_ && !classic && workspace_!=control::Workspace::session);sessionView_.setVisible(!pianoActive_ && workspace_==control::Workspace::session);
    pianoRoll_.setTimelineGutter(pianoActive_ && showAutomation_?184:64);
    automationView_.bindTimeline(pianoActive_?&pianoRoll_.timeline():nullptr);
    if(!pianoActive_){automationView_.setTimelineScale(arranger_.timelineZoom());automationView_.setTimeline(arranger_.viewStartTick());}
    if(pianoActive_)pianoRoll_.setBounds(area);else if(classic)arranger_.setBounds(area);else if(workspace_==control::Workspace::session)sessionView_.setBounds(area);else patternWorkspace_.setBounds(area);
}
bool MainComponent::hasValidLayout() const noexcept
{
    if(auto* dj=commands_.djIfCreated();dj && dj->active())return djView_ && djView_->isVisible() && getLocalBounds().contains(djView_->getBounds()) && djView_->layoutValid();
    for (const auto* component : std::initializer_list<const juce::Component*>
         {&menuBar_,&transport_,&mixer_,&footer_,&load_,&save_,&saveAs_,&undo_,&redo_,&hints_})
        if (component!=&mixer_ || component->isVisible())
            if (!component->isVisible() || component->getBounds().isEmpty() || !getLocalBounds().contains(component->getBounds())) return false;
    if(commands_.arrangerSettings().enabled)return keyboardArrangerView_->isVisible()&&!keyboardArrangerView_->getBounds().isEmpty()&&getLocalBounds().contains(keyboardArrangerView_->getBounds());
    if(commands_.keyboardPerformance().enabled)return keyboardView_->isVisible() && !keyboardView_->getBounds().isEmpty() && getLocalBounds().contains(keyboardView_->getBounds());
    if(commands_.dawViewPreferences().overrideLayout && commands_.dawViewPreferences().view==control::DawView::mixer)return mixer_.isVisible() && !mixer_.getBounds().isEmpty() && !arranger_.isVisible() && !pianoRoll_.isVisible() && (!showAutomation_ || (automationView_.isVisible() && !automationView_.getBounds().isEmpty() && !automationView_.getBounds().intersects(mixer_.getBounds())));
    const juce::Component& editor=pianoActive_ ? static_cast<const juce::Component&>(pianoRoll_) : (workspace_==control::Workspace::classic?static_cast<const juce::Component&>(arranger_):(workspace_==control::Workspace::session?static_cast<const juce::Component&>(sessionView_):static_cast<const juce::Component&>(patternWorkspace_)));
    if(!editor.isVisible() || editor.getBounds().isEmpty() || !getLocalBounds().contains(editor.getBounds()))return false;
    return !mixer_.isVisible() || !editor.getBounds().intersects(mixer_.getBounds());
}
bool MainComponent::runInteractionSmokeTest()
{
    const auto failed=[](int line){std::cerr<<"MAIN_SMOKE_ASSERT line="<<line<<std::endl;return false;};
    testingArranger_=true;resized();
    if (!arranger_.runInteractionSmokeTest()) return failed(__LINE__);
    const auto tempo = commands_.snapshot().project.tempoBpm;
    if (!dispatch(control::SetTempo{133.0}).ok()) return failed(__LINE__);
    if (!dispatch(control::Undo{}).ok() || commands_.snapshot().project.tempoBpm != tempo) return failed(__LINE__);
    if (!dispatch(control::Redo{}).ok() || commands_.snapshot().project.tempoBpm != 133.0) return failed(__LINE__);
    if (!keyPressed(juce::KeyPress('Z',juce::ModifierKeys::ctrlModifier,0)) || commands_.snapshot().project.tempoBpm != tempo) return failed(__LINE__);
    return keyPressed(juce::KeyPress('Y',juce::ModifierKeys::ctrlModifier,0)) && commands_.snapshot().project.tempoBpm == 133.0;
}
void MainComponent::openPiano(model::ObjectId id)
{
    if(!pianoRoll_.openClip(id))return;
    if(commands_.dawViewPreferences().overrideLayout && commands_.dawViewPreferences().view==control::DawView::mixer)setDawView(control::DawView::combined);
    pianoRoll_.setReturnLabel(workspace_==control::Workspace::classic?"Arranger":juce::String::fromUTF8("Zurück"));pianoActive_=true;masterSelected_=false;resized();menuItemsChanged();pianoRoll_.grabKeyboardFocus();
    hints_.setText(u8"Piano Roll: Zeichnen/Ziehen | Ctrl-Klick: Mehrfachauswahl | Shift-Ziehen: Rahmen | Lineal: Einfügecursor | Q: Quantisieren",juce::dontSendNotification);
}
bool MainComponent::setWorkspace(control::Workspace value,bool persist)
{
    if(value!=control::Workspace::classic && value!=control::Workspace::pattern && value!=control::Workspace::groups && value!=control::Workspace::session)return false;
    workspace_=value;pianoActive_=false;masterSelected_=false;patternWorkspace_.setGroupsMode(value==control::Workspace::groups);
    resized();menuItemsChanged();
    if(persist){const auto result=control::writeWorkspacePreference(workspacePreference_,value,commands_.middleCOctave(),automationHeight_);if(!result.ok()){footer_.setText("Arbeitsbereich aktiv; Benutzereinstellung konnte nicht gespeichert werden",juce::dontSendNotification);return false;}}
    return true;
}
void MainComponent::saveViewPreference()
{
    masterDock_.height=automationHeight_;masterDock_.save();
    const auto result=control::writeWorkspacePreference(workspacePreference_,workspace_,commands_.middleCOctave(),automationHeight_);
    if(!result.ok())footer_.setText(juce::String::fromUTF8("Lane-Höhe konnte nicht gespeichert werden"),juce::dontSendNotification);
}
std::filesystem::path MainComponent::dawViewPreferencePath() const
{return workspacePreference_.empty()?std::filesystem::path{}:workspacePreference_.parent_path()/"daw-view.pref";}
model::MixerLayout MainComponent::effectiveMixerLayout() const
{
    const auto& p=commands_.dawViewPreferences();if(!p.overrideLayout)return commands_.mixerLayout();
    return {p.view!=control::DawView::arranger,p.expanded,p.mixerHeight};
}
control::DawViewPreferences MainComponent::editableViewPreferences() const
{
    auto p=commands_.dawViewPreferences();if(!p.overrideLayout){const auto layout=commands_.mixerLayout();p.view=layout.visible?control::DawView::combined:control::DawView::arranger;p.expanded=layout.expanded;p.mixerHeight=layout.height;p.overrideLayout=true;}return p;
}
void MainComponent::applyViewPreferences(const control::DawViewPreferences& p,bool persist)
{
    if(!commands_.setDawViewPreferences(p))return;displayedViewGeneration_=commands_.viewGeneration();
    mixer_.setUiLayout(p.overrideLayout?std::optional<model::MixerLayout>{effectiveMixerLayout()}:std::nullopt,p.channelWidth,p.mixerScroll);
    pianoRoll_.applyViewPreferences();
    resized();menuItemsChanged();if(persist){dawViewSavePending_=true;dawViewSaveAfter_=juce::Time::getMillisecondCounterHiRes()+600;}
}
void MainComponent::flushDawViewPreference()
{
    if(!dawViewSavePending_)return;dawViewSavePending_=false;const auto r=control::writeDawViewPreferences(dawViewPreferencePath(),commands_.dawViewPreferences());if(!r.ok())footer_.setText(l10n::tr("view.save_failed"),juce::dontSendNotification);
}
void MainComponent::setDawView(control::DawView view)
{auto p=editableViewPreferences();p.view=view;applyViewPreferences(p);}
void MainComponent::setKeyboardArrangerMode()
{
    if(commands_.djIfCreated() && commands_.djIfCreated()->active())setDjMode(false);
    if(commands_.arrangerSettings().style.id.empty())
    {
        const auto styles=commands_.arrangerStyles();auto selected=std::find_if(styles.begin(),styles.end(),[](const auto& s){return s.id=="pop";});
        if(selected==styles.end()){footer_.setText(juce::String::fromUTF8("Kein gültiger Style im Styleverzeichnis."),juce::dontSendNotification);return;}dispatch(control::LoadArrangerStyle{selected->path});
    }
    else {auto settings=commands_.arrangerSettings();settings.enabled=true;dispatch(control::ArrangerEdit{settings});}
    resized();
}
void MainComponent::setKeyboardMode(bool enabled)
{
    if(commands_.djIfCreated() && commands_.djIfCreated()->active())setDjMode(false);
    control::KeyboardCommand c;c.action=control::KeyboardCommand::Action::mode;c.enabled=enabled;
    const auto result=dispatch(c);if(result.ok()){commands_.panicLiveMidi();if(enabled && !commands_.keyboardPerformance().zones.empty())midiInput_->setTrack(commands_.keyboardPerformance().zones.front().trackId);}resized();
}
bool MainComponent::setDjMode(bool enabled)
{
    if(!commands_.setDjMode(enabled)){footer_.setText(l10n::tr("dj.stop_recording_first"),juce::dontSendNotification);return false;}
    if(enabled)
    {
        auto& engine=commands_.dj();
        if(!djView_){djView_=std::make_unique<DjView>(engine,&commands_,workspacePreference_.empty()?std::filesystem::path{}:workspacePreference_.parent_path()/"dj-layout.pref");addChildComponent(*djView_);djView_->onDaw=[this]{setDjMode(false);setKeyboardMode(false);};djView_->onKeyboard=[this]{if(setDjMode(false))setKeyboardMode(true);};djView_->onAudioSettings=[this]{if(settingsWindow_){settingsWindow_->toFront(true);return;}juce::DialogWindow::LaunchOptions options;options.dialogTitle=l10n::tr("window.audio");options.useNativeTitleBar=true;options.resizable=true;options.content.setOwned(new AudioSettings(commands_));settingsWindow_=options.launchAsync();
            if(settingsWindow_)settingsWindow_->setResizeLimits(556,430,2000,1600);};}
        engine.setActive(true);
    }
    else if(auto* engine=commands_.djIfCreated())engine->setActive(false);
    refresh();return true;
}
void MainComponent::showMcpAutomationForTest(model::ObjectId track,bool plugin)
{
    arranger_.refresh();const auto clips=commands_.clips(track);if(!clips.items.empty())openPiano(clips.items.front().id);showChannelAutomation(track);
    automationTestView_=track && !pianoActive_?arranger_.automationEditorForTest(track):&automationView_;
    if(automationTestView_)automationTestView_->showMcpPluginForTest(plugin);
}
void MainComponent::showArranger()
{
    pianoActive_=false;if(showAutomation_)automationView_.configureInline(0,{true,true,false},false);resized();menuItemsChanged();
    hints_.setText("Double-click: MIDI clip / Piano Roll | Drag: move | Ctrl-drag: copy | Audio edges: trim | Snap: beat",juce::dontSendNotification);
}
bool MainComponent::runPianoSmokeTest()
{
    const auto track=dispatch(control::AddTrack{model::TrackKind::midi,"Piano test"});
    if(!track.ok())return false;
    const auto clip=dispatch(control::AddMidiClip{track.id,{1,1,0},15360,"Four bars"});
    if(!clip.ok() || !arranger_.runOpenClipSmokeTest() || !pianoActive_ || pianoRoll_.clipId()!=clip.id)return false;
    if(!pianoRoll_.runInteractionSmokeTest())return false;
    menuItemSelected(selectAllNotes,5);if(!pianoRoll_.hasSelection() || !menuEnabled(copyNotes))return false;
    menuItemSelected(deleteNotes,5);if(commands_.snapshot().noteCount!=0)return false;
    menuItemSelected(undoEdit,1);if(commands_.snapshot().noteCount!=4)return false;
    return commands_.snapshot().master.arrangerVisible && commands_.snapshot().trackCount==1 && hasValidLayout();
}
bool MainComponent::runControllerSmokeTest()
{
    const auto track=dispatch(control::AddTrack{model::TrackKind::midi,"Controller test"});if(!track.ok())return false;
    const auto clip=dispatch(control::AddMidiClip{track.id,{1,1,0},15360,"Controller clip"});if(!clip.ok())return false;
    openPiano(clip.id);return pianoRoll_.runControllerSmokeTest() && hasValidLayout();
}

}

namespace opendaw::ui {
void MainComponent::showStyleEditor(){
#if JUCE_WINDOWS || JUCE_LINUX
    if(styleEditorWindow_){styleEditorWindow_->toFront(true);return;}
    if(!dispatch(control::StyleLibrary{control::StyleLibrary::Action::begin}).ok())return;
    auto* view=new StyleEditorView(commands_);view->onInstrument=keyboardView_->onInstrument;view->onSampler=keyboardView_->onSampler;view->onVst=keyboardView_->onVst;view->onMidiSettings=[this](model::ObjectId track){arranger_.refresh();arranger_.selectTrack(track);menuItemSelected(midiSettingsAction,0);};styleEditorWindow_=new StyleEditorWindow(view);
#endif
}
}

namespace opendaw::ui {
juce::String MainComponent::updateShutdownBlocker() const
{
    if(styleEditorWindow_)return "Close the Style Editor after saving its changes.";
    if(aiBridge_.updateWorkActive())return "Wait for the OpenDAW file or cluster operation to finish.";
    return {};
}

bool MainComponent::resolveStyleEditorClose(std::function<void()> after){
#if JUCE_WINDOWS || JUCE_LINUX
    if(styleEditorWindow_)if(auto* view=dynamic_cast<StyleEditorView*>(styleEditorWindow_->getContentComponent())){juce::Component::SafePointer<MainComponent> safe(this);view->requestClose([safe,after]{if(!safe)return;delete safe->styleEditorWindow_.getComponent();after();});return true;}
#endif
    return false;
}
}
