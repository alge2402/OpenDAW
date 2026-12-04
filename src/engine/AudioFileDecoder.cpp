#include <opendaw/model/DirectoryAccess.h>
#include "AudioFileDecoder.h"
#include <opendaw/model/Diagnostics.h>
#include <atomic>
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#define DR_MP3_NO_STDIO
#define DR_MP3_FLOAT_OUTPUT
#define DR_MP3_IMPLEMENTATION
#include "../../third_party/dr_libs/dr_mp3.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#define FLAC__NO_DLL
namespace juce::FlacNamespace
{
#include <juce_audio_formats/codecs/flac/stream_decoder.h>
}
namespace juce::OggVorbisNamespace
{
#include <juce_audio_formats/codecs/oggvorbis/vorbisfile.h>
}
namespace opendaw::engine
{
namespace
{
std::atomic<std::uint64_t> ioViolations{};
bool wrongThread() noexcept{if(!diagnostics::isRealtimeThread())return false;++ioViolations;return true;}
constexpr std::uint64_t maxAudioBytes=1ull<<40;
std::uint16_t u16(const unsigned char* p){return p[0]|(p[1]<<8);}
std::uint32_t u32(const unsigned char* p){return p[0]|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);}
std::uint64_t u64(const unsigned char* p){return u32(p)|(std::uint64_t(u32(p+4))<<32);}
std::uint32_t be32(const unsigned char* p){return (std::uint32_t(p[0])<<24)|(p[1]<<16)|(p[2]<<8)|p[3];}
bool tag(const unsigned char* p,const char* s){return !std::memcmp(p,s,4);}
// Local regular-file input. Windows reads are cancellable, overlapped and have a
// 500-ms application deadline; no decoder or file handle enters the RT path.
class DiskFile
{
public:
 explicit DiskFile(const std::filesystem::path& path):access_(model::DirectoryAccess::current()),pin_(model::DirectoryAccess::pinRead(path))
 {
#ifdef _WIN32
  const auto text=path.native();
  if(text.starts_with(L"\\\\")){const bool drive=text.size()>6 && text.starts_with(L"\\\\?\\") && ((text[4]>=L'A' && text[4]<=L'Z') || (text[4]>=L'a' && text[4]<=L'z')) && text[5]==L':' && text[6]==L'\\';if(!drive)return;}
  file_=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
  if(file_==INVALID_HANDLE_VALUE)return;LARGE_INTEGER size{};if(GetFileType(file_)!=FILE_TYPE_DISK || !GetFileSizeEx(file_,&size) || size.QuadPart<0)return;size_=static_cast<std::uint64_t>(size.QuadPart);event_=CreateEventW(nullptr,TRUE,FALSE,nullptr);good_=event_!=nullptr;
#else
  file_=::open(path.c_str(),O_RDONLY|O_NONBLOCK);if(file_<0)return;struct stat s{};if(::fstat(file_,&s) || !S_ISREG(s.st_mode) || s.st_size<0)return;size_=s.st_size;good_=true;
#endif
  if(size_>maxAudioBytes)good_=false;
 }
 ~DiskFile()
 {
#ifdef _WIN32
  if(file_!=INVALID_HANDLE_VALUE)CloseHandle(file_);if(event_)CloseHandle(event_);
#else
  if(file_>=0)::close(file_);
#endif
 }
 bool good() const{return good_;}std::uint64_t size() const{return size_;}std::uint64_t reads() const{return reads_;}
 bool read(std::uint64_t offset,void* bytes,std::size_t count,std::stop_token stop)
 {
  if(wrongThread())return false;
  if(access_ && !access_->active())return false;
  if(!good_ || offset>size_ || count>size_-offset || stop.stop_requested())return false;if(!count)return true;++reads_;
#ifdef _WIN32
  OVERLAPPED op{};op.Offset=static_cast<DWORD>(offset);op.OffsetHigh=static_cast<DWORD>(offset>>32);op.hEvent=event_;ResetEvent(event_);DWORD done{};
  if(!ReadFile(file_,bytes,static_cast<DWORD>(count),&done,&op))
  {
   if(GetLastError()!=ERROR_IO_PENDING)return false;const auto started=GetTickCount64();
   for(;;){const auto status=WaitForSingleObject(event_,10);if(status==WAIT_OBJECT_0)break;if(status!=WAIT_TIMEOUT || stop.stop_requested() || GetTickCount64()-started>=500){CancelIoEx(file_,&op);GetOverlappedResult(file_,&op,&done,TRUE);return false;}}
   if(!GetOverlappedResult(file_,&op,&done,FALSE))return false;
  }
  return done==count;
#else
  std::size_t done=0;while(done<count && !stop.stop_requested()){const auto n=::pread(file_,static_cast<char*>(bytes)+done,count-done,static_cast<off_t>(offset+done));if(n<=0)return false;done+=n;}return done==count;
#endif
 }
private:
 std::shared_ptr<model::DirectoryAccess> access_;std::shared_ptr<void> pin_;
 bool good_{};std::uint64_t size_{},reads_{};
#ifdef _WIN32
 HANDLE file_{INVALID_HANDLE_VALUE},event_{};
#else
 int file_{-1};
#endif
};
// One adapter into the existing DiskFile/AudioFileDecoder/StreamingCache path.
// All indexing, synthesis, allocation and byte callbacks run on preparation/I/O workers.
class Mp3Decoder final:public AudioFileDecoder
{
public:
 explicit Mp3Decoder(std::shared_ptr<DiskFile> file):file_(std::move(file)){}
 ~Mp3Decoder() override{if(initialised_)drmp3_uninit(&decoder_);}
 bool initialise(std::stop_token stop)
 {
  begin(stop,std::chrono::seconds(30));
  if(file_->size()>1024ull*1024*1024)return false;
  const drmp3_allocation_callbacks memory{this,allocate,reallocate,deallocate};
  if(!drmp3_init(&decoder_,readInput,seekInput,tellInput,nullptr,this,&memory))return false;
  initialised_=true;
  if(failed_ || !decoder_.sampleRate || decoder_.sampleRate>48000 || decoder_.channels<1 || decoder_.channels>2)return false;
  info.sampleRate=decoder_.sampleRate;info.channels=decoder_.channels;info.fileBytes=file_->size();info.format="MP3";
  // Validate constant stream geometry and count physical PCM positions. Do not
  // trust an approximate VBR duration or let damaged headers invent a huge song.
  const auto end=decoder_.streamLength;auto at=decoder_.streamStartOffset;
  if(end>file_->size() || at>=end)return false;
  std::array<unsigned char,65536> scan{};std::uint64_t cached=~std::uint64_t{},available{},total{};
  static constexpr unsigned rates[]{44100,48000,32000};
  static constexpr unsigned high[]{0,32,40,48,56,64,80,96,112,128,160,192,224,256,320};
  static constexpr unsigned low[]{0,8,16,24,32,40,48,56,64,80,96,112,128,144,160};
  while(at<end && okay())
  {
   if(end-at<4)return false;
   const unsigned char* h{};
   if(cached==~std::uint64_t{} || at<cached || at+4>cached+available)
   {
    cached=at;available=std::min<std::uint64_t>(scan.size(),end-at);
    if(!file_->read(cached,scan.data(),static_cast<std::size_t>(available),stop_))return false;
   }
   h=scan.data()+(at-cached);
   const auto version=(h[1]>>3)&3,layer=(h[1]>>1)&3,bitrate=h[2]>>4,rate=(h[2]>>2)&3;
   if(h[0]!=255 || (h[1]&224)!=224 || version==1 || layer!=1 || !bitrate || bitrate==15 || rate==3)return false;
   const auto hz=rates[rate]/(version==3?1:version==2?2:4);
   const auto channels=(h[3]>>6)==3?1u:2u;
   if(hz!=info.sampleRate || channels!=info.channels)return false;
   const auto bytes=(version==3?144000u:72000u)*(version==3?high[bitrate]:low[bitrate])/hz+((h[2]>>1)&1);
   if(bytes<4 || bytes>end-at)return false;
   total+=version==3?1152:576;at+=bytes;
   if(total>std::uint64_t(info.sampleRate)*24*60*60)return false;
  }
  if(!okay() || at!=end || !total)return false;
  if(decoder_.totalPCMFrameCount!=DRMP3_UINT64_MAX && decoder_.totalPCMFrameCount!=total)return false;
  const auto removed=std::uint64_t(decoder_.delayInPCMFrames)+decoder_.paddingInPCMFrames;
  if(total<removed+2)return false;
  decoder_.totalPCMFrameCount=total;info.frames=total-removed;
  info.encoderDelayFrames=decoder_.delayInPCMFrames;info.endPaddingFrames=decoder_.paddingInPCMFrames;
  drmp3_uint32 points=static_cast<drmp3_uint32>(std::clamp<std::uint64_t>(info.frames/std::max(1u,info.sampleRate/4)+1,1,4096));
  index_.resize(points);
  if(!drmp3_calculate_seek_points(&decoder_,&points,index_.data()) || !okay() || !drmp3_bind_seek_table(&decoder_,points,index_.data()))return false;
  info.seekIndexBytes=index_.size()*sizeof(drmp3_seek_point);
  if(!drmp3_seek_to_pcm_frame(&decoder_,0))return false;
  cursor_=0;return okay();
 }
 bool read(std::uint64_t frame,std::size_t count,float* out,std::stop_token stop) override
 {
  if(wrongThread() || failed_ || count>8192 || frame>info.frames || count>info.frames-frame)return false;
  begin(stop,std::chrono::seconds(2));
  if(frame!=cursor_ && !drmp3_seek_to_pcm_frame(&decoder_,frame))return false;
  if(drmp3_read_pcm_frames_f32(&decoder_,count,out)!=count || !okay())return false;
  cursor_=frame+count;
  for(std::size_t n=0;n<count*info.channels;++n){if(!std::isfinite(out[n]))return false;out[n]=std::clamp(out[n],-1.f,1.f);}
  return true;
 }
 std::uint64_t diskReads() const noexcept override{return file_->reads();}
private:
 void begin(std::stop_token stop,std::chrono::seconds budget){stop_=stop;deadline_=std::chrono::steady_clock::now()+budget;}
 bool okay(){if(stop_.stop_requested() || std::chrono::steady_clock::now()>deadline_)failed_=true;return !failed_;}
 static size_t readInput(void* user,void* output,size_t bytes)
 {
  auto& d=*static_cast<Mp3Decoder*>(user);if(!d.okay() || bytes>256*1024)return 0;
  const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(bytes,d.file_->size()-d.at_));
  if(!d.file_->read(d.at_,output,count,d.stop_)){d.failed_=true;return 0;}d.at_+=count;return count;
 }
 static drmp3_bool32 seekInput(void* user,int offset,drmp3_seek_origin origin)
 {
  auto& d=*static_cast<Mp3Decoder*>(user);if(!d.okay())return DRMP3_FALSE;
  const auto base=origin==DRMP3_SEEK_SET?0:origin==DRMP3_SEEK_END?static_cast<std::int64_t>(d.file_->size()):static_cast<std::int64_t>(d.at_);
  const auto next=base+offset;if(next<0 || std::uint64_t(next)>d.file_->size())return DRMP3_FALSE;d.at_=static_cast<std::uint64_t>(next);return DRMP3_TRUE;
 }
 static drmp3_bool32 tellInput(void* user,drmp3_int64* at){*at=static_cast<drmp3_int64>(static_cast<Mp3Decoder*>(user)->at_);return DRMP3_TRUE;}
 struct alignas(std::max_align_t) Allocation {std::size_t size;};
 static void* allocate(size_t size,void* user)
 {
  auto& d=*static_cast<Mp3Decoder*>(user);if(wrongThread() || size>256*1024 || size>512*1024-d.allocated_)return nullptr;
  auto* p=static_cast<Allocation*>(std::malloc(sizeof(Allocation)+size));if(!p)return nullptr;p->size=size;d.allocated_+=size;return p+1;
 }
 static void deallocate(void* pointer,void* user)
 {if(!pointer)return;auto* p=static_cast<Allocation*>(pointer)-1;static_cast<Mp3Decoder*>(user)->allocated_-=p->size;std::free(p);}
 static void* reallocate(void* pointer,size_t size,void* user)
 {
  if(!pointer)return allocate(size,user);if(!size){deallocate(pointer,user);return nullptr;}
  auto* old=static_cast<Allocation*>(pointer)-1;auto& d=*static_cast<Mp3Decoder*>(user);
  if(wrongThread() || size>256*1024 || size>512*1024-(d.allocated_-old->size))return nullptr;
  const auto previous=old->size;auto* p=static_cast<Allocation*>(std::realloc(old,sizeof(Allocation)+size));
  if(!p)return nullptr;p->size=size;d.allocated_=d.allocated_-previous+size;return p+1;
 }
 std::shared_ptr<DiskFile> file_;drmp3 decoder_{};std::vector<drmp3_seek_point> index_;
 std::uint64_t at_{},cursor_{};std::size_t allocated_{};std::stop_token stop_;
 std::chrono::steady_clock::time_point deadline_;bool initialised_{},failed_{};
};
#include "OggVorbisDecoder.h"
class WaveDecoder final:public AudioFileDecoder
{
public:
 explicit WaveDecoder(std::shared_ptr<DiskFile> file):file_(std::move(file)){}
 bool initialise(std::stop_token stop)
 {
  std::array<unsigned char,64> h{};if(!file_->read(0,h.data(),12,stop) || !tag(h.data()+8,"WAVE"))return false;
  const bool rf64=tag(h.data(),"RF64");if(!rf64 && !tag(h.data(),"RIFF"))return false;
  std::uint64_t end=rf64?file_->size():8ull+u32(h.data()+4),rfData{};if(end<12 || end>file_->size())return false;
  std::uint64_t offset=12,dataBytes{};unsigned chunks=0;
  while(offset+8<=end && ++chunks<=4096)
  {
   if(!file_->read(offset,h.data(),8,stop))return false;auto length=std::uint64_t(u32(h.data()+4));const auto payload=offset+8;
   if(rf64 && tag(h.data(),"data") && length==0xffffffffu)length=rfData;
   if(length>end-payload)return false;
   if(tag(h.data(),"ds64") && rf64){if(length<28 || !file_->read(payload,h.data(),28,stop))return false;end=8+u64(h.data());rfData=u64(h.data()+8);if(end<12 || end>file_->size())return false;}
   else if(tag(h.data(),"fmt "))
   {
    if(length<16 || !file_->read(payload,h.data(),static_cast<std::size_t>(std::min<std::uint64_t>(length,40)),stop))return false;
    encoding_=u16(h.data());info.channels=u16(h.data()+2);info.sampleRate=u32(h.data()+4);alignment_=u16(h.data()+12);info.bits=u16(h.data()+14);
    if(encoding_==0xfffe){static constexpr unsigned char tail[]{0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};if(length<40 || u16(h.data()+16)<22 || u16(h.data()+18)!=info.bits || std::memcmp(h.data()+28,tail,12))return false;encoding_=u32(h.data()+24);}
   }
   else if(tag(h.data(),"data")){data_=payload;dataBytes=length;}
   offset=payload+length+(length&1);
  }
  if(chunks>4096 || !data_ || !dataBytes || (info.channels!=1 && info.channels!=2) || !info.sampleRate || info.sampleRate>384000 || alignment_!=info.channels*(info.bits/8) || !alignment_ || dataBytes%alignment_)return false;
  if((encoding_==1 && info.bits!=8 && info.bits!=16 && info.bits!=24 && info.bits!=32) || (encoding_==3 && info.bits!=32 && info.bits!=64) || (encoding_!=1 && encoding_!=3))return false;
  info.frames=dataBytes/alignment_;info.fileBytes=file_->size();info.format=rf64?"RF64":encoding_==3?"WAV Float":"WAV PCM";return info.frames>=2 && info.frames<=maxAudioBytes/(info.channels*sizeof(float));
 }
 bool read(std::uint64_t frame,std::size_t count,float* out,std::stop_token stop) override
 {
  if(wrongThread())return false;
  if(frame>info.frames || count>info.frames-frame)return false;const auto bytes=info.bits/8;std::size_t done=0;
  while(done<count)
  {
   const auto n=std::min<std::size_t>(count-done,buffer_.size()/alignment_);if(!file_->read(data_+(frame+done)*alignment_,buffer_.data(),n*alignment_,stop))return false;
   for(std::size_t i=0;i<n*info.channels;++i){const auto* p=buffer_.data()+i*bytes;double value{};
    if(encoding_==1){if(info.bits==8)value=(int(p[0])-128)/128.0;else if(info.bits==16)value=std::bit_cast<std::int16_t>(u16(p))/32768.0;else if(info.bits==24){auto v=std::int32_t(p[0]|(p[1]<<8)|(p[2]<<16));if(v&0x800000)v-=0x1000000;value=v/8388608.0;}else value=std::bit_cast<std::int32_t>(u32(p))/2147483648.0;}
    else value=info.bits==32?std::bit_cast<float>(u32(p)):std::bit_cast<double>(u64(p));
    if(!std::isfinite(value))return false;out[done*info.channels+i]=static_cast<float>(std::clamp(value,-1.0,1.0));
   }done+=n;
  }return true;
 }
 std::uint64_t diskReads() const noexcept override{return file_->reads();}
private:
 std::shared_ptr<DiskFile> file_;std::uint64_t data_{};unsigned encoding_{},alignment_{};std::array<unsigned char,65536> buffer_{};
};
class Input final:public juce::InputStream
{
public:
 explicit Input(std::shared_ptr<DiskFile> file,std::stop_token stop):file_(std::move(file)),stop_(stop){}
 juce::int64 getTotalLength() override{return static_cast<juce::int64>(file_->size());}
 juce::int64 getPosition() override{return static_cast<juce::int64>(at_);}
 bool setPosition(juce::int64 p) override{if(p<0 || static_cast<std::uint64_t>(p)>file_->size())return false;at_=p;return true;}
 bool isExhausted() override{return at_>=file_->size() || failed;}
 int read(void* bytes,int maximum) override{if(maximum<=0)return 0;const auto count=static_cast<int>(std::min<std::uint64_t>(maximum,file_->size()-at_));if(!file_->read(at_,bytes,count,stop_)){failed=true;return 0;}at_+=count;return count;}
 void token(std::stop_token stop){stop_=stop;failed=false;}
 bool failed{};
private:
 std::shared_ptr<DiskFile> file_;std::stop_token stop_;std::uint64_t at_{};
};
// Use the existing bundled libFLAC C API directly: JUCE 8's FlacReader
// narrows seek offsets/lengths to 32 bits and hides CRC/decode failures.
class FlacDecoder final:public AudioFileDecoder
{
 using F=juce::FlacNamespace::FLAC__StreamDecoder;
public:
 explicit FlacDecoder(std::shared_ptr<DiskFile> file):file_(std::move(file)){}
 ~FlacDecoder() override{if(decoder_)juce::FlacNamespace::FLAC__stream_decoder_delete(decoder_);}
 bool initialise(std::stop_token stop)
 {
  using namespace juce::FlacNamespace;stop_=stop;decoder_=FLAC__stream_decoder_new();if(!decoder_)return false;
  if(FLAC__stream_decoder_init_stream(decoder_,readInput,seekInput,tellInput,lengthInput,eofInput,writeFrame,metadataFrame,errorFrame,this)!=FLAC__STREAM_DECODER_INIT_STATUS_OK)return false;
  if(!FLAC__stream_decoder_process_until_end_of_metadata(decoder_) || failed_ || stop.stop_requested() || !info.frames)return false;
  info.fileBytes=file_->size();info.format="FLAC";return info.channels>=1 && info.channels<=2 && info.sampleRate>=1 && info.sampleRate<=384000 && info.frames>=2 && info.frames<=maxAudioBytes/(info.channels*sizeof(float));
 }
 bool read(std::uint64_t frame,std::size_t count,float* out,std::stop_token stop) override
 {
  if(wrongThread())return false;
  using namespace juce::FlacNamespace;if(failed_ || frame>info.frames || count>info.frames-frame || stop.stop_requested())return false;stop_=stop;readsLeft_=256;steps_=0;
  while(count && !stop.stop_requested())
  {
   if(frame<start_ || frame>=start_+buffered_)
   {
    if(!buffered_ || frame!=start_+buffered_){buffered_=0;if(!FLAC__stream_decoder_seek_absolute(decoder_,frame))return false;}
    else {buffered_=0;if(!FLAC__stream_decoder_process_single(decoder_))return false;}
    if(failed_ || ++steps_>1024)return false;if(!buffered_){if(FLAC__stream_decoder_get_state(decoder_)==FLAC__STREAM_DECODER_END_OF_STREAM)return false;continue;}
    if(frame<start_ || frame>=start_+buffered_)return false;
   }
   const auto n=std::min<std::size_t>(count,static_cast<std::size_t>(start_+buffered_-frame));std::copy_n(buffer_.data()+(frame-start_)*info.channels,n*info.channels,out);out+=n*info.channels;frame+=n;count-=n;
  }return !count && !failed_;
 }
 std::uint64_t diskReads() const noexcept override{return file_->reads();}
private:
 static juce::FlacNamespace::FLAC__StreamDecoderReadStatus readInput(const F*,unsigned char buffer[],std::size_t* bytes,void* user)
 {
  using namespace juce::FlacNamespace;auto& d=*static_cast<FlacDecoder*>(user);if(d.stop_.stop_requested() || !d.readsLeft_--){d.failed_=true;return FLAC__STREAM_DECODER_READ_STATUS_ABORT;}
  const auto n=static_cast<std::size_t>(std::min<std::uint64_t>(*bytes,d.file_->size()-d.at_));if(!n){*bytes=0;return FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;}
  if(!d.file_->read(d.at_,buffer,n,d.stop_)){d.failed_=true;return FLAC__STREAM_DECODER_READ_STATUS_ABORT;}d.at_+=n;*bytes=n;return FLAC__STREAM_DECODER_READ_STATUS_CONTINUE;
 }
 static juce::FlacNamespace::FLAC__StreamDecoderSeekStatus seekInput(const F*,juce::FlacNamespace::FLAC__uint64 offset,void* user)
 {using namespace juce::FlacNamespace;auto& d=*static_cast<FlacDecoder*>(user);if(offset>d.file_->size())return FLAC__STREAM_DECODER_SEEK_STATUS_ERROR;d.at_=offset;return FLAC__STREAM_DECODER_SEEK_STATUS_OK;}
 static juce::FlacNamespace::FLAC__StreamDecoderTellStatus tellInput(const F*,juce::FlacNamespace::FLAC__uint64* offset,void* user)
 {*offset=static_cast<FlacDecoder*>(user)->at_;return juce::FlacNamespace::FLAC__STREAM_DECODER_TELL_STATUS_OK;}
 static juce::FlacNamespace::FLAC__StreamDecoderLengthStatus lengthInput(const F*,juce::FlacNamespace::FLAC__uint64* size,void* user)
 {*size=static_cast<FlacDecoder*>(user)->file_->size();return juce::FlacNamespace::FLAC__STREAM_DECODER_LENGTH_STATUS_OK;}
 static juce::FlacNamespace::FLAC__bool eofInput(const F*,void* user){auto& d=*static_cast<FlacDecoder*>(user);return d.at_>=d.file_->size() || d.failed_ || d.stop_.stop_requested();}
 static void metadataFrame(const F*,const juce::FlacNamespace::FLAC__StreamMetadata* m,void* user)
 {
  auto& d=*static_cast<FlacDecoder*>(user);if(m->type!=juce::FlacNamespace::FLAC__METADATA_TYPE_STREAMINFO)return;const auto& s=m->data.stream_info;
  if(s.channels<1 || s.channels>2 || s.max_blocksize<16 || s.max_blocksize>65535 || (s.bits_per_sample!=8 && s.bits_per_sample!=16 && s.bits_per_sample!=24)){d.failed_=true;return;}
  d.info.frames=s.total_samples;d.info.channels=s.channels;d.info.sampleRate=s.sample_rate;d.info.bits=s.bits_per_sample;d.fixedBlock_=s.max_blocksize;
  try{d.buffer_.resize(static_cast<std::size_t>(s.max_blocksize)*s.channels);}catch(...){d.failed_=true;}
 }
 static juce::FlacNamespace::FLAC__StreamDecoderWriteStatus writeFrame(const F*,const juce::FlacNamespace::FLAC__Frame* frame,const juce::FlacNamespace::FLAC__int32* const channels[],void* user)
 {
  using namespace juce::FlacNamespace;auto& d=*static_cast<FlacDecoder*>(user);if(d.failed_ || frame->header.channels!=d.info.channels || frame->header.bits_per_sample!=d.info.bits || frame->header.blocksize>d.fixedBlock_)return FLAC__STREAM_DECODER_WRITE_STATUS_ABORT;
  d.start_=frame->header.number_type==FLAC__FRAME_NUMBER_TYPE_SAMPLE_NUMBER?frame->header.number.sample_number:std::uint64_t(frame->header.number.frame_number)*d.fixedBlock_;d.buffered_=frame->header.blocksize;
  const auto divisor=static_cast<double>(std::uint64_t{1}<<(d.info.bits-1));for(std::size_t n=0;n<d.buffered_;++n)for(unsigned c=0;c<d.info.channels;++c)d.buffer_[n*d.info.channels+c]=static_cast<float>(channels[c][n]/divisor);
  return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
 }
 static void errorFrame(const F*,juce::FlacNamespace::FLAC__StreamDecoderErrorStatus,void* user){static_cast<FlacDecoder*>(user)->failed_=true;}
 std::shared_ptr<DiskFile> file_;F* decoder_{};std::stop_token stop_;std::uint64_t at_{},start_{};std::uint32_t buffered_{},fixedBlock_{},readsLeft_{256},steps_{};bool failed_{};std::vector<float> buffer_;
};
class JuceDecoder final:public AudioFileDecoder
{
public:
 std::shared_ptr<DiskFile> file;Input* input{};std::unique_ptr<juce::AudioFormatReader> reader;
 bool read(std::uint64_t frame,std::size_t count,float* out,std::stop_token stop) override
 {
  if(wrongThread())return false;
  if(count>8192 || frame>info.frames || count>info.frames-frame || stop.stop_requested())return false;input->token(stop);float* channels[]{scratch_.data(),scratch_.data()+8192};
  if(!reader->read(channels,static_cast<int>(info.channels),static_cast<juce::int64>(frame),static_cast<int>(count)) || input->failed || stop.stop_requested())return false;
  for(std::size_t i=0;i<count;++i)for(std::uint32_t ch=0;ch<info.channels;++ch){const auto x=channels[ch][i];if(!std::isfinite(x))return false;out[i*info.channels+ch]=std::clamp(x,-1.f,1.f);}return true;
 }
 std::uint64_t diskReads() const noexcept override{return file->reads();}
private:std::array<float,16384> scratch_{};
};
}
std::uint64_t samplerIoThreadViolations() noexcept{return ioViolations.load();}
DecoderResult openAudioFile(const std::filesystem::path& path,std::stop_token stop)
{
 try
 {
  if(wrongThread())return {{},MediaError::io,"Audiodecoder darf nicht auf dem Audiothread laufen"};
  auto disk=std::make_shared<DiskFile>(path);if(!disk->good()){diagnostics::event(diagnostics::Level::error,"media","AUDIO_SOURCE_UNAVAILABLE",diagnostics::assetName(path),"io");return {{},MediaError::io,"Audiodatei nicht lesbar (lokale Datei bis 1 TiB erforderlich)"};}std::array<unsigned char,64> h{};
  if(!disk->read(0,h.data(),12,stop))return {{},stop.stop_requested()?MediaError::cancelled:MediaError::invalidFormat,"Audioheader nicht lesbar"};
  if((tag(h.data(),"RIFF") || tag(h.data(),"RF64")) && tag(h.data()+8,"WAVE"))
  {auto decoder=std::make_unique<WaveDecoder>(disk);if(!decoder->initialise(stop))return {{},MediaError::invalidFormat,"WAV/RF64: ungültiger, abgeschnittener oder nicht unterstützter Header"};return {std::move(decoder)};}
  if(std::memcmp(h.data(),"ID3",3)==0 || (h[0]==255 && (h[1]&224)==224) || juce::String::fromUTF8(reinterpret_cast<const char*>(path.extension().u8string().c_str())).equalsIgnoreCase(".mp3"))
  {auto decoder=std::make_unique<Mp3Decoder>(disk);if(!decoder->initialise(stop)){diagnostics::event(stop.stop_requested()?diagnostics::Level::info:diagnostics::Level::error,"media",stop.stop_requested()?"MP3_PREPARE_CANCELLED":"MP3_PREPARE_FAILED",diagnostics::assetName(path),stop.stop_requested()?"cancelled":"invalidData");return {{},stop.stop_requested()?MediaError::cancelled:MediaError::invalidFormat,"MP3: ungültige/abgeschnittene Layer-III-Datei, wechselnde Streamparameter oder Vorbereitungsbudget überschritten"};}return {std::move(decoder)};}
  if(tag(h.data(),"OggS") || juce::String::fromUTF8(reinterpret_cast<const char*>(path.extension().u8string().c_str())).equalsIgnoreCase(".ogg") || juce::String::fromUTF8(reinterpret_cast<const char*>(path.extension().u8string().c_str())).equalsIgnoreCase(".oga"))
  {
   // Content dispatch also works for extensionless C2 assets. This codec is
   // deliberately excluded by OGG_VORBIS_SUPPORT.md and bundled FLAC__HAS_OGG=0.
   // Inspect the first packet only; never reinterpret it as Vorbis or transcode.
   if(tag(h.data(),"OggS")&&disk->read(0,h.data(),std::size_t(std::min<std::uint64_t>(h.size(),disk->size())),stop))
   {
    const auto packet=27u+h[26];std::array<unsigned char,5> signature{};
    if(packet<=disk->size()&&signature.size()<=disk->size()-packet&&disk->read(packet,signature.data(),signature.size(),stop)&&signature[0]==0x7f&&std::memcmp(signature.data()+1,"FLAC",4)==0)
     return {{},MediaError::unsupported,"Ogg/FLAC: nicht unterstützt (gebündelte libFLAC ohne Ogg); native FLAC oder WAV verwenden"};
   }
   auto decoder=std::make_unique<OggVorbisDecoder>(disk);
   if(!decoder->initialise(stop))
   {
    const bool unsupported=decoder->unsupportedCodec();
    diagnostics::event(stop.stop_requested()?diagnostics::Level::info:diagnostics::Level::error,"media",stop.stop_requested()?"VORBIS_PREPARE_CANCELLED":unsupported?"OGG_CODEC_UNSUPPORTED":"VORBIS_PREPARE_FAILED",diagnostics::assetName(path),stop.stop_requested()?"cancelled":unsupported?"unsupported":"invalidData");
    return {{},stop.stop_requested()?MediaError::cancelled:unsupported?MediaError::unsupported:MediaError::invalidFormat,unsupported?"Ogg: nur Vorbis unterstützt; Opus und andere Ogg-Codecs sind nicht freigeschaltet":"Ogg Vorbis: beschädigte/abgeschnittene Datei, nicht unterstützte Streamparameter oder Vorbereitungsbudget überschritten"};
   }
   return {std::move(decoder)};
  }
  const bool aiff=tag(h.data(),"FORM") && (tag(h.data()+8,"AIFF") || tag(h.data()+8,"AIFC"));const bool flac=tag(h.data(),"fLaC");
  if(!aiff && !flac)return {{},MediaError::unsupported,"Unterstützt: WAV/RF64 PCM/Float, AIFF/AIF, FLAC, MP3 (Layer III) und Ogg Vorbis."};
  if(aiff && (8ull+be32(h.data()+4)>disk->size() || be32(h.data()+4)<4))return {{},MediaError::invalidFormat,"AIFF-Datei abgeschnitten"};
  if(aiff)
  {
   std::uint64_t at=12,dataBytes{},frames{};unsigned channels{},bits{},chunks{};const auto end=8ull+be32(h.data()+4);
   while(at+8<=end && ++chunks<=4096)
   {
    if(!disk->read(at,h.data(),8,stop))return {{},MediaError::invalidFormat,"AIFF-Chunk nicht lesbar"};const auto size=std::uint64_t(be32(h.data()+4));const auto payload=at+8;if(size>end-payload)return {{},MediaError::invalidFormat,"AIFF-Chunk abgeschnitten"};
    if(tag(h.data(),"COMM")){if(size<18 || !disk->read(payload,h.data(),static_cast<std::size_t>(std::min<std::uint64_t>(size,22)),stop))return {{},MediaError::invalidFormat,"AIFF COMM ungültig"};channels=(h[0]<<8)|h[1];frames=be32(h.data()+2);bits=(h[6]<<8)|h[7];if(size>=22 && !tag(h.data()+18,"NONE") && !tag(h.data()+18,"twos") && !tag(h.data()+18,"sowt") && !tag(h.data()+18,"fl32") && !tag(h.data()+18,"FL32"))return {{},MediaError::unsupported,"AIFF-Kompression nicht unterstützt"};}
    else if(tag(h.data(),"SSND")){if(size<8 || !disk->read(payload,h.data(),8,stop) || be32(h.data())>size-8)return {{},MediaError::invalidFormat,"AIFF SSND ungültig"};dataBytes=size-8-be32(h.data());}
    at=payload+size+(size&1);
   }
   if(chunks>4096 || channels<1 || channels>2 || (bits!=8 && bits!=16 && bits!=24 && bits!=32) || frames<2 || frames*channels*(bits/8)>dataBytes)return {{},MediaError::invalidFormat,"AIFF: PCM 8/16/24/32 oder Float32 Mono/Stereo, vollständige Daten erforderlich"};
  }
  if(flac)
  {
   if(!disk->read(0,h.data(),42,stop) || (h[4]&0x7f)!=0 || (h[5]<<16|h[6]<<8|h[7])!=34)return {{},MediaError::invalidFormat,"FLAC STREAMINFO ungültig"};
   const auto bits=((h[20]&1)<<4)|(h[21]>>4);if(bits+1!=8 && bits+1!=16 && bits+1!=24)return {{},MediaError::unsupported,"FLAC: 8/16/24 Bit unterstützt"};
  }
  if(flac){auto decoder=std::make_unique<FlacDecoder>(disk);if(!decoder->initialise(stop))return {{},MediaError::invalidFormat,"FLAC: Decoder-/Metadatenfehler"};return {std::move(decoder)};}
  auto result=std::make_unique<JuceDecoder>();result->file=disk;auto stream=std::make_unique<Input>(disk,stop);result->input=stream.get();
  juce::AiffAudioFormat format;result->reader.reset(format.createReaderFor(stream.release(),true));
  if(!result->reader)return {{},MediaError::invalidFormat,"AIFF/FLAC-Decoder konnte Datei nicht öffnen"};
  const auto& reader=*result->reader;if(reader.numChannels<1 || reader.numChannels>2 || reader.sampleRate<1 || reader.sampleRate>384000 || std::floor(reader.sampleRate)!=reader.sampleRate || reader.lengthInSamples<2 || static_cast<std::uint64_t>(reader.lengthInSamples)>maxAudioBytes/(reader.numChannels*sizeof(float)))return {{},MediaError::unsupported,"Audio: Mono/Stereo, 1..384000 Hz, maximal 1 TiB PCM erforderlich"};
  result->info={static_cast<std::uint64_t>(reader.lengthInSamples),disk->size(),reader.numChannels,static_cast<std::uint32_t>(reader.sampleRate),reader.bitsPerSample,aiff?"AIFF":"FLAC"};return {std::move(result)};
 }
 catch(const std::bad_alloc&){return {{},MediaError::tooLarge,"Speicher für Audiodecoder erschöpft"};}
 catch(...){return {{},MediaError::io,"Audiodecoder fehlgeschlagen"};}
}
}
