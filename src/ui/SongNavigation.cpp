#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/MarkerList.h>
#include <opendaw/ui/PluginUtilityWindow.h>
#include <opendaw/control/ProjectFile.h>
#include <chrono>
#include <utility>
namespace opendaw::ui
{
void MainComponent::pollProjectLifecycle()
{
    if(lifecycleDisplayedGeneration_!=commands_.projectGeneration())
    {
        if(lifecycleDisplayedGeneration_)
        {
            delete samplerWindow_.getComponent();delete pluginWindow_.getComponent();delete instrumentWindow_.getComponent();
            pianoRoll_.clearClip();pianoActive_=false;masterSelected_=false;showAutomation_=false;arranger_.selectTrack(0);refresh();
        }
        lifecycleDisplayedGeneration_=commands_.projectGeneration();
    }
    // The physical-host QA endpoint supplies explicit lifecycle decisions through
    // its isolated control plan. Native plugin-window consent stays independent.
    if(externalLifecycleDecisionsForTest_)return;
    const auto state=aiBridge_.clusterLifecycleStatus();
    const auto phase=state["state"].toString(),op=state["operation"].toString(),error=state["error"].toString();
    const auto openOp=state["openOperation"].toString();
    if(bool(state["openFileChoiceRequired"]) && lifecycleOpenDialogOperation_!=openOp)
    {
        lifecycleOpenDialogOperation_=openOp;chooser_=std::make_unique<juce::FileChooser>(l10n::tr("cluster.song.open_master").render(),juce::File::getCurrentWorkingDirectory(),"*.opendaw");
        juce::Component::SafePointer<MainComponent> safe(this);
        chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe,openOp](const juce::FileChooser& chooser)
            {
                if(!safe)return;std::filesystem::path path;if(chooser.getResult()!=juce::File())path=std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString());
                const auto error=safe->aiBridge_.clusterMasterSync().setClusterOpenPath(openOp,std::move(path));
                if(error.isNotEmpty())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Projekt",error);
            });
    }
    if(bool(state["fileChoiceRequired"]) && lifecycleFileDialogOperation_!=op)
    {
        lifecycleFileDialogOperation_=op;const auto current=commands_.snapshot().filePath;const auto stemBytes=current.stem().u8string();const std::string stem(stemBytes.begin(),stemBytes.end());
        const auto initial=current.empty()?juce::File::getCurrentWorkingDirectory().getChildFile(model::projectFileName(model::ProjectType::cluster))
            :juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(current.u8string().c_str()))).getSiblingFile(model::projectFileName(model::ProjectType::cluster,stem));
        chooser_=std::make_unique<juce::FileChooser>("Cluster-Projekt zentral speichern",initial,"*.opendaw");
        juce::Component::SafePointer<MainComponent> safe(this);
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe,op](const juce::FileChooser& chooser)
            {
                if(!safe)return;auto file=chooser.getResult();std::filesystem::path path;
                if(file!=juce::File()){if(file.getFileExtension().isEmpty())file=file.withFileExtension("opendaw");path=std::filesystem::u8path(file.getFullPathName().toStdString());}
                const auto error=safe->aiBridge_.clusterMasterSync().setClusterSavePath(op,std::move(path));
                if(error.isNotEmpty())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Projekt",error);
            });
    }
    if(bool(state["locked"]))footer_.setText("Cluster-Projekt: "+phase+" | "+error,juce::dontSendNotification);
    else if(bool(state["synchronized"]))footer_.setText("Cluster-Projekt synchronisiert | "+state["actual"]["songGeneration"].toString(),juce::dontSendNotification);
    if(error.isNotEmpty() && error!=lifecycleDisplayedError_)
    {
        lifecycleDisplayedError_=error;
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Projekt",error);
    }
    if(!bool(state["decisionRequired"]) || op==lifecycleDialogOperation_)return;
    lifecycleDialogOperation_=op;juce::String affected;
    const auto nodes=state["participantLabels"].isArray()?state["participantLabels"]:state["target"]["participants"];
    if(nodes.isArray())for(const auto& node:*nodes.getArray())affected+="\n - "+node.toString();
    const auto action=state["action"].toString();const auto title=action=="open"?juce::String(l10n::tr("cluster.song.open").render()):action=="close"?juce::String(l10n::tr("cluster.song.close").render()):juce::String("Neuer Cluster-Song");
    const auto message=l10n::tr("cluster.song.unsaved").render()+affected;
    juce::Component::SafePointer<MainComponent> safe(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withAssociatedComponent(this).withIconType(juce::MessageBoxIconType::QuestionIcon)
        .withTitle(title).withMessage(message).withButton("Speichern und fortfahren").withButton(l10n::tr("cluster.song.discard_continue").render()).withButton(l10n::tr("common.cancel")),
        [safe,op,affected](int choice)
        {
            if(!safe)return;
            const auto decide=[safe,op](int selected)
            {
                if(!safe)return;const auto error=safe->aiBridge_.clusterMasterSync().decideNewSong(op,selected);
                if(error.isNotEmpty())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Projekt",error);
            };
            if(choice!=2){decide(choice==1?1:0);return;}
            juce::AlertWindow::showAsync(juce::MessageBoxOptions().withAssociatedComponent(safe.getComponent()).withIconType(juce::MessageBoxIconType::WarningIcon)
                .withTitle(l10n::tr("cluster.song.confirm_discard").render()).withMessage("Die ungespeicherten Projektinhalte dieser Teilnehmer werden verworfen:"+affected)
                .withButton("Verwerfen und gemeinsam wechseln").withButton(l10n::tr("common.cancel")),[decide](int confirmed){decide(confirmed==1?2:0);});
        });
}
void MainComponent::chooseNewSong()
{
    if(fileJob_ || pendingNewChoice_ || saveThenNew_){refresh({control::Error::busy});return;}
    juce::Component::SafePointer<MainComponent> safe(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withAssociatedComponent(this)
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Neuer Song")
        .withMessage("Single-Host erstellt einen lokalen Song. Cluster wechselt gemeinsam auf allen beteiligten Hosts.")
        .withButton("Single-Host").withButton("Cluster").withButton(l10n::tr("common.cancel")),
        [safe](int choice)
        {
            if(!safe)return;
            if(choice==1)safe->chooseLocalNewSong();
            if(choice==2)
            {
                const auto error=safe->aiBridge_.clusterMasterSync().newSong();
                if(error.isNotEmpty())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Song",error);
            }
        });
}
void MainComponent::chooseLocalNewSong()
{
    juce::Component::SafePointer<MainComponent> closing(this);if(resolveStyleEditorClose([closing]{if(closing)closing->chooseLocalNewSong();}))return;
    if(fileJob_ || pendingNewChoice_ || saveThenNew_){refresh({control::Error::busy});return;}
    const auto state=commands_.snapshot();
    if(!state.dirty){resolveNewSong(2,state.revision);return;}
    juce::Component::SafePointer<MainComponent> safe(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withAssociatedComponent(this)
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Neuer Song")
        .withMessage(u8"Der aktuelle Song hat ungespeicherte Änderungen. Vor dem neuen Song speichern? Externe Audiodateien, Samples, Presets und Aufnahmen bleiben erhalten.")
        .withButton(l10n::tr("common.save")).withButton("Verwerfen").withButton(l10n::tr("common.cancel")),
        [safe,revision=state.revision](int choice){if(safe)safe->resolveNewSong(choice,revision);});
}
void MainComponent::resolveNewSong(int choice,std::uint64_t revision)
{
    if(choice!=1 && choice!=2)return; // Cancel leaves content, playback and recording untouched.
    if(commands_.snapshot().revision!=revision || fileJob_){refresh({control::Error::staleRevision});return;}
    pendingNewChoice_=choice;setEnabled(false);
    const auto stopped=dispatch(control::Stop{});
    if(!stopped.ok()){pendingNewChoice_=0;setEnabled(true);refresh(stopped);return;}
    continueNewSong();
}
void MainComponent::continueNewSong()
{
    if(!pendingNewChoice_ || commands_.audioRecordingStatus().busy || commands_.midiRecordingStatus().recording
       || commands_.instrumentPresetBusy() || commands_.samplerPresetLoading())return;
    if(auto status=commands_.importStatus();status && status->phase==control::ImportPhase::queued)return;
    const auto choice=std::exchange(pendingNewChoice_,0);setEnabled(true);
    if(choice==1){saveThenNew_=true;chooseSave();if(!fileJob_ && !chooser_)saveThenNew_=false;}
    else performNewSong();
}
void MainComponent::performNewSong()
{
    const auto result=commands_.execute(control::NewProject{});if(!result.ok()){refresh(result);return;}
    delete samplerWindow_.getComponent();delete pluginWindow_.getComponent();delete instrumentWindow_.getComponent();
    pianoRoll_.clearClip();pianoActive_=false;masterSelected_=false;showAutomation_=false;
    setWorkspace(control::Workspace::classic,false);arranger_.selectTrack(0);refresh();
}
void MainComponent::showMarkers(model::ObjectId selected)
{
    if(!markersWindow_)
    {
        auto panel=std::make_unique<MarkerList>(commands_);panel->onCommand=[this](const control::Command& c){return dispatch(c);};
        markersWindow_=new PluginUtilityWindow("OpenDAW - Songmarker",std::move(panel),*this,true);
        markersWindow_->setResizeLimits(660,300,2400,1600);
    }
    if(markersWindow_){if(auto* panel=dynamic_cast<MarkerList*>(markersWindow_->getContentComponent());panel && selected)panel->select(selected);markersWindow_->toFront(true);}
}
bool MainComponent::runMarkersSmokeTest()
{
    const auto track=commands_.execute(control::AddTrack{model::TrackKind::midi,"Preserve on cancel"}).id;
    const auto before=commands_.snapshot();resolveNewSong(0,before.revision);
    if(commands_.snapshot().revision!=before.revision || commands_.snapshot().trackCount!=1)return false;
    if(!transport_.runMarkerSmokeTest())return false;
    MarkerList list(commands_);if(!list.runSmokeTest())return false;
    refresh();if(!arranger_.runMarkerSmokeTest())return false;
    const auto modals=juce::Component::getNumCurrentlyModalComponents();
    showMarkers();if(!markersWindow_ || !markersWindow_->isVisible() || juce::Component::getNumCurrentlyModalComponents()!=modals)return false;delete markersWindow_.getComponent();
    if(commands_.tracks().items.front().id!=track)return false;
    resolveNewSong(2,commands_.snapshot().revision);
    if(commands_.snapshot().trackCount || !commands_.markers().items.empty() || commands_.timecodeRate()!=25
       || commands_.snapshot().dirty || commands_.snapshot().canUndo || commands_.snapshot().project.name!="Untitled")return false;
    const auto saved=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("OpenDAW-save-before-new",".opendaw",false);
    const auto path=std::filesystem::u8path(saved.getFullPathName().toStdString());
    commands_.execute(control::AddMarker{1234,"Save before New"});
    if(!commands_.execute(control::SaveProject{path}).ok())return false;
    commands_.execute(control::AddMarker{2400,"Unsaved addition"});resolveNewSong(1,commands_.snapshot().revision);
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while((fileJob_ || saveThenNew_ || pendingNewChoice_) && std::chrono::steady_clock::now()<deadline)juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
    model::ProjectState restored;const auto loaded=control::readProjectFile(path,restored);saved.deleteFile();
    if(!loaded.ok() || restored.markers.size()!=2 || !commands_.markers().items.empty() || commands_.snapshot().dirty)return false;
    setSize(1000,800);transport_.refresh();return hasValidLayout();
}
}
