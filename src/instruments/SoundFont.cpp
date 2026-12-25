#include <opendaw/instruments/SoundFont.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <limits>
#include <map>
#include <new>
#include <span>
#include <stdexcept>
#include <mutex>
#include <opendaw/model/Diagnostics.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#endif
namespace
{
struct Resources {std::mutex mutex;opendaw::instruments::FontUsage usage;};
Resources& resources(){static auto* r=new Resources;return *r;}
struct alignas(std::max_align_t) Allocation {std::size_t bytes;std::uint64_t generation;};
constexpr std::size_t virtualThreshold=1024*1024;
std::atomic<std::uint64_t> nextGeneration{};
thread_local std::size_t allocated{};thread_local std::uint64_t generation{};thread_local bool bounded{},allocationRejected{};
thread_local bool pcmSoundFont{};
void* fontMalloc(std::size_t n)
{
    if(opendaw::diagnostics::isRealtimeThread())return nullptr;
    if(n>std::numeric_limits<std::size_t>::max()-sizeof(Allocation)-8){allocationRejected=true;return nullptr;}
    const auto charged=n+sizeof(Allocation)+8;auto& r=resources();
    {std::lock_guard lock(r.mutex);if(!opendaw::instruments::fitsFontBudget(r.usage.ram,charged,r.usage.limits.ram)){allocationRejected=true;return nullptr;}r.usage.ram+=charged;r.usage.peakRam=std::max(r.usage.peakRam,r.usage.ram);}
    // The Windows debug CRT fills large allocations/frees while holding its
    // process-wide heap lock. A worker freeing 1 GiB can otherwise stall GUI
    // allocations for half a second despite asynchronous SoundFont loading.
#ifdef _WIN32
    auto* p=static_cast<Allocation*>(n>=virtualThreshold?VirtualAlloc(nullptr,charged,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE) : ::operator new(charged,std::nothrow));
#else
    auto* p=static_cast<Allocation*>(::operator new(charged,std::nothrow));
#endif
    if(!p){std::lock_guard lock(r.mutex);r.usage.ram-=charged;allocationRejected=true;return nullptr;}
    p->bytes=n;p->generation=bounded?generation:0;if(bounded)allocated+=n;return p+1;
}
void fontFree(void* ptr)
{
    if(!ptr)return;auto* p=static_cast<Allocation*>(ptr)-1;if(bounded && p->generation==generation)allocated-=p->bytes;
    {auto& r=resources();std::lock_guard lock(r.mutex);r.usage.ram-=p->bytes+sizeof(Allocation)+8;}
#ifdef _WIN32
    if(p->bytes>=virtualThreshold){VirtualFree(p,0,MEM_RELEASE);return;}
#endif
    ::operator delete(p);
}
void* fontRealloc(void* ptr,std::size_t n){if(!ptr)return fontMalloc(n);if(!n){fontFree(ptr);return nullptr;}if(n<=(static_cast<Allocation*>(ptr)-1)->bytes)return ptr;auto* next=fontMalloc(n);if(!next)return nullptr;std::memcpy(next,ptr,std::min(n,(static_cast<Allocation*>(ptr)-1)->bytes));fontFree(ptr);return next;}
}
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_MAX_CHANNELS 2
#define malloc(n) fontMalloc(n)
#define realloc(p,n) fontRealloc(p,n)
#define free(p) fontFree(p)
#ifdef _MSC_VER
#pragma warning(push,0)
#endif
#include <stb/stb_vorbis.c>
#undef malloc
#undef realloc
#undef free
#define TSF_NO_STDIO
#define TSF_MALLOC fontMalloc
#define TSF_REALLOC fontRealloc
#define TSF_FREE fontFree
#define OPENDAW_SF2_PCM pcmSoundFont
#define TSF_IMPLEMENTATION
#include <TinySoundFont/tsf.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif
namespace opendaw::instruments
{
bool fitsFontBudget(std::uint64_t used,std::uint64_t requested,std::uint64_t limit) noexcept{return used<=limit && requested<=limit-used;}
bool setFontLimits(FontLimits limits)
{
    if(!limits.files || !limits.samples || !limits.ram || limits.files>maxFontResources || limits.samples>maxFontResources || limits.ram>maxFontResources)return false;
    auto& r=resources();std::lock_guard lock(r.mutex);
    if(r.usage.files>limits.files || r.usage.samples>limits.samples || r.usage.ram>limits.ram)return false;
    r.usage.limits=limits;return true;
}
FontUsage fontUsage(){auto& r=resources();std::lock_guard lock(r.mutex);return r.usage;}
namespace
{
// Private copy-on-write mapping: originals are opened read-only. Only RIFF
// padding headers may become private dirty pages, never the source file.
struct MappedFont
{
    std::uint8_t* data{};std::size_t size{};
#ifdef _WIN32
    HANDLE file{INVALID_HANDLE_VALUE},mapping{};
    MappedFont(const std::filesystem::path& path,std::size_t n):size(n){file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(file!=INVALID_HANDLE_VALUE)mapping=CreateFileMappingW(file,nullptr,PAGE_WRITECOPY,0,0,nullptr);if(mapping)data=static_cast<std::uint8_t*>(MapViewOfFile(mapping,FILE_MAP_COPY,0,0,n));}
    ~MappedFont(){if(data)UnmapViewOfFile(data);if(mapping)CloseHandle(mapping);if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
#else
    int file{-1};
    MappedFont(const std::filesystem::path& path,std::size_t n):size(n){file=open(path.c_str(),O_RDONLY);if(file>=0){auto* p=mmap(nullptr,n,PROT_READ|PROT_WRITE,MAP_PRIVATE,file,0);if(p!=MAP_FAILED)data=static_cast<std::uint8_t*>(p);}}
    ~MappedFont(){if(data)munmap(data,size);if(file>=0)close(file);}
#endif
};
using Bytes=std::span<const std::uint8_t>;
std::uint32_t u32(Bytes b,std::size_t at){if(at+4>b.size())throw std::runtime_error("SoundFont abgeschnitten");return b[at]|std::uint32_t(b[at+1])<<8|std::uint32_t(b[at+2])<<16|std::uint32_t(b[at+3])<<24;}
unsigned u16(Bytes b,std::size_t at){if(at+2>b.size())throw std::runtime_error("SoundFont-Tabelle abgeschnitten");return b[at]|unsigned(b[at+1])<<8;}
std::string tag(Bytes b,std::size_t at){if(at+4>b.size())throw std::runtime_error("SoundFont-Chunk fehlt");return {reinterpret_cast<const char*>(b.data()+at),4};}
void check(bool b,const char* text){if(!b)throw std::runtime_error(text);}
struct Inspection {std::vector<std::string> warnings;std::uint64_t decoded{};bool pcm{};};
Inspection validate(std::span<std::uint8_t> file)
{
    Bytes b=file;check(b.size()>=12 && tag(b,0)=="RIFF" && tag(b,8)=="sfbk" && u32(b,4)==b.size()-8,"Keine vollständige SF2/SF3-RIFF-Datei");
    std::map<std::string,Bytes> tables;Bytes samples;bool pcm24=false;std::vector<std::size_t> oddSizes;
    auto chunks=[&](std::size_t begin,std::size_t end,auto&& callback)
    {
        for(auto at=begin;at<end;){check(end-at>=8,"SoundFont-Chunkheader abgeschnitten");const auto n=u32(b,at+4);check(n<=end-at-8,"SoundFont-Chunklänge ungültig");const auto padded=std::size_t(n)+(n&1);check(padded<=end-at-8,"SoundFont-Padding fehlt");callback(at,n);if(n&1)oddSizes.push_back(at+4);at+=8+padded;}
    };
    chunks(12,b.size(),[&](std::size_t at,std::size_t n)
    {
        if(tag(b,at)!="LIST")return;check(n>=4,"Leere SoundFont-LIST");const auto type=tag(b,at+8);
        chunks(at+12,at+8+n,[&](std::size_t child,std::size_t size){const auto key=tag(b,child);if(type=="sdta" && key=="sm24")pcm24=true;if(type=="pdta"){check(!tables.contains(key),"Doppelte SoundFont-Tabelle");tables[key]=b.subspan(child+8,size);}else if(type=="sdta" && (key=="smpl" || key=="smpo")){check(samples.empty(),"Doppelte Sample-Daten");samples=b.subspan(child+8,size);}});
    });
    for(const auto [key,width]:std::array<std::pair<const char*,std::size_t>,9>{{{"phdr",38},{"pbag",4},{"pmod",10},{"pgen",4},{"inst",22},{"ibag",4},{"imod",10},{"igen",4},{"shdr",46}}})check(tables.contains(key) && tables[key].size()>=width && tables[key].size()%width==0,"SoundFont-Hydra-Tabelle fehlt/ungültig");
    auto ph=tables["phdr"],pb=tables["pbag"],pg=tables["pgen"],pm=tables["pmod"],ins=tables["inst"],ib=tables["ibag"],ig=tables["igen"],im=tables["imod"],sh=tables["shdr"];
    check(ins.size()/22<=65536 && pb.size()/4<=65536 && ib.size()/4<=65536 && pg.size()/4<=65536 && ig.size()/4<=65536 && pm.size()/10<=65536 && im.size()/10<=65536,"SoundFont-Hydra überschreitet unterstützte 16-Bit-Indextabellen");
    check(ph.size()/38>=2 && ph.size()/38-1<=maxFontPresets && ins.size()/22>=2 && sh.size()/46>=2 && sh.size()/46<=32768,"SoundFont-Preset/Sample-Grenze");check(!samples.empty(),"SoundFont ohne Samples");
    auto indices=[&](Bytes a,std::size_t stride,std::size_t field,std::size_t limit){unsigned last=0;for(std::size_t i=0;i<a.size();i+=stride){auto value=u16(a,i+field);check(value>=last && value<limit,"SoundFont-Hydra-Index außerhalb der Tabelle");last=value;}};
    indices(ph,38,24,pb.size()/4);indices(ins,22,20,ib.size()/4);indices(pb,4,0,pg.size()/4);indices(pb,4,2,pm.size()/10);indices(ib,4,0,ig.size()/4);indices(ib,4,2,im.size()/10);
    for(const auto generators:{pg,ig})for(std::size_t i=0;i<generators.size();i+=4){const auto op=u16(generators,i),v=u16(generators,i+2);check(op<=60,"Unbekannter SoundFont-Generator");if(op==41)check(v<ins.size()/22-1,"SoundFont-Instrumentreferenz fehlt");if(op==53)check(v<sh.size()/46-1,"SoundFont-Samplereferenz fehlt");if(op==43 || op==44)check((v&255)<=127 && (v>>8)<=127 && (v&255)<=(v>>8),"Ungültiger Key-/Velocity-Bereich");}
    bool raw=false,compressed=false;std::uint64_t decoded=0;std::size_t invalidLoops=0;
    for(std::size_t i=0;i+46<sh.size();i+=46)
    {
        const auto start=u32(sh,i+20),end=u32(sh,i+24),loopStart=u32(sh,i+28),loopEnd=u32(sh,i+32),rate=u32(sh,i+36);const auto type=u16(sh,i+44);
        check(rate>=1 && rate<=384000 && !(type&0x8000) && start<end,"Ungültiger SoundFont-Sampleheader / ROM-Sample");
        check((type&15)==1 || (type&15)==2 || (type&15)==4 || (type&15)==8,"Unbekannter SoundFont-Sampletyp");if((type&15)!=1)check(u16(sh,i+42)<sh.size()/46-1,"Ungültiger Stereo-Link");
        if(type&0x30)
        {
            compressed=true;check(end<=samples.size() && end-start>=4 && end-start<=2147483647,"SF3-Sample außerhalb der Daten");int error=0;auto* vorbis=stb_vorbis_open_memory(samples.data()+start,int(end-start),&error,nullptr);check(vorbis!=nullptr,"SF3-Vorbis-Daten ungültig");const auto info=stb_vorbis_get_info(vorbis);const auto length=stb_vorbis_stream_length_in_samples(vorbis);stb_vorbis_close(vorbis);check(info.channels==1 && info.sample_rate==rate && length>0 && loopStart<=loopEnd && loopEnd<=length,"SF3 erwartet einzelne Mono-Samples und gültige Looppositionen");decoded+=length;
        }
        else
        {
            raw=true;check(samples.size()%2==0 && end<=samples.size()/2,"SF2-Samplegrenze außerhalb PCM");
            // Loop generators can override these positions, and one-shot zones
            // do not use them. Validate the effective TSF regions below instead
            // of rejecting an entire bank for unused/broken header metadata.
            if(!(loopStart>=start && loopStart<=loopEnd && loopEnd<=end))++invalidLoops;
        }
    }
    check(!(raw && compressed),"Gemischte PCM/Vorbis-SoundFonts werden nicht unterstützt");
    if(raw)decoded=samples.size()/2;
    // Keep TSF's unsigned sample counters and Vorbis growth headroom bounded.
    check(decoded<=(std::uint64_t{1}<<30)-1048576,"SoundFont überschreitet die dekodierte Einzelbankgrenze (knapp 4 GiB PCM)");
    // TSF skips by chunk length; normalize legal RIFF padding into ignored payload bytes.
    for(const auto at:oddSizes){auto n=u32(file,at)+1;for(unsigned j=0;j<4;++j)file[at+j]=static_cast<std::uint8_t>(n>>(8*j));}
    std::vector<std::string> warnings;
    if(invalidLoops)warnings.push_back(std::to_string(invalidLoops)+" Sampleheader mit ungültigen Loop-Metadaten; effektive Spielzonen werden separat geprüft");
    if(pcm24)warnings.push_back("24-Bit-Erweiterung sm24 wird nicht ausgewertet; 16-Bit-PCM wird verwendet");
    bool otherModulators=false;
    for(const auto mods:{pm,im})for(std::size_t n=0;n+10<mods.size();n+=10)
        if(!(u16(mods,n)==0x0081 && u16(mods,n+2)==6 && u16(mods,n+6)==0 && u16(mods,n+8)==0))otherModulators=true;
    if(otherModulators)warnings.push_back("Linearer CC1-Vibrato-Modulator wird ausgewertet; übrige SF2-Modulatormatrix bleibt eingeschränkt, Aftertouch verwendet eine feste Gain-Zuordnung");
    bool effects=false;for(const auto g:{pg,ig})for(std::size_t i=0;i<g.size();i+=4)if((u16(g,i)==15 || u16(g,i)==16) && u16(g,i+2))effects=true;
    if(effects)warnings.push_back("SoundFont-Reverb-/Chorus-Sends bleiben ohne Effekt");return {std::move(warnings),decoded*sizeof(float),raw};
}
float pressureGain(int channel,int poly){return 20.0f*std::log10(1.0f+0.25f*(channel+poly)/127.0f);}
}
struct SoundFontBank::Impl {std::mutex owners;tsf* synth{};~Impl(){tsf_close(synth);}};
SoundFontBank::SoundFontBank():impl(std::make_unique<Impl>()){}
SoundFontBank::~SoundFontBank(){impl.reset();if(fileBytes){auto& r=resources();std::lock_guard lock(r.mutex);r.usage.files-=fileBytes;r.usage.samples-=sampleBytes;--r.usage.banks;}}
FontResult loadSoundFont(const std::filesystem::path& path,bool useCache,FontProgress progress)
{
    struct Budget {Budget(){generation=++nextGeneration;allocated=0;bounded=true;allocationRejected=false;}~Budget(){bounded=false;}} budget;
    struct Cached {std::filesystem::file_time_type stamp;std::uintmax_t size;std::weak_ptr<SoundFontBank> bank;};
    struct Cache {std::mutex mutex;std::map<std::filesystem::path,Cached> items;};
    // Weak ownership: a file-selection preflight may share its decoded bank with
    // command validation, without retaining banks after their owners unload them.
    static auto* cache=new Cache;
    // Coalesce concurrent misses before allocating PCM. Never used by render.
    static std::mutex loading;
    const auto fail=[&](FontError code,const char* message)->FontResult
    {diagnostics::record("soundfont",code==FontError::tooLarge?"FONT_TOO_LARGE":code==FontError::memory?"FONT_MEMORY_LIMIT":"FONT_LOAD_FAILED",diagnostics::assetName(path),std::to_string(static_cast<int>(code)));return {nullptr,message,code};};
    try
    {
        if(progress)progress(FontLoadPhase::opening);
        std::error_code ec;const auto size=std::filesystem::file_size(path,ec);
        if(ec)return fail(FontError::io,"SoundFont-Datei fehlt oder ist nicht lesbar");
        if(size>maxFontFileBytes)return fail(FontError::tooLarge,"SoundFont größer als 2 GiB minus 1 Byte (TSF-Einzeldateigrenze; mehrere Banken verwenden)");
        check(size>=12,"Keine vollständige SF2/SF3-Datei (Datei zu kurz)");
        const auto key=std::filesystem::absolute(path,ec).lexically_normal();const auto stamp=std::filesystem::last_write_time(path,ec);
        const auto cached=[&]()->std::shared_ptr<SoundFontBank>{if(!useCache || ec)return {};std::lock_guard lock(cache->mutex);const auto found=cache->items.find(key);if(found!=cache->items.end() && found->second.stamp==stamp && found->second.size==size)return found->second.bank.lock();return {};};
        // Ready cache hits never wait behind an unrelated bank's decoding.
        if(auto bank=cached()){if(progress)progress(FontLoadPhase::ready);return {std::move(bank),{}};}
        std::unique_lock loadingLock(loading);
        if(auto bank=cached()){if(progress)progress(FontLoadPhase::ready);return {std::move(bank),{}};}
        if(!useCache){std::lock_guard lock(cache->mutex);cache->items.erase(key);}
        auto result=std::make_shared<SoundFontBank>();
        {MappedFont file(path,static_cast<std::size_t>(size));if(!file.data)return fail(FontError::memory,"SoundFont konnte nicht privat in den Adressraum eingeblendet werden");
        if(progress)progress(FontLoadPhase::validating);auto inspection=validate({file.data,file.size});
        {auto& r=resources();std::lock_guard lock(r.mutex);
        if(!fitsFontBudget(r.usage.files,size,r.usage.limits.files) || !fitsFontBudget(r.usage.samples,inspection.decoded,r.usage.limits.samples) || !fitsFontBudget(r.usage.ram,inspection.decoded+8,r.usage.limits.ram))return fail(FontError::memory,"SoundFont passt nicht in das Datei-, Sample- oder RAM-Budget; Instrumentbrowser: Budgets prüfen");
        r.usage.files+=size;r.usage.samples+=inspection.decoded;++r.usage.banks;result->fileBytes=size;result->sampleBytes=inspection.decoded;}
        result->warnings=std::move(inspection.warnings);pcmSoundFont=inspection.pcm;if(progress)progress(FontLoadPhase::decoding);
        result->impl->synth=tsf_load_memory(file.data,static_cast<int>(size));check(result->impl->synth,"SoundFont konnte nicht decodiert werden");}
        auto* f=result->impl->synth;const auto sampleCount=result->sampleBytes/sizeof(float);
        check((static_cast<Allocation*>(static_cast<void*>(f->fontSamples))-1)->bytes>=result->sampleBytes,"SoundFont-Samplepuffer zu kurz");
        f->fontSamples[sampleCount]=f->fontSamples[sampleCount+1]=0; // allocator owns eight guard bytes
        std::size_t regions=0,disabledLoops=0;
        for(int i=0;i<f->presetNum;++i)
        {
            const auto& preset=f->presets[i];check(preset.bank<=16383 && preset.preset<=127 && preset.regionNum>=0 && (regions+=preset.regionNum)<=65536,"SoundFont-Preset-/Region-Grenze");
            for(int n=0;n<preset.regionNum;++n)
            {
                auto& r=f->presets[i].regions[n];
                if(r.loop_mode==TSF_LOOPMODE_NONE || !(r.offset<=r.loop_start && r.loop_start<r.loop_end && r.loop_end<r.end && r.loop_end<sampleCount))
                {
                    if(r.loop_mode!=TSF_LOOPMODE_NONE)++disabledLoops;
                    r.loop_mode=TSF_LOOPMODE_NONE;r.loop_start=r.loop_end=r.offset;
                }
                if(!(r.offset<r.end && r.end<=sampleCount && r.sample_rate>0 && r.sample_rate<=384000 && r.loop_start<=r.loop_end && r.loop_end<sampleCount))throw std::runtime_error("SoundFont-Region außerhalb Samplepuffer: "+std::to_string(r.offset)+".."+std::to_string(r.end)+" / "+std::to_string(sampleCount)+" loop "+std::to_string(r.loop_start)+".."+std::to_string(r.loop_end));
            }
            std::string name(preset.presetName,std::find(preset.presetName,preset.presetName+20,'\0'));if(!model::validName(name))name="Preset "+std::to_string(preset.bank)+":"+std::to_string(preset.preset);result->presets.push_back({preset.bank,preset.preset,std::move(name)});
        }
        if(disabledLoops)result->warnings.push_back(std::to_string(disabledLoops)+" Spielzonen mit ungültigem Loop: Loop deaktiviert, Sample wird einmal abgespielt");
        result->bytes=allocated;
        {std::lock_guard lock(cache->mutex);std::erase_if(cache->items,[](const auto& e){return e.second.bank.expired();});if(cache->items.size()<32)cache->items.insert_or_assign(key,Cached{stamp,size,result});}
        if(progress)progress(FontLoadPhase::ready);diagnostics::record("soundfont","FONT_READY",diagnostics::assetName(path),std::to_string(result->presets.size()));return {std::move(result),{}};
    }
    catch(const std::bad_alloc&){return fail(FontError::memory,"Nicht genug Arbeitsspeicher für die SoundFont-Datei");}
    catch(const std::exception& e){if(allocationRejected)return fail(FontError::memory,"SoundFont-Decodierung überschreitet das Speicherbudget oder freien Arbeitsspeicher");diagnostics::record("soundfont","FONT_INVALID",diagnostics::assetName(path));return {nullptr,e.what(),FontError::invalid};}
}
struct SoundFontSynth::Impl
{
    std::shared_ptr<SoundFontBank> source;tsf* f{};int selectedBank{},selectedProgram{};
    std::array<model::ObjectId,fontVoices> ids{};std::array<float,fontVoices> pressureOffset{};
    std::array<int,16> bankMsb{},bankLsb{},programs{},pressure{};std::array<std::array<int,128>,16> poly{};
    std::array<bool,16> playable{};
    std::array<tsf_voice,fontVoices> tails{};std::array<std::array<float,2>,fontVoices> residual{};std::array<unsigned,fontVoices> residualFrames{};
    std::size_t nextTail{}, tailExtent{};
    int voiceExtent{};
    void steal(unsigned index) noexcept
    {
        auto& tail=tails[nextTail];if(tail.playingPreset>=0){float sample[2]{};tsf_voice_render(f,&tail,sample,1);residual[nextTail][0]+=sample[0];residual[nextTail][1]+=sample[1];residualFrames[nextTail]=std::max(1u,static_cast<unsigned>(f->outSampleRate*.01f));}
        tail=f->voices[index];tsf_voice_endquick(f,&tail);f->voices[index].playingPreset=-1;
        tailExtent=std::max(tailExtent,nextTail+1);nextTail=(nextTail+1)%fontVoices;
    }
    ~Impl(){if(source){std::lock_guard lock(source->impl->owners);tsf_close(f);}}
    void choose(int ch) noexcept {const auto bank=ch==9 && bankMsb[ch]==0 && bankLsb[ch]==0?128:bankMsb[ch]*128+bankLsb[ch];playable[ch]=tsf_channel_set_bank_preset(f,ch,bank,programs[ch])!=0;}
    void updatePressure(int channel) noexcept {for(int i=0;i<f->voiceNum;++i){auto& v=f->voices[i];if(v.playingPreset<0 || v.playingChannel!=channel)continue;const auto db=pressureGain(pressure[channel],poly[channel][v.playingKey]);v.noteGainDB+=db-pressureOffset[i];pressureOffset[i]=db;}}
};
SoundFontSynth::SoundFontSynth(std::shared_ptr<SoundFontBank> source,int bank,int program):impl(std::make_unique<Impl>())
{
    impl->source=std::move(source);impl->selectedBank=bank;impl->selectedProgram=program;{std::lock_guard lock(impl->source->impl->owners);impl->f=tsf_copy(impl->source->impl->synth);}
    for(auto& t:impl->tails)t.playingPreset=-1;
    if(!impl->f || !tsf_set_max_voices(impl->f,fontVoices) || !tsf_channel_init(impl->f,15))throw std::bad_alloc();defaults();
}
SoundFontSynth::~SoundFontSynth()=default;
bool SoundFontSynth::valid() const noexcept{return impl && impl->f;}
void SoundFontSynth::sampleRate(double rate) noexcept{if(impl->f->outSampleRate!=rate){tsf_set_output(impl->f,TSF_STEREO_INTERLEAVED,static_cast<int>(rate),-10);for(int i=0;i<impl->f->voiceNum;++i)if(impl->f->voices[i].playingPreset>=0)tsf_voice_calcpitchratio(&impl->f->voices[i],0,impl->f->outSampleRate);}}
void SoundFontSynth::defaults() noexcept
{
    for(int ch=0;ch<16;++ch){const auto bank=ch==9?128:impl->selectedBank;impl->bankMsb[ch]=bank/128;impl->bankLsb[ch]=bank%128;impl->programs[ch]=ch==9 && impl->selectedBank!=128?0:impl->selectedProgram;impl->pressure[ch]=0;impl->poly[ch]={};impl->choose(ch);tsf_channel_midi_control(impl->f,ch,121,0);tsf_channel_set_pitchwheel(impl->f,ch,8192);}
}
bool SoundFontSynth::noteOn(model::ObjectId id,int channel,int pitch,int velocity) noexcept
{
    auto& i=*impl;const auto ch=channel-1;if(ch<0 || ch>15 || pitch<0 || pitch>127 || velocity<1 || velocity>127 || !i.playable[ch])return false;for(int n=0;n<i.f->voiceNum;++n)if(i.ids[n]==id && i.f->voices[n].playingPreset>=0 && i.f->voices[n].ampenv.segment<TSF_SEGMENT_RELEASE)return true;const auto play=i.f->voicePlayIndex;
    const auto& preset=i.f->presets[i.f->channels->channels[ch].presetIndex];unsigned needed=0;
    for(int r=0;r<preset.regionNum;++r){const auto& region=preset.regions[r];if(pitch>=region.lokey && pitch<=region.hikey && velocity>=region.lovel && velocity<=region.hivel)++needed;}
    needed=std::min<unsigned>(needed,fontVoices);
    // InternalInstrument's result means "handled", not "voice created".
    // A valid preset with an unmapped key must remain silent, rather than
    // requesting the engine's sine fallback for a missing instrument.
    if(!needed)return true;
    for(unsigned turn=0;turn<fontVoices;++turn)
    {
        const auto free=std::count_if(i.f->voices,i.f->voices+i.f->voiceNum,[](const auto& v){return v.playingPreset<0;});if(free>=needed)break;
        int oldest=-1;for(int n=0;n<i.f->voiceNum;++n)if(i.f->voices[n].playingPreset>=0 && (oldest<0 || i.f->voices[n].playIndex<i.f->voices[oldest].playIndex))oldest=n;
        if(oldest<0)break;const auto victim=i.f->voices[oldest].playIndex;for(int n=0;n<i.f->voiceNum;++n)if(i.f->voices[n].playingPreset>=0 && i.f->voices[n].playIndex==victim)i.steal(n);
    }
    tsf_channel_note_on(i.f,ch,pitch,velocity/127.0f);
    for(int n=0;n<i.f->voiceNum;++n)if(i.f->voices[n].playingPreset>=0 && i.f->voices[n].playIndex==play)
    {i.ids[n]=id;i.pressureOffset[n]=0;i.voiceExtent=std::max(i.voiceExtent,n+1);}
    i.updatePressure(ch);return true;
}
void SoundFontSynth::noteOff(model::ObjectId id) noexcept
{auto& i=*impl;for(int n=0;n<i.f->voiceNum;++n){auto& v=i.f->voices[n];if(i.ids[n]!=id || v.playingPreset<0 || v.ampenv.segment>=TSF_SEGMENT_RELEASE || v.heldSustain)continue;if(i.f->channels->channels[v.playingChannel].sustain)v.heldSustain=1;else tsf_voice_end(i.f,&v);}}
void SoundFontSynth::midi(model::MidiEventKind kind,int channel,int number,int value) noexcept
{
    auto& i=*impl;const auto ch=channel-1;if(ch<0 || ch>15)return;using K=model::MidiEventKind;
    if(kind==K::cc)
    {
        if(number==6 || number==38 || (number>=98 && number<=101))return; // RPN/NRPN interpretation is deferred; MIDI sink retains messages.
        if(number==120){silence(channel);return;}
        if(number==0)i.bankMsb[ch]=value;else if(number==32)i.bankLsb[ch]=value;
        const auto volume=i.f->channels->channels[ch].midiVolume,pan=i.f->channels->channels[ch].midiPan;
        tsf_channel_midi_control(i.f,ch,number,value);
        if(number==121){tsf_channel_midi_control(i.f,ch,7,volume>>7);tsf_channel_midi_control(i.f,ch,39,volume&127);tsf_channel_midi_control(i.f,ch,10,pan>>7);tsf_channel_midi_control(i.f,ch,42,pan&127);i.pressure[ch]=0;i.poly[ch]={};tsf_channel_set_sustain(i.f,ch,0);tsf_channel_set_pitchwheel(i.f,ch,8192);i.updatePressure(ch);}
    }
    else if(kind==K::programChange){i.programs[ch]=value;i.choose(ch);}
    else if(kind==K::pitchBend)tsf_channel_set_pitchwheel(i.f,ch,value);
    else if(kind==K::channelPressure){i.pressure[ch]=value;i.updatePressure(ch);}
    else if(kind==K::polyPressure){i.poly[ch][number]=value;i.updatePressure(ch);}
}
void SoundFontSynth::select(int channel,int bank,int program) noexcept
{const auto ch=channel-1;if(ch<0 || ch>=16)return;impl->bankMsb[ch]=bank/128;impl->bankLsb[ch]=bank%128;impl->programs[ch]=program;impl->choose(ch);}
void SoundFontSynth::restorePressure(int channel,int pressure,const std::array<std::uint8_t,128>& poly) noexcept
{if(channel<1 || channel>16)return;const auto ch=channel-1;impl->pressure[ch]=pressure;std::copy(poly.begin(),poly.end(),impl->poly[ch].begin());impl->updatePressure(ch);}
bool supports(model::MidiEventKind kind,int n) noexcept
{using K=model::MidiEventKind;if(kind==K::pitchBend || kind==K::programChange || kind==K::channelPressure || kind==K::polyPressure)return true;return kind==K::cc && (n==0 || n==1 || n==32 || n==7 || n==39 || n==10 || n==42 || n==11 || n==43 || n==64 || n==120 || n==121 || n==123);}
void SoundFontSynth::silence(int channel) noexcept{auto& i=*impl;for(int n=0;n<i.f->voiceNum;++n)if(channel==0 || i.f->voices[n].playingChannel==channel-1)i.f->voices[n].playingPreset=-1;for(std::size_t n=0;n<fontVoices;++n)if(channel==0 || i.tails[n].playingChannel==channel-1){i.tails[n].playingPreset=-1;i.residual[n]={};i.residualFrames[n]=0;}}
void SoundFontSynth::releaseAll() noexcept{for(int ch=0;ch<16;++ch){tsf_channel_set_sustain(impl->f,ch,0);tsf_channel_note_off_all(impl->f,ch);}}
std::array<float,2> SoundFontSynth::render() noexcept
{
    std::array<float,2> out{};
    auto& i=*impl;
    // Use TSF's original ascending render order, bounded by the last live
    // voice. The reserved slots above it are only needed by note allocation.
    int liveVoices=0;
    for(int n=0;n<i.voiceExtent;++n)
    {
        auto& voice=i.f->voices[n];
        if(voice.playingPreset<0)continue;
        tsf_voice_render(i.f,&voice,out.data(),1);
        if(voice.playingPreset>=0)liveVoices=n+1;
    }
    i.voiceExtent=liveVoices;

    std::size_t liveTails=0;
    for(std::size_t n=0;n<i.tailExtent;++n)
    {
        auto& tail=i.tails[n];
        auto& frames=i.residualFrames[n];
        if(tail.playingPreset>=0)tsf_voice_render(i.f,&tail,out.data(),1);
        if(frames)
        {
            auto& fade=i.residual[n];
            out[0]+=fade[0];
            out[1]+=fade[1];
            const auto remaining=frames--;
            for(auto& value:fade)value*=float(remaining-1)/remaining;
        }
        if(tail.playingPreset>=0 || frames)liveTails=n+1;
    }
    i.tailExtent=liveTails;
    return out;
}
int SoundFontSynth::bank(int ch) const noexcept{return ch>=1 && ch<=16 && impl->playable[ch-1]?impl->f->presets[impl->f->channels->channels[ch-1].presetIndex].bank:-1;}
int SoundFontSynth::program(int ch) const noexcept{return ch>=1 && ch<=16?impl->programs[ch-1]:-1;}
}
