#include <opendaw/engine/SampleStreaming.h>
#include "AudioFileDecoder.h"
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <limits>
#include <cstdlib>
#include <charconv>
namespace opendaw::engine
{
static_assert(std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<std::uint32_t>::is_always_lock_free);
namespace {constexpr std::uint32_t writing=0x80000000u;}
struct StreamPage
{
 std::atomic<std::uint32_t> pins{};std::uint32_t source{},block{};std::uint64_t age{};
 std::array<float,streamBlockFrames*2> data{};
};
struct StreamingCache::Impl
{
 struct Entry {std::atomic<unsigned> state{};std::atomic<std::uint32_t> id{};std::atomic<bool> failed{};std::unique_ptr<AudioFileDecoder> decoder;};
 struct Demand {std::atomic<std::uint64_t> first{},second{},ahead{},aheadEnd{};};
 explicit Impl(StreamingConfig c):config(c)
 {
  config.cacheBytes=std::clamp(config.cacheBytes,std::size_t{8*1024*1024},std::size_t{128*1024*1024});
  std::size_t count=128;while((count*2)*streamPageBytes<=config.cacheBytes)count*=2;pageCount=count;config.cacheBytes=pageCount*streamPageBytes;
  config.ramThresholdBytes=std::min(config.ramThresholdBytes,maxWaveDecodedBytes);config.simulatedIoDelayMs=std::min(config.simulatedIoDelayMs,500u);
 }
 ~Impl(){stop();}
 void stop()
 {if(stopped.exchange(true))return;worker.request_stop();delayReady.notify_all();if(worker.joinable())worker.join();std::lock_guard lock(ioMutex);for(auto& entry:entries){entry.failed=true;entry.decoder.reset();}sources=0;}
 void initialise()
 {if(pages)return;pages=std::make_unique<StreamPage[]>(pageCount);worker=std::jthread([this](std::stop_token stop){run(stop);});}
 std::size_t bucket(std::uint32_t source,std::uint32_t block) const noexcept{return ((source*2654435761u+block*2246822519u)&(pageCount/4-1))*4;}
 StreamPage* pin(std::uint32_t source,std::uint32_t block) noexcept
 {
  if(!pages)return nullptr;const auto first=bucket(source,block);
  for(std::size_t n=first;n<first+4;++n)
  {auto& page=pages[n];auto count=page.pins.load(std::memory_order_relaxed);if(count&writing)continue;
   if(!page.pins.compare_exchange_strong(count,count+1,std::memory_order_acquire,std::memory_order_relaxed))continue;
   if(page.source==source && page.block==block)return &page;page.pins.fetch_sub(1,std::memory_order_release);
  }return nullptr;
 }
 static void unpin(StreamPage*& p) noexcept{if(p){p->pins.fetch_sub(1,std::memory_order_release);p=nullptr;}}
 bool load(std::uint32_t source,std::uint32_t block,std::stop_token stop)
 {
  // Only non-RT callers. One decoder is shared safely between initial preparation
  // on the graph worker and subsequent I/O on the cache worker.
  std::lock_guard lock(ioMutex);auto& entry=entries[source&255];const auto state=entry.state.load(std::memory_order_acquire);
  if((state!=1 && state!=3) || entry.id.load()!=source || entry.failed || !entry.decoder || stop.stop_requested())return false;
  auto& decoder=*entry.decoder;const auto frame=std::uint64_t(block)*streamBlockFrames;if(frame>=decoder.info.frames)return true;
  if(auto* existing=pin(source,block)){existing->age=++age;unpin(existing);return true;}
  const auto begin=bucket(source,block);StreamPage* chosen{};
  for(std::size_t n=begin;n<begin+4;++n){auto& p=pages[n];std::uint32_t expected=0;if(!p.pins.compare_exchange_strong(expected,writing,std::memory_order_acquire))continue;
   if(!chosen || !p.source || p.age<chosen->age){if(chosen)chosen->pins.store(0,std::memory_order_release);chosen=&p;if(!p.source)break;}else p.pins.store(0,std::memory_order_release);}
  if(!chosen){++pinnedEvictions;return false;}
  if(config.simulatedIoDelayMs){std::unique_lock waitLock(delayMutex);delayReady.wait_for(waitLock,stop,std::chrono::milliseconds(config.simulatedIoDelayMs),[]{return false;});}
  const auto before=decoder.diskReads();const bool ok=!stop.stop_requested() && decoder.read(frame,static_cast<std::size_t>(std::min<std::uint64_t>(streamBlockFrames,decoder.info.frames-frame)),chosen->data.data(),stop);
  ++decoderReads;diskReads.fetch_add(decoder.diskReads()-before);const bool occupied=chosen->source!=0;
  if(ok){chosen->source=source;chosen->block=block;chosen->age=++age;if(!occupied)++resident;}
  else {chosen->source=0;if(occupied)--resident;if(!stop.stop_requested()){entry.failed=true;++decodeErrors;}}
  chosen->pins.store(0,std::memory_order_release);return ok;
 }
 std::uint32_t add(std::unique_ptr<AudioFileDecoder> decoder,std::stop_token stop)
 {
  std::lock_guard registry(registryMutex);if(stopped.load())return 0;initialise();std::uint32_t id{};
  {std::lock_guard io(ioMutex);for(std::size_t n=0;n<entries.size();++n){unsigned empty=0;if(entries[n].state.compare_exchange_strong(empty,3)){if(generation>=0xffffffu){entries[n].state=0;break;}id=(++generation<<8)|static_cast<std::uint32_t>(n);entries[n].id=id;entries[n].failed=false;diskReads.fetch_add(decoder->diskReads());entries[n].decoder=std::move(decoder);++sources;break;}}}
  if(!id)return 0;
  load(id,0,stop);load(id,1,stop);auto& entry=entries[id&255];const bool ok=!entry.failed && !stop.stop_requested();entry.state.store(ok?1u:2u,std::memory_order_release);return ok?id:0;
 }
 void request(std::atomic<std::uint64_t>& mailbox,std::uint32_t source,std::uint32_t block) noexcept
 {mailbox.store((std::uint64_t(source)<<32)|block,std::memory_order_release);++requests;}
 void requestAhead(Demand& demand,std::uint32_t source,std::uint32_t block) noexcept
 {demand.aheadEnd.store((std::uint64_t(source)<<32)|(block+2),std::memory_order_relaxed);request(demand.ahead,source,block);}
 bool consume(std::atomic<std::uint64_t>& mailbox,std::stop_token stop,Demand* prefetch=nullptr)
 {
  if(!mailbox.load(std::memory_order_relaxed))return false;const auto wanted=mailbox.exchange(0,std::memory_order_acquire);if(!wanted)return false;const auto source=static_cast<std::uint32_t>(wanted>>32),block=static_cast<std::uint32_t>(wanted);
  if(load(source,block,stop) && prefetch){const auto end=prefetch->aheadEnd.load(std::memory_order_relaxed);if((end>>32)==source && block<static_cast<std::uint32_t>(end)){std::uint64_t empty=0;if(mailbox.compare_exchange_strong(empty,(std::uint64_t(source)<<32)|(block+1),std::memory_order_release))++requests;}}return true;
 }
 void run(std::stop_token stop)
 {
  std::uint64_t reportedUnderruns{},reportedErrors{};auto nextReport=std::chrono::steady_clock::now();
  // Coalesce diagnostics on this worker; the callback only increments atomics.
  auto report=[&](bool force) noexcept
  {
   const auto now=std::chrono::steady_clock::now();if(!force && now<nextReport)return;nextReport=now+std::chrono::milliseconds(200);
   const auto misses=underruns.load(std::memory_order_relaxed),errors=decodeErrors.load(std::memory_order_relaxed);
   try
   {
    if(misses!=reportedUnderruns)diagnostics::event(diagnostics::Level::warn,"media","STREAMING_UNDERRUN","count="+std::to_string(misses));
    if(errors!=reportedErrors)diagnostics::event(diagnostics::Level::error,"media","STREAMING_DECODE_FAILED","count="+std::to_string(errors));
   }catch(...){}reportedUnderruns=misses;reportedErrors=errors;
  };
  while(!stop.stop_requested())
  {
   {std::lock_guard lock(ioMutex);for(auto& entry:entries)if(entry.state.load(std::memory_order_acquire)==2)
    {const auto id=entry.id.load();for(std::size_t n=0;n<pageCount;++n){auto& p=pages[n];std::uint32_t zero=0;if(p.pins.compare_exchange_strong(zero,writing,std::memory_order_acquire)){if(p.source==id){p.source=0;--resident;}p.pins.store(0,std::memory_order_release);}}entry.decoder.reset();entry.id=0;entry.failed=false;entry.state.store(0,std::memory_order_release);--sources;}}
   unsigned handled=0;
   for(std::size_t n=0;n<demands.size() && !stop.stop_requested();++n){auto& d=demands[(scan+n)%demands.size()];handled+=consume(d.first,stop);handled+=consume(d.second,stop);if(handled>=8){scan=(scan+n+1)%demands.size();break;}}
   bool ahead=false;if(!handled)for(std::size_t n=0;n<demands.size() && !stop.stop_requested();++n){const auto index=(prefetchScan+n)%demands.size();auto& demand=demands[index];if(consume(demand.ahead,stop,&demand)){prefetchScan=(index+1)%demands.size();ahead=true;break;}}
   report(false);
   if(handled || ahead)continue;
   std::unique_lock wait(delayMutex);delayReady.wait_for(wait,stop,std::chrono::milliseconds(1),[]{return false;});
  }
  report(true);
 }
 StreamingConfig config;std::size_t pageCount{},scan{},prefetchScan{};std::unique_ptr<StreamPage[]> pages;
 std::array<Entry,maxStreamSources> entries;std::array<Demand,streamConsumerSlots> demands;
 std::uint32_t generation{};std::uint64_t age{};std::mutex registryMutex,ioMutex,delayMutex;std::condition_variable_any delayReady;std::jthread worker;
 std::atomic<bool> stopped{};
 std::atomic<std::uint64_t> resident{},sources{},underruns{},requests{},decoderReads{},diskReads{},decodeErrors{},pinnedEvictions{};
};
StreamingConfig defaultStreamingConfig() noexcept
{
 StreamingConfig config;auto value=[](const char* name,std::size_t fallback,std::size_t low,std::size_t high){if(const auto* text=std::getenv(name)){std::size_t n{};const auto* end=text;while(*end)++end;const auto parsed=std::from_chars(text,end,n);if(parsed.ec==std::errc{} && parsed.ptr==end && n>=low && n<=high)return n*1024*1024;}return fallback;};
 config.cacheBytes=value("OPENDAW_SAMPLER_CACHE_MIB",config.cacheBytes,8,128);config.ramThresholdBytes=value("OPENDAW_SAMPLER_RAM_MIB",config.ramThresholdBytes,0,64);return config;
}
StreamingCache::StreamingCache(StreamingConfig c):impl_(std::make_unique<Impl>(c)){}
StreamingCache::~StreamingCache()=default;
void StreamingCache::stop(){impl_->stop();}
bool StreamingCache::warm(const SampleStream& source,std::uint64_t frame,std::stop_token stop)
{return source.cache_.get()==this && impl_->load(source.id_,static_cast<std::uint32_t>(frame/streamBlockFrames),stop);}
const StreamingConfig& StreamingCache::config() const noexcept{return impl_->config;}
StreamingStats StreamingCache::statistics() const noexcept
{const auto& p=*impl_;return {p.config.cacheBytes,p.resident.load()*streamPageBytes,p.resident.load(),p.sources.load(),p.underruns.load(),p.requests.load(),p.decoderReads.load(),p.diskReads.load(),p.decodeErrors.load(),p.pinnedEvictions.load()};}
SampleStream::SampleStream(std::shared_ptr<StreamingCache> cache,std::uint32_t id,std::uint64_t frames,std::uint32_t channels):cache_(std::move(cache)),id_(id),channels_(channels),frames_(frames){}
SampleStream::~SampleStream(){auto& entry=cache_->impl_->entries[id_&255];if(entry.id.load()==id_){unsigned active=1;entry.state.compare_exchange_strong(active,2,std::memory_order_release);}}
void SampleStream::prefetchFrame(std::uint64_t frame,std::uint32_t consumer) const noexcept
{auto& impl=*cache_->impl_;auto& demand=impl.demands[consumer%streamConsumerSlots];impl.requestAhead(demand,id_,static_cast<std::uint32_t>(std::min(frame,frames_-1)/streamBlockFrames));}
bool SampleStream::warmRange(std::uint64_t first,std::uint64_t last,std::stop_token stop) const
{
 if(diagnostics::isRealtimeThread()){return false;}
 if(!frames_)return true;first=std::min(first,frames_-1);last=std::min(last,frames_-1);
 for(auto frame=first/streamBlockFrames*streamBlockFrames;frame<=last;frame+=streamBlockFrames)
 {if(stop.stop_requested() || !cache_->warm(*this,frame,stop))return false;}
 return true;
}
bool SampleStream::failed() const noexcept{const auto& e=cache_->impl_->entries[id_&255];return e.id.load()!=id_ || e.failed.load();}
StreamCursor::StreamCursor(StreamCursor&& other) noexcept {first_=other.first_;second_=other.second_;missing_=other.missing_;retry_=other.retry_;loopHint_=other.loopHint_;other.first_=other.second_=nullptr;}
StreamCursor& StreamCursor::operator=(StreamCursor&& other) noexcept{if(this!=&other){reset();first_=other.first_;second_=other.second_;missing_=other.missing_;retry_=other.retry_;loopHint_=other.loopHint_;other.first_=other.second_=nullptr;}return *this;}
void StreamCursor::reset() noexcept{StreamingCache::Impl::unpin(first_);StreamingCache::Impl::unpin(second_);missing_=false;retry_=0;loopHint_=~0u;}
bool StreamCursor::read(const SampleStream& source,std::uint64_t a,std::uint64_t b,std::uint32_t consumer,std::array<float,2>& x,std::array<float,2>& y,std::uint64_t loopStart,std::uint64_t loopEnd) noexcept
{
 auto& cache=*source.cache_->impl_;const auto blockA=static_cast<std::uint32_t>(a/streamBlockFrames),blockB=static_cast<std::uint32_t>(b/streamBlockFrames);auto& demand=cache.demands[consumer%streamConsumerSlots];
 auto matches=[&](StreamPage* p,std::uint32_t block){return p && p->source==source.id_ && p->block==block;};
 if(!matches(first_,blockA))
 {if(matches(second_,blockA))std::swap(first_,second_);else {StreamingCache::Impl::unpin(first_);first_=cache.pin(source.id_,blockA);}
  // Interpolation pins the next page before crossing its boundary. A page swap
  // must extend prefetch just like a newly pinned page, including at rate 1:1.
  if(first_)cache.requestAhead(demand,source.id_,blockA+1);}
 if(blockA!=blockB && !matches(second_,blockB)){StreamingCache::Impl::unpin(second_);second_=cache.pin(source.id_,blockB);}
 if(!first_ || (blockA!=blockB && !second_))
 {if(!retry_){if(!first_)cache.request(demand.first,source.id_,blockA);if(blockA!=blockB && !second_)cache.request(demand.second,source.id_,blockB);retry_=64;}--retry_;if(!missing_){++cache.underruns;++source.underruns_;missing_=true;}return false;}
 if(loopEnd && a+2*streamBlockFrames>=loopEnd){if(loopHint_!=blockA){cache.requestAhead(demand,source.id_,static_cast<std::uint32_t>(loopStart/streamBlockFrames));loopHint_=blockA;}}else loopHint_=~0u;
 missing_=false;retry_=0;const auto* next=blockA==blockB?first_:second_;for(unsigned ch=0;ch<2;++ch){const auto c=std::min(ch,source.channels_-1);x[ch]=first_->data[(a%streamBlockFrames)*source.channels_+c];y[ch]=next->data[(b%streamBlockFrames)*source.channels_+c];}return true;
}
namespace
{
std::shared_ptr<WaveData> metadata(const AudioFileInfo& info)
{auto data=std::make_shared<WaveData>();data->frames=info.frames;data->channels=info.channels;data->sampleRate=info.sampleRate;data->format=info.format;data->sourceBytes=info.fileBytes;data->bits=info.bits;return data;}
}
WaveResult inspectSamplerFile(const std::filesystem::path& path,std::stop_token stop)
{auto opened=openAudioFile(path,stop);if(!opened.decoder)return {opened.error,opened.message,{}};return {MediaError::none,{},metadata(opened.decoder->info)};}
WaveResult readSamplerFile(const std::filesystem::path& path,std::shared_ptr<StreamingCache> cache,std::stop_token stop,std::size_t ramBudget)
{
 auto opened=openAudioFile(path,stop);if(!opened.decoder)return {opened.error,opened.message,{}};
 try
 {
  auto result=metadata(opened.decoder->info);const auto bytes=result->frames*result->channels*sizeof(float);const auto threshold=cache?cache->config().ramThresholdBytes:defaultStreamingConfig().ramThresholdBytes;
  if(bytes>threshold || bytes>ramBudget)
  {
   std::array<float,256*2> block{};
   for(std::size_t bin=0;bin<result->preview.size();++bin)
   {
    const auto first=result->frames*bin/result->preview.size(),end=result->frames*(bin+1)/result->preview.size();
    const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(256,end-first));if(!count)continue;
    if(!opened.decoder->read(first,count,block.data(),stop))return {stop.stop_requested()?MediaError::cancelled:MediaError::invalidFormat,"Wellenform konnte nicht gelesen werden",{}};
    auto& peak=result->preview[bin];for(std::size_t i=0;i<count*result->channels;++i){peak[0]=std::min(peak[0],block[i]);peak[1]=std::max(peak[1],block[i]);}
   }
  }
  if(bytes<=threshold && bytes<=ramBudget)
  {
   result->samples.resize(static_cast<std::size_t>(result->frames*result->channels));
   for(std::uint64_t frame=0;frame<result->frames;frame+=streamBlockFrames)if(!opened.decoder->read(frame,static_cast<std::size_t>(std::min<std::uint64_t>(streamBlockFrames,result->frames-frame)),result->samples.data()+frame*result->channels,stop))return {stop.stop_requested()?MediaError::cancelled:MediaError::invalidFormat,"Audiodatei beim Dekodieren ungültig/abgeschnitten",{}};
  }
  else
  {
   if(!cache)cache=std::make_shared<StreamingCache>();const auto id=cache->impl_->add(std::move(opened.decoder),stop);if(!id)return {MediaError::tooLarge,"Streaming-Ressource nicht vorbereitet (Decoderfehler, Cachebelegung oder 256 Ressourcen)",{}};
   result->stream=std::shared_ptr<SampleStream>(new SampleStream(cache,id,result->frames,result->channels));
  }
  if(!result->stream)for(std::uint64_t f=0;f<result->frames;++f)
  {if((f&4095)==0 && stop.stop_requested())return {MediaError::cancelled,"Audioimport abgebrochen",{}};auto& p=result->preview[f*result->preview.size()/result->frames];for(unsigned ch=0;ch<result->channels;++ch){const auto x=result->samples[f*result->channels+ch];p[0]=std::min(p[0],x);p[1]=std::max(p[1],x);}}
  return {MediaError::none,{},std::move(result)};
 }
 catch(const std::bad_alloc&){return {MediaError::tooLarge,"Speicherbudget für Sampler erschöpft",{}};}
 catch(...){return {MediaError::io,"Sampler-Vorbereitung fehlgeschlagen",{}};}
}
}
