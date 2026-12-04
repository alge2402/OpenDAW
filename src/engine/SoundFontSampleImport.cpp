#include <opendaw/engine/SoundFontSampleImport.h>
#include <opendaw/model/Diagnostics.h>
#include "AudioFileDecoder.h"
#include <algorithm>
#include <cmath>
namespace opendaw::engine
{
SoundFontSampleImport importSoundFontSample(const std::filesystem::path& path,std::stop_token stop,std::uint64_t budget)
{
    using namespace instruments;SoundFontSampleImport out;
    if(diagnostics::isRealtimeThread()){out.status={Sf2Error::unsupported,"Sample decoding is forbidden in the audio callback"};return out;}
    if(stop.stop_requested()){out.status={Sf2Error::cancelled,"Sample import cancelled"};return out;}
    auto opened=openAudioFile(path,stop);if(!opened.decoder){out.status={opened.error==MediaError::cancelled?Sf2Error::cancelled:Sf2Error::io,opened.message};return out;}
    try
    {
        const auto& info=opened.decoder->info;out.format=info.format;out.sourceBytes=info.fileBytes;budget=std::min(budget,maxSf2EditorPcmBytes);
        if(info.channels<1 || info.channels>2 || info.sampleRate<400 || info.sampleRate>384000 || info.frames<48){out.status={Sf2Error::metadata,"SF2 samples require mono/stereo, at least 48 frames and a supported nonzero rate"};return out;}
        if(info.frames>budget/2/info.channels){out.status={Sf2Error::limit,"Imported PCM exceeds the remaining SoundFont editor budget"};return out;}
        auto pcm=std::make_shared<Sf2Pcm>();pcm->sampleRate=info.sampleRate;pcm->channels=info.channels;pcm->frames=info.frames;pcm->interleaved.resize(static_cast<std::size_t>(info.frames*info.channels));std::array<float,8192> block{};
        for(std::uint64_t frame=0;frame<info.frames;frame+=4096)
        {
            if(stop.stop_requested()){out.status={Sf2Error::cancelled,"Sample import cancelled"};return out;}
            const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(4096,info.frames-frame));if(!opened.decoder->read(frame,count,block.data(),stop)){out.status={stop.stop_requested()?Sf2Error::cancelled:Sf2Error::io,"Sample decoder failed before the end of the source"};return out;}
            for(std::size_t n=0;n<count*info.channels;++n)
            {
                const auto value=block[n];if(!std::isfinite(value)){out.status={Sf2Error::metadata,"Sample contains non-finite PCM"};return out;}if(value<-1 || value>1)++out.clippedValues;
                const auto clipped=std::clamp(value,-1.f,1.f);pcm->interleaved[static_cast<std::size_t>(frame*info.channels)+n]=static_cast<std::int16_t>(std::lround(clipped*32767.f));
                auto& peak=out.sample.peaks[std::min<std::size_t>(511,(frame+n/info.channels)*512/info.frames)];peak[0]=std::min(peak[0],clipped);peak[1]=std::max(peak[1],clipped);
            }
        }
        const auto source=std::filesystem::absolute(path).u8string();out.sample.sourcePath.assign(source.begin(),source.end());
        const auto stem=path.stem().u8string();for(const auto c:stem){if(out.sample.name.size()==17)break;const auto byte=static_cast<unsigned char>(c);out.sample.name.push_back(byte>=32 && byte<=126?static_cast<char>(byte):'_');}if(out.sample.name.empty())out.sample.name="Sample";out.sample.pcm=std::move(pcm);return out;
    }
    catch(const std::bad_alloc&){out.status={Sf2Error::limit,"Sample import memory budget exceeded"};return out;}
    catch(...){out.status={Sf2Error::io,"Sample import failed"};return out;}
}
}
