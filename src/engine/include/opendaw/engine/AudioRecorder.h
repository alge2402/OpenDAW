#pragma once
#include <atomic>
#include <array>
#include <filesystem>
#include <memory>
#include <span>
#include <thread>
#include <vector>

namespace opendaw::engine
{
enum class RecordingPhase {idle,opening,ready,recording,finishing,complete};
enum class RecordingError {none,open,write,finalize,overflow,inputLost,transportStopped,sizeLimit};
struct AudioCaptureStatus
{
    RecordingPhase phase{};RecordingError error{};
    std::uint64_t capturedFrames{},writtenFrames{};
    double startTick{},sampleRate{};unsigned channels{};
};
// All sink calls, including destruction, belong to the writer thread. A short
// write returns the number of complete frames persisted; finalize repairs length.
class AudioRecordingSink
{
public:
    virtual ~AudioRecordingSink()=default;
    virtual bool open(const std::filesystem::path&,unsigned rate,unsigned channels)=0;
    virtual std::size_t write(std::span<const float>)=0;
    virtual bool checkpoint(std::uint64_t){return true;}
    virtual bool finalize(std::uint64_t frames)=0;
};
std::shared_ptr<AudioRecordingSink> makeWaveRecordingSink();
std::uint64_t audioRecordingIoThreadViolations() noexcept;

// One control owner, one callback producer, one disk consumer. Persistent storage
// avoids callback-owned lifetime management, allocation and file operations.
class AudioRecorder final
{
public:
    static constexpr std::size_t capacityFrames=262144; // 2 MiB, 5.46 s at 48 kHz.
    AudioRecorder();~AudioRecorder();
    bool start(std::filesystem::path,double rate,unsigned first,unsigned channels,std::shared_ptr<AudioRecordingSink> = {});
    bool activate() noexcept;
    void stop(RecordingError=RecordingError::none) noexcept;
    AudioCaptureStatus status() const noexcept;
    void capture(const float* const*,int inputs,int frames,double tick,bool playing,int skipFrames=0) noexcept;
    void waitUntilFinished(); // Shutdown/tests only; never used by GUI Stop.
private:
    struct Job {std::filesystem::path path;unsigned rate{},first{},channels{};std::shared_ptr<AudioRecordingSink> sink;};
    void run(std::stop_token);
    void fail(RecordingError) noexcept;
    std::vector<std::array<float,2>> ring_;
    alignas(64) std::atomic<std::uint64_t> write_{},read_{};
    std::atomic<Job*> request_{};
    std::atomic<RecordingPhase> phase_{RecordingPhase::idle};
    std::atomic<RecordingError> error_{};
    std::atomic<bool> accepting_{},stopping_{},started_{};
    std::atomic<unsigned> producers_{},first_{},channels_{},rate_{};
    std::atomic<std::uint64_t> captured_{},written_{};
    std::atomic<double> startTick_{};
    std::jthread writer_;
};
const char* recordingErrorMessage(RecordingError) noexcept;
}
