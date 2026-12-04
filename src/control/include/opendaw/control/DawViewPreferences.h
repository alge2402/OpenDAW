#pragma once
#include <opendaw/control/Result.h>
#include <filesystem>
namespace opendaw::control
{
enum class DawView {arranger,mixer,combined};
struct DawViewPreferences
{
    bool overrideLayout{};
    DawView view{DawView::combined};
    int mixerHeight{360},channelWidth{156},mixerScroll{},noteRowHeight{14};
    bool expanded{true},audition{true},auditionCreate{true},auditionMove{true},auditionSelect{};
    int auditionVelocity{100};
    bool operator==(const DawViewPreferences&) const=default;
};
bool validDawViewPreferences(const DawViewPreferences&) noexcept;
Result readDawViewPreferences(const std::filesystem::path&,DawViewPreferences&);
Result writeDawViewPreferences(const std::filesystem::path&,const DawViewPreferences&);
}
