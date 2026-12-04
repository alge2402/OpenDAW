#include <opendaw/engine/AudioRecorder.h>
#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <bit>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace opendaw::engine
{
static_assert(std::endian::native==std::endian::little && sizeof(float)==4 && std::atomic<unsigned>::is_always_lock_free);
namespace
{
std::atomic<std::uint64_t> ioViolations{};
bool diskThread() noexcept{if(!diagnostics::isRealtimeThread())return true;++ioViolations;return false;}
class WaveSink final:public AudioRecordingSink
{
public:
    ~WaveSink() override {close();}
    bool open(const std::filesystem::path& path,unsigned rate,unsigned channels) override
    {
        if(!diskThread())return false;
        if(access_ && !access_->allows(path))return false;
        channels_=channels;rate_=rate;
#ifdef _WIN32
        file_=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file_==INVALID_HANDLE_VALUE)return false;
#else
        file_=::open(path.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);if(file_<0)return false;
#endif
        return header(0);
    }
    std::size_t write(std::span<const float> data) override
    {
        if(!diskThread() || access_ && !access_->active())return 0;
        return bytes(data.data(),data.size_bytes())/(channels_*sizeof(float));
    }
    bool finalize(std::uint64_t frames) override
    {
        if(!diskThread())return false;
        // Discard an incomplete frame following an OS short write.
        const auto end=58+frames*channels_*4;
#ifdef _WIN32
        LARGE_INTEGER offset;offset.QuadPart=static_cast<LONGLONG>(end);
        bool ok=SetFilePointerEx(file_,offset,nullptr,FILE_BEGIN)!=0 && SetEndOfFile(file_)!=0;
        offset.QuadPart=0;ok=(SetFilePointerEx(file_,offset,nullptr,FILE_BEGIN)!=0)&&ok;
        ok=header(frames)&&ok;ok=(FlushFileBuffers(file_)!=0)&&ok;
#else
        bool ok=ftruncate(file_,static_cast<off_t>(end))==0 && lseek(file_,0,SEEK_SET)==0;
        ok=header(frames)&&ok;ok=(fsync(file_)==0)&&ok;
#endif
        close();return ok;
    }
    bool checkpoint(std::uint64_t frames) override
    {
        if(!diskThread())return false;
#ifdef _WIN32
        LARGE_INTEGER position{},zero{};if(!SetFilePointerEx(file_,zero,&position,FILE_CURRENT) || !SetFilePointerEx(file_,zero,nullptr,FILE_BEGIN))return false;
        const bool ok=header(frames);const bool restored=SetFilePointerEx(file_,position,nullptr,FILE_BEGIN)!=0;return ok && restored && FlushFileBuffers(file_)!=0;
#else
        const auto position=lseek(file_,0,SEEK_CUR);if(position<0 || lseek(file_,0,SEEK_SET)<0)return false;
        const bool ok=header(frames);const bool restored=lseek(file_,position,SEEK_SET)>=0;return ok && restored && fsync(file_)==0;
#endif
    }
private:
    std::size_t bytes(const void* ptr,std::size_t count)
    {
        std::size_t total=0;
        while(total<count)
        {
#ifdef _WIN32
            DWORD done=0;if(!WriteFile(file_,static_cast<const char*>(ptr)+total,static_cast<DWORD>(count-total),&done,nullptr) || !done)break;
#else
            const auto done=::write(file_,static_cast<const char*>(ptr)+total,count-total);if(done<=0)break;
#endif
            total+=static_cast<std::size_t>(done);
        }
        return total;
    }
    bool header(std::uint64_t frames)
    {
        // IEEE float WAVEFORMATEX + fact; all integers explicitly little endian.
        std::array<unsigned char,58> h{};
        auto word=[&](unsigned at,std::uint64_t n,unsigned size){for(unsigned i=0;i<size;++i)h[at+i]=static_cast<unsigned char>(n>>(8*i));};
        std::memcpy(h.data(),"RIFF",4);word(4,50+frames*channels_*4,4);std::memcpy(h.data()+8,"WAVEfmt ",8);
        word(16,18,4);word(20,3,2);word(22,channels_,2);word(24,rate_,4);word(28,rate_*channels_*4,4);word(32,channels_*4,2);word(34,32,2);word(36,0,2);
        std::memcpy(h.data()+38,"fact",4);word(42,4,4);word(46,frames,4);std::memcpy(h.data()+50,"data",4);word(54,frames*channels_*4,4);
        return bytes(h.data(),h.size())==h.size();
    }
    void close()
    {
#ifdef _WIN32
        if(file_!=INVALID_HANDLE_VALUE){CloseHandle(file_);file_=INVALID_HANDLE_VALUE;}
#else
        if(file_>=0){::close(file_);file_=-1;}
#endif
    }
    std::shared_ptr<model::DirectoryAccess> access_{model::DirectoryAccess::current()};
    unsigned rate_{},channels_{};
#ifdef _WIN32
    HANDLE file_{INVALID_HANDLE_VALUE};
#else
    int file_{-1};
#endif
};
}
std::shared_ptr<AudioRecordingSink> makeWaveRecordingSink(){return std::make_shared<WaveSink>();}
std::uint64_t audioRecordingIoThreadViolations() noexcept{return ioViolations.load();}
AudioRecorder::AudioRecorder():ring_(capacityFrames),writer_([this](std::stop_token s){run(s);}){}
AudioRecorder::~AudioRecorder(){stop();writer_.request_stop();writer_.join();delete request_.exchange(nullptr);}
bool AudioRecorder::start(std::filesystem::path path,double rate,unsigned first,unsigned channels,std::shared_ptr<AudioRecordingSink> sink)
{
    const auto p=phase_.load(std::memory_order_acquire);
    if((p!=RecordingPhase::idle && p!=RecordingPhase::complete) || !std::isfinite(rate) || rate<8000 || rate>384000 || channels<1 || channels>2 || first>127)return false;
    auto job=std::make_unique<Job>(Job{std::move(path),static_cast<unsigned>(std::llround(rate)),first,channels,sink?std::move(sink):makeWaveRecordingSink()});
    accepting_.store(false);stopping_.store(false);started_.store(false);error_.store(RecordingError::none);
    write_.store(0);read_.store(0);captured_.store(0);written_.store(0);startTick_.store(0);
    first_.store(first);channels_.store(channels);rate_.store(job->rate);
    phase_.store(RecordingPhase::opening,std::memory_order_release);request_.store(job.release(),std::memory_order_release);return true;
}
bool AudioRecorder::activate() noexcept
{
    if(phase_.load(std::memory_order_acquire)!=RecordingPhase::ready || stopping_.load())return false;
    accepting_.store(true);return true;
}
void AudioRecorder::fail(RecordingError e) noexcept{auto expected=RecordingError::none;error_.compare_exchange_strong(expected,e);}
void AudioRecorder::stop(RecordingError e) noexcept
{
    const auto phase=phase_.load();
    if(e!=RecordingError::none && phase!=RecordingPhase::idle && phase!=RecordingPhase::complete
        && !((e==RecordingError::inputLost || e==RecordingError::transportStopped) && stopping_.load()))fail(e);
    accepting_.store(false);stopping_.store(true);
}
AudioCaptureStatus AudioRecorder::status() const noexcept
{return {phase_.load(std::memory_order_acquire),error_.load(),captured_.load(),written_.load(),startTick_.load(),double(rate_.load()),channels_.load()};}
void AudioRecorder::capture(const float* const* inputs,int count,int frames,double tick,bool playing,int skipFrames) noexcept
{
    skipFrames=std::clamp(skipFrames,0,std::max(0,frames));frames-=skipFrames;
    // seq_cst gate + reader count: disk completion cannot race an accepted block.
    producers_.fetch_add(1);
    if(accepting_.load())
    {
        if(!playing){if(started_.load())stop(RecordingError::transportStopped);}
        else if(frames>0)
        {
            const auto first=first_.load(),channels=channels_.load();
            if(!inputs || count<0 || first+channels>static_cast<unsigned>(count) || !inputs[first] || (channels==2 && !inputs[first+1]))stop(RecordingError::inputLost);
            else
            {
                const auto w=write_.load(std::memory_order_relaxed),r=read_.load(std::memory_order_acquire);
                if(static_cast<std::uint64_t>(frames)>capacityFrames-(w-r))stop(RecordingError::overflow);
                else
                {
                    if(!started_.exchange(true)){startTick_.store(tick);phase_.store(RecordingPhase::recording,std::memory_order_release);}
                    for(int n=0;n<frames;++n)for(unsigned c=0;c<channels;++c)
                    {const auto v=inputs[first+c][skipFrames+n];ring_[(w+n)%capacityFrames][c]=std::isfinite(v)?v:0.0f;}
                    captured_.fetch_add(static_cast<unsigned>(frames));write_.store(w+frames,std::memory_order_release);
                }
            }
        }
    }
    producers_.fetch_sub(1);
}
void AudioRecorder::waitUntilFinished()
{stop();while(phase_.load()!=RecordingPhase::idle && phase_.load()!=RecordingPhase::complete)std::this_thread::sleep_for(std::chrono::milliseconds(1));}
void AudioRecorder::run(std::stop_token token)
{
    std::array<float,8192> block{};
    while(!token.stop_requested() || request_.load())
    {
        std::unique_ptr<Job> job(request_.exchange(nullptr,std::memory_order_acquire));
        if(!job){std::this_thread::sleep_for(std::chrono::milliseconds(2));continue;}
        bool opened=false;
        std::uint64_t checkpointFrames=0;
        try
        {
            std::filesystem::create_directories(job->path.parent_path());
            opened=job->sink->open(job->path,job->rate,job->channels);
            if(!opened){fail(RecordingError::open);stop();}
            else phase_.store(RecordingPhase::ready,std::memory_order_release);
            while(opened)
            {
                if(token.stop_requested())stop();
                const bool finish=stopping_.load();
                if(finish){accepting_.store(false);phase_.store(RecordingPhase::finishing,std::memory_order_release);}
                const auto r=read_.load(std::memory_order_relaxed),w=write_.load(std::memory_order_acquire);
                if(r==w)
                {
                    if(finish && producers_.load()==0 && write_.load(std::memory_order_acquire)==r)break;
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));continue;
                }
                const auto frames=static_cast<std::size_t>(std::min<std::uint64_t>(w-r,block.size()/job->channels));
                for(std::size_t n=0;n<frames;++n)for(unsigned c=0;c<job->channels;++c)block[n*job->channels+c]=ring_[(r+n)%capacityFrames][c];
                const auto limit=(0xffffff00ULL-58)/(4*job->channels);
                if(written_.load()+frames>limit){stop(RecordingError::sizeLimit);read_.store(r+frames,std::memory_order_release);continue;}
                const auto done=job->sink->write(std::span<const float>(block.data(),frames*job->channels));
                written_.fetch_add(std::min(done,frames));read_.store(r+frames,std::memory_order_release);
                if(done!=frames){stop(RecordingError::write);break;}
                if(written_.load()-checkpointFrames>=job->rate)
                {checkpointFrames=written_.load();if(!job->sink->checkpoint(checkpointFrames)){stop(RecordingError::write);break;}}
            }
            accepting_.store(false);
            while(producers_.load()!=0)std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if(opened && !job->sink->finalize(written_.load()))fail(RecordingError::finalize);
        }
        catch(...){stop(opened?RecordingError::write:RecordingError::open);while(producers_.load()!=0)std::this_thread::sleep_for(std::chrono::milliseconds(1));if(opened)try{job->sink->finalize(written_.load());}catch(...){} }
        job.reset();phase_.store(RecordingPhase::complete,std::memory_order_release);
    }
}
const char* recordingErrorMessage(RecordingError e) noexcept
{
    switch(e){case RecordingError::none:return "";case RecordingError::open:return "Aufnahmedatei konnte nicht neu angelegt werden (Pfad/Berechtigung).";
    case RecordingError::write:return "WAV-Schreibfehler (Datenträger voll oder nicht erreichbar). Teilaufnahme erhalten.";
    case RecordingError::finalize:return "WAV-Abschluss fehlgeschlagen. Aufnahmedatei zur Wiederherstellung erhalten.";
    case RecordingError::overflow:return "Aufnahmepuffer übergelaufen: Writer zu langsam. Teilaufnahme erhalten.";
    case RecordingError::inputLost:return "Audioeingang getrennt oder geändert. Teilaufnahme erhalten.";
    case RecordingError::transportStopped:return "Transport während Aufnahme gestoppt. Teilaufnahme erhalten.";
    case RecordingError::sizeLimit:return "WAV-Größenlimit erreicht (4 GiB). Teilaufnahme erhalten.";}return "Aufnahmefehler";
}
}
