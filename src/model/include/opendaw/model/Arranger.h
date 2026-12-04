#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <iosfwd>
namespace opendaw::model
{
enum class ChordType {major,minor,major7,minor7,dominant7,sus2,sus4,diminished,augmented,power};
struct Chord
{
    int root{},bass{};ChordType type{ChordType::major};std::uint16_t mask{};bool valid{},ambiguous{};
    bool operator==(const Chord&) const=default;
};
Chord recognizeChord(const std::array<bool,128>&,int low,int high,Chord previous={}) noexcept;
const char* chordSuffix(ChordType) noexcept;
int harmonizePitch(Chord,int degree,int registerRoot,int low,int high) noexcept;
enum class ArrangerSection {intro,mainA,mainB,mainC,mainD,fill,breakSection,ending};
enum class ArrangerRole {drums,bass,chord,pad,phrase,melodic};
inline constexpr std::size_t maxArrangerParts=16,legacyArrangerParts=5,maxStyleEvents=2048,maxSectionEvents=512,maxArrangerActiveNotes=128;
struct StylePart
{
    std::string name;ArrangerRole role{ArrangerRole::chord};int bank{},program{},channel{1},registerRoot{60},low{36},high{96};
    double volume{1},pan{};std::string instrumentHint;
    std::array<int,128> drumMap=[] {std::array<int,128> a{};for(int i=0;i<128;++i)a[i]=i;return a;}();
    bool enabled{true};
    bool operator==(const StylePart&) const=default;
};
struct StyleEvent
{
    int part{},tick{},length{240},degree{},octave{},velocity{90};
    int chromatic{};std::uint64_t id{};
    bool operator==(const StyleEvent&) const=default;
};
struct StyleSectionPart {
    bool enabled{true};int target{-1},velocityPercent{100},channel{};
    bool operator==(const StyleSectionPart&) const=default;
};
struct StyleSection
{
    int bars{1};std::vector<StyleEvent> events;
    int quantization{3840},transition{},next{-1}; // 0 auto/Main (Ending stops), 1 repeat, 2 stop, 3 explicit next.
    std::array<StyleSectionPart,maxArrangerParts> parts{};
    bool operator==(const StyleSection&) const=default;
};
struct ArrangerStyle
{
    unsigned version{1};std::string id,name,category,author;double tempo{100};int numerator{4},denominator{4};
    std::vector<StylePart> parts;std::array<StyleSection,8> sections;
    std::string description,tags;
    bool operator==(const ArrangerStyle&) const=default;
};
struct ArrangerPart
{
    std::uint64_t trackId{};double volume{1},pan{};bool enabled{true};
    bool operator==(const ArrangerPart&) const=default;
};
struct ArrangerSettings
{
    bool enabled{},syncStart{},startWithIntro{},holdLast{true},stopOnRelease{};
    int low{},high{59},inputChannel{},variation{};double volume{.8};
    ArrangerStyle style;std::array<ArrangerPart,maxArrangerParts> parts;
    bool operator==(const ArrangerSettings&) const=default;
};
int harmonizeArrangerPitch(Chord,ArrangerRole,int degree,int chromatic,int registerRoot,int low,int high) noexcept;
int harmonizeStylePitch(Chord,int degree,int chromatic,int registerRoot,int low,int high) noexcept;
ArrangerStyle editableStyle(ArrangerStyle);
bool validArrangerStyle(const ArrangerStyle&) noexcept;
bool readArrangerStyle(std::istream&,ArrangerStyle&);
bool writeArrangerStyle(std::ostream&,const ArrangerStyle&);
const char* arrangerSectionName(ArrangerSection) noexcept;
}
