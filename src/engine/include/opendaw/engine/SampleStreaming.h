#pragma once
#include <opendaw/engine/WaveFile.h>
#include <array>
#include <atomic>
#include <functional>
namespace opendaw::engine
{
inline constexpr std::size_t streamBlockFrames=8192,streamPageBytes=streamBlockFrames*2*sizeof(float),maxStreamSources=256,samplerStreamConsumerSlots=8192,streamConsumerSlots=samplerStreamConsumerSlots+256;
struct StreamingConfig {std::size_t cacheBytes=32*1024*1024,ramThresholdBytes=8*1024*1024;unsigned simulatedIoDelayMs{};};
StreamingConfig defaultStreamingConfig() noexcept;
struct StreamingStats {std::uint64_t cacheBytes{},residentBytes{},pages{},sources{},underruns{},requests{},decoderReads{},diskReads{},decodeErrors{},pinnedEvictions{};};
std::uint64_t samplerIoThreadViolations() noexcept;
struct StreamPage;
class SampleStream;
class StreamingCache final:public std::enable_shared_from_this<StreamingCache>
{
public:
 explicit StreamingCache(StreamingConfig=defaultStreamingConfig());~StreamingCache();
 void stop(); // Stops I/O; already published/pinned pages remain valid.
 StreamingStats statistics() const noexcept;
 bool warm(const SampleStream&,std::uint64_t frame,std::stop_token={});
 const StreamingConfig& config() const noexcept;
 struct Impl; // Internal page/cache protocol, never used by clients.
private:
 friend class StreamCursor;friend class SampleStream;
 friend WaveResult readSamplerFile(const std::filesystem::path&,std::shared_ptr<StreamingCache>,std::stop_token,std::size_t);
 std::unique_ptr<Impl> impl_;
};
class SampleStream final
{
public:
 ~SampleStream();
 void prefetchFrame(std::uint64_t frame,std::uint32_t consumer) const noexcept;
 bool warmRange(std::uint64_t first,std::uint64_t last,std::stop_token) const; // Offline worker, never callback.
 bool failed() const noexcept;
 std::uint64_t underruns() const noexcept{return underruns_.load(std::memory_order_relaxed);}
private:
 friend class StreamingCache;friend class StreamCursor;friend WaveResult readSamplerFile(const std::filesystem::path&,std::shared_ptr<StreamingCache>,std::stop_token,std::size_t);
 SampleStream(std::shared_ptr<StreamingCache>,std::uint32_t,std::uint64_t,std::uint32_t);
 std::shared_ptr<StreamingCache> cache_;std::uint32_t id_{},channels_{};std::uint64_t frames_{};mutable std::atomic<std::uint64_t> underruns_{};
};
// Two pinned immutable pages per voice; moves release old pins without owning or
// deleting PCM. No allocation, shared_ptr access, mutex, decoder or disk call.
class StreamCursor final
{
public:
 StreamCursor()=default;~StreamCursor(){reset();}
 StreamCursor(const StreamCursor&)=delete;StreamCursor& operator=(const StreamCursor&)=delete;
 StreamCursor(StreamCursor&&) noexcept;StreamCursor& operator=(StreamCursor&&) noexcept;
 void reset() noexcept;
 bool read(const SampleStream&,std::uint64_t a,std::uint64_t b,std::uint32_t consumer,std::array<float,2>& x,std::array<float,2>& y,std::uint64_t loopStart=0,std::uint64_t loopEnd=0) noexcept;
private:
 StreamPage* first_{},*second_{};bool missing_{};unsigned retry_{};std::uint32_t loopHint_{~0u};
};
// Metadata probing is bounded and does not allocate the complete decoded file.
WaveResult inspectSamplerFile(const std::filesystem::path&,std::stop_token={});
WaveResult readSamplerFile(const std::filesystem::path&,std::shared_ptr<StreamingCache> = {},std::stop_token={},std::size_t ramBudget=maxWaveDecodedBytes);
}
