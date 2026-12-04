#pragma once
#include <opendaw/instruments/SoundFont.h>
#include <atomic>
#include <mutex>
namespace opendaw::control
{
struct DefaultFontSettings
{
    std::filesystem::path path;
    bool automatic{true};
    instruments::FontLimits limits;
};
enum class DefaultFontPhase {none,loading,ready,failed};
struct DefaultFontStatus
{
    DefaultFontSettings settings;DefaultFontPhase phase{DefaultFontPhase::none};
    instruments::FontLoadPhase progress{instruments::FontLoadPhase::opening};
    std::string message;std::shared_ptr<instruments::SoundFontBank> bank;
};
// Control-thread facade. Detached jobs capture only owned state; destruction
// never waits for a decoder, and stale jobs cannot publish into a new setting.
class DefaultSoundFont
{
public:
    DefaultSoundFont();
    ~DefaultSoundFont();
    bool configure(std::filesystem::path settingsFile,std::filesystem::path firstRunFont={});
    bool set(DefaultFontSettings);
    DefaultFontStatus status() const;
private:
    struct Job;
    std::shared_ptr<Job> job_;
    std::filesystem::path file_;
    void begin(DefaultFontSettings);
};
}
