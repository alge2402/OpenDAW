#pragma once
#include <opendaw/engine/AudioExportFormat.h>
#include <cstdio>
#include <memory>
namespace opendaw::engine
{
class EncoderOutput
{
public:
    virtual ~EncoderOutput()=default;
    virtual bool write(const void*,std::size_t)=0;
    virtual std::int64_t position()=0;
    virtual bool seek(std::uint64_t)=0;
    virtual bool failed() const=0;
};
std::unique_ptr<EncoderOutput> fileEncoderOutput(std::FILE*);
// Worker-only encoder. Caller owns the exclusively opened seekable file and
// publishes only after finish(), flush and close all succeed.
class AudioFileEncoder
{
public:
    virtual ~AudioFileEncoder()=default;
    virtual bool write(const float*,const float*,int,AudioExportResult&)=0;
    virtual bool finish(AudioExportResult&)=0;
};
std::unique_ptr<AudioFileEncoder> makeAudioFileEncoder(EncoderOutput&,const AudioExportOptions&,const model::SongMetadata&,std::uint64_t frames);
// Fully decode an already container-validated cover on a worker before committing/export.
bool decodableCover(const model::CoverImage&) noexcept;
}
