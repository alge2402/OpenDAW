#pragma once
#include <opendaw/instruments/InternalInstrument.h>
#include <filesystem>
#include <memory>
#include <array>
#include <functional>
#include <map>
namespace opendaw::instruments
{
inline constexpr std::uint64_t gib=std::uint64_t{1024}*1024*1024,maxFontResources=32*gib;
// RIFF itself permits UINT32_MAX+8 bytes. TSF's memory reader takes signed int.
inline constexpr std::size_t maxFontFileBytes=2147483647,maxFontMemory=std::size_t{2}*1024*1024*1024,maxFontPresets=2048,fontVoices=128;
struct FontLimits {std::uint64_t files{maxFontResources},samples{maxFontResources},ram{maxFontMemory};};
struct FontUsage {FontLimits limits;std::uint64_t files{},samples{},ram{},peakRam{},banks{};};
bool setFontLimits(FontLimits); // Reject invalid limits or reductions below live ownership.
FontUsage fontUsage(); // Control/worker thread only.
bool fitsFontBudget(std::uint64_t used,std::uint64_t requested,std::uint64_t limit) noexcept;
enum class FontLoadPhase {opening,validating,decoding,ready};
using FontProgress=std::function<void(FontLoadPhase)>;
struct Preset {int bank{},program{};std::string name;};
bool isPercussionPreset(const Preset&) noexcept;
std::string soundFontContentHash(const std::filesystem::path&); // Non-audio threads only.
void registerSoundFontLocations(const std::string& host,const std::map<std::string,std::string>&);
std::string soundFontLocation(const std::string& host,const std::string& hash);
struct FontCatalog {model::ObjectId id{};std::string name,path,error;std::vector<Preset> presets;std::size_t bytes{};std::vector<std::string> warnings;};
class SoundFontBank
{
public:
    struct Impl;std::unique_ptr<Impl> impl;
    SoundFontBank();~SoundFontBank();
    std::vector<Preset> presets;std::size_t bytes{};std::uint64_t fileBytes{},sampleBytes{};std::vector<std::string> warnings;
};
enum class FontError {none,io,tooLarge,invalid,memory};
struct FontResult {std::shared_ptr<SoundFontBank> bank;std::string error;FontError code{FontError::none};};
FontResult loadSoundFont(const std::filesystem::path&,bool useCache=true,FontProgress progress={}); // Never the audio thread.
bool supports(model::MidiEventKind,int number) noexcept;
class SoundFontSynth : public InternalInstrument
{
public:
    struct Impl;std::unique_ptr<Impl> impl;
    SoundFontSynth(std::shared_ptr<SoundFontBank>,int bank,int program);~SoundFontSynth();
    bool handles(model::MidiEventKind k,int n) const noexcept override {return supports(k,n);}
    bool valid() const noexcept;
    void sampleRate(double) noexcept; // Allocation-free, call quiescent / graph adoption.
    bool noteOn(model::ObjectId,int channel,int pitch,int velocity) noexcept;
    void noteOff(model::ObjectId) noexcept;
    void midi(model::MidiEventKind,int channel,int number,int value) noexcept;
    void silence(int channel=0) noexcept;
    void defaults() noexcept;
    void select(int channel,int bank,int program) noexcept;
    void restorePressure(int channel,int pressure,const std::array<std::uint8_t,128>& poly) noexcept;
    void releaseAll() noexcept;
    std::array<float,2> render() noexcept;
    int bank(int channel) const noexcept;int program(int channel) const noexcept;
};
bool supports(model::MidiEventKind,int number) noexcept;
const char* gmName(int program) noexcept;
const char* gmCategory(int program,bool drum=false) noexcept;
}
