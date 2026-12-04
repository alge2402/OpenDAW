#include "StreamingFixtures.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <numbers>
#include <iostream>
namespace streamingqa
{
void codecQaLog()
{struct Log final:juce::Logger {juce::Logger* previous{};Log(){previous=getCurrentLogger();setCurrentLogger(this);}~Log() override{setCurrentLogger(previous);}void logMessage(const juce::String& message) override{std::cerr<<message<<std::endl;}};static Log log;}

void encodedFixture(const std::filesystem::path& path,unsigned channels,unsigned bits,unsigned rate,std::uint64_t frames)
{
 const auto text=path.u8string();juce::File file(juce::String::fromUTF8(reinterpret_cast<const char*>(text.c_str())));auto output=file.createOutputStream();if(!output || !output->setPosition(0) || output->truncate().failed())throw std::runtime_error("fixture file");
 std::unique_ptr<juce::OutputStream> stream=std::move(output);std::unique_ptr<juce::AudioFormat> format;
 if(path.extension()==".flac")format=std::make_unique<juce::FlacAudioFormat>();else format=std::make_unique<juce::AiffAudioFormat>();
 auto writer=format->createWriterFor(stream,juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(channels).withBitsPerSample(static_cast<int>(bits)));if(!writer)throw std::runtime_error("fixture writer");
 juce::AudioBuffer<float> buffer(static_cast<int>(channels),8192);
 for(std::uint64_t at=0;at<frames;at+=8192){const auto count=static_cast<int>(std::min<std::uint64_t>(8192,frames-at));for(unsigned ch=0;ch<channels;++ch)for(int n=0;n<count;++n)buffer.setSample(static_cast<int>(ch),n,static_cast<float>(.1*std::sin(2*std::numbers::pi*220*(at+n)/rate))*(ch?-.5f:1.f));if(!writer->writeFromAudioSampleBuffer(buffer,0,count))throw std::runtime_error("fixture encode");}
}
}
