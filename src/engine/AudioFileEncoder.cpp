#include "AudioFileEncoder.h"
#include <opendaw/engine/SongCover.h>
#include <fstream>
#include <opendaw/model/Diagnostics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_graphics/juce_graphics.h>
#include "../../third_party/lame/lame-RELEASE__4_0/include/lame.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <string_view>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#define FLAC__NO_DLL
namespace juce::FlacNamespace
{
#include <juce_audio_formats/codecs/flac/stream_encoder.h>
}
namespace opendaw::engine
{
namespace
{
namespace fl=juce::FlacNamespace;
using Bytes=std::vector<std::uint8_t>;
void little(Bytes& b,std::uint64_t n,unsigned count){for(unsigned i=0;i<count;++i)b.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void sync(Bytes& b,std::size_t n){for(int i=3;i>=0;--i)b.push_back(static_cast<std::uint8_t>((n>>(7*i))&127));}
void raw(Bytes& b,const char* s,std::size_t n){b.insert(b.end(),s,s+n);}
void chunk(Bytes& b,const char* name,const Bytes& value){raw(b,name,4);little(b,value.size(),4);b.insert(b.end(),value.begin(),value.end());if(value.size()&1)b.push_back(0);}
class FileOutput final:public EncoderOutput
{
public:
    explicit FileOutput(std::FILE* f):file_(f){}
    bool write(const void* p,std::size_t n) override{if(std::fwrite(p,1,n,file_)==n)return true;failed_=true;return false;}
    std::int64_t position() override
    {
#ifdef _WIN32
        return _ftelli64(file_);
#else
        return ftello(file_);
#endif
    }
    bool seek(std::uint64_t n) override
    {
        if(n>std::uint64_t(std::numeric_limits<std::int64_t>::max()))return false;
#ifdef _WIN32
        const bool ok=_fseeki64(file_,static_cast<std::int64_t>(n),SEEK_SET)==0;
#else
        const bool ok=fseeko(file_,static_cast<off_t>(n),SEEK_SET)==0;
#endif
        failed_|=!ok;return ok;
    }
    bool failed() const override{return failed_ || std::ferror(file_);}
private:std::FILE* file_;bool failed_{};
};
bool writeBytes(EncoderOutput& f,const Bytes& b){return b.empty() || f.write(b.data(),b.size());}
std::int64_t position(EncoderOutput& f){return f.position();}
bool seek(EncoderOutput& f,std::uint64_t n){return f.seek(n);}

class Quantizer
{
public:
    std::int32_t pcm(float x,unsigned bits,AudioExportResult& r)
    {
        measure(x,r);const double scale=double(std::uint32_t{1}<<(bits-1));
        auto uniform=[&]{random_^=random_>>12;random_^=random_<<25;random_^=random_>>27;return double((random_*2685821657736338717ull)>>32)/4294967296.0;};
        if(x<-1 || x>=1)++r.clippedSamples;const auto dither=uniform()-uniform();
        return static_cast<std::int32_t>(std::clamp(std::round(double(x)*scale+dither),-scale,scale-1));
    }
    static void measure(float x,AudioExportResult& r){r.peak=std::max(r.peak,double(std::abs(x)));}
private:std::uint64_t random_{0x8dbdfcb2ee231465ull};
};
Bytes info(const model::SongMetadata& m)
{
    Bytes values;raw(values,"INFO",4);const auto fields=model::metadataFields(m);
    // RIFF INFO has no interoperable mapping for every ID3/Vorbis field.
    constexpr const char* names[]{"INAM","IART","IPRD",nullptr,"ICRD","IGNR","ITRK",nullptr,nullptr,"ICMT","ICOP",nullptr};
    for(std::size_t i=0;i<fields.size();++i)if(names[i] && !fields[i]->empty()){Bytes text(fields[i]->begin(),fields[i]->end());text.push_back(0);chunk(values,names[i],text);}
    Bytes result;if(values.size()>4)chunk(result,"LIST",values);return result;
}
class WaveEncoder final:public AudioFileEncoder
{
public:
    WaveEncoder(EncoderOutput& f,const AudioExportOptions& o,const model::SongMetadata& m,std::uint64_t frames):file_(f),channels_(o.channels),bits_(o.encoding==WaveEncoding::pcm16?16:o.encoding==WaveEncoding::pcm24?24:32),floating_(o.encoding==WaveEncoding::float32)
    {
        auto tags=info(m);const auto bytes=frames*channels_*(bits_/8);const auto size=(floating_?58u:44u)+tags.size();
        if(bytes>std::numeric_limits<std::uint32_t>::max()-size)throw std::runtime_error("WAV überschreitet die RIFF-Grenze");
        Bytes h;raw(h,"RIFF",4);little(h,bytes+size-8,4);raw(h,"WAVEfmt ",8);little(h,floating_?18:16,4);little(h,floating_?3:1,2);little(h,channels_,2);little(h,o.sampleRate,4);little(h,o.sampleRate*channels_*(bits_/8),4);little(h,channels_*(bits_/8),2);little(h,bits_,2);
        if(floating_){little(h,0,2);raw(h,"fact",4);little(h,4,4);little(h,frames,4);}h.insert(h.end(),tags.begin(),tags.end());raw(h,"data",4);little(h,bytes,4);
        if(!writeBytes(file_,h))throw std::runtime_error("WAV-Header konnte nicht geschrieben werden");
    }
    bool write(const float* l,const float* r,int n,AudioExportResult& result) override
    {
        if(n<0 || n>256)return false;std::array<unsigned char,256*2*4> bytes{};std::size_t count=0;
        for(int i=0;i<n;++i)for(unsigned c=0;c<channels_;++c)
        {
            const auto x=channels_==1?(l[i]+r[i])*.5f:c?r[i]:l[i];if(!std::isfinite(x))return false;std::uint32_t v{};
            if(floating_){Quantizer::measure(x,result);v=std::bit_cast<std::uint32_t>(x);}else v=static_cast<std::uint32_t>(q_.pcm(x,bits_,result));
            for(unsigned b=0;b<bits_/8;++b)bytes[count++]=static_cast<unsigned char>(v>>(b*8));
        }
        return file_.write(bytes.data(),count);
    }
    bool finish(AudioExportResult&) override{return !file_.failed();}
private:EncoderOutput& file_;unsigned channels_,bits_;bool floating_;Quantizer q_;
};
class FlacEncoder final:public AudioFileEncoder
{
public:
    FlacEncoder(EncoderOutput& f,const AudioExportOptions& o,const model::SongMetadata& metadata,std::uint64_t frames):file_(f),channels_(o.channels),bits_(o.encoding==WaveEncoding::pcm16?16:24)
    {
        encoder_=fl::FLAC__stream_encoder_new();if(!encoder_)throw std::runtime_error("FLAC-Encoder nicht verfügbar");
        try
        {
            for(std::size_t i=0;i<model::songMetadataFieldCount;++i)
            {
                const auto& field=*model::metadataFields(metadata)[i];if(field.empty())continue;
                constexpr const char* names[]{"TITLE","ARTIST","ALBUM","ALBUMARTIST","DATE","GENRE","TRACKNUMBER","DISCNUMBER","COMPOSER","COMMENT","COPYRIGHT","ISRC"};tags_.push_back(std::string(names[i])+"="+field);
            }
            for(auto& tag:tags_)entries_.push_back({static_cast<fl::FLAC__uint32>(tag.size()),reinterpret_cast<fl::FLAC__byte*>(tag.data())});
            comments_.type=fl::FLAC__METADATA_TYPE_VORBIS_COMMENT;comments_.data.vorbis_comment.num_comments=static_cast<fl::FLAC__uint32>(entries_.size());comments_.data.vorbis_comment.comments=entries_.data();
            comments_.length=8;for(const auto& entry:entries_)comments_.length+=4+entry.length;
            metadata_.push_back(&comments_);
            if(metadata.cover)
            {
                cover_=metadata.cover;picture_.type=fl::FLAC__METADATA_TYPE_PICTURE;auto& p=picture_.data.picture;p.type=fl::FLAC__STREAM_METADATA_PICTURE_TYPE_FRONT_COVER;p.mime_type=const_cast<char*>(cover_->mime().c_str());p.description=reinterpret_cast<fl::FLAC__byte*>(const_cast<char*>(""));p.width=cover_->width();p.height=cover_->height();p.depth=cover_->depth();p.colors=cover_->colors();p.data_length=static_cast<fl::FLAC__uint32>(cover_->data().size());p.data=const_cast<fl::FLAC__byte*>(cover_->data().data());picture_.length=32+static_cast<fl::FLAC__uint32>(cover_->mime().size())+p.data_length;metadata_.push_back(&picture_);
            }
            const bool ready=fl::FLAC__stream_encoder_set_channels(encoder_,channels_) && fl::FLAC__stream_encoder_set_bits_per_sample(encoder_,bits_) && fl::FLAC__stream_encoder_set_sample_rate(encoder_,o.sampleRate) && fl::FLAC__stream_encoder_set_compression_level(encoder_,o.flacCompression) && fl::FLAC__stream_encoder_set_verify(encoder_,true) && fl::FLAC__stream_encoder_set_total_samples_estimate(encoder_,frames) && fl::FLAC__stream_encoder_set_metadata(encoder_,metadata_.data(),static_cast<unsigned>(metadata_.size()));
            if(!ready || fl::FLAC__stream_encoder_init_stream(encoder_,writeCallback,seekCallback,tellCallback,nullptr,this)!=fl::FLAC__STREAM_ENCODER_INIT_STATUS_OK)throw std::runtime_error("FLAC-Encoder konnte nicht initialisiert werden");
        }
        catch(...){fl::FLAC__stream_encoder_delete(encoder_);encoder_=nullptr;throw;}
    }
    ~FlacEncoder() override{if(encoder_)fl::FLAC__stream_encoder_delete(encoder_);}
    bool write(const float* l,const float* r,int n,AudioExportResult& result) override
    {
        if(n<0 || n>256)return false;std::array<fl::FLAC__int32,512> pcm{};
        for(int i=0;i<n;++i)for(unsigned c=0;c<channels_;++c){const auto x=channels_==1?(l[i]+r[i])*.5f:c?r[i]:l[i];if(!std::isfinite(x))return false;pcm[i*channels_+c]=q_.pcm(x,bits_,result);}
        return fl::FLAC__stream_encoder_process_interleaved(encoder_,pcm.data(),static_cast<unsigned>(n)) && !failed_;
    }
    bool finish(AudioExportResult&) override{return fl::FLAC__stream_encoder_finish(encoder_) && !failed_ && !file_.failed();}
private:
    static fl::FLAC__StreamEncoderWriteStatus writeCallback(const fl::FLAC__StreamEncoder*,const fl::FLAC__byte* data,std::size_t n,unsigned,unsigned,void* context)
    {auto& self=*static_cast<FlacEncoder*>(context);if(self.file_.write(data,n))return fl::FLAC__STREAM_ENCODER_WRITE_STATUS_OK;self.failed_=true;return fl::FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;}
    static fl::FLAC__StreamEncoderSeekStatus seekCallback(const fl::FLAC__StreamEncoder*,fl::FLAC__uint64 offset,void* context)
    {auto& self=*static_cast<FlacEncoder*>(context);if(seek(self.file_,offset))return fl::FLAC__STREAM_ENCODER_SEEK_STATUS_OK;self.failed_=true;return fl::FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;}
    static fl::FLAC__StreamEncoderTellStatus tellCallback(const fl::FLAC__StreamEncoder*,fl::FLAC__uint64* offset,void* context)
    {const auto n=position(static_cast<FlacEncoder*>(context)->file_);if(n<0)return fl::FLAC__STREAM_ENCODER_TELL_STATUS_ERROR;*offset=static_cast<fl::FLAC__uint64>(n);return fl::FLAC__STREAM_ENCODER_TELL_STATUS_OK;}
    EncoderOutput& file_;unsigned channels_,bits_;Quantizer q_;bool failed_{};fl::FLAC__StreamEncoder* encoder_{};
    std::vector<std::string> tags_;std::vector<fl::FLAC__StreamMetadata_VorbisComment_Entry> entries_;std::vector<fl::FLAC__StreamMetadata*> metadata_;
    fl::FLAC__StreamMetadata comments_{},picture_{};std::shared_ptr<const model::CoverImage> cover_;
};
struct LameLibrary
{
#ifdef _WIN32
    HMODULE handle{};
    template<class T>T load(const char* name){return handle?reinterpret_cast<T>(GetProcAddress(handle,name)):nullptr;}
#else
    void* handle{};
    template<class T>T load(const char* name){return handle?reinterpret_cast<T>(dlsym(handle,name)):nullptr;}
#endif
#define LAME_FUNCTION(name) decltype(&name) name##_{};
    LAME_FUNCTION(lame_init) LAME_FUNCTION(lame_close) LAME_FUNCTION(lame_set_num_channels) LAME_FUNCTION(lame_set_in_samplerate) LAME_FUNCTION(lame_set_out_samplerate) LAME_FUNCTION(lame_set_brate) LAME_FUNCTION(lame_set_VBR) LAME_FUNCTION(lame_set_VBR_q) LAME_FUNCTION(lame_set_quality) LAME_FUNCTION(lame_set_bWriteVbrTag) LAME_FUNCTION(lame_set_write_id3tag_automatic) LAME_FUNCTION(lame_set_num_samples) LAME_FUNCTION(lame_init_params) LAME_FUNCTION(lame_encode_buffer_ieee_float) LAME_FUNCTION(lame_encode_flush) LAME_FUNCTION(lame_get_lametag_frame) LAME_FUNCTION(lame_get_encoder_delay) LAME_FUNCTION(lame_get_encoder_padding)
#undef LAME_FUNCTION
    bool ready{};
    LameLibrary()
    {
        auto file=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile(
#ifdef _WIN32
            "OpenDAWMP3Encoder.dll"
#elif __APPLE__
            "libOpenDAWMP3Encoder.dylib"
#else
            "libOpenDAWMP3Encoder.so"
#endif
        );
#ifdef _WIN32
        handle=LoadLibraryExW(file.getFullPathName().toWideCharPointer(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
#else
        handle=dlopen(file.getFullPathName().toRawUTF8(),RTLD_NOW|RTLD_LOCAL);
#endif
        if(!handle)return;ready=true;
#define LOAD_LAME(name) name##_=load<decltype(&name)>(#name);ready=ready && name##_; 
        LOAD_LAME(lame_init) LOAD_LAME(lame_close) LOAD_LAME(lame_set_num_channels) LOAD_LAME(lame_set_in_samplerate) LOAD_LAME(lame_set_out_samplerate) LOAD_LAME(lame_set_brate) LOAD_LAME(lame_set_VBR) LOAD_LAME(lame_set_VBR_q) LOAD_LAME(lame_set_quality) LOAD_LAME(lame_set_bWriteVbrTag) LOAD_LAME(lame_set_write_id3tag_automatic) LOAD_LAME(lame_set_num_samples) LOAD_LAME(lame_init_params) LOAD_LAME(lame_encode_buffer_ieee_float) LOAD_LAME(lame_encode_flush) LOAD_LAME(lame_get_lametag_frame) LOAD_LAME(lame_get_encoder_delay) LOAD_LAME(lame_get_encoder_padding)
#undef LOAD_LAME
    }
    ~LameLibrary()
    {
#ifdef _WIN32
        if(handle)FreeLibrary(handle);
#else
        if(handle)dlclose(handle);
#endif
    }
};
LameLibrary& lameLibrary(){static LameLibrary library;return library;}
void id3Unicode(Bytes& value,std::string_view text)
{
    value.insert(value.end(),{0xff,0xfe});
    if(text.empty())return;
    const auto unicode=juce::String::fromUTF8(text.data(),static_cast<int>(text.size()));
    for(auto* unit=unicode.toUTF16().getAddress();*unit;++unit)
        little(value,static_cast<std::uint16_t>(*unit),2);
}
Bytes id3FrontCover(const model::CoverImage& cover)
{
    const auto source=juce::ImageFileFormat::loadFrom(cover.data().data(),cover.data().size());
    if(!source.isValid() || unsigned(source.getWidth())!=cover.width() || unsigned(source.getHeight())!=cover.height())
        throw std::runtime_error("MP3-Cover konnte nicht gelesen werden");

    constexpr int size=600;
    juce::Image square(juce::Image::RGB,size,size,true,juce::SoftwareImageType{});
    {
        juce::Graphics graphics(square);
        graphics.fillAll(juce::Colours::black);
        graphics.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        graphics.drawImageWithin(source,0,0,size,size,juce::RectanglePlacement::centred);
    }
    juce::MemoryOutputStream jpeg;
    juce::JPEGImageFormat format;
    format.setQuality(.92f);
    if(!format.writeImageToStream(square,jpeg) || jpeg.getDataSize()==0)
        throw std::runtime_error("MP3-Cover konnte nicht als JPEG geschrieben werden");

    Bytes value{0};
    raw(value,"image/jpeg",sizeof("image/jpeg"));
    value.insert(value.end(),{3,0}); // Front cover, empty description.
    raw(value,static_cast<const char*>(jpeg.getData()),jpeg.getDataSize());
    return value;
}
Bytes id3v23(const model::SongMetadata& m)
{
    Bytes frames;
    const auto add=[&](const char* name,const Bytes& value)
    {
        raw(frames,name,4);
        for(int shift=24;shift>=0;shift-=8)
            frames.push_back(static_cast<std::uint8_t>(value.size()>>shift));
        little(frames,0,2);
        frames.insert(frames.end(),value.begin(),value.end());
    };
    const auto ascii=[&](const char* name,std::string_view text)
    {
        if(text.empty())return;
        Bytes value{0};
        raw(value,text.data(),text.size());
        add(name,value);
    };
    const auto unicode=[&](const char* name,std::string_view text)
    {
        if(text.empty())return;
        Bytes value{1};
        id3Unicode(value,text);
        add(name,value);
    };
    unicode("TIT2",m.title);
    unicode("TPE1",m.artist);
    unicode("TALB",m.album);
    unicode("TPE2",m.albumArtist);

    const std::string_view date=m.date;
    const auto digits=[](std::string_view text)
    {
        return std::all_of(text.begin(),text.end(),[](char c){return c>='0' && c<='9';});
    };
    const bool hasYear=date.size()>=4 && digits(date.substr(0,4)) && (date.size()==4 || date[4]=='-');
    const bool hasDay=hasYear && date.size()>=10 && date[7]=='-'
        && digits(date.substr(5,2)) && digits(date.substr(8,2))
        && date.substr(5,2)>="01" && date.substr(5,2)<="12"
        && date.substr(8,2)>="01" && date.substr(8,2)<="31";
    if(hasYear)ascii("TYER",date.substr(0,4));
    if(hasDay)ascii("TDAT",m.date.substr(8,2)+m.date.substr(5,2));
    if(!date.empty() && !(hasYear && date.size()==4) && !(hasDay && date.size()==10))
    {
        Bytes value{1};
        id3Unicode(value,"DATE");
        little(value,0,2);
        id3Unicode(value,date);
        add("TXXX",value);
    }

    // A project genre is free text. Escape a leading '(' in ID3v2.3.
    unicode("TCON",m.genre.starts_with('(')?"("+m.genre:m.genre);
    ascii("TRCK",m.trackNumber);
    ascii("TPOS",m.discNumber);
    unicode("TCOM",m.composer);
    if(!m.comment.empty())
    {
        Bytes value{1};
        // The project has no comment language. Windows reads the generic
        // ID3 comment marker even when its display language is not English.
        raw(value,"XXX",3);
        id3Unicode(value,{});
        little(value,0,2);
        id3Unicode(value,m.comment);
        add("COMM",value);
    }
    unicode("TCOP",m.copyright);
    ascii("TSRC",m.isrc);
    if(m.cover)add("APIC",id3FrontCover(*m.cover));

    if(frames.empty())return {};
    Bytes tag;
    raw(tag,"ID3",3);
    tag.insert(tag.end(),{3,0,0});
    // The tag header remains sync-safe. ID3v2.3 frame sizes are big-endian.
    sync(tag,frames.size());
    tag.insert(tag.end(),frames.begin(),frames.end());
    return tag;
}
class Mp3Encoder final:public AudioFileEncoder
{
public:
    Mp3Encoder(EncoderOutput& f,const AudioExportOptions& o,const model::SongMetadata& metadata,std::uint64_t frames):file_(f),library_(lameLibrary())
    {
        if(!library_.ready)throw std::runtime_error("LAME-Encoder-DLL fehlt oder ihre API ist unvollständig");encoder_=library_.lame_init_();if(!encoder_)throw std::runtime_error("LAME konnte nicht gestartet werden");
        try
        {
            if(frames>std::numeric_limits<unsigned long>::max())throw std::runtime_error("MP3 überschreitet das Samplelimit des Encoders");
            const bool configured=library_.lame_set_num_channels_(encoder_,2)==0 && library_.lame_set_in_samplerate_(encoder_,int(o.sampleRate))==0 && library_.lame_set_out_samplerate_(encoder_,int(o.sampleRate))==0 && library_.lame_set_quality_(encoder_,2)==0 && library_.lame_set_bWriteVbrTag_(encoder_,1)==0 && library_.lame_set_num_samples_(encoder_,static_cast<unsigned long>(frames))==0;
            library_.lame_set_write_id3tag_automatic_(encoder_,0);
            if(!configured || library_.lame_set_VBR_(encoder_,o.mp3Vbr?vbr_mtrh:vbr_off)!=0 || (o.mp3Vbr?library_.lame_set_VBR_q_(encoder_,int(o.mp3VbrQuality)):library_.lame_set_brate_(encoder_,int(o.mp3Bitrate)))!=0 || library_.lame_init_params_(encoder_)<0)throw std::runtime_error("MP3-Encoderoptionen werden nicht unterstützt");
            auto tags=id3v23(metadata);if(!writeBytes(file_,tags))throw std::runtime_error("MP3-Tags konnten nicht geschrieben werden");audioStart_=position(file_);if(audioStart_<0)throw std::runtime_error("MP3-Datei nicht positionierbar");
        }
        catch(...){library_.lame_close_(encoder_);encoder_=nullptr;throw;}
    }
    ~Mp3Encoder() override{if(encoder_)library_.lame_close_(encoder_);}
    bool write(const float* l,const float* r,int n,AudioExportResult& result) override
    {
        if(n<0 || n>256)return false;std::array<float,256> left{},right{};
        for(int i=0;i<n;++i)for(unsigned c=0;c<2;++c){const auto x=c?r[i]:l[i];if(!std::isfinite(x))return false;Quantizer::measure(x,result);if(x<-1 || x>=1)++result.clippedSamples;(c?right:left)[i]=std::clamp(x,-1.f,1.f);}
        const auto count=library_.lame_encode_buffer_ieee_float_(encoder_,left.data(),right.data(),n,buffer_.data(),int(buffer_.size()));return count>=0 && file_.write(buffer_.data(),static_cast<std::size_t>(count));
    }
    bool finish(AudioExportResult& result) override
    {
        const auto count=library_.lame_encode_flush_(encoder_,buffer_.data(),int(buffer_.size()));if(count<0 || !file_.write(buffer_.data(),std::size_t(count)))return false;
        const auto end=position(file_);const auto tag=library_.lame_get_lametag_frame_(encoder_,buffer_.data(),buffer_.size());if(end<0 || !tag || tag>buffer_.size() || !seek(file_,std::uint64_t(audioStart_)) || !file_.write(buffer_.data(),tag) || !seek(file_,std::uint64_t(end)))return false;
        result.encoderDelay=static_cast<unsigned>(library_.lame_get_encoder_delay_(encoder_));result.encoderPadding=static_cast<unsigned>(library_.lame_get_encoder_padding_(encoder_));return !file_.failed();
    }
private:EncoderOutput& file_;LameLibrary& library_;lame_t encoder_{};std::int64_t audioStart_{};std::array<unsigned char,16384> buffer_{};
};
}
std::unique_ptr<EncoderOutput> fileEncoderOutput(std::FILE* f){if(!f)return {};return std::make_unique<FileOutput>(f);}
bool mp3EncoderAvailable() noexcept
{if(diagnostics::isRealtimeThread())return false;try{return lameLibrary().ready;}catch(...){return false;}}
const char* exportExtension(AudioExportFormat format) noexcept
{switch(format){case AudioExportFormat::wave:return ".wav";case AudioExportFormat::flac:return ".flac";case AudioExportFormat::mp3:return ".mp3";}return "";}
bool decodableCover(const model::CoverImage& cover) noexcept
{try{const auto image=juce::ImageFileFormat::loadFrom(cover.data().data(),cover.data().size());return image.isValid() && unsigned(image.getWidth())==cover.width() && unsigned(image.getHeight())==cover.height();}catch(...){return false;}}
std::shared_ptr<const model::CoverImage> readSongCover(const std::filesystem::path& path,std::string& error)
{
    try
    {
        if(diagnostics::isRealtimeThread())throw std::runtime_error("Coverlesen im Audiocallback abgewiesen");
        std::error_code ec;const auto size=std::filesystem::file_size(path,ec);if(ec || !size || size>model::maxCoverBytes)throw std::runtime_error("Cover: nur PNG/JPEG bis 4 MiB");
        std::ifstream file(path,std::ios::binary);std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
        if(!file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)) || file.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Coverdatei konnte nicht vollständig gelesen werden");
        auto cover=model::makeCoverImage(std::move(bytes));if(!cover || !decodableCover(*cover))throw std::runtime_error("Cover beschädigt, zu groß oder kein unterstütztes PNG/JPEG");return cover;
    }
    catch(const std::exception& e){error=e.what();return {};}
}
std::unique_ptr<AudioFileEncoder> makeAudioFileEncoder(EncoderOutput& f,const AudioExportOptions& o,const model::SongMetadata& m,std::uint64_t frames)
{
    if(!model::validSongMetadata(m) || (m.cover && o.format!=AudioExportFormat::mp3 && !decodableCover(*m.cover)))throw std::runtime_error("Ungültige Song-Metadaten oder nicht lesbares Coverbild");
    switch(o.format)
    {
        case AudioExportFormat::wave:return std::make_unique<WaveEncoder>(f,o,m,frames);
        case AudioExportFormat::flac:return std::make_unique<FlacEncoder>(f,o,m,frames);
        case AudioExportFormat::mp3:return std::make_unique<Mp3Encoder>(f,o,m,frames);
    }
    throw std::runtime_error("Unbekanntes Audioexportformat");
}
}
