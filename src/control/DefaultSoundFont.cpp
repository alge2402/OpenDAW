#include <opendaw/control/DefaultSoundFont.h>
#include <fstream>
#include <iomanip>
#include <thread>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
namespace opendaw::control
{
struct DefaultSoundFont::Job
{
    DefaultFontSettings settings;
    std::atomic<DefaultFontPhase> phase{DefaultFontPhase::none};
    std::atomic<instruments::FontLoadPhase> progress{instruments::FontLoadPhase::opening};
    std::atomic<bool> retired{};
    instruments::FontResult result;
};
DefaultSoundFont::DefaultSoundFont():job_(std::make_shared<Job>()){}
DefaultSoundFont::~DefaultSoundFont(){job_->retired.store(true);if(job_->phase.load()==DefaultFontPhase::ready)try{std::thread([old=std::move(job_)]{}).detach();}catch(const std::system_error&){} }
bool DefaultSoundFont::configure(std::filesystem::path file,std::filesystem::path first)
{
    file_=std::move(file);DefaultFontSettings settings;settings.path=std::move(first);
    std::error_code ec;
    if(!file_.empty() && std::filesystem::exists(file_,ec))
    {
        std::ifstream in(file_,std::ios::binary);std::string magic,path;int automatic{};
        if(!(in>>magic>>automatic>>settings.limits.files>>settings.limits.samples>>settings.limits.ram>>std::quoted(path)) || magic!="OpenDAW-DefaultFont-1" || (automatic!=0 && automatic!=1))return false;
        settings.automatic=automatic!=0;settings.path=std::filesystem::u8path(path);
        if(!instruments::setFontLimits(settings.limits))return false;
        begin(std::move(settings));return true;
    }
    return set(std::move(settings));
}
bool DefaultSoundFont::set(DefaultFontSettings settings)
{
    if(!settings.path.empty())
    {
        std::error_code ec;settings.path=std::filesystem::absolute(settings.path,ec).lexically_normal();if(ec)return false;
        const auto u8=settings.path.u8string();if(u8.size()>4096)return false;
    }
    const auto old=instruments::fontUsage().limits;
    if(!instruments::setFontLimits(settings.limits))return false;
    if(!file_.empty())
    {
        std::error_code ec;std::filesystem::create_directories(file_.parent_path(),ec);
        const auto temporary=std::filesystem::path(file_.wstring()+L".tmp");
        std::ofstream out(temporary,std::ios::binary|std::ios::trunc);const auto u8=settings.path.u8string();
        out<<"OpenDAW-DefaultFont-1\n"<<settings.automatic<<' '<<settings.limits.files<<' '<<settings.limits.samples<<' '<<settings.limits.ram<<'\n'<<std::quoted(std::string(u8.begin(),u8.end()))<<'\n';out.close();
        if(!out){(void)instruments::setFontLimits(old);return false;}
       #ifdef _WIN32
        if(!MoveFileExW(temporary.c_str(),file_.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))ec=std::error_code(static_cast<int>(GetLastError()),std::system_category());
       #else
        std::filesystem::rename(temporary,file_,ec);
       #endif
        if(ec){(void)instruments::setFontLimits(old);return false;}
    }
    // Unchanged path retains an already prepared bank when toggling automatic
    // assignment or budgets, rather than decoding the same file again.
    if(settings.path==job_->settings.path && job_->phase.load()==DefaultFontPhase::ready){job_->settings=std::move(settings);return true;}
    begin(std::move(settings));return true;
}
void DefaultSoundFont::begin(DefaultFontSettings settings)
{
    job_->retired.store(true);auto old=std::move(job_);job_=std::make_shared<Job>();job_->settings=std::move(settings);
    if(job_->settings.path.empty())
    {
        // A potentially huge last PCM release belongs on a worker as well.
        if(old->phase.load()==DefaultFontPhase::ready)try{std::thread([old=std::move(old)]{}).detach();}catch(const std::system_error&){}
        return;
    }
    job_->phase.store(DefaultFontPhase::loading);auto job=job_;
    try{std::thread([job,old=std::move(old)]() mutable
    {
        old.reset();
        if(job->retired.load())return;
        job->result=instruments::loadSoundFont(job->settings.path,true,[job](auto phase){if(job->retired.load())throw std::runtime_error("SoundFont-Vorbereitung abgebrochen");job->progress.store(phase);});
        if(job->retired.load()){job->result.bank.reset();return;}
        job->phase.store(job->result.bank?DefaultFontPhase::ready:DefaultFontPhase::failed,std::memory_order_release);
    }).detach();}
    catch(const std::system_error&){job_->result.error="SoundFont-Ladethread konnte nicht gestartet werden";job_->phase.store(DefaultFontPhase::failed);}
}
DefaultFontStatus DefaultSoundFont::status() const
{
    DefaultFontStatus out;out.settings=job_->settings;out.phase=job_->phase.load(std::memory_order_acquire);out.progress=job_->progress.load();
    switch(out.phase)
    {
        case DefaultFontPhase::none:out.message="Keine Standard-SoundFont";break;
        case DefaultFontPhase::loading:out.message=out.progress==instruments::FontLoadPhase::opening?"Standard-SoundFont: Datei öffnen...":out.progress==instruments::FontLoadPhase::validating?"Standard-SoundFont: Struktur und Budget prüfen...":"Standard-SoundFont: Samples decodieren...";break;
        case DefaultFontPhase::ready:{out.bank=job_->result.bank;const auto name=job_->settings.path.filename().u8string();out.message="Standard-SoundFont bereit: "+std::string(name.begin(),name.end());break;}
        case DefaultFontPhase::failed:out.message="Standard-SoundFont: "+job_->result.error+". Im Instrumentbrowser Datei neu zuordnen.";break;
    }
    return out;
}
}
