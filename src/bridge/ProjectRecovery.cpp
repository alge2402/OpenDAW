#include "ProjectRecovery.h"
#include "ClusterSecurity.h"
#include <opendaw/bridge/ClusterJobs.h>
#include <thread>
namespace opendaw::bridge::cluster
{
struct ProjectRecovery::Impl
{
    control::CommandService& commands;juce::String node;std::filesystem::path root;
    std::shared_ptr<const model::ProjectState> observed;
    model::ProjectIdentity identity;juce::String operation,session,failure,hash;
    std::uint64_t serial{},savedSerial{},capturingSerial{},capturingRevision{};double changed{};
    std::shared_ptr<CheckpointTask> capture,restore;
    bool restoring{},active{},coordinator{};
    Impl(control::CommandService& c,juce::String n,std::filesystem::path p,bool master):commands(c),node(std::move(n)),root(std::move(p)),coordinator(master){}
    Json state() const
    {return object({{"version",1},{"node",node},{"serial",id(serial)},{"saved_serial",id(savedSerial)},{"session",session},{"operation",operation},{"song",juce::String(identity.songId)},{"generation",juce::String(identity.songGeneration)},{"coordinator",juce::String(identity.coordinator)},{"sha256",hash}});}
    void persist(){detail::secureDirectory(root);detail::writePrivate(root/"state.json",encode(state()).toStdString());}
    bool invalidate() noexcept
    {
        if(!active || restoring || !observed)return true;
        try{++serial;failure.clear();changed=juce::Time::getMillisecondCounterHiRes();persist();return true;}
        catch(...){failure=juce::String::fromUTF8("Wiederaufnahme-Checkpoint konnte vor der Änderung nicht gesperrt werden. Änderung abgewiesen.");return false;}
    }
    bool writeCompleted()
    {
        if(!capture || !capture->done.load(std::memory_order_acquire))return false;
        const auto result=capture;capture.reset();
        if(capturingSerial!=serial || observed!=commands.clusterProject())return false;
        if(result->error.isNotEmpty()){failure=result->error;return false;}
        detail::writePrivate(root/"checkpoint.json",encode(object({{"serial",id(serial)},{"checkpoint",checkpointJson(result->checkpoint)}})).toStdString());
        savedSerial=serial;hash=juce::String(result->checkpoint.sha256);failure.clear();persist();return true;
    }
    void beginCapture()
    {
        if(capture || savedSerial==serial || !observed || failure.isNotEmpty() || !commands.projectSwitchBlocker(true).empty())return;
        control::ProjectSaveSnapshot snapshot;const auto captured=commands.captureProjectForProcessing(snapshot);
        if(!captured.ok()){if(captured.error!=control::Error::busy)failure=juce::String::fromUTF8(control::errorMessage(captured.error));return;}
        // Capture can pump a native editor; a changed owner is not our snapshot.
        if(observed!=commands.clusterProject())return;
        auto source=std::make_shared<model::ProjectState>(*snapshot.project);source->nextId=snapshot.nextId;
        capturingSerial=serial;capturingRevision=commands.snapshot().revision;capture=captureCheckpoint(std::move(source),node,identity,capturingRevision,root/"capture");
    }
    void observe(const model::ProjectIdentity& current,const juce::String& op,const juce::String& run,bool active)
    {
        this->active=active;
        if(restoring && active){restoring=false;restore.reset();observed.reset();savedSerial=0;failure.clear();}
        if(restoring)return;
        if(active && current.type==model::ProjectType::cluster && (current.coordinator==node.toStdString())==coordinator)
        {
            if(!observed || observed!=commands.clusterProject() || current!=identity || operation!=op || session!=run)
            {observed=commands.clusterProject();identity=current;operation=op;session=run;++serial;failure.clear();changed=juce::Time::getMillisecondCounterHiRes();persist();}
        }
        (void)writeCompleted();
        if(active && serial!=savedSerial && juce::Time::getMillisecondCounterHiRes()-changed>=200)beginCapture();
    }
};
ProjectRecovery::ProjectRecovery(control::CommandService& c,juce::String n,std::filesystem::path p,bool master):impl_(std::make_unique<Impl>(c,std::move(n),std::move(p),master)){c.setRecoveryInvalidator([this]{return impl_->invalidate();});}
ProjectRecovery::~ProjectRecovery(){impl_->commands.setRecoveryInvalidator({});if(impl_->capture)impl_->capture->stop.request_stop();if(impl_->restore)impl_->restore->stop.request_stop();}
void ProjectRecovery::observe(const model::ProjectIdentity& identity,const juce::String& operation,const juce::String& session,bool active)
{try{impl_->observe(identity,operation,session,active);}catch(...){impl_->failure=juce::String::fromUTF8("Privater Wiederaufnahme-Checkpoint konnte nicht atomar gespeichert werden.");}}
void ProjectRecovery::flush(const model::ProjectIdentity& identity,const juce::String& operation,const juce::String& session)
{
    auto& s=*impl_;if(s.restoring)return;
    try
    {
        s.observe(identity,operation,session,true);s.beginCapture();
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(s.capture && !s.capture->done.load(std::memory_order_acquire) && std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(5));
        (void)s.writeCompleted();
    }
    catch(...){s.failure=juce::String::fromUTF8("Wiederaufnahme-Checkpoint beim Beenden nicht vollständig.");}
}
bool ProjectRecovery::beginRestore(const model::ProjectIdentity& identity,const juce::String& operation)
{
    auto& s=*impl_;if(s.restoring)return false;s.restoring=true;
    try
    {
        const auto meta=juce::JSON::parse(juce::String::fromUTF8(detail::readPrivate(s.root/"state.json").c_str()));
        std::uint64_t serial{},saved{};
        if(int(meta["version"])!=1 || meta["node"].toString()!=s.node || !unsignedId(meta["serial"],serial) || !serial || !unsignedId(meta["saved_serial"],saved) || serial!=saved || !model::projectUuid(meta["session"].toString().toStdString()) || meta["operation"].toString()!=operation || meta["song"].toString()!=juce::String(identity.songId) || meta["generation"].toString()!=juce::String(identity.songGeneration) || meta["coordinator"].toString()!=juce::String(identity.coordinator) || (identity.coordinator==s.node.toStdString())!=s.coordinator)throw std::runtime_error("Checkpoint generation, serial or ownership mismatch");
        const auto savedCheckpoint=juce::JSON::parse(juce::String::fromUTF8(detail::readPrivate(s.root/"checkpoint.json",false,model::maxClusterCheckpointBytes*2+2*1024*1024).c_str()));model::ClusterCheckpoint checkpoint;
        std::uint64_t fileSerial{};if(!unsignedId(savedCheckpoint["serial"],fileSerial) || fileSerial!=serial || !parseCheckpoint(savedCheckpoint["checkpoint"],checkpoint) || checkpoint.nodeId!=s.node.toStdString() || checkpoint.sha256!=meta["sha256"].toString().toStdString())throw std::runtime_error("Checkpoint identity or hash mismatch");
        s.identity=identity;s.operation=operation;s.serial=s.savedSerial=serial;s.session=meta["session"].toString();s.hash=meta["sha256"].toString();s.restore=verifyCheckpoint(std::move(checkpoint),identity,s.root/"verify",true);return true;
    }
    catch(...){s.failure=juce::String::fromUTF8("Kein vollständiger, passender Wiederaufnahme-Checkpoint. Gespeichertes Cluster-Projekt am Master öffnen.");return false;}
}
std::shared_ptr<const model::ProjectState> ProjectRecovery::restored() const
{const auto& s=*impl_;return s.restore && s.restore->done.load(std::memory_order_acquire) && s.restore->error.isEmpty()?s.restore->project:nullptr;}
Json ProjectRecovery::descriptor() const
{
    const auto& s=*impl_;const bool verified=s.restoring?bool(restored()):s.observed && s.observed==s.commands.clusterProject();
    return object({{"ready",verified && s.serial && s.serial==s.savedSerial && s.failure.isEmpty() && validContentHash(s.hash)},{"session",s.session},{"operation",s.operation},{"sha256",s.hash},{"serial",id(s.serial)}});
}
juce::String ProjectRecovery::error() const
{const auto& s=*impl_;if(s.restore && s.restore->done.load(std::memory_order_acquire) && s.restore->error.isNotEmpty())return s.restore->error;return s.failure;}
}
