#pragma once
#include <opendaw/control/CommandService.h>
#include <opendaw/engine/WaveFile.h>
#include <opendaw/engine/SpscRing.h>
#include <opendaw/engine/SampleStreaming.h>
#include <thread>
#include <functional>
namespace opendaw::control
{
struct ImportRequest {std::uint64_t jobId{},generation{};model::ObjectId trackId{};model::Tick startTick{};std::filesystem::path path;model::ObjectId replaceClipId{};};
struct ImportCompletion {ImportRequest request;engine::WaveResult wave;std::string path;};
class MediaImporter final
{
public:
    explicit MediaImporter(std::shared_ptr<engine::StreamingCache>);~MediaImporter();
    bool submit(std::unique_ptr<ImportRequest>);
    bool background(std::function<void(std::stop_token)>);
    std::unique_ptr<ImportCompletion> poll();
    std::unique_ptr<ImportRequest> pollFailed();
private:
    void run(std::stop_token);
    engine::SpscRing<std::function<void(std::stop_token)>*,16> background_;
    engine::SpscRing<ImportRequest*,8> requests_;
    engine::SpscRing<ImportCompletion*,8> results_;
    engine::SpscRing<ImportRequest*,8> failed_;
    std::shared_ptr<engine::StreamingCache> streaming_;
    std::jthread worker_;
};
}
