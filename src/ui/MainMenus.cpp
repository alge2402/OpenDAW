#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/MasterTrackView.h>
#include <opendaw/ui/DjView.h>
#include <opendaw/ui/AnalyzerPanel.h>
#include <opendaw/ui/SignalDiagnosisPanel.h>
#include <opendaw/ui/AudioExportPanel.h>
#include <opendaw/ui/SongMetadataPanel.h>
#include <iostream>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/ui/PluginUtilityWindow.h>
#include <opendaw/ui/AudioSettings.h>
#include <opendaw/ui/DspMonitor.h>
#include <opendaw/ui/LanguageSettings.h>
#include <opendaw/ui/AboutDialog.h>
#include <opendaw/ui/SystemDiagnostics.h>
#include <opendaw/ui/UserManual.h>
#include <opendaw/ui/AiSettings.h>
#include <opendaw/ui/ClusterSettings.h>
#include <opendaw/midi/MidiFile.h>

namespace opendaw::ui
{
void MainComponent::showMidiLearn(const control::ControlTarget& target)
{
    const juce::ScopedValueSetter<bool> preserveMusicalRoute(openingMidiLearn_,true);
    menuItemSelected(midiSettingsAction,8);
    if(midiWindow_)if(auto* view=dynamic_cast<MidiSettings*>(midiWindow_->getContentComponent()))view->showMidiLearn(target);
}
juce::StringArray MainComponent::getMenuBarNames()
{
    return l10n::strings({l10n::tr("menu.file"),l10n::tr("menu.edit"),l10n::tr("menu.view"),l10n::tr("menu.tracks"),l10n::tr("menu.clips"),"MIDI","Audio","Plugins",l10n::tr("menu.options"),l10n::tr("menu.help"),l10n::tr("menu.mode"),l10n::tr("menu.tools")});
}
bool MainComponent::menuEnabled(int action) const
{
    // Local presentation actions never execute against the selected owner.
    if(remoteView_)return action==languageSettingsAction || action==aboutApp || action==systemDiagnosticsAction || action==pluginBrowserAction;
    const auto state=commands_.snapshot();
    if(workspace_!=control::Workspace::classic && !pianoActive_ && (action==copyClip || action==deleteClip || action==moveClipLeft || action==moveClipRight || action==shortenClip || action==lengthenClip || action==makeIndependentAction || action==openPianoAction || (action>=4000 && action<4256)))return false;
    if(action>=4000 && action<4256)return !masterSelected_ && arranger_.selectedPatternInstance().has_value() && linkMenuRevision_==state.revision && static_cast<std::size_t>(action-4000)<linkPatternIds_.size();
    switch(action)
    {
        case djModeAction:case languageSettingsAction:case analyzerAction:case signalDiagnosisAction:case styleEditorAction:case soundFontEditorAction:case keyboardArrangerAction:case keyboardPerformanceAction:case keyboardDawAction:return true;
        case pluginBrowserAction:return true; // A controller may use a worker's catalogue without a local plugin backend.
        case dspMonitorAction:case toggleMixer:case compactMixer:case expandedMixer:case showTrackAutomation:case arrangerViewAction:case mixerViewAction:case combinedViewAction:return true;
        case returnArrangerPlayback:return true;
        case stopSessionPlayback:return commands_.engineTelemetry().prepared;
        case instrumentBrowserAction:case workspaceClassic:case workspacePattern:case workspaceGroups:case workspaceSession:return true;
        case makeIndependentAction:return !masterSelected_ && arranger_.selectedPatternInstance().has_value();
        case importMidi:case exportMidi0:case exportMidi1:return true;
        case futureImport:return !masterSelected_ && arranger_.selectedTrackId()!=0 && !arranger_.selectedTrackIsMidi();
        case futureDevices:case midiSettingsAction:case autoStopAtOutAction:case sampleBrowserAction:return true;
        case undoEdit:return state.canUndo;
        case redoEdit:return state.canRedo;
        case renameTrack:case deleteTrack:return !masterSelected_ && arranger_.selectedTrackId()!=0;
        case addClip:return !masterSelected_ && arranger_.selectedTrackIsMidi();
        case deleteClip:return !masterSelected_ && arranger_.hasSelectedClip();
        case copyClip:case moveClipRight:case lengthenClip:return !masterSelected_ && arranger_.hasSelectedClip();
        case moveClipLeft:{auto clip=arranger_.selectedTimelineClipData();return !masterSelected_ && clip && *model::toTicks(clip->position,state.project.timeSignature)>=model::ticksPerBeat(state.project.timeSignature);}
        case shortenClip:{auto clip=arranger_.selectedTimelineClipData();return !masterSelected_ && clip && clip->lengthTicks>model::ticksPerBeat(state.project.timeSignature);}
        case openPianoAction:return (!masterSelected_ && arranger_.selectedClipData().has_value()) || pianoRoll_.hasClip();
        case showArrangerAction:return pianoActive_;
        case copyNotes:case deleteNotes:case transposeNotesUp:case transposeNotesDown:return pianoActive_ && !masterSelected_ && pianoRoll_.hasSelection();
        case pasteNotes:return pianoActive_ && !masterSelected_ && pianoRoll_.hasClip() && pianoRoll_.hasClipboard();
        case selectAllNotes:return pianoActive_ && !masterSelected_ && pianoRoll_.hasClip();
        case quantizeNotes:return pianoActive_ && !masterSelected_ && pianoRoll_.canQuantize();
        case clusterCloseSongAction:return state.project.name.size() && commands_.clusterProject()->identity.type==model::ProjectType::cluster && !commands_.projectLifecycleLocked();
        case futureNew:return !fileJob_ && !pendingNewChoice_ && !saveThenNew_;
        case songMetadataAction:return !fileJob_;
        case audioExportAction:return !fileJob_ && !commands_.midiRecordingStatus().recording && !commands_.audioRecordingStatus().busy;
        case followPlayheadAction:case followMargin48:case followMargin96:case followMargin160:
        case markersAction:case midiInformationAction:case aiSettingsAction:case clusterSettingsAction:return true;
        case openSong:case saveSong:case saveAsSong:case toggleMaster:case addAudio:case addMidi:case 3901:case masterEffects:case aboutApp:case systemDiagnosticsAction:return true;
        default:return false;
    }
}
juce::PopupMenu MainComponent::getMenuForIndex(int index,const juce::String&)
{
    juce::PopupMenu menu;
    if(remoteView_ && index!=7 && index!=8 && index!=9)
    {menu.addItem(1,l10n::tr("remote.readonly"),false);return menu;}
    auto add=[&](int id,const juce::String& text){menu.addItem(id,text,menuEnabled(id));};
    switch(index)
    {
        case 0:
            add(futureNew,l10n::tr("file.new"));add(openSong,l10n::tr("file.open"));add(saveSong,l10n::tr("file.save"));add(saveAsSong,l10n::tr("common.save_as"));add(clusterCloseSongAction,l10n::tr("cluster.song.close").render());menu.addSeparator();add(importMidi,l10n::tr("file.import_midi"));add(exportMidi0,l10n::tr("file.export_midi0"));add(exportMidi1,l10n::tr("file.export_midi1"));menu.addSeparator();add(songMetadataAction,l10n::tr("file.metadata"));add(audioExportAction,l10n::tr("file.export_audio"));break;
        case 1:
            add(undoEdit,l10n::tr("edit.undo"));add(redoEdit,l10n::tr("edit.redo"));menu.addSeparator();
            if(pianoActive_ && !masterSelected_){add(selectAllNotes,l10n::tr("piano.select_shortcut"));add(copyNotes,l10n::tr("piano.copy"));add(pasteNotes,l10n::tr("piano.paste"));add(deleteNotes,l10n::tr("piano.delete"));}
            else{add(copyClip,l10n::tr("clip.copy_shortcut"));add(deleteClip,l10n::tr("clip.delete"));}break;
        case 2:
            menu.addItem(followPlayheadAction,follow_.suspended?juce::String(l10n::tr("view.follow_paused")):juce::String(l10n::tr("view.follow")),true,follow_.active());
            menu.addSeparator();
            menu.addItem(arrangerViewAction,l10n::tr("view.arranger_only"),true,!effectiveMixerLayout().visible);menu.addItem(mixerViewAction,l10n::tr("view.mixer_only"),true,commands_.dawViewPreferences().overrideLayout && commands_.dawViewPreferences().view==control::DawView::mixer);menu.addItem(combinedViewAction,l10n::tr("view.combined"),true,effectiveMixerLayout().visible && commands_.dawViewPreferences().view!=control::DawView::mixer);menu.addSeparator();
            menu.addItem(toggleMixer,l10n::tr("view.mixer"),true,effectiveMixerLayout().visible);menu.addItem(compactMixer,l10n::tr("view.compact"),true,!effectiveMixerLayout().expanded);menu.addItem(expandedMixer,l10n::tr("view.expanded"),true,effectiveMixerLayout().expanded);add(showTrackAutomation,l10n::tr("view.automation"));menu.addSeparator();
        {
            juce::PopupMenu workspaces;workspaces.addItem(workspaceClassic,l10n::tr("view.classic"),true,workspace_==control::Workspace::classic);workspaces.addItem(workspacePattern,"Pattern",true,workspace_==control::Workspace::pattern);workspaces.addItem(workspaceGroups,l10n::tr("view.groups"),true,workspace_==control::Workspace::groups);workspaces.addItem(workspaceSession,l10n::tr("view.session"),true,workspace_==control::Workspace::session);menu.addSubMenu(l10n::tr("view.workspace"),workspaces);menu.addSeparator();add(returnArrangerPlayback,l10n::tr("view.arranger_play"));add(stopSessionPlayback,l10n::tr("view.session_stop"));menu.addSeparator();
            menu.addItem(toggleMaster,l10n::tr("hotfix.automation.master"),true,showAutomation_);
            add(dspMonitorAction,l10n::tr("dsp.monitor"));menu.addSeparator();
            menu.addItem(1100,l10n::tr("view.mixer_visible"),false,true);add(openPianoAction,l10n::tr("view.piano"));add(showArrangerAction,l10n::tr("view.back"));break;
        }
        case 3:
            add(addAudio,l10n::tr("track.add_audio"));add(addMidi,l10n::tr("track.add_midi"));add(3901,l10n::tr("track.add_submix"));menu.addSeparator();
            add(renameTrack,l10n::tr("track.rename"));add(deleteTrack,l10n::tr("track.delete"));break;
        case 4:
            add(addClip,l10n::tr("clip.add"));add(copyClip,l10n::tr("clip.copy"));add(deleteClip,l10n::tr("clip.delete"));menu.addSeparator();
            add(moveClipLeft,l10n::tr("clip.left"));add(moveClipRight,l10n::tr("clip.right"));add(shortenClip,l10n::tr("clip.shorten"));add(lengthenClip,l10n::tr("clip.lengthen"));menu.addSeparator();add(makeIndependentAction,l10n::tr("clip.independent"));
            {
                juce::PopupMenu links;linkPatternIds_.clear();linkMenuRevision_=commands_.snapshot().revision;
                for(std::size_t at=0;;){auto page=commands_.patterns(at,128,linkMenuRevision_);for(const auto& p:page.items){const auto id=4000+static_cast<int>(linkPatternIds_.size());linkPatternIds_.push_back(p.id);links.addItem(id,juce::String::fromUTF8(p.name.c_str()),menuEnabled(id));}if(!page.nextOffset)break;at=*page.nextOffset;}
                menu.addSubMenu(l10n::tr("clip.link"),links,arranger_.selectedPatternInstance().has_value());
            }
            break;
        case 5:add(midiInformationAction,l10n::tr("midi.information"));add(markersAction,l10n::tr("midi.markers"));menu.addSeparator();add(importMidi,l10n::tr("file.import_midi"));add(exportMidi0,l10n::tr("file.export_midi0"));add(exportMidi1,l10n::tr("file.export_midi1"));menu.addSeparator();add(addClip,l10n::tr("clip.add"));add(openPianoAction,l10n::tr("view.piano"));menu.addSeparator();
            add(selectAllNotes,l10n::tr("piano.select_all"));add(quantizeNotes,l10n::tr("piano.quantize"));add(transposeNotesUp,l10n::tr("piano.up"));add(transposeNotesDown,l10n::tr("piano.down"));break;
        case 6:add(futureImport,l10n::tr("audio.import"));add(futureRecord,l10n::tr("audio.record_planned"));break;
        case 7:add(instrumentBrowserAction,l10n::tr("plugins.instruments"));menu.addSeparator();add(masterEffects,l10n::tr("plugins.master_fx"));menu.addSeparator();add(pluginBrowserAction,l10n::tr("plugins.browser"));break;
        case 8:
        {
            juce::PopupMenu languages;
            int id=languageLocaleFirst;
            for(const auto& catalog:l10n::Localization::instance().catalogs())
                languages.addItem(id++,catalog.nativeName,true,catalog.locale==l10n::Localization::instance().language());
            languages.addSeparator();languages.addItem(languageSettingsAction,l10n::tr("menu.language_more"));
            menu.addSubMenu(l10n::tr("menu.language"),languages);menu.addSeparator();
            add(futureDevices,l10n::tr("options.audio"));add(midiSettingsAction,"MIDI...");menu.addSeparator();add(aiSettingsAction,l10n::tr("options.ai"));add(clusterSettingsAction,"Cluster...");
            menu.addItem(autoStopAtOutAction,l10n::tr("transport.auto_stop_at_out"),menuEnabled(autoStopAtOutAction),commands_.autoStopAtOut());
            if(managedMcp_)
            {
                menu.addSeparator();
                juce::Component::SafePointer<MainComponent> safe(this);
                menu.addItem(l10n::tr("managed.title"), [safe]{ if(safe)safe->showManagedMcpSettings(); });
            }
            break;
        }
        case 10:{const bool dj=commands_.djIfCreated() && commands_.djIfCreated()->active();menu.addItem(keyboardDawAction,"DAW",true,!dj&&!commands_.keyboardPerformance().enabled);juce::PopupMenu keyboard;keyboard.addItem(keyboardPerformanceAction,"Performance",true,!dj&&commands_.keyboardPerformance().enabled&&!commands_.arrangerSettings().enabled);keyboard.addItem(keyboardArrangerAction,"Arranger",true,!dj&&commands_.arrangerSettings().enabled);
#if JUCE_WINDOWS || JUCE_LINUX
keyboard.addItem(styleEditorAction,l10n::tr("style.editor"));
#endif
menu.addSubMenu("Keyboard",keyboard);menu.addItem(djModeAction,l10n::tr("dj.mode"),true,commands_.djIfCreated() && commands_.djIfCreated()->active());break;}
        case 11:add(signalDiagnosisAction,l10n::tr("signal.menu"));add(analyzerAction,l10n::tr("analyzer.menu"));menu.addSeparator();add(soundFontEditorAction,l10n::tr("sf.editor_menu"));add(sampleBrowserAction,"Sample Browser");break;
        case 9:menu.addItem(l10n::tr("help.manual"),[]{manual::show();});add(systemDiagnosticsAction,l10n::tr("help.diagnostics"));menu.addSeparator();add(aboutApp,l10n::tr("help.about"));break;
        default:break;
    }
    return menu;
}
void MainComponent::showAiSettings(const juce::String& session)
{
    if (!aiWindow_)
        aiWindow_ = new PluginUtilityWindow(l10n::tr("options.ai"), std::make_unique<AiSettings>(aiBridge_), *this, true);
    if (auto* view = dynamic_cast<AiSettings*>(aiWindow_->getContentComponent()))
        view->selectMcpSession(session);
    aiWindow_->toFront(true);
}

void MainComponent::menuItemSelected(int action,int)
{
    if(action>=languageLocaleFirst && action<languageLocaleFirst+int(l10n::Localization::instance().catalogs().size()))
    {l10n::Localization::instance().setLanguage(l10n::Localization::instance().catalogs()[size_t(action-languageLocaleFirst)].locale);return;}
    // Recheck selection/state when the menu closes, including programmatic invocation.
    if(!menuEnabled(action))return;
    if(action>=4000 && action<4256){if(auto v=arranger_.selectedPatternInstance())dispatch(control::PatternTransaction{{control::LinkPatternInstance{v->id,linkPatternIds_[static_cast<std::size_t>(action-4000)]}}});return;}
    const auto beat=model::ticksPerBeat(commands_.snapshot().project.timeSignature);
    switch(action)
    {
        case languageSettingsAction:
        {
            if(languageWindow_){languageWindow_->toFront(true);break;}
            languageWindow_=new PluginUtilityWindow(l10n::tr("language.settings"),std::make_unique<LanguageSettings>(),*this,true);
            languageWindow_->setResizeLimits(460,400,1200,1400);break;
        }
        case signalDiagnosisAction:{if(signalWindow_){signalWindow_->toFront(true);break;}signalWindow_=new PluginUtilityWindow(l10n::tr("signal.menu"),std::make_unique<SignalDiagnosisPanel>(commands_),*this,true);signalWindow_->setResizeLimits(800,500,2400,1800);break;}
        case analyzerAction:showAnalyzer();break;
        case soundFontEditorAction:showSoundFontEditor();break;
        case sampleBrowserAction:showSampleBrowser();break;
        case styleEditorAction:showStyleEditor();break;
        case keyboardArrangerAction:setKeyboardArrangerMode();break;
        case keyboardDawAction:setKeyboardMode(false);break;
        case djModeAction:setDjMode(true);break;
        case keyboardPerformanceAction:setKeyboardMode(true);break;
        case songMetadataAction:{if(songMetadataWindow_){songMetadataWindow_->toFront(true);break;}auto panel=std::make_unique<SongMetadataPanel>(commands_);songMetadataWindow_=new PluginUtilityWindow(l10n::tr("window.metadata"),std::move(panel),*this,false);break;}
        case audioExportAction:{if(exportWindow_){exportWindow_->toFront(true);break;}auto panel=std::make_unique<AudioExportPanel>(commands_);panel->onMetadataRequested=[this]{menuItemSelected(songMetadataAction,0);};panel->onCoverRequested=[this]{menuItemSelected(songMetadataAction,0);if(songMetadataWindow_)if(auto* metadata=dynamic_cast<SongMetadataPanel*>(songMetadataWindow_->getContentComponent()))metadata->requestCover();};exportWindow_=new PluginUtilityWindow(l10n::tr("window.export"),std::move(panel),*this,false);break;}
        case followPlayheadAction:follow_.click();menuItemsChanged();break;
        case autoStopAtOutAction:dispatch(control::SetAutoStopAtOut{!commands_.autoStopAtOut()});break;
        case followMargin48:case followMargin96:case followMargin160:follow_.rightMarginPixels=action==followMargin48?48:action==followMargin96?96:160;menuItemsChanged();break;
        case aiSettingsAction:showAiSettings();break;
        case clusterSettingsAction:{if(clusterWindow_){clusterWindow_->toFront(true);break;}auto view=std::make_unique<ClusterSettings>(aiBridge_);clusterWindow_=new PluginUtilityWindow(l10n::tr("hotfix.mcp.cluster"),std::move(view),*this,true);break;}
        case midiInformationAction:showMidiInformation();break;
        case midiSettingsAction:
        {
            if(midiWindow_){midiWindow_->toFront(true);break;}
            if(!midiInput_)midiInput_=std::make_unique<MidiInputRouter>(commands_);
            if(arranger_.selectedTrackIsMidi() && !openingMidiLearn_ && !commands_.midiRecordingStatus().recording)midiInput_->setTrack(arranger_.selectedTrackId());
            auto view=std::make_unique<MidiSettings>(commands_,*midiInput_);
            view->onCommand=[this](const control::Command& command){return dispatch(command);};
            view->onDisplayChanged=[this]
            {
                const auto result=control::writeWorkspacePreference(workspacePreference_,workspace_,commands_.middleCOctave(),automationHeight_);
                pianoRoll_.refresh();patternWorkspace_.repaint();
                if(!result.ok())footer_.setText("MIDI-Anzeige aktiv; Einstellung konnte nicht gespeichert werden",juce::dontSendNotification);
            };
            midiWindow_=new PluginUtilityWindow("OpenDAW - MIDI",std::move(view),*this,false,diagnostics::InputWindowRole::midi);break;
        }
        case pluginBrowserAction:
        {
            if(pluginWindow_)
            {
                if(!workspacePreference_.empty())if(auto* browser=dynamic_cast<PluginBrowser*>(pluginWindow_->getContentComponent()))browser->setClusterBridge(aiBridge_,aiBridge_.clusterMasterSync().remoteStatus()["peer"].toString());
                pluginWindow_->setMinimised(false);pluginWindow_->toFront(true);break;
            }
            auto view=std::make_unique<PluginBrowser>(commands_,masterSelected_?0:arranger_.selectedTrackId());
            if(!workspacePreference_.empty())view->setClusterBridge(aiBridge_,aiBridge_.clusterMasterSync().remoteStatus()["peer"].toString());
            view->onCommand=[this](const control::Command& c){return dispatch(c);};
            pluginWindow_=new PluginUtilityWindow(l10n::tr("plugins.browser"),std::move(view),*this,true);break;
        }
        case returnArrangerPlayback:dispatch(control::ReturnToArranger{});break;
        case stopSessionPlayback:dispatch(control::StopSession{});break;
        case dspMonitorAction:showDspMonitor();break;
        case arrangerViewAction:setDawView(control::DawView::arranger);break;
        case mixerViewAction:setDawView(control::DawView::mixer);break;
        case combinedViewAction:setDawView(control::DawView::combined);break;
        case toggleMixer:case compactMixer:case expandedMixer:{auto p=editableViewPreferences();if(action==toggleMixer)p.view=effectiveMixerLayout().visible?control::DawView::arranger:control::DawView::combined;else p.expanded=action==expandedMixer;applyViewPreferences(p);break;}
        case showTrackAutomation:showChannelAutomation(masterSelected_?0:arranger_.selectedTrackId());break;
        case instrumentBrowserAction:showInstrumentBrowser();break;
        case workspaceSession:setWorkspace(control::Workspace::session);break;
        case workspaceClassic:setWorkspace(control::Workspace::classic);break;
        case workspacePattern:setWorkspace(control::Workspace::pattern);break;
        case workspaceGroups:setWorkspace(control::Workspace::groups);break;
        case makeIndependentAction:if(auto v=arranger_.selectedPatternInstance())dispatch(control::PatternTransaction{{control::MakePatternIndependent{v->id}}});break;
        case openSong:load_.onClick();break;
        case saveSong:save_.onClick();break;
        case saveAsSong:saveAs_.onClick();break;
        case undoEdit:undo_.onClick();break;
        case redoEdit:redo_.onClick();break;
        case toggleMaster:toggleMasterAutomation();break;
        case addAudio:arranger_.createTrack(model::TrackKind::audio);break;
        case addMidi:arranger_.createTrack(model::TrackKind::midi);break;
        case 3901:arranger_.createSubmix();break;
        case renameTrack:arranger_.focusTrackName();break;
        case deleteTrack:arranger_.deleteSelectedTrack();break;
        case addClip:arranger_.createSelectedClip();break;
        case copyClip:arranger_.copySelectedClip();break;
        case deleteClip:arranger_.deleteSelection();break;
        case moveClipLeft:arranger_.moveSelectedClipBy(-beat);break;
        case moveClipRight:arranger_.moveSelectedClipBy(beat);break;
        case shortenClip:arranger_.resizeSelectedClipBy(-beat);break;
        case lengthenClip:arranger_.resizeSelectedClipBy(beat);break;
        case openPianoAction:if(auto clip=arranger_.selectedClipData();clip && !masterSelected_)openPiano(arranger_.sequenceForClip(clip->id));else if(pianoRoll_.hasClip())openPiano(pianoRoll_.clipId());break;
        case showArrangerAction:showArranger();break;
        case copyNotes:pianoRoll_.copySelection();break;
        case pasteNotes:pianoRoll_.paste();break;
        case deleteNotes:pianoRoll_.deleteSelection();break;
        case selectAllNotes:pianoRoll_.selectAll();break;
        case quantizeNotes:pianoRoll_.quantizeSelection();break;
        case transposeNotesUp:pianoRoll_.transpose(1);break;
        case transposeNotesDown:pianoRoll_.transpose(-1);break;
        case masterEffects:
            selectMasterChannel();mixer_.showEffects(0);menuItemsChanged();break;
        case importMidi:chooseMidiImport();break;
        case exportMidi0:chooseMidiExport(0);break;
        case exportMidi1:chooseMidiExport(1);break;
        case clusterCloseSongAction:{const auto error=aiBridge_.clusterMasterSync().closeClusterProject();if(error.isNotEmpty())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Projekt",error);break;}
        case futureNew:chooseNewSong();break;
        case markersAction:showMarkers();break;
        case futureImport:chooseImport();break;
        case futureDevices:
        {
            if(settingsWindow_){settingsWindow_->toFront(true);break;}
            juce::DialogWindow::LaunchOptions options;options.dialogTitle=l10n::tr("window.audio");options.useNativeTitleBar=true;options.resizable=true;
            options.content.setOwned(new AudioSettings(commands_));settingsWindow_=options.launchAsync();
            if(settingsWindow_)settingsWindow_->setResizeLimits(556,430,2000,1600);break;
        }
        case systemDiagnosticsAction:
        {
            if(diagnosticsWindow_){diagnosticsWindow_->toFront(true);break;}
            juce::DialogWindow::LaunchOptions options;options.dialogTitle=l10n::tr("window.diagnostics");options.useNativeTitleBar=true;options.resizable=true;
            options.content.setOwned(new SystemDiagnostics(commands_));diagnosticsWindow_=options.launchAsync();break;
        }
        case aboutApp:
        {
            if(aboutWindow_){aboutWindow_->toFront(true);break;}
            auto content=std::make_unique<AboutDialog>();content->onClose=[this]
            {auto window=aboutWindow_;juce::MessageManager::callAsync([window]{if(window)window->closeButtonPressed();});};
            aboutWindow_=new PluginUtilityWindow(l10n::tr("about.title"),std::move(content),*this,true);
            aboutWindow_->setResizeLimits(500,380,1500,1400);break;
        }
        default:break;
    }
}
bool MainComponent::runWorkspaceSmokeTest()
{
    if(!menuEnabled(systemDiagnosticsAction))return false;
    menuItemSelected(systemDiagnosticsAction,9);if(!diagnosticsWindow_ || !diagnosticsWindow_->isVisible())return false;delete diagnosticsWindow_.getComponent();
    const auto names=getMenuBarNames();
    auto textFor=[&](int menuIndex,int id)
    {
        const auto menu=getMenuForIndex(menuIndex,names[menuIndex]);
        for(juce::PopupMenu::MenuItemIterator item(menu);item.next();)if(item.getItem().itemID==id)return item.getItem().text;
        return juce::String{};
    };
    if(textFor(1,undoEdit)!=juce::String::fromUTF8("R\xc3\xbc" "ckg\xc3\xa4ngig  Ctrl+Z")
       || textFor(4,deleteClip)!=juce::String::fromUTF8("Clip l\xc3\xb6schen")
       || textFor(0,openSong)!=juce::String::fromUTF8("\xc3\x96" "ffnen...  Ctrl+O")
       || textFor(0,importMidi)!=juce::String::fromUTF8("MIDI-Datei importieren\xe2\x80\xa6"))return false;
    if(names!=juce::StringArray{"Datei","Bearbeiten","Ansicht","Spuren","Clips","MIDI","Audio","Plugins","Optionen","Hilfe","Modus","Werkzeuge"})return false;
    auto itemEnabled=[&](int menuIndex,int id)
    {
        const auto menu=getMenuForIndex(menuIndex,names[menuIndex]);
        for(juce::PopupMenu::MenuItemIterator item(menu);item.next();)if(item.getItem().itemID==id)return item.getItem().isEnabled;
        return false;
    };
    if(!itemEnabled(11,analyzerAction) || textFor(11,analyzerAction)!="Audio & MIDI Analyzer...")return false;
    if(itemEnabled(1,undoEdit)||!itemEnabled(0,futureNew)||itemEnabled(6,futureImport)||itemEnabled(7,futurePlugin))return false;
    const auto initial=commands_.snapshot().revision;menuItemSelected(futurePlugin,7);
    if(commands_.snapshot().revision!=initial)return false;
    menuItemSelected(toggleMaster,2);if(!showAutomation_ || !automationView_.isVisible() || commands_.snapshot().revision!=initial)return false;
    menuItemSelected(toggleMaster,2);if(showAutomation_ || automationView_.isVisible() || commands_.snapshot().revision!=initial)return false;
    // Legacy project visibility remains serializable and undoable, independently of UI preferences.
    if(!dispatch(control::SetMasterTrackVisible{false}).ok() || commands_.snapshot().master.arrangerVisible)return false;
    menuItemSelected(undoEdit,1);if(!commands_.snapshot().master.arrangerVisible)return false;
    menuItemSelected(addMidi,3);const auto id=arranger_.selectedTrackId();
    if(!id || !itemEnabled(3,deleteTrack)||!itemEnabled(4,addClip))return false;
    menuItemSelected(addClip,4);if(commands_.snapshot().clipCount!=1 || !itemEnabled(4,copyClip))return false;
    menuItemSelected(copyClip,4);if(commands_.snapshot().clipCount!=2)return false;
    menuItemSelected(undoEdit,1);if(commands_.snapshot().clipCount!=1)return false;
    menuItemSelected(redoEdit,1);if(commands_.snapshot().clipCount!=2)return false;
    if(!mixer_.runInteractionSmokeTest(id)){std::cerr<<"Mixer interaction failed\n";return false;}
    MasterTrackView legacyMaster(commands_);legacyMaster.setSize(1200,136);legacyMaster.onSelected=[this]{selectMasterChannel();};legacyMaster.onCommand=[this,&legacyMaster](const control::Command& c){const auto result=dispatch(c);legacyMaster.refresh();return result;};
    if(!legacyMaster.runInteractionSmokeTest()){std::cerr<<"Master interaction failed\n";return false;}
    if(itemEnabled(3,deleteTrack) || arranger_.selectedTrackId()!=0)return false; // Master selection also clears the normal-track buttons.
    menuItemSelected(deleteTrack,3);if(commands_.snapshot().trackCount!=1)return false;
    if(commands_.snapshot().master.effectCount!=1 || commands_.snapshot().master.volume!=1.25 || !hasValidLayout())return false;
    // Exercise the production song import through Arranger/Piano Roll, with
    // independent generated UTF-8 track and file names. No modal dialog here.
    model::ProjectState source;source.name="MIDI UI QA";
    for(int i=0;i<3;++i)
    {
        model::Track t;t.id=source.nextId++;t.name=std::string("Gr\xc3\xbc\xc3\x9f" "e ")+std::to_string(i+1);
        model::MidiClip c;c.id=source.nextId++;c.name=t.name;
        model::MidiNote n;n.id=source.nextId++;n.pitch=60+i;n.channel=i==2?10:i+1;n.lengthTicks=960;c.notes.push_back(n);
        t.clips.push_back(std::move(c));source.tracks.push_back(std::move(t));
    }
    const auto temporary=juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getNonexistentChildFile(u8"OpenDAW-MIDI-Grüße",".midi",false);
    struct RemoveFixture {juce::File file;~RemoveFixture(){file.deleteFile();}} removeFixture{temporary};
    const auto path=std::filesystem::u8path(temporary.getFullPathName().toStdString());
    if(!midi::writeSmf(path,source).ok())return false;
    const auto oldCount=commands_.snapshot().trackCount;
    if(!commands_.execute(control::ImportMidiFile{path}).ok())return false;refresh();
    if(commands_.snapshot().trackCount!=oldCount+3)return false;
    if(!commands_.execute(control::Undo{}).ok() || commands_.snapshot().trackCount!=oldCount)return false;
    if(!commands_.execute(control::Redo{}).ok() || commands_.snapshot().trackCount!=oldCount+3)return false;refresh();
    const auto imported=commands_.tracks().items.back();const auto clip=commands_.clips(imported.id).items.front();
    arranger_.selectClip(clip.id);openPiano(clip.id);
    if(!pianoActive_ || !pianoRoll_.hasClip() || commands_.notes(clip.id).items.front().channel!=10)return false;
    pianoRoll_.selectAll();pianoRoll_.transpose(12);
    if(commands_.notes(clip.id).items.front().pitch!=74)return false;
    showArranger();return hasValidLayout();
}
void MainComponent::showDspMonitor()
{
    if (dspMonitorWindow_)
    {
        dspMonitorWindow_->toFront(true);
        return;
    }
    dspMonitorWindow_=new PluginUtilityWindow(l10n::tr("dsp.monitor"),std::make_unique<DspMonitor>(commands_),*this,true);
    dspMonitorWindow_->setResizeLimits(560,460,2200,1600);
}

bool MainComponent::runViewPreferencesSmokeTest()
{
    const auto before=commands_.snapshot();const auto legacy=commands_.mixerLayout();const auto original=commands_.dawViewPreferences();
    for(auto size:{juce::Point<int>{1000,800},juce::Point<int>{1280,1000},juce::Point<int>{1920,1080}})
    {
        setSize(size.x,size.y);
        for(auto mode:{arrangerViewAction,mixerViewAction,combinedViewAction})
        {
            menuItemSelected(mode,2);if(!hasValidLayout())return false;
            if(mode==arrangerViewAction && mixer_.isVisible())return false;
            if(mode==mixerViewAction){if(arranger_.isVisible() || mixer_.getHeight()<getHeight()/2)return false;showAutomation_=true;resized();if(!hasValidLayout() || !automationView_.isVisible())return false;showAutomation_=false;resized();}
            menuItemSelected(compactMixer,2);menuItemSelected(expandedMixer,2);
        }
        mixerResize_.onBegin();mixerResize_.onResize(30,false);mixerResize_.onResize(30,true);
    }
    flushDawViewPreference();const auto p=commands_.dawViewPreferences();control::DawViewPreferences loaded;
    if(!control::readDawViewPreferences(dawViewPreferencePath(),loaded).ok() || (!dawViewPreferencePath().empty() && loaded!=p))return false;
    const auto after=commands_.snapshot();const bool valid=before.revision==after.revision && before.dirty==after.dirty && before.canUndo==after.canUndo && before.canRedo==after.canRedo && legacy==commands_.mixerLayout();
    applyViewPreferences(original);return valid;
}
}

