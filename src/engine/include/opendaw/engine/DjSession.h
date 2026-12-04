#pragma once
#include <opendaw/engine/DjEngine.h>
#include <opendaw/engine/DjCollections.h>
#include <optional>
#include <stop_token>
namespace opendaw::engine
{
struct DjDeckSettings
{
    std::filesystem::path path;
    double position{},speed{1},bpm{},firstBeat{};
    bool manualBpm{},manualGrid{},quantize{true};
    DjTempoMode tempoMode{DjTempoMode::varispeed};int syncMaster{-1};
    std::array<DjHotCue,8> cues;DjLoop loop;
    double gain{1},volume{1};std::array<double,3> eq{1,1,1};
};
struct DjSessionData
{
    static constexpr int version=2;
    std::array<DjDeckSettings,2> decks;
    double crossfader{.5},masterVolume{.8},headphoneVolume{.8};
    DjCurve curve{DjCurve::equalPower};unsigned tempoMaster{},masterPair{},cuePair{1};
    std::array<bool,2> headphoneCue{};
    std::array<std::vector<DjEffectSlot>,2> effects;
    std::vector<std::filesystem::path> libraryRoots;
    unsigned midiChannel{};int midiController{-1};bool midiReversed{};
    DjCollections collections;bool automixHeadroom{};
};
bool validateDjSession(const DjSessionData&,std::string& error);
std::optional<DjSessionData> readDjSession(const std::filesystem::path&,std::string& error);
bool writeDjSession(const std::filesystem::path&,const DjSessionData&,bool overwrite,std::string& error,std::stop_token={});
}
