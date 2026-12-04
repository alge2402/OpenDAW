#include <opendaw/control/CommandService.h>

namespace opendaw::control
{
Result CommandService::startAnalysis(analyzer::Options options)
{
    try
    {
        const auto live=engine_.arrangerStatus();
        if(midiCapture_ || audioBusy_ || controlGesturePending() || instrumentPresetBusy() || samplerPresetLoading() || live.recording || live.takeReady)return {Error::busy};
        if(analyzer_.status().running || audioExportStatus().running)return {Error::busy};
        // Capture plugin state only into this detached copy. prepareProjectSave()
        // can commit pending gestures/plugin edits and is intentionally not used.
        auto project=std::make_shared<model::ProjectState>(*history_.current());
        std::shared_ptr<engine::PluginFactory> factory;
        if(options.mode!=analyzer::Mode::midi && options.externalFile.empty() && !project->plugins.empty())
        {
            // Detached analysis must not promote the live runtime's state
            // fingerprint: the unchanged project must still reuse that node.
            if(const auto captured=captureDetachedPluginStates(*project);!captured.ok())return captured;
            factory=engine_.offlinePluginFactory(options.signalDiagnosis);if(!factory)return {Error::pluginUnavailable};
        }
        const auto id=analyzer_.start(std::move(project),revision_,songGeneration_,std::move(options),std::move(factory));return {Error::none,id};
    }
    catch(const std::bad_alloc&){return {Error::allocationFailure};}catch(...){return {Error::invalidProject};}
}
}
