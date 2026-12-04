#include <opendaw/bridge/ClusterAudio.h>
#include <opendaw/analyzer/Analyzer.h>
#include "../src/engine/AudioFileDecoder.h"
#include <fstream>
#include <iostream>
#define FLAC__NO_DLL
namespace juce::FlacNamespace {
#include <juce_audio_formats/codecs/flac/stream_decoder.h>
}
int main(int argc,char** argv)
{
    using namespace opendaw;using namespace bridge;
    if(argc!=3)return 2;
    const auto path=std::filesystem::u8path(argv[1]);auto opened=engine::openAudioFile(path,{});
    auto data=object({{"decoderOpened",bool(opened.decoder)},{"decoderMessage",juce::String(opened.message)},{"bundledFlacOggSupport",bool(juce::FlacNamespace::FLAC_API_SUPPORTS_OGG_FLAC)}});
    if(opened.decoder){const auto& i=opened.decoder->info;data.getDynamicObject()->setProperty("input",object({{"format",juce::String(i.format)},{"sampleRate",int(i.sampleRate)},{"channels",int(i.channels)},{"bits",int(i.bits)},{"frames",id(i.frames)}}));}
    try{data.getDynamicObject()->setProperty("metrics",analyzer::metricsJson(analyzer::analyzeAudioFile(path,false)));}
    catch(const analyzer::AudioAnalysisError& error){data.getDynamicObject()->setProperty("diagnostic",cluster::jobDiagnostic(error.code,error.phase));}
    catch(...){return 3;}
    std::ofstream out(std::filesystem::u8path(argv[2]));out<<encode(data);std::cout<<encode(data)<<'\n';return opened.decoder?0:1;
}
