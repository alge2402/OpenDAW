#include <opendaw/engine/DjMixExport.h>
#include <opendaw/model/Diagnostics.h>
#include "AudioFileDecoder.h"
#include "AudioFileEncoder.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <cwctype>
#include <opendaw/model/FilePublication.h>
#ifndef _WIN32
#include <fcntl.h>
#endif
namespace opendaw::engine
{
AudioExportResult exportDjMix(const std::filesystem::path& source,const AudioExportOptions& requested,std::stop_token stop,const std::function<void(double)>& progress)
{
    AudioExportResult result;
    if(diagnostics::isRealtimeThread()){result.message="dj_export_realtime";return result;}
    if(stop.stop_requested()){result.cancelled=true;result.message="dj_export_cancelled";return result;}
    if(!source.is_absolute() || !requested.path.is_absolute() || (requested.format!=AudioExportFormat::wave && requested.format!=AudioExportFormat::flac && requested.format!=AudioExportFormat::mp3))
    {result.message="dj_export_options";return result;}
   #ifdef _WIN32
    auto extension=requested.path.extension().native();for(auto& c:extension)c=wchar_t(std::towlower(c));
    if(extension!=(requested.format==AudioExportFormat::wave?L".wav":requested.format==AudioExportFormat::flac?L".flac":L".mp3")){result.message="dj_export_extension";return result;}
   #else
    auto extension=requested.path.extension().u8string();for(auto& c:extension)if(c>=u8'A'&&c<=u8'Z')c=char8_t(c+(u8'a'-u8'A'));
    if(extension!=(requested.format==AudioExportFormat::wave?u8".wav":requested.format==AudioExportFormat::flac?u8".flac":u8".mp3")){result.message="dj_export_extension";return result;}
   #endif
    std::error_code ec;
    if(std::filesystem::exists(requested.path,ec) || ec){result.message="dj_export_exists";return result;}
    auto opened=openAudioFile(source,stop);
    if(!opened.decoder || (!opened.decoder->info.format.starts_with("WAV") && opened.decoder->info.format!="RF64")){result.message="dj_export_source";return result;}
    auto& decoder=*opened.decoder;auto options=requested;options.channels=2;
    options.sampleRate=decoder.info.sampleRate;
    if(options.format==AudioExportFormat::mp3 && options.sampleRate!=32000 && options.sampleRate!=44100 && options.sampleRate!=48000)options.sampleRate=48000;
    const auto frames=std::uint64_t(std::ceil(double(decoder.info.frames)*options.sampleRate/decoder.info.sampleRate));
    static std::atomic<std::uint64_t> serial{};
    auto temporary=requested.path;
   #ifdef _WIN32
    temporary+=L".dj-export-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(++serial)+L".tmp";
    std::FILE* file=_wfopen(temporary.c_str(),L"wbx");
   #else
    temporary+=".dj-export-"+std::to_string(::getpid())+"-"+std::to_string(++serial)+".tmp";
    const int fd=::open(temporary.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
    std::FILE* file=fd<0 ? nullptr : ::fdopen(fd,"wb");if(fd>=0&&!file)::close(fd);
   #endif
    if(!file){result.message="dj_export_open";return result;}
    try
    {
        auto output=fileEncoderOutput(file);auto encoder=makeAudioFileEncoder(*output,options,{},frames);
        if(!encoder)throw std::runtime_error("dj_export_encoder");
        constexpr int block=256,radius=48;
        std::vector<float> input;std::array<float,block> left{},right{};
        const double ratio=double(decoder.info.sampleRate)/options.sampleRate,cutoff=std::min(1.,1./ratio)*.94;
        for(std::uint64_t first=0;first<frames;first+=block)
        {
            if(stop.stop_requested()){result.cancelled=true;throw std::runtime_error("dj_export_cancelled");}
            const int count=int(std::min<std::uint64_t>(block,frames-first));
            const auto begin=std::max<std::int64_t>(0,std::int64_t(std::floor(first*ratio))-radius);
            const auto end=std::min<std::uint64_t>(decoder.info.frames,std::uint64_t(std::ceil((first+count)*ratio))+radius+1);
            input.resize(std::size_t(end-begin)*decoder.info.channels);
            if(!decoder.read(std::uint64_t(begin),std::size_t(end-begin),input.data(),stop))throw std::runtime_error("dj_export_decode");
            for(int i=0;i<count;++i)
            {
                double sums[2]{},weightSum=0;const double position=(first+i)*ratio;
                if(options.sampleRate==decoder.info.sampleRate)
                {for(unsigned c=0;c<2;++c)sums[c]=input[(first+i-begin)*decoder.info.channels+std::min(c,decoder.info.channels-1)];weightSum=1;}
                else
                {
                    const auto middle=std::int64_t(std::floor(position));
                    for(auto n=middle-radius+1;n<=middle+radius;++n)
                    {
                        const double distance=position-n,phase=std::numbers::pi*distance*cutoff;
                        const double weight=(std::abs(phase)<1e-12?cutoff:std::sin(phase)/(std::numbers::pi*distance))*(.5+.5*std::cos(std::numbers::pi*distance/radius));
                        weightSum+=weight;const auto frame=std::clamp<std::int64_t>(n,0,std::int64_t(decoder.info.frames)-1);
                        for(unsigned c=0;c<2;++c)sums[c]+=weight*input[(frame-begin)*decoder.info.channels+std::min(c,decoder.info.channels-1)];
                    }
                }
                left[i]=float(sums[0]/weightSum);right[i]=float(sums[1]/weightSum);
            }
            if(!encoder->write(left.data(),right.data(),count,result))throw std::runtime_error("dj_export_encode");
            if(progress)progress(double(first+count)/frames);
        }
        if(!encoder->finish(result))throw std::runtime_error("dj_export_finish");
        encoder.reset();output.reset();const bool flushed=std::fflush(file)==0;const bool closed=std::fclose(file)==0;file=nullptr;
        if(!flushed || !closed)throw std::runtime_error("dj_export_flush");
        if(stop.stop_requested()){result.cancelled=true;throw std::runtime_error("dj_export_cancelled");}
        auto publication=model::DirectoryAccess::publication(requested.path);
        if(!model::publishStagedFile(temporary,requested.path,false))throw std::runtime_error("dj_export_publish");
        result.ok=true;result.frames=frames;const auto basename=requested.path.filename().u8string();result.files.emplace_back(reinterpret_cast<const char*>(basename.data()),basename.size());return result;
    }
    catch(const std::exception& e){result.ok=false;result.message=e.what();}
    if(file)std::fclose(file);std::filesystem::remove(temporary,ec);return result;
}
}
