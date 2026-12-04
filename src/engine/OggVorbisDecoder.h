// Private adapter included in AudioFileDecoder.cpp's anonymous namespace.
// All validation, seeking and synthesis execute on existing media/cache workers.
namespace vorbis = juce::OggVorbisNamespace;
class OggVorbisDecoder final : public AudioFileDecoder
{
public:
 explicit OggVorbisDecoder(std::shared_ptr<DiskFile> file) : file_(std::move(file)) {}
 ~OggVorbisDecoder() override { if (opened_) vorbis::ov_clear(&decoder_); }
 bool initialise(std::stop_token stop)
 {
  begin(stop, std::chrono::seconds(30));
  if (file_->size() > 1024ull*1024*1024 || !validatePages()) return false;
  const vorbis::ov_callbacks callbacks{readInput, seekInput, nullptr, tellInput};
  if (vorbis::ov_open_callbacks(this, &decoder_, nullptr, 0, callbacks) != 0) return false;
  opened_ = true;
  const auto* data = vorbis::ov_info(&decoder_, 0);
  const auto frames = vorbis::ov_pcm_total(&decoder_, -1);
  if (!okay() || !data || vorbis::ov_streams(&decoder_) != 1 || !vorbis::ov_seekable(&decoder_) ||
      data->channels != static_cast<int>(info.channels) || data->rate != info.sampleRate ||
      frames < 2 || static_cast<std::uint64_t>(frames) != info.frames) return false;
  if (vorbis::ov_pcm_seek(&decoder_, 0) || vorbis::ov_pcm_tell(&decoder_) != 0) return false;
  return okay();
 }
 bool read(std::uint64_t frame, std::size_t count, float* output, std::stop_token stop) override
 {
  if (wrongThread() || failed_ || count > 8192 || frame > info.frames || count > info.frames-frame) return false;
  begin(stop, std::chrono::seconds(2));
  if (!okay()) return false;
  if (vorbis::ov_pcm_tell(&decoder_) != static_cast<vorbis::ogg_int64_t>(frame))
  {
   // Ultra-short single-audio-page streams can expose libvorbisfile's EOS seek
   // boundary. Reconstruct these positions from zero with <=8192 discarded
   // frames. Longer streams use normal PCM seeking and library bisection.
   const bool shortSource=info.frames<=8192;
   if (vorbis::ov_pcm_seek(&decoder_, shortSource?0:static_cast<vorbis::ogg_int64_t>(frame))) return false;
   if (shortSource)
   {
    std::uint64_t discarded{};
    while (discarded<frame && okay())
    {float** pcm{};int section{-1};const auto got=vorbis::ov_read_float(&decoder_,&pcm,static_cast<int>(frame-discarded),&section);if(got<=0 || section!=0 || static_cast<std::uint64_t>(got)>frame-discarded)return false;discarded+=got;}
   }
  }
  if (vorbis::ov_pcm_tell(&decoder_) != static_cast<vorbis::ogg_int64_t>(frame)) return false;
  std::size_t done{};
  while (done < count && okay())
  {
   float** pcm{}; int section{-1};
   const auto got = vorbis::ov_read_float(&decoder_, &pcm, static_cast<int>(count-done), &section);
   // Never turn decoder holes/errors or premature EOF into successful cached silence.
   if (got <= 0 || static_cast<std::size_t>(got) > count-done || section != 0 || !pcm) { failed_=true; return false; }
   for (long n=0; n<got; ++n) for (unsigned channel=0; channel<info.channels; ++channel)
   {
    const auto value=pcm[channel][n];
    if (!std::isfinite(value)) { failed_=true; return false; }
    output[(done+n)*info.channels+channel]=std::clamp(value,-1.f,1.f);
   }
   done+=static_cast<std::size_t>(got);
  }
  return done==count && okay();
 }
 std::uint64_t diskReads() const noexcept override { return file_->reads(); }
 bool unsupportedCodec() const noexcept { return unsupported_; }
private:
 void begin(std::stop_token stop, std::chrono::seconds budget) { stop_=stop; deadline_=std::chrono::steady_clock::now()+budget; }
 bool okay() { if (stop_.stop_requested() || std::chrono::steady_clock::now()>deadline_) failed_=true; return !failed_; }
 // A complete structural/CRC preflight prevents libvorbisfile's resynchronisation
 // from hiding truncated pages, lost pages, chaining or an unrelated Ogg codec.
 bool validatePages()
 {
  std::array<unsigned char,65307> page{};
  std::array<unsigned char,30> identification{};
  std::array<unsigned char,7> prefix{};
  std::uint64_t position{},packetBytes{},packets{},lastGranule{};
  std::uint32_t serial{},sequence{}; bool continued{},eos{};
  static const auto crcTable=[] {
   std::array<std::uint32_t,256> table{};
   for (unsigned i=0;i<256;++i) {auto value=std::uint32_t(i)<<24;for(int bit=0;bit<8;++bit)value=(value<<1)^((value&0x80000000u)?0x04c11db7u:0);table[i]=value;}return table;
  }();
  while (position<file_->size() && okay())
  {
   if (eos || file_->size()-position<27 || !file_->read(position,page.data(),27,stop_)) return false;
   if (std::memcmp(page.data(),"OggS",4) || page[4]!=0 || (page[5]&~7u)) return false;
   const auto flags=page[5];const auto pageSerial=u32(page.data()+14),pageSequence=u32(page.data()+18);
   if (position==0) { if (flags!=2 || pageSequence!=0) return false; serial=pageSerial; }
   else if ((flags&2) || pageSerial!=serial || pageSequence!=sequence || bool(flags&1)!=continued) return false;
   sequence=pageSequence+1;
   const auto segments=page[26];
   if (file_->size()-position<27u+segments || !file_->read(position+27,page.data()+27,segments,stop_)) return false;
   std::size_t body{}; for(unsigned i=0;i<segments;++i)body+=page[27+i];
   const auto header=27u+segments;const auto size=header+body;
   if (file_->size()-position<size || !file_->read(position+header,page.data()+header,body,stop_)) return false;
   const auto expected=u32(page.data()+22);std::fill_n(page.data()+22,4,0);
   std::uint32_t crc{};for(std::size_t i=0;i<size;++i)crc=(crc<<8)^crcTable[((crc>>24)^page[i])&255];
   if (crc!=expected) return false;
   const auto granule=u64(page.data()+6);
   if (granule!=~std::uint64_t{}) { if (granule<lastGranule || granule>(192000ull*24*60*60)) return false;lastGranule=granule; }
   auto offset=header;
   for(unsigned i=0;i<segments;++i)
   {
    const auto bytes=page[27+i];
    for(unsigned n=0;n<bytes;++n)
    {
     if (packetBytes+n<prefix.size()) prefix[packetBytes+n]=page[offset+n];
     if (packets==0 && packetBytes+n<identification.size()) identification[packetBytes+n]=page[offset+n];
    }
    packetBytes+=bytes;offset+=bytes;
    if (packetBytes>(packets==1?256u*1024:packets==2?128u*1024:64u*1024)) return false;
    continued=bytes==255;
    if (!continued)
    {
     if (packets<3)
     {
      const unsigned type=packets==0?1:packets==1?3:5;
      if (packetBytes<7 || prefix[0]!=type || std::memcmp(prefix.data()+1,"vorbis",6)) { unsupported_=packets==0;return false; }
      if (packets==0)
      {
       if (packetBytes!=30 || u32(identification.data()+7)!=0) return false;
       info.channels=identification[11];info.sampleRate=u32(identification.data()+12);
       const auto shortBlock=identification[28]&15,longBlock=identification[28]>>4;
       if (info.channels<1 || info.channels>2 || info.sampleRate<8000 || info.sampleRate>192000 ||
           shortBlock<6 || longBlock>13 || shortBlock>longBlock || identification[29]!=1) return false;
      }
     }
     else if (!packetBytes || (prefix[0]&1)) return false;
     ++packets;packetBytes=0;prefix.fill(0);
    }
   }
   position+=size;eos=(flags&4)!=0;
   if (eos && (continued || granule==~std::uint64_t{})) return false;
  }
  if (!okay() || position!=file_->size() || !eos || continued || packets<4 || lastGranule<2 ||
      lastGranule>std::uint64_t(info.sampleRate)*24*60*60) return false;
  info.frames=lastGranule;info.fileBytes=file_->size();info.format="OGG Vorbis";
  return true;
 }
 static std::size_t readInput(void* output,std::size_t size,std::size_t count,void* user)
 {
  auto& self=*static_cast<OggVorbisDecoder*>(user);
  if (!self.okay() || !size || size>256*1024 || count>(256*1024)/size) return 0;
  auto bytes=static_cast<std::size_t>(std::min<std::uint64_t>(size*count,self.file_->size()-self.at_));bytes-=bytes%size;
  if (!self.file_->read(self.at_,output,bytes,self.stop_)) {self.failed_=true;return 0;}self.at_+=bytes;return bytes/size;
 }
 static int seekInput(void* user,vorbis::ogg_int64_t offset,int origin)
 {
  auto& self=*static_cast<OggVorbisDecoder*>(user);if (!self.okay()) return -1;
  const auto base=origin==SEEK_SET?0:origin==SEEK_END?static_cast<std::int64_t>(self.file_->size()):origin==SEEK_CUR?static_cast<std::int64_t>(self.at_):-1;
  if (base<0 || offset < -base || offset>static_cast<std::int64_t>(self.file_->size())-base) return -1;
  self.at_=static_cast<std::uint64_t>(base+offset);return 0;
 }
 static long tellInput(void* user) {auto& self=*static_cast<OggVorbisDecoder*>(user);return self.okay()?static_cast<long>(self.at_):-1;}
 std::shared_ptr<DiskFile> file_;vorbis::OggVorbis_File decoder_{};
 std::uint64_t at_{};std::stop_token stop_;std::chrono::steady_clock::time_point deadline_;
 bool opened_{},failed_{},unsupported_{};
};
