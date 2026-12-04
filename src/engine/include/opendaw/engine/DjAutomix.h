#pragma once
#include <opendaw/engine/DjCollections.h>
#include <opendaw/engine/DjEngine.h>
namespace opendaw::analyzer {struct AudioMetrics;}
namespace opendaw::engine
{
class DjWorkspace;
enum class DjAutomixPhase {stopped,loading,running,preloading,analyzing,armed,transitioning,paused,complete,failed};
struct DjMixCandidate
{
    double outgoingSeconds{},incomingSeconds{},durationSeconds{8},score{},confidence{},bpmDifference{},tempoRatio{1},gainFactor{1};
    DjTransitionProfile requested{},effective{};bool synchronized{};std::string reason;
};
struct DjAutomixStatus
{
    DjAutomixPhase phase{};unsigned currentDeck{},cursor{},completedTransitions{},skippedFiles{};
    std::uint64_t runToken{};double progress{};bool previewAvailable{};std::string reason;
    std::filesystem::path currentPath,nextPath;
    std::vector<DjMixCandidate> candidates;
};
std::vector<DjMixCandidate> planDjTransitions(const DjDeckStatus&,const DjDeckStatus&,const analyzer::AudioMetrics*,const analyzer::AudioMetrics*,const DjAutomixSettings&,const DjListEntry&,const DjListEntry&);
// The owner thread coordinates existing decks; analysis is isolated on one
// cancellable worker. Only the existing audio callback executes the fade.
class DjAutomixController final
{
public:
    DjAutomixController(DjEngine&,DjWorkspace&);~DjAutomixController();
    void shutdown();void tick();
    void sessionRestored(); // Paused queue-associated deck references only.
    bool start(std::function<bool(const std::filesystem::path&)> allowed={});
    bool pause();bool resume(std::function<bool(const std::filesystem::path&)> allowed={});void stop();void takeOver();bool skipNext();
    DjAutomixStatus status() const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
