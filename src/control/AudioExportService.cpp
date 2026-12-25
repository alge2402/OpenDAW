#include <opendaw/control/CommandService.h>
#include <thread>
#include <algorithm>
#include <juce_core/juce_core.h>
#include <cmath>
namespace opendaw::control
{
void CommandService::setExportPreferenceFile(std::filesystem::path path)
{
    exportPreferenceFile_=std::move(path);exportTailSeconds_=5.0;
    const auto utf=exportPreferenceFile_.u8string();const juce::File file(juce::String::fromUTF8(reinterpret_cast<const char*>(utf.data()),int(utf.size())));
    if(!file.existsAsFile() || file.getSize()>4096)return;
    const auto value=juce::JSON::parse(file.loadFileAsString());const auto tail=value["tail_seconds"];
    if(int(value["version"])==1 && (tail.isDouble() || tail.isInt()) && std::isfinite(double(tail)) && double(tail)>=0 && double(tail)<=60)exportTailSeconds_=double(tail);
}
bool CommandService::rememberExportTail(double seconds)
{
    if(!std::isfinite(seconds) || seconds<0 || seconds>60)return false;
    if(exportPreferenceFile_.empty()){exportTailSeconds_=seconds;return true;}
    const auto utf=exportPreferenceFile_.u8string();const juce::File file(juce::String::fromUTF8(reinterpret_cast<const char*>(utf.data()),int(utf.size())));
    if(file.getParentDirectory().createDirectory().failed())return false;
    auto* value=new juce::DynamicObject;value->setProperty("version",1);value->setProperty("tail_seconds",seconds);
    juce::TemporaryFile temporary(file);if(!temporary.getFile().replaceWithText(juce::JSON::toString(juce::var(value))) || !temporary.overwriteTargetFileWithTemporary())return false;
    exportTailSeconds_=seconds;return true;
}
struct CommandService::ExportJob
{
    std::uint64_t id{};engine::AudioExportOptions options;
    std::shared_ptr<const model::ProjectState> project;std::shared_ptr<engine::PluginFactory> factory;
    std::atomic<bool> done{};std::atomic<std::uint64_t> completed{},total{};std::atomic<int> effectiveDspWorkers{-1};
    engine::AudioExportResult result;std::jthread worker;
};
Result CommandService::startAudioExport(engine::AudioExportOptions options)
{
    if(analyzer_.status().running)return {Error::busy};
    const auto live=engine_.arrangerStatus();if(live.running||live.recording||live.takeReady)return {Error::busy};
    if(exportJob_ && !exportJob_->done.load(std::memory_order_acquire))return {Error::busy};
    const auto source=history_.current();
    const auto liveBuild=engine_.buildStatus();
    const auto sourceRevision=revision_;
    const bool cluster=source->identity.type==model::ProjectType::cluster ||
        std::any_of(source->tracks.begin(),source->tracks.end(),[](const auto& track)
        {return !track.clusterMaster.id.empty() || track.clusterPlayback.mode!=model::ClusterPlaybackMode::disabled;});
    const auto dsp=engine_.dspConfiguration();
    options.offlineDsp=dsp.offline;
    options.dspCategories=dsp.categories;
    auto job=std::make_shared<ExportJob>();job->options=std::move(options);
    if(cluster)
    {
        // The cluster validator pins individual verified checkpoint assets
        // into the existing destination scope.
        job->options.sourceDirectoryAccess.reset();
        if(!projectSwitchBlocker(true).empty() || projectLifecycleLocked_)return {Error::busy};
        if(!clusterExportValidator_)return {Error::clusterExportUnsynchronized};
        if(const auto validated=clusterExportValidator_(*source,nullptr);!validated.ok())return validated;
        const auto revision=revision_;
        auto detached=std::make_shared<model::ProjectState>(*source);
        for(auto& track:detached->tracks)
            if(track.kind==model::TrackKind::clusterHost && track.clusterPlayback.mode==model::ClusterPlaybackMode::live)
                track.clusterPlayback.mode=model::ClusterPlaybackMode::render;
        std::erase_if(detached->plugins,[&](const auto& slot)
        {
            return std::any_of(detached->tracks.begin(),detached->tracks.end(),[&](const auto& track)
            {return track.id==slot.channel && track.clusterHostId;});
        });
        if(const auto captured=captureDetachedPluginStates(*detached);!captured.ok())return captured;
        if(revision_!=revision || history_.current()!=source || projectLifecycleLocked_)return {Error::staleRevision};
        if(const auto validated=clusterExportValidator_(*source,job->options.directoryAccess.get());!validated.ok())return validated;
        job->project=std::move(detached);
    }
    else
    {
        ProjectSaveSnapshot snapshot;
        const auto prepared=prepareProjectSave(snapshot);
        if(!prepared.ok())return prepared;
        job->project=std::move(snapshot.project);
    }
    job->id=nextExportId_++;
    if(!job->options.stems && !cluster)
    {
        if(liveBuild->revision==sourceRevision && !liveBuild->building && !liveBuild->pluginsPending)
        {
            const auto& issues=liveBuild->readiness.issues;
            const auto failed=std::find_if(issues.begin(),issues.end(),[](const auto& issue)
                {return issue.fatal && issue.type=="plugin" && issue.category=="pluginInitialization";});
            if(failed!=issues.end())
            {
                job->result.failure=failed->category;
                job->result.message="Plugin-Slot "+std::to_string(failed->resource)+" ("+failed->asset+") konnte nicht vorbereitet werden";
                job->done.store(true,std::memory_order_release);
                exportJob_=std::move(job);
                return {Error::none,exportJob_->id};
            }
        }
    }
    if(!job->project->plugins.empty()){job->factory=engine_.offlinePluginFactory(job->options.realtimePacing);if(!job->factory)return {Error::pluginUnavailable};}
    auto* raw=job.get();job->worker=std::jthread([raw](std::stop_token stop)
    {
        raw->result=engine::exportAudio(*raw->project,raw->options,raw->factory.get(),stop,[raw](auto n,auto total){raw->completed.store(n);raw->total.store(total);},
            engine::defaultStreamingConfig(),[raw](unsigned workers){raw->effectiveDspWorkers.store(static_cast<int>(workers));});
        // Completed jobs retain their result for polling. Release the VST3 host
        // before reporting completion so its GUI disposal and scanner shutdown can run.
        raw->factory.reset();
        raw->done.store(true,std::memory_order_release);
    });
    exportJob_=std::move(job);(void)rememberExportTail(exportJob_->options.tailSeconds);return {Error::none,exportJob_->id};
}
int CommandService::effectiveOfflineDspWorkers() const noexcept
{return exportJob_ ? exportJob_->effectiveDspWorkers.load(std::memory_order_relaxed) : -1;}

AudioExportStatus CommandService::audioExportStatus() const
{
    AudioExportStatus out;if(!exportJob_)return out;out.id=exportJob_->id;out.options=exportJob_->options;
    out.done=exportJob_->done.load(std::memory_order_acquire);out.running=!out.done;
    out.completedFrames=exportJob_->completed.load();out.totalFrames=exportJob_->total.load();
    out.effectiveDspWorkers=exportJob_->effectiveDspWorkers.load();
    if(out.done)out.result=exportJob_->result;
    return out;
}
bool CommandService::cancelAudioExport(std::uint64_t id)
{if(!exportJob_ || (id && id!=exportJob_->id) || exportJob_->done.load(std::memory_order_acquire))return false;exportJob_->worker.request_stop();return true;}
void CommandService::shutdownAudioExport()
{if(exportJob_){exportJob_->worker.request_stop();if(exportJob_->worker.joinable())exportJob_->worker.join();exportJob_.reset();}}
}
