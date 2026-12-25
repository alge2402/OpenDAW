#include <opendaw/ui/FontSupport.h>
#include <opendaw/BuildInfo.h>
#include <opendaw/UpdateGate.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/control/SoundFontEditor.h>
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/devices/JuceAudioService.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/plugins/Vst3Host.h>
#include "../plugins/PluginScanner.h"

#include <memory>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <utility>
#include <functional>
#include <opendaw/model/Diagnostics.h>
#include <opendaw/model/InputDiagnostics.h>
#include "AudioProbe.h"
#include "Vst3IntegrationTests.h"
#include "ProjectRestoreTests.h"
#include "AutomationCurveGuiTests.h"
#include "PianoAutomationSyncTests.h"
#include "McpAutomationGuiTests.h"
#include "ClipEditingGuiTests.h"
#include "AnalyzerGuiTests.h"
#include "SignalVst3Tests.h"
#include "TrackFxGuiTests.h"
#include "ClusterGuiTests.h"
#include "ParameterRangeTests.h"
#include "DeviceThreadTests.h"
#include "ScannerStabilityTests.h"
#include "AccessibilityLifetimeTests.h"
#include "PluginLoadStabilityTests.h"
#include "EditorIntegrationTests.h"
#include "PluginProgressTests.h"
#include "InstrumentPresetIntegrationTests.h"
#include "CursorInputTests.h"
#include "MidiPitchIntegrationTests.h"
#include "MidiInputDiagnosticsIntegrationTests.h"
#include "MidiControllerIntegrationTests.h"
#include "SamplerIntegrationTests.h"
#include "SamplerWindowTests.h"
#include "ArrangerAudioUITests.h"
#include "Fm8IntegrationTests.h"
#include "PluginCompatibilityTests.h"
#include "GuiHangTests.h"
#include "LocalizationTests.h"
#include "DjGuiTests.h"
#include "Phase5aGuiTests.h"
#include "Sf2GuiTests.h"
#include "DjVst3Tests.h"
#if JUCE_WINDOWS || JUCE_LINUX
#include "OpenDAWIcon.h"
#endif

namespace opendaw
{
// Resolve preset storage before CommandService is constructed. Its ordinary
// defaults intentionally belong to the normal installation; candidate and
// explicit test profiles must never inherit those writable stores.
juce::String candidateProfileName()
{
    const auto executable=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    const auto adjacent=executable.getChildFile("OpenDAW.candidate-profile");
    const auto resource=executable.getParentDirectory().getChildFile("Resources/OpenDAW.candidate-profile");
    const auto marker=adjacent.existsAsFile()?adjacent:resource;
    if(!marker.existsAsFile() || marker.getSize()>32)return {};
    const auto name=marker.loadFileAsString().trim();
    return name=="OpenDAW-RC1" || name=="OpenDAW-RC2" || name=="OpenDAW-RC3" || name=="OpenDAW-RC4" || name=="OpenDAW-RC5" || name=="OpenDAW-RC5.1" || name=="OpenDAW-RC6"
        ? name : juce::String{};
}
std::filesystem::path startupPresetDirectory(bool sampler)
{
    auto profile=juce::SystemStats::getEnvironmentVariable("OPENDAW_PROFILE_DIRECTORY",{});
    const auto candidate=candidateProfileName();
    if(profile.isEmpty() && candidate.isNotEmpty())
        profile=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile(candidate).getFullPathName();
    if(profile.isNotEmpty() && juce::File::isAbsolutePath(profile) && !profile.startsWith("\\\\") && !profile.startsWith("//"))
        return std::filesystem::u8path(profile.toStdString())/(sampler?"SamplerPresets":"InstrumentPresets");
    return sampler?control::defaultSamplerPresetDirectory():control::defaultInstrumentPresetDirectory();
}
class TestLog final : public juce::Logger
{
public:
    void enable(){previous_=getCurrentLogger();setCurrentLogger(this);enabled_=true;}
    ~TestLog() override{if(enabled_)setCurrentLogger(previous_);}
private:
    void logMessage(const juce::String& message) override
    {juce::Logger::outputDebugString(message);std::cerr<<message<<std::endl;}
    juce::Logger* previous_{};bool enabled_{};
};
TestLog& testLog()
{
    // Construct before test UI providers, so their static leak counters are
    // destroyed while assertion logging is still available to CTest.
    static TestLog logger;
    return logger;
}
class MessageHeartbeat final:private juce::Timer
{
public:
    MessageHeartbeat(){startTimer(100);}
    ~MessageHeartbeat() override{stopTimer();}
    std::function<void()> updateCheck;
private:
    void timerCallback() override
    {
        heartbeat_.pulse();input_.pulse();const auto violations=diagnostics::realtimeViolations();
        if(violations!=lastViolations_){lastViolations_=violations;diagnostics::event(diagnostics::Level::error,"diagnostics","REALTIME_LOG_CALL_REJECTED","count="+std::to_string(violations),"REALTIME_LOG_FORBIDDEN");}
        if(updateCheck && ++updateTicks_==5){updateTicks_=0;updateCheck();}
    }
    std::uint64_t lastViolations_{};
    int updateTicks_{};
    diagnostics::Heartbeat heartbeat_;
    diagnostics::InputMonitor input_;
};
class MainWindow final : public juce::DocumentWindow
{
public:
    explicit MainWindow(control::CommandService& commands,std::filesystem::path preference={})
        : DocumentWindow("OpenDAW " OPENDAW_VERSION " - Unbenannt", juce::Colour(0xff171a20), allButtons), commands_(commands)
    {
        setUsingNativeTitleBar(true);
        auto* content = new ui::MainComponent(commands,std::move(preference));
        content->onProjectChanged = [this]
        {
            const auto state = commands_.snapshot();
            setName("OpenDAW " OPENDAW_VERSION " - " + (state.filePath.empty() && state.project.name=="Untitled"?juce::String("Unbenannt"):juce::String::fromUTF8(state.projectDisplayName().c_str())) + (state.dirty ? " *" : ""));
        };
        content->onProjectChanged();
        setContentOwned(content, true);
#if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu(content);
#endif
        setResizable(true, true);
        setResizeLimits(1000, 800, 7680, 4320);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
        if(auto* peer=getPeer())inputWindow_.set(reinterpret_cast<std::uintptr_t>(peer->getNativeHandle()),diagnostics::InputWindowRole::main);
#if JUCE_WINDOWS || JUCE_LINUX
        int iconBytes=0;
        const auto* iconData=OpenDAWIconData::getNamedResource(OpenDAWIconData::namedResourceList[0],iconBytes);
        const auto icon=juce::ImageFileFormat::loadFrom(iconData,static_cast<std::size_t>(iconBytes))
            .rescaled(256,256,juce::Graphics::highResamplingQuality);
        setIcon(icon);
        if(auto* peer=getPeer())peer->setIcon(icon);
#endif
    }

    ~MainWindow() override
    {
#if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu(nullptr);
#endif
    }

    void requestUpdateClose()
    {
        juce::String reason;
        if(const auto project=commands_.projectSwitchBlocker(true);!project.empty())
            reason=juce::String::fromUTF8(project.c_str());
        else if(commands_.projectLifecycleLocked())
            reason="Wait for the coordinated project operation to finish.";
        else if(commands_.analyzer().status().running)
            reason="Wait for the audio analysis to finish.";
        else if(const auto* editor=commands_.soundFontEditorIfCreated();editor && (editor->status().dirty || editor->status().busy))
            reason="Save the SoundFont project or wait for its current operation to finish.";
        else if(auto* workspace=commands_.djWorkspaceIfCreated();workspace &&
            (workspace->status().dirty || workspace->status().phase==engine::DjJobPhase::running))
            reason="Save the DJ workspace or wait for its current operation to finish.";
        else if(auto* dj=commands_.djIfCreated();dj && dj->recordingStatus().phase!=engine::RecordingPhase::idle
            && dj->recordingStatus().phase!=engine::RecordingPhase::complete)
            reason="Finish the DJ recording.";
        else if(commands_.snapshot().dirty)
            reason="Save the current song.";
        else if(auto* main=dynamic_cast<ui::MainComponent*>(getContentComponent()))
            reason=main->updateShutdownBlocker();

        if(reason.isEmpty()){juce::JUCEApplication::getInstance()->quit();return;}
        if(updateNoticeShown_)return;
        updateNoticeShown_=true;
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::InfoIcon)
            .withTitle("OpenDAW Update").withMessage(reason+" The installer is waiting.").withButton("OK"),[](int){});
    }

    void resetUpdateNotice(){updateNoticeShown_=false;}

    void closeButtonPressed() override
    {
        if(update::pending()){requestUpdateClose();return;}
        if(auto* dj=commands_.djIfCreated()){const auto phase=dj->recordingStatus().phase;if(phase!=engine::RecordingPhase::idle && phase!=engine::RecordingPhase::complete){dj->stopRecording();return;}}
        if(auto* workspace=commands_.djWorkspaceIfCreated())
        {
            const auto state=workspace->status();if(state.phase==engine::DjJobPhase::running){workspace->cancel();return;}
            if(state.dirty && (!discardedDjRevision_ || *discardedDjRevision_!=commands_.dj().dataRevision()))
            {
                juce::Component::SafePointer<MainWindow> safe(this);const auto revision=commands_.dj().dataRevision();
                juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(ui::l10n::tr("dj.session")).withMessage(ui::l10n::tr("dj.close_unsaved")).withButton(ui::l10n::tr("dj.discard_close")).withButton(ui::l10n::tr("common.cancel")),[safe,revision](int result){if(safe && result==1){safe->discardedDjRevision_=revision;safe->closeButtonPressed();}});return;
            }
        }
        if(commands_.audioRecordingStatus().busy){(void)commands_.execute(control::Stop{});return;} // Finish the take before closing; status remains nonmodal.
        if(auto* editor=commands_.soundFontEditorIfCreated())
        {
            const auto state=editor->status();if(state.busy){editor->cancel();return;}
            if(state.dirty && (!discardedSoundFontRevision_ || *discardedSoundFontRevision_!=state.revision))
            {
                juce::Component::SafePointer<MainWindow> safe(this);const auto revision=state.revision;
                juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(ui::l10n::tr("sf.editor")).withMessage(ui::l10n::tr("sf.close_unsaved")).withButton(ui::l10n::tr("sf.discard_close")).withButton(ui::l10n::tr("common.cancel")),[safe,revision](int choice){if(!safe)return;if(choice==1){safe->discardedSoundFontRevision_=revision;safe->closeButtonPressed();}else{safe->discardedSoundFontRevision_.reset();safe->discardedDjRevision_.reset();}});return;
            }
        }
        juce::Component::SafePointer<MainWindow> closing(this);if(auto* main=dynamic_cast<ui::MainComponent*>(getContentComponent()))if(main->resolveStyleEditorClose([closing]{if(closing)closing->closeButtonPressed();}))return;
        if (!commands_.snapshot().dirty) { juce::JUCEApplication::getInstance()->quit(); return; }
        juce::Component::SafePointer<MainWindow> safe(this);
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon)
            .withTitle("Close song?").withMessage("The current song has unsaved changes.")
            .withButton("Discard and close").withButton("Cancel"),
            [safe](int result) { if (safe && result == 1) juce::JUCEApplication::getInstance()->quit();else if(safe){safe->discardedDjRevision_.reset();safe->discardedSoundFontRevision_.reset();} });
    }
private:
    diagnostics::InputWindowRegistration inputWindow_;
    control::CommandService& commands_;
    std::optional<std::uint64_t> discardedDjRevision_;
    bool updateNoticeShown_{};
    std::optional<std::uint64_t> discardedSoundFontRevision_;
};

class Application final : public juce::JUCEApplication, private juce::Timer
{
    void startTestTimer(int delay)
    {
#if JUCE_LINUX
        if(!diagnosticsGuiTest_)
        {
            startupTest_=[this,delay]
            {juce::MessageManager::getInstance()->runDispatchLoopUntil(delay);timerCallback();};
            return;
        }
#endif
        startTimer(delay);
    }
    template<class Callback> void runStartupTest(Callback&& callback)
    {
#if JUCE_LINUX
        // These synchronous test bodies pump a nested message loop. Run them
        // before the outer Linux fd dispatcher owns its callback storage.
        startupTest_=std::forward<Callback>(callback);
#else
        juce::MessageManager::callAsync(std::forward<Callback>(callback));
#endif
    }
public:
    const juce::String getApplicationName() override { return "OpenDAW"; }
    const juce::String getApplicationVersion() override { return OPENDAW_VERSION; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String& commandLine) override
    {
        if(update::pending()){setApplicationReturnValue(75);quit();return;}
#if JUCE_LINUX
        // Destroy the APP_INITIALISE diagnostic scope before entering a test.
        // This also keeps uninstrumented hangs from inheriting a completed
        // startup phase while the test runs outside the outer fd dispatcher.
        struct TestOnExit
        {
            std::function<void()>& pending;
            ~TestOnExit(){while(pending){auto run=std::move(pending);pending={};run();}}
        } testOnExit{startupTest_};
#endif
        if(commandLine.contains("--"))testLog().enable();
        // The packaged portable app keeps writable data beside its executable.
        // Developer builds and all diagnostic test modes retain their existing root.
        const auto executableDirectory=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
        auto runtimeDirectory=
#if JUCE_MAC
            (!commandLine.contains("--") || executableDirectory.getParentDirectory().getChildFile("Resources/OpenDAW.release").existsAsFile())
            ? juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("OpenDAW") :
#endif
            !commandLine.contains("--") && executableDirectory.getChildFile("OpenDAW.portable").existsAsFile()
            ? executableDirectory : juce::File(juce::String(OPENDAW_PROJECT_DIRECTORY));
        // Explicit machine-local profile for isolated candidate GUI sessions.
        // This never reads a profile path from the cluster/MCP transport.
        auto profileOverride=juce::SystemStats::getEnvironmentVariable("OPENDAW_PROFILE_DIRECTORY",{});
        const auto candidateName=candidateProfileName();
        const bool isolatedCandidate=candidateName.isNotEmpty();
        if(isolatedCandidate)
        {
            if(profileOverride.isEmpty())
            {
                const auto directory=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile(candidateName);
                if(directory.createDirectory().failed()){std::cerr<<"Cannot create isolated candidate profile\n";setApplicationReturnValue(1);quit();return;}
                profileOverride=directory.getFullPathName();
            }
            if(juce::SystemStats::getEnvironmentVariable("OPENDAW_AI_PIPE_SUFFIX",{}).isEmpty())
            {
                const auto prefix=candidateName=="OpenDAW-RC6"?"release-candidate-rc6-":
                    candidateName=="OpenDAW-RC5.1"?"release-candidate-rc5-1-":
                    candidateName=="OpenDAW-RC5"?"release-candidate-rc5-":
                    candidateName=="OpenDAW-RC4"?"release-candidate-rc4-":
                    candidateName=="OpenDAW-RC3"?"release-candidate-rc3-":
                    candidateName=="OpenDAW-RC2"?"release-candidate-rc2-":"release-candidate-";
               #if JUCE_WINDOWS
                _putenv_s("OPENDAW_AI_PIPE_SUFFIX",(std::string(prefix)+"windows").c_str());
               #elif JUCE_MAC
                setenv("OPENDAW_AI_PIPE_SUFFIX",(std::string(prefix)+"macos").c_str(),1);
               #else
                setenv("OPENDAW_AI_PIPE_SUFFIX",(std::string(prefix)+"linux").c_str(),1);
               #endif
            }
        }
        if(profileOverride.isNotEmpty())
        {
            if(!juce::File::isAbsolutePath(profileOverride)||profileOverride.startsWith("\\\\")||profileOverride.startsWith("//")||!juce::File(profileOverride).isDirectory())
            {std::cerr<<"OPENDAW_PROFILE_DIRECTORY must name an existing absolute local directory\n";setApplicationReturnValue(1);quit();return;}
            runtimeDirectory=juce::File(profileOverride);
        }
        const auto runtimeRoot=std::filesystem::u8path(runtimeDirectory.getFullPathName().toStdString());
        if(profileOverride.isNotEmpty() || !commandLine.contains("--"))commands_.setExportPreferenceFile(runtimeRoot/"out"/"user-settings"/"audio-export.json");
        // Automated modes never read the user's language. Explicit LAN language
        // QA may persist only in its already validated private profile.
        const auto catalogs=executableDirectory.getChildFile("localization");
        const bool isolatedLanguageQa=profileOverride.isNotEmpty() && commandLine.contains("lan_c38")
            && juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_LANGUAGE_PERSISTENCE",{})=="1";
        const auto languagePreference=commandLine.contains("--") && !isolatedLanguageQa?juce::File{}:
            profileOverride.isNotEmpty()?runtimeDirectory.getChildFile("out/user-settings/language.txt"):
            juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("OpenDAW/language.txt");
        ui::l10n::Localization::instance().initialise(catalogs,languagePreference);
        commands_.setRecordingDirectory(runtimeRoot/"out"/"recordings");
        diagnostics::configure(runtimeRoot/"out"/"diagnostics");
        diagnostics::GuiOperation startup("APP_INITIALISE",0,{},true);
        heartbeat_=std::make_unique<MessageHeartbeat>();
        diagnostics::record("application","STARTED");
        lookAndFeel_.setColour(juce::ResizableWindow::backgroundColourId, juce::Colour(0xff171a20));
        lookAndFeel_.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff292e38));
        juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel_);
        const auto arguments = juce::StringArray::fromTokens(commandLine, true);
        if(arguments.contains("--candidate-profile-probe"))
        {
            const auto text=[](const std::filesystem::path& path){const auto bytes=path.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(bytes.data()),int(bytes.size()));};
            std::cout<<juce::JSON::toString(bridge::object({{"candidate",isolatedCandidate},{"profile",runtimeDirectory.getFullPathName()},
                {"instrument_preset_directory",text(instrumentPresetRoot_)},{"sampler_preset_directory",text(samplerPresetRoot_)},
                {"product_version",build::productVersion},{"development_build",build::developmentBuild},
                {"pipe_suffix",juce::SystemStats::getEnvironmentVariable("OPENDAW_AI_PIPE_SUFFIX",{})}}),true).toStdString()<<std::endl;
            setApplicationReturnValue(isolatedCandidate?0:1);quit();return;
        }
        if(arguments.contains("--midi-audio-vst3-test")){const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runSignalVst3Tests(copy)?0:1);quit();});return;}
        if(arguments.contains("--localization-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runLocalizationTests(copy)?0:1);quit();});return;}
#if JUCE_WINDOWS || JUCE_LINUX
        if(arguments.contains("--dj-vst3-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runDjVst3Tests(copy)?0:1);quit();});return;}
        if(arguments.contains("--dj-gui-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runDjGuiTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--phase5a-gui-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runPhase5aGuiTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--sf2-gui-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runSf2GuiTests(copy)?0:1);quit();});return;}
#endif
        if(arguments.contains("--soundfont-bank-test") || arguments.contains("--default-soundfont-test"))
        {
            const auto copy=arguments;
            runStartupTest([this,copy]
            {
                const bool ok=copy.size()==3 && ui::InstrumentBrowser::runRealBankTest(commands_,engine_,std::filesystem::u8path(copy[1].unquoted().toStdString()),std::filesystem::u8path(copy[2].unquoted().toStdString()),copy.contains("--default-soundfont-test"));
                setApplicationReturnValue(ok?0:1);quit();
            });return;
        }
#if JUCE_WINDOWS || JUCE_LINUX
        if(arguments.contains("--style-editor-test")){arrangerAudioTest_=startStyleEditorTest(arguments,[this](bool ok){setApplicationReturnValue(ok?0:1);quit();});return;}
#endif
        if(arguments.contains("--arranger-audio-test"))
        {arrangerAudioTest_=startArrangerAudioTest(arguments,[this](bool ok){setApplicationReturnValue(ok?0:1);quit();});return;}
        if(arguments.contains("--sampler-window-test"))
        {samplerWindowTest_=startSamplerWindowTest(arguments,[this](bool ok){setApplicationReturnValue(ok?0:1);quit();});return;}
        if(arguments.contains("--sampler-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runSamplerIntegrationTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--midi-controller-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runMidiControllerIntegrationTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--midi-input-diagnostics-test") || arguments.contains("--midi-input-inventory") || arguments.contains("--midi-input-observe"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runMidiInputDiagnosticsIntegrationTests(copy)?0:1);quit();});return;}
        // Diagnostic baseline: real empty main UI, no device service, plugin host,
        // scan, preference restore, audio start, or locally held pattern references.
        if(arguments.contains("--uia-repro-minimal"))
        {
            window_=std::make_unique<MainWindow>(commands_);
            juce::Logger::writeToLog("UIA REPRO READY");
            return;
        }
        if(arguments.contains("--diagnostics-gui-test"))
        {diagnosticsGuiTest_=true;startTestTimer(100);return;}
        if(arguments.contains("--gui-regression-test"))
        {
            const auto copy=arguments;
            runStartupTest([this,copy]{setApplicationReturnValue(runGuiHangTests(copy)?0:1);quit();});return;
        }
        if(arguments.contains("--instrument-preset-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runInstrumentPresetIntegrationTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--pairing-save-native-test")){startPairingSaveNativeTest(arguments,[this](bool ok){setApplicationReturnValue(ok?0:1);quit();});return;}
#if JUCE_LINUX || JUCE_MAC
        if(arguments.contains("--cluster-test")){const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runClusterGuiTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--analyzer-test")){const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runAnalyzerGuiTests(copy)?0:1);quit();});return;}
#endif
#if JUCE_WINDOWS
        if(arguments.contains("--cluster-test")){const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runClusterGuiTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--track-fx-test")){const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runTrackFxGuiTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--analyzer-test")){const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runAnalyzerGuiTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--clip-editing-test")){const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runClipEditingGuiTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--mcp-automation-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runMcpAutomationGuiTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--piano-sync-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runPianoAutomationSyncTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--automation-curves-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runAutomationCurveGuiTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--project-restore-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runProjectRestoreTests(copy,[](control::CommandService& commands,const std::filesystem::path& preference){return std::make_unique<MainWindow>(commands,preference);})?0:1);quit();});return;}
#endif
        if(arguments.contains("--plugin-progress-test"))
        {const auto copy=arguments;runStartupTest([this,copy]{setApplicationReturnValue(runPluginProgressTests(copy)?0:1);quit();});return;}
        if(arguments.contains("--cursor-input-test"))
        {cursorTest_=startCursorInputTest(arguments,[this](bool ok){setApplicationReturnValue(ok?0:1);quit();});return;}
        if(arguments.contains("--keyboard-arranger-ui-test") || arguments.contains("--keyboard-ui-test") || arguments.contains("--midi-recording-ui-test") || arguments.contains("--midi-pitch-ui-test") || arguments.contains("--midi-pitch-vst3-test"))
        {
            const auto copy=arguments;
            runStartupTest([this,copy]{setApplicationReturnValue(runMidiPitchIntegrationTests(copy)?0:1);quit();});return;
        }
        if(arguments.contains("--editor-integration-test"))
        {
            const auto copy=arguments;
            runStartupTest([this,copy]{setApplicationReturnValue(runEditorIntegrationTests(copy)?0:1);quit();});return;
        }
        startup.phase("AUDIO_DEVICE_SERVICE_CREATE_BEGIN");
        devices_=std::make_unique<devices::JuceAudioService>(engine_);commands_.setDeviceController(devices_.get());
        if (profileOverride.isNotEmpty() || !commandLine.contains("--"))
            devices_->setDspPreferenceFile(runtimeDirectory.getChildFile("out/user-settings/dsp.json"));
        startup.phase("AUDIO_DEVICE_SERVICE_CREATE_OK");
        if(arguments.contains("--parameter-range-test"))
        {setApplicationReturnValue(runParameterRangeTests()?0:1);quit();return;}
        if(arguments.contains("--scanner-stability-test"))
        {scannerTest_=true;scannerArguments_=arguments;startTestTimer(10);return;}
        if(arguments.contains("--device-thread-test"))
        {
            deviceTestGroup_=arguments.size()>1?arguments[1]:juce::String{};
            deviceTest_=true;startTestTimer(10);return;
        }
        const auto testing=commandLine.contains("--");
        const auto pluginData=runtimeRoot/"out"/"plugin-data"/(testing?"tests":"user");
        const auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile(
#if JUCE_WINDOWS
            "OpenDAWPluginScanner.exe"
#else
            "OpenDAWPluginScanner"
#endif
        );
        plugins_=std::make_shared<plugins::Vst3Host>(pluginData,std::filesystem::u8path(scanner.getFullPathName().toStdString()));plugins_->connect(&commands_);commands_.setPluginController(plugins_.get());engine_.setPluginFactory(plugins_);
        const auto timeoutFile=runtimeDirectory.getChildFile("out/user-settings/plugin-timeouts.xml");
        if(timeoutFile.existsAsFile() && timeoutFile.getSize()<16384)
        {
            if(auto xml=juce::XmlDocument::parse(timeoutFile);xml && xml->hasTagName("OPENDAW_PLUGIN_TIMEOUTS"))
            {
                plugins_->scanTimeout(std::chrono::milliseconds(xml->getIntAttribute("scan_ms",60000)));
                plugins_->scanParallelism(xml->getIntAttribute("scan_workers",2));
                std::vector<std::string> serial,isolated;
                for(auto* child:xml->getChildIterator())
                {
                    if(child->hasTagName("SERIAL") && serial.size()<64)serial.push_back(child->getStringAttribute("module").toStdString());
                    if(child->hasTagName("ISOLATED") && isolated.size()<64)isolated.push_back(child->getStringAttribute("module").toStdString());
                }
                plugins_->serialScanPlugins(std::move(serial));
                plugins_->isolatedModules(std::move(isolated));
                plugins_->preflightTimeout(std::chrono::milliseconds(xml->getIntAttribute("preflight_ms",60000)));
                plugins_->instanceTimeout(std::chrono::milliseconds(xml->getIntAttribute("load_ms",60000)));
                plugins_->inactivityTimeout(std::chrono::milliseconds(xml->getIntAttribute("inactivity_ms",20000)));
                diagnostics::record("plugin_host","TIMEOUT_CONFIGURATION_LOADED");
            }
        }
        // Existing sample-exact QA integration retains its one-frame contract;
        // the compatibility probe exercises the normal 32-frame host path.
        if(testing && !arguments.contains("--plugin-compatibility-test"))plugins_->processingBlockSize(1);
        std::filesystem::path preference;
        if(!testing){const auto user=juce::String::toHexString(juce::SystemStats::getLogonName().hashCode64()).toStdString();preference=runtimeRoot/"out"/"user-settings"/(user+".workspace");}
        // The workspace smoke test exercises persistence. Construct its bridge
        // with the same isolated settings directory as its view from the start.
        if(testing && arguments.contains("--pattern-smoke-test"))preference=std::filesystem::current_path()/"workspace-ui.preference";
        startup.phase("MAIN_WINDOW_CREATE_BEGIN");
        if(!testing)
        {
            std::filesystem::path firstFont;
           #if JUCE_WINDOWS
            firstFont=std::filesystem::u8path(juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads/FluidR3_GM2-2.SF2").getFullPathName().toStdString());
           #endif
            if(!commands_.configureDefaultSoundFont(preference.parent_path()/(preference.stem().wstring()+L".soundfont"),firstFont))diagnostics::record("soundfont","DEFAULT_FONT_SETTINGS_FAILED");
        }
        const auto bundledStyles=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory().getChildFile("styles");
        if(bundledStyles.isDirectory())commands_.setArrangerStyleDirectory(std::filesystem::u8path(bundledStyles.getFullPathName().toStdString()));
        window_ = std::make_unique<MainWindow>(commands_,preference);
        if(!testing)heartbeat_->updateCheck=[this]
        {
            if(!window_)return;
            if(update::pending())window_->requestUpdateClose();
            else window_->resetUpdateNotice();
        };
        startup.phase("MAIN_WINDOW_CREATE_OK");
        if(arguments[0]=="--update-shutdown-test")
        {
            const auto mode=arguments[1];
            const auto profile=juce::File(profileOverride);
            if(arguments.size()!=2 || profileOverride.isEmpty() || !profile.isDirectory()
                || (mode!="saved" && mode!="song" && mode!="soundfont"))
            {setApplicationReturnValue(2);quit();return;}
            const auto path=[&](const char* name){return std::filesystem::u8path(profile.getChildFile(name).getFullPathName().toStdString());};
            const auto seeded=mode=="soundfont"
                ? commands_.soundFontEditor().edit(control::SfSetMetadata{"Update QA","",""}).ok()
                : commands_.execute(control::AddTrack{model::TrackKind::midi,"Update QA"}).ok();
            if(!seeded || (mode=="saved" && !commands_.execute(control::SaveProject{path("qa.opendaw")}).ok())
                || !profile.getChildFile("ready").replaceWithText("ready"))
            {setApplicationReturnValue(3);quit();return;}
            heartbeat_->updateCheck=[this,profile,mode,saving=false]() mutable
            {
                if(mode!="saved" && !saving && profile.getChildFile("save").existsAsFile())
                {
                    saving=true;
                    if(mode=="song")
                    {
                        const auto file=std::filesystem::u8path(profile.getChildFile("qa.opendaw").getFullPathName().toStdString());
                        if(!commands_.execute(control::SaveProject{file}).ok()){setApplicationReturnValue(4);quit();return;}
                    }
                    else
                    {
                        const auto file=std::filesystem::u8path(profile.getChildFile("qa.odsfproj").getFullPathName().toStdString());
                        auto& editor=commands_.soundFontEditor();
                        const auto revision=editor.status().revision;
                        if(!editor.saveProject(file,false,revision).ok()){setApplicationReturnValue(4);quit();return;}
                    }
                }
                if(saving && mode=="soundfont")commands_.soundFontEditor().poll();
                if(window_ && update::pending())window_->requestUpdateClose();
            };
            return;
        }
        // Queue only: the scanner worker publishes the saved registry first,
        // then discovers changes and validates cache misses outside this thread.
        if(!testing)(void)plugins_->action(control::PluginAction{control::PluginActionKind::scan},0);
        if(arguments.contains("--plugin-native-probe")){nativeProbe_=true;loadArguments_=arguments;startTestTimer(10);return;}
        if(arguments.contains("--plugin-compatibility-test")){compatibilityTest_=true;loadArguments_=arguments;startTestTimer(10);return;}
        if(arguments.contains("--plugin-load-stability-test"))
        {loadTest_=true;loadArguments_=arguments;startTestTimer(10);return;}
        if(arguments.contains("--uia-repro-dialogs"))
        {
            auto* content=dynamic_cast<ui::MainComponent*>(window_->getContentComponent());
            shutdownTest_=true;
            if(!content || !content->runLifetimeSmokeTest(shutdownAudit_,true))
            {setApplicationReturnValue(1);quit();}
            juce::Logger::writeToLog("UIA REPRO READY");
            return;
        }
        lifetimeTest_=arguments.contains("--ui-lifetime-test");
        shutdownTest_=arguments.contains("--ui-shutdown-test");
        if(lifetimeTest_ || shutdownTest_)
        {if(arguments.size()>1)sessionFont_=std::filesystem::u8path(arguments[1].unquoted().toStdString());startTestTimer(100);return;}
        vstArguments_=arguments;vstTest_=arguments.contains("--vst3-test");
        interactionTest_ = arguments.contains("--interaction-smoke-test");
        workspaceTest_=arguments.contains("--workspace-smoke-test");
        exportMetadataTest_=arguments.contains("--export-metadata-test");if(exportMetadataTest_ && arguments.size()==3){exportMetadataCase_=arguments[1].unquoted().toStdString();exportMetadataDirectory_=std::filesystem::u8path(arguments[2].unquoted().toStdString());}
        loopFollowTest_=arguments.contains("--loop-follow-test");if(loopFollowTest_ && arguments.size()==3){loopFollowCase_=arguments[1].unquoted().toStdString();loopFollowDirectory_=std::filesystem::u8path(arguments[2].unquoted().toStdString());}
        markersTest_=arguments.contains("--markers-smoke-test");
        metadataTest_=arguments.contains("--midi-metadata-smoke-test");
        if(metadataTest_ && arguments.size()>1)metadataPath_=std::filesystem::u8path(arguments[1].unquoted().toStdString());
        pianoTest_=arguments.contains("--piano-smoke-test");
        sessionTest_=arguments.contains("--session-instrument-smoke-test");if(sessionTest_ && arguments.size()>1)sessionFont_=std::filesystem::u8path(arguments[1].unquoted().toStdString());
        mixerTest_=arguments.contains("--mixer-smoke-test");if(mixerTest_ && arguments.size()>1)mixerWave_=std::filesystem::u8path(arguments[1].unquoted().toStdString());
        patternTest_=arguments.contains("--pattern-smoke-test");
        controllerTest_=arguments.contains("--controller-smoke-test");
        audioTest_=arguments.contains("--audio-smoke-test");
        if(audioTest_ && arguments.size()>1)audioTestPath_=std::filesystem::u8path(arguments[1].unquoted().toStdString());
        if(arguments.contains("--audio-device-probe"))
        {probe_=std::make_unique<AudioProbe>(commands_,[this](bool ok){setApplicationReturnValue(ok?0:1);quit();});return;}
        if (arguments.contains("--smoke-test") || interactionTest_ || workspaceTest_ || loopFollowTest_ || exportMetadataTest_ || markersTest_ || metadataTest_ || pianoTest_ || audioTest_ || controllerTest_ || patternTest_ || sessionTest_ || mixerTest_ || vstTest_)
            startTestTimer(250);
        else (void)commands_.execute(control::StartAudioEngine{});
    }

    void systemRequestedQuit() override { if (window_) window_->closeButtonPressed(); else quit(); }

    void shutdown() override
    {
        stopTimer();diagnostics::record("application","SHUTDOWN_BEGIN");
        engine_.setPlaying(false);
        arrangerAudioTest_.reset();samplerWindowTest_.reset();cursorTest_.reset();probe_.reset();window_.reset();
        commands_.analyzer().shutdown();
        if(plugins_){plugins_->connect(nullptr);plugins_->closeEditors();}
        commands_.setDeviceController(nullptr);devices_.reset();engine_.shutdown();engine_.setPluginFactory({});commands_.setPluginController(nullptr);
        if(plugins_){plugins_->drainDisposals();plugins_.reset();}
        if(!plugins::Scanner::drainWorkersForShutdown()){diagnostics::record("scanner","WORKER_SHUTDOWN_TIMEOUT");setApplicationReturnValue(1);}
        if((shutdownTest_ || vstTest_) && !shutdownAudit_.verifyDestroyed())setApplicationReturnValue(1);
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
        heartbeat_.reset();diagnostics::record("application","SHUTDOWN_COMPLETED");diagnostics::shutdown();
    }

private:
    void timerCallback() override
    {
        stopTimer();
        if(diagnosticsGuiTest_)
        {
            if(!diagnosticsGuiBlocked_)
            {
                diagnosticsGuiBlocked_=true;
                diagnostics::Operation operation("gui_test");operation.observe("INTENTIONAL_GUI_BLOCK");
                std::this_thread::sleep_for(std::chrono::milliseconds(2600));
                operation.phase("INTENTIONAL_GUI_BLOCK_RETURNED");startTimer(400);return;
            }
            diagnostics::flush();bool detected=false,recovered=false,operationSeen=false;
            for(const auto& line:diagnostics::recent())
            {detected|=line.find("HANG_DETECTED")!=line.npos;recovered|=line.find("GUI_RECOVERED")!=line.npos;operationSeen|=line.find("ACTIVE_OPERATION")!=line.npos && line.find("INTENTIONAL_GUI_BLOCK")!=line.npos;}
            std::cout<<"GUI watchdog detected="<<detected<<" recovered="<<recovered<<" operation="<<operationSeen<<std::endl;
            setApplicationReturnValue(detected && recovered && operationSeen?0:1);quit();return;
        }
        if(nativeProbe_){setApplicationReturnValue(runNativePluginProbe(loadArguments_)?0:1);quit();return;}
        if(compatibilityTest_){setApplicationReturnValue(runPluginCompatibilityTests(*plugins_,loadArguments_)?0:1);quit();return;}
        if(loadTest_){const auto fm8=loadArguments_[1]=="fm8" || loadArguments_[1]=="fm8fx";setApplicationReturnValue((fm8?runFm8IntegrationTests(commands_,engine_,*plugins_,loadArguments_):runPluginLoadStabilityTests(*plugins_,loadArguments_))?0:1);quit();return;}
        if(lifetimeTest_ || shutdownTest_)
        {
            auto* content=dynamic_cast<ui::MainComponent*>(window_->getContentComponent());
            bool ok=ui::InstrumentBrowser::runPendingLoadLifetimeTest(commands_,sessionFont_);
            ok=content && content->runLifetimeSmokeTest(shutdownAudit_,shutdownTest_) && ok;
            shutdownAudit_.capture(*window_);
#if JUCE_WINDOWS
            ok=shutdownAudit_.toggleCount()>0 && shutdownAudit_.valueCount()>0 && ok;
#endif
            if(lifetimeTest_)
            {
                window_.reset();
                juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
                ok=shutdownAudit_.verifyDestroyed() && ok;
            }
            setApplicationReturnValue(ok?0:1);
            if(shutdownTest_)window_->closeButtonPressed();else quit();
            return;
        }
        if(scannerTest_){setApplicationReturnValue(runScannerStabilityTests(scannerArguments_)?0:1);quit();return;}
        if(deviceTest_){setApplicationReturnValue(runDeviceThreadTests(deviceTestGroup_)?0:1);quit();return;}
        if(vstTest_){const auto ok=runVst3IntegrationTests(commands_,engine_,*plugins_,vstArguments_,&shutdownAudit_);setApplicationReturnValue(ok?0:1);quit();return;}
        if(exportMetadataTest_)
        {
            runStartupTest([this]{auto* panel=dynamic_cast<ui::MainComponent*>(window_->getContentComponent());const bool valid=panel && window_->isVisible() && panel->runExportMetadataSmokeTest(engine_,exportMetadataCase_,exportMetadataDirectory_);setApplicationReturnValue(valid?0:1);quit();});return;
        }
        if(loopFollowTest_)
        {
            // Run outside the startup Timer callback, like an actual user action.
            runStartupTest([this]
            {
                auto* panel=dynamic_cast<ui::MainComponent*>(window_->getContentComponent());
                const bool valid=panel && window_->isVisible() && panel->runLoopFollowSmokeTest(engine_,loopFollowCase_,loopFollowDirectory_);
                setApplicationReturnValue(valid?0:1);quit();
            });return;
        }
        auto* content = dynamic_cast<ui::MainComponent*>(window_->getContentComponent());
        bool valid = window_->isVisible() && content != nullptr;
        if (content != nullptr)
        {
            content->setSize(1000, 640);
            valid = content->hasValidLayout() && valid;
            if(workspaceTest_)valid=content->runWorkspaceSmokeTest() && valid;
            if(markersTest_)valid=content->runMarkersSmokeTest() && valid;
            if(metadataTest_)valid=content->runMidiMetadataSmokeTest(engine_,metadataPath_) && valid;
            if (interactionTest_)
            {
                // Keep the compact-layout check above. The drag regression
                // needs two visible track rows, below the enlarged toolbars.
                content->setSize(1000,800);
                valid = content->hasValidLayout() && content->runInteractionSmokeTest() && valid;
            }
            content->setSize(1280, 800);
            valid = content->hasValidLayout() && valid;
            if(audioTest_)valid=content->runAudioSmokeTest(audioTestPath_) && valid;
            if(mixerTest_){engine_.prepare(48000);content->setSize(1440,1200);valid=content->runMixerAutomationSmokeTest(engine_,mixerWave_) && valid;}
            if(sessionTest_){engine_.prepare(48000);content->setSize(1280,1100);valid=content->runSessionInstrumentSmokeTest(engine_,sessionFont_) && valid;}
            if(patternTest_){content->setSize(1280,1100);valid=content->runPatternWorkspaceSmokeTest() && valid;}
            if(controllerTest_){content->setSize(1280,1100);valid=content->runControllerSmokeTest() && valid;}
            if(pianoTest_){content->setSize(1280,1000);valid=content->runPianoSmokeTest() && valid;}
        }
        setApplicationReturnValue(valid ? 0 : 1);
        quit();
    }

    // Destruction order keeps all services alive until after the window is gone.
#if JUCE_LINUX
    std::function<void()> startupTest_;
#endif
    std::unique_ptr<MessageHeartbeat> heartbeat_;
    bool diagnosticsGuiTest_{},diagnosticsGuiBlocked_{};
    AccessibilityLifetimeAudit shutdownAudit_;
    bool lifetimeTest_{},shutdownTest_{};
    engine::AudioEngine engine_;
    const std::filesystem::path instrumentPresetRoot_=startupPresetDirectory(false);
    const std::filesystem::path samplerPresetRoot_=startupPresetDirectory(true);
    control::CommandService commands_ { engine_,instrumentPresetRoot_,samplerPresetRoot_ };
    std::shared_ptr<plugins::Vst3Host> plugins_;
    std::unique_ptr<devices::JuceAudioService> devices_;
    ui::l10n::InternationalLookAndFeel lookAndFeel_;
    std::unique_ptr<MainWindow> window_;
    bool vstTest_{};juce::StringArray vstArguments_;
    bool compatibilityTest_{},nativeProbe_{};
    bool loadTest_{};juce::StringArray loadArguments_;
    bool deviceTest_{};juce::String deviceTestGroup_;
    bool scannerTest_{};juce::StringArray scannerArguments_;
    bool interactionTest_ {};
    bool workspaceTest_ {};
    bool exportMetadataTest_{};std::string exportMetadataCase_;std::filesystem::path exportMetadataDirectory_;
    bool loopFollowTest_{};std::string loopFollowCase_;std::filesystem::path loopFollowDirectory_;
    bool markersTest_ {};
    bool metadataTest_{};std::filesystem::path metadataPath_;
    bool pianoTest_ {},audioTest_ {},controllerTest_ {},patternTest_ {},sessionTest_ {},mixerTest_ {};
    std::filesystem::path audioTestPath_,sessionFont_,mixerWave_;
    std::unique_ptr<AudioProbe> probe_;
    std::unique_ptr<CursorInputTest> cursorTest_;
    std::unique_ptr<ArrangerAudioTest> arrangerAudioTest_;
    std::unique_ptr<SamplerWindowTest> samplerWindowTest_;
};
}

START_JUCE_APPLICATION(opendaw::Application)
