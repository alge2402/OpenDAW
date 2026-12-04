#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/model/ExclusiveOutput.h>
#include <set>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/control/PluginCommands.h>
#include <opendaw/engine/SongCover.h>

#include <atomic>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <set>
#include <string_view>
#include <type_traits>
#if defined(__APPLE__)
#include <xlocale.h>
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace opendaw::control
{
namespace
{
template<class P,class F> void visitAutomationPoints(P& project,F&& visit)
{
    for(auto& c:project.master.automation)for(auto& p:c.points)visit(p);
    for(auto& t:project.tracks)for(auto& c:t.automation)for(auto& p:c.points)visit(p);
    for(auto& slot:project.plugins)for(auto& a:slot.parameters)for(auto& p:a.automation.points)visit(p);
}
class Reader
{
public:
    explicit Reader(std::istream& stream) : stream_(stream) {}
    bool word(std::string_view expected) { section_=expected;position_=stream_.tellg();std::string value; return token(value) && value == expected; }
    std::string diagnostic() const {return "section="+section_+" byte="+std::to_string(position_);}
    template<class T> bool number(T& value)
    {
        std::string text;
        if (!token(text)) return false;
        if constexpr (requires { std::from_chars(text.data(), text.data() + text.size(), value); })
        {
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
            return parsed.ec == std::errc() && parsed.ptr == text.data() + text.size();
        }
        else
        {
            // Older Apple libc++ SDKs have no floating-point from_chars.
            // Parsing stays local to this stream; never mutate the process locale.
            static_assert(std::is_floating_point_v<T>);
            if (text.empty() || text.front() == '+' || text.find_first_not_of("0123456789.eE+-") != text.npos) return false;
#if defined(__APPLE__)
            static_assert(std::is_same_v<T,double>);
            struct NumericLocale
            {
                locale_t value{newlocale(LC_NUMERIC_MASK,"C",nullptr)};
                ~NumericLocale(){if(value)freelocale(value);}
            };
            static const NumericLocale locale;
            if(!locale.value)return false;
            char* end{};const auto savedErrno=errno;errno=0;
            const auto parsed=strtod_l(text.c_str(),&end,locale.value);
            const auto parseError=errno;errno=savedErrno;
            // ERANGE also marks representable subnormal values in strtod_l.
            // Preserve those; reject overflow and underflow rounded to zero.
            if(end!=text.data()+text.size() || !std::isfinite(parsed)
                || (parseError==ERANGE && parsed==0.0))return false;
            value=parsed;return true;
#else
            std::istringstream input(text);
            input.imbue(std::locale::classic());
            T parsed{};
            input >> std::noskipws >> parsed;
            if (input.fail() || input.peek() != std::char_traits<char>::eof()) return false;
            value = parsed;
            return true;
#endif
        }
    }
    bool name(std::string& value, bool path = false, bool allowEmpty = false)
    {
        stream_ >> std::ws;
        if (stream_.get() != '"') return false;
        value.clear();
        char character;
        while (stream_.get(character))
        {
            if (character == '"') return (allowEmpty && value.empty()) || (path ? model::validSourcePath(value) : model::validName(value));
            if (character == '\\' && (!stream_.get(character) || (character != '"' && character != '\\'))) return false;
            if (value.size() >= (path ? model::maxSourcePathBytes : model::maxNameBytes)) return false;
            value += character;
        }
        return false;
    }
    bool payload(std::vector<std::uint8_t>& bytes,std::size_t& total,std::size_t cap=model::maxMidiPayload,std::size_t budget=model::maxSongMidiBytes)
    {
        std::size_t count{};if(!number(count) || count>cap || count>budget-total)return false;
        total+=count;
        return hexPayload(bytes,count);
    }
    bool hexPayload(std::vector<std::uint8_t>& bytes,std::size_t count)
    {
        bytes.reserve(count);stream_>>std::ws;
        auto hex=[](int c){return c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:c>='A' && c<='F'?c-'A'+10:-1;};
        for(std::size_t i=0;i<count;++i){const auto a=hex(stream_.get()),b=hex(stream_.get());if(a<0 || b<0)return false;bytes.push_back(static_cast<std::uint8_t>(a*16+b));}return true;
    }

private:
    bool token(std::string& value)
    {
        stream_ >> std::ws;
        while (stream_.good())
        {
            const auto next = stream_.peek();
            if (next == std::char_traits<char>::eof() || next == ' ' || next == '\t' || next == '\r' || next == '\n') break;
            if (value.size() >= 32) return false;
            value += static_cast<char>(stream_.get());
        }
        return !value.empty();
    }
    std::istream& stream_;
    std::string section_{"header"};std::streamoff position_{};
};

Result projectFileSizeError(std::uintmax_t size)
{
    return {Error::limitExceeded,0,"The project file is "+std::to_string(size)
        +" bytes. The file limit is "+std::to_string(maxProjectFileBytes/(1024*1024))+" MiB."};
}

struct StagingFile
{
    std::filesystem::path directory, file;
    ~StagingFile()
    {
        std::error_code ignored;
        if (!file.empty()) std::filesystem::remove(file, ignored);
        if (!directory.empty()){if(auto access=model::DirectoryAccess::current())access->releaseOwnedDirectory(directory);std::filesystem::remove(directory, ignored);}
    }
};
}

Result readProjectFile(const std::filesystem::path& path, model::ProjectState& destination,std::string* diagnostic)
{
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error) return { Error::ioFailure };
    if (size > maxProjectFileBytes) return projectFileSizeError(size);
    std::ifstream file(path, std::ios::binary);
    if (!file) return { Error::ioFailure };
    Reader reader(file);
    struct Diagnostic
    {
        Reader& reader;std::string* output;
        ~Diagnostic(){if(output)*output=reader.diagnostic();}
    } trace{reader,diagnostic};
    unsigned version {};
    if (!reader.word("OPENDAW_PROJECT") || !reader.number(version)) return { Error::invalidProject };
    if (version < 1 || version > projectFormatVersion) return { Error::unsupportedVersion };
    model::ProjectState candidate;
    model::Tick resolution {};
    std::size_t tracks {};
    if (!reader.word("PPQ") || !reader.number(resolution) || resolution != model::ticksPerQuarter
        || !reader.word("NAME") || !reader.name(candidate.name)
        || !reader.word("TEMPO") || !reader.number(candidate.tempoBpm)
        || !reader.word("METER") || !reader.number(candidate.timeSignature.numerator) || !reader.number(candidate.timeSignature.denominator)
        || !reader.word("NEXT_ID") || !reader.number(candidate.nextId)) return { Error::invalidProject };
    if(version>=5)
    {
        std::size_t count{};if(!reader.word("TEMPO_MAP") || !reader.number(count))return {Error::invalidProject};if(count>model::maxMapPoints)return {Error::limitExceeded};
        for(std::size_t i=0;i<count;++i){model::ProjectState::TempoPoint v;if(!reader.word("TEMPO_POINT") || !reader.number(v.tick) || !reader.number(v.microseconds))return {Error::invalidProject};candidate.tempoMap.push_back(v);}
        if(!reader.word("METER_MAP") || !reader.number(count))return {Error::invalidProject};if(count>model::maxMapPoints)return {Error::limitExceeded};
        for(std::size_t i=0;i<count;++i){model::ProjectState::MeterPoint v;if(!reader.word("METER_POINT") || !reader.number(v.tick) || !reader.number(v.meter.numerator) || !reader.number(v.meter.denominator) || !reader.number(v.clocks) || !reader.number(v.thirtySeconds))return {Error::invalidProject};candidate.meterMap.push_back(v);}
    }
    if (version >= 2)
    {
        unsigned visible {}, enabled {}, bypassed {}, lanes {};
        std::size_t effects {};
        if (!reader.word("MASTER") || !reader.number(candidate.master.volume) || !reader.number(candidate.master.pan)
            || !reader.number(visible) || visible > 1 || !reader.word("EFFECTS") || !reader.number(effects)) return {Error::invalidProject};
        candidate.master.arrangerVisible = visible == 1;
        if (effects > model::maxMasterEffects) return {Error::limitExceeded};
        for (std::size_t i=0; i<effects; ++i)
        {
            model::EffectSlot effect;
            if (!reader.word("EFFECT") || !reader.number(effect.id) || !reader.number(bypassed) || bypassed > 1
                || !reader.name(effect.name) || !reader.name(effect.identifier)) return {Error::invalidProject};
            effect.bypassed = bypassed == 1;
            candidate.master.effects.push_back(std::move(effect));
        }
        if (!reader.word("AUTOMATION") || !reader.number(lanes) || lanes != 2) return {Error::invalidProject};
        for (unsigned lane=0; lane<2; ++lane)
        {
            unsigned parameter {};
            std::size_t count {};
            if (!reader.word("CURVE") || !reader.number(parameter) || parameter != lane
                || !reader.number(enabled) || enabled > 1 || !reader.number(count)) return {Error::invalidProject};
            if (count > model::maxAutomationPointsPerCurve) return {Error::limitExceeded};
            auto& curve = candidate.master.automation[lane];
            curve.enabled = enabled == 1;
            for (std::size_t p=0; p<count; ++p)
            {
                model::AutomationPoint point;
                if (!reader.word("POINT") || !reader.number(point.id) || !reader.number(point.tick) || !reader.number(point.value)) return {Error::invalidProject};
                curve.points.push_back(point);
            }
            if (!reader.word("END_CURVE")) return {Error::invalidProject};
        }
        if (!reader.word("END_MASTER")) return {Error::invalidProject};
    }
    if (!reader.word("TRACKS") || !reader.number(tracks)) return {Error::invalidProject};
    if (tracks > model::maxTracks) return { Error::limitExceeded };
    std::size_t totalClips = 0;
    std::size_t totalNotes = 0;
    std::size_t totalAudio = 0,totalEvents=0,totalPayload=0;
    auto readSequence=[&](model::MidiClip& clip)->Result
    {
            if (!reader.word("CLIP") || !reader.number(clip.id) || !reader.name(clip.name)
                || !reader.number(clip.position.bar) || !reader.number(clip.position.beat)
                || !reader.number(clip.position.tick) || !reader.number(clip.lengthTicks)) return { Error::invalidProject };
            if(version>=3)
            {
                std::size_t count {};
                if(!reader.word("NOTES") || !reader.number(count))return {Error::invalidProject};
                if(count>model::maxNotesPerClip || count>model::maxSongNotes-totalNotes)return {Error::limitExceeded};
                totalNotes+=count;
                for(std::size_t n=0;n<count;++n)
                {
                    model::MidiNote note;
                    if(!reader.word("NOTE") || !reader.number(note.id) || !reader.number(note.pitch)
                        || !reader.number(note.startTick) || !reader.number(note.lengthTicks)
                        || !reader.number(note.velocity) || !reader.number(note.channel))return {Error::invalidProject};
                    if(version>=5){unsigned zero{};if(!reader.number(note.onOrder) || !reader.number(note.offOrder) || !reader.number(note.releaseVelocity) || !reader.number(zero) || zero>1)return {Error::invalidProject};note.zeroVelocityOff=zero==1;}
                    clip.notes.push_back(note);
                }
            }
            if(version>=5)
            {
                model::Tick end{};std::size_t count{};if(!reader.word("END_TICK") || !reader.number(end) || end<-1 || !reader.word("EVENTS") || !reader.number(count))return {Error::invalidProject};
                if(end>=0)clip.endOfTrackTick=end;if(count>model::maxMidiEventsPerClip || count>model::maxSongMidiEvents-totalEvents)return {Error::limitExceeded};totalEvents+=count;
                for(std::size_t e=0;e<count;++e)
                {
                    model::MidiEvent event;unsigned kind{};
                    if(!reader.word("EVENT") || !reader.number(event.id) || !reader.number(kind) || kind>7 || !reader.number(event.tick) || !reader.number(event.channel) || !reader.number(event.number) || !reader.number(event.value) || !reader.number(event.order) || !reader.payload(event.payload,totalPayload))return {Error::invalidProject};
                    event.kind=static_cast<model::MidiEventKind>(kind);clip.events.push_back(std::move(event));
                }
            }
        return {};
    };
    for (std::size_t i = 0; i < tracks; ++i)
    {
        model::Track track;
        unsigned kind {};
        std::size_t clips {};
        if (!reader.word("TRACK") || !reader.number(track.id) || !reader.number(kind) || kind > (version>=26?3u:version>=25?2u:1u)
            || !reader.name(track.name) || !reader.number(clips)) return { Error::invalidProject };
        if (clips > model::maxClips - totalClips) return { Error::limitExceeded };
        totalClips += clips;
        track.kind = static_cast<model::TrackKind>(kind);
        if(version>=26)
        {
            unsigned mode{};
            if(!reader.word("CLUSTER") || !reader.number(track.cluster.version) || !reader.number(mode) || mode>2
                || !reader.name(track.cluster.nodeId,false,true) || !reader.name(track.cluster.displayName,false,true)
                || !reader.number(track.clusterHostId))return {Error::invalidProject};
            track.cluster.mode=static_cast<model::ClusterExecution>(mode);
            if(!model::validClusterAssignment(track.cluster))return {Error::invalidProject};
        }
        if(version>=27)
        {
            auto& link=track.clusterMaster;unsigned worker{};std::size_t count{};
            if(!reader.word("HOST_MASTER") || !reader.number(link.version) || !reader.name(link.id,false,true) || !reader.name(link.masterNode,false,true) || !reader.name(link.workerNode,false,true) || !reader.number(link.masterTrack) || !reader.number(worker) || worker>1 || !reader.number(count) || count>3*model::maxAutomationPointsPerCurve)return {Error::invalidProject};
            link.worker=worker!=0;
            for(std::size_t n=0;n<count;++n){model::ClusterPointIdentity point;if(!reader.word("HOST_POINT") || !reader.number(point.localId) || !reader.name(point.key))return {Error::invalidProject};link.points.push_back(std::move(point));}
            if(!model::validClusterMasterLink(link))return {Error::invalidProject};
        }
        if(version>=25){unsigned collapsed{};if(!reader.word("SUBMIX") || !reader.number(track.submixId) || !reader.number(collapsed) || collapsed>1)return {Error::invalidProject};track.submixCollapsed=collapsed!=0;}
        if (version >= 2)
        {
            unsigned mute {}, solo {};
            if (!reader.word("MIXER") || !reader.number(track.mixer.volume) || !reader.number(track.mixer.pan)
                || !reader.number(mute) || mute > 1 || !reader.number(solo) || solo > 1) return {Error::invalidProject};
            track.mixer.mute = mute == 1; track.mixer.solo = solo == 1;
        }
        if(version>=7){unsigned kind{};if(!reader.word("INSTRUMENT") || !reader.number(kind) || kind>(version>=11?2u:1u) || !reader.number(track.instrument.soundFontId) || !reader.number(track.instrument.bank) || !reader.number(track.instrument.program))return {Error::invalidProject};track.instrument.kind=static_cast<model::InstrumentKind>(kind);}
        for (std::size_t c = 0; c < clips; ++c)
        {
            model::MidiClip clip;const auto result=readSequence(clip);if(!result.ok())return result;
            track.clips.push_back(std::move(clip));
        }
        if(version>=4)
        {
            std::size_t count{};
            if(!reader.word("AUDIO_CLIPS") || !reader.number(count))return {Error::invalidProject};
            if(count>model::maxAudioClips-totalAudio || count>model::maxClips-totalClips)return {Error::limitExceeded};
            totalAudio+=count;totalClips+=count;
            for(std::size_t c=0;c<count;++c)
            {
                model::AudioClip clip;
                if(!reader.word("AUDIO_CLIP") || !reader.number(clip.id) || !reader.name(clip.name)
                    || !reader.number(clip.position.bar) || !reader.number(clip.position.beat) || !reader.number(clip.position.tick)
                    || !reader.number(clip.lengthTicks) || !reader.number(clip.sourceSampleRate) || !reader.number(clip.sourceChannels)
                    || !reader.number(clip.sourceFrames) || !reader.name(clip.sourcePath,true))return {Error::invalidProject};
                if(version>=14)
                {unsigned enabled{};if(!reader.word("AUDIO_EDIT") || !reader.number(clip.sourceOffsetFrames) || !reader.number(clip.sourceLengthFrames) || !reader.number(clip.gain) || !reader.number(enabled) || enabled>1)return {Error::invalidProject};clip.enabled=enabled!=0;}
                track.audioClips.push_back(std::move(clip));
            }
        }
        if(version>=6)
        {
            std::size_t count{};if(!reader.word("INSTANCES") || !reader.number(count))return {Error::invalidProject};
            if(count>model::maxPatternInstances || count>model::maxClips-totalClips)return {Error::limitExceeded};totalClips+=count;
            for(std::size_t n=0;n<count;++n){model::PatternInstance v;if(!reader.word("INSTANCE") || !reader.number(v.id) || !reader.number(v.patternId) || !reader.number(v.position.bar) || !reader.number(v.position.beat) || !reader.number(v.position.tick) || !reader.number(v.lengthTicks))return {Error::invalidProject};track.instances.push_back(v);}
        }
        if (!reader.word("END_TRACK")) return { Error::invalidProject };
        candidate.tracks.push_back(std::move(track));
    }
    if(version>=6)
    {
        std::size_t count{};if(!reader.word("GROUPS") || !reader.number(count))return {Error::invalidProject};if(count>model::maxGroups)return {Error::limitExceeded};
        for(std::size_t n=0;n<count;++n)
        {
            model::Group g;std::size_t slots{};if(!reader.word("GROUP") || !reader.number(g.id) || !reader.name(g.name) || !reader.number(slots))return {Error::invalidProject};if(slots>model::maxSoundSlots)return {Error::limitExceeded};
            for(std::size_t j=0;j<slots;++j){model::SoundSlot slot;if(!reader.word("SLOT") || !reader.number(slot.id) || !reader.number(slot.trackId) || !reader.name(slot.name) || !reader.number(slot.pitch) || !reader.number(slot.channel))return {Error::invalidProject};g.slots.push_back(std::move(slot));}
            if(!reader.word("END_GROUP"))return {Error::invalidProject};candidate.groups.push_back(std::move(g));
        }
        if(!reader.word("PATTERNS") || !reader.number(count))return {Error::invalidProject};if(count>model::maxPatterns)return {Error::limitExceeded};
        for(std::size_t n=0;n<count;++n)
        {
            model::Pattern a;std::size_t lanes{};if(!reader.word("PATTERN") || !reader.number(a.id) || !reader.name(a.name) || !reader.number(a.lengthTicks) || !reader.number(a.stepTicks) || !reader.number(a.groupId) || !reader.number(lanes))return {Error::invalidProject};
            if(lanes>model::maxPatternLanes || lanes>model::maxClips-totalClips)return {Error::limitExceeded};totalClips+=lanes;
            for(std::size_t j=0;j<lanes;++j){model::PatternLane l;if(!reader.word("LANE") || !reader.number(l.trackId) || !reader.number(l.stepPitch) || !reader.number(l.stepChannel))return {Error::invalidProject};const auto result=readSequence(l.sequence);if(!result.ok())return result;a.lanes.push_back(std::move(l));}
            if(!reader.word("END_PATTERN"))return {Error::invalidProject};candidate.patterns.push_back(std::move(a));
        }
    }
    if(version>=7)
    {
        std::size_t count{};if(!reader.word("SOUNDFONTS") || !reader.number(count))return {Error::invalidProject};if(count>model::maxSoundFonts)return {Error::limitExceeded};
        for(std::size_t i=0;i<count;++i){model::SoundFontReference f;if(!reader.word("FONT") || !reader.number(f.id) || !reader.name(f.name) || !reader.name(f.path,true))return {Error::invalidProject};if(version>=33 && (!reader.word("FONT_IDENTITY") || !reader.name(f.hostId,false,true) || !reader.name(f.contentHash,false,true)))return {Error::invalidProject};candidate.soundFonts.push_back(std::move(f));}
        if(!reader.word("SCENES") || !reader.number(count))return {Error::invalidProject};if(count>model::maxScenes)return {Error::limitExceeded};std::size_t totalSlots=0;
        for(std::size_t i=0;i<count;++i){model::Scene s;std::size_t slots{};if(!reader.word("SCENE") || !reader.number(s.id) || !reader.name(s.name) || !reader.number(slots))return {Error::invalidProject};if(slots>model::maxSceneSlots || slots>model::maxSessionSlots-totalSlots)return {Error::limitExceeded};totalSlots+=slots;
        for(std::size_t j=0;j<slots;++j){model::SceneSlot c;if(!reader.word("SESSION_SLOT") || !reader.number(c.id) || !reader.number(c.trackId) || !reader.number(c.patternId))return {Error::invalidProject};s.slots.push_back(c);}if(!reader.word("END_SCENE"))return {Error::invalidProject};candidate.scenes.push_back(std::move(s));}
        unsigned q{};if(!reader.word("LAUNCH_QUANT") || !reader.number(q) || q>3)return {Error::invalidProject};candidate.launchQuantization=static_cast<model::LaunchQuantization>(q);
    }
    if(version>=8)
    {
        unsigned visible{},expanded{};std::size_t channels{};
        if(!reader.word("MIXER_LAYOUT") || !reader.number(visible) || visible>1 || !reader.number(expanded) || expanded>1 || !reader.number(candidate.mixerLayout.height)
            || !reader.word("CHANNEL_STATES") || !reader.number(channels) || channels!=candidate.tracks.size()+1)return {Error::invalidProject};
        candidate.mixerLayout.visible=visible!=0;candidate.mixerLayout.expanded=expanded!=0;
        std::size_t totalPoints=0;for(const auto& c:candidate.master.automation)totalPoints+=c.points.size();
        for(std::size_t channel=0;channel<channels;++channel)
        {
            model::ObjectId id{};unsigned mode{},mask{};std::uint32_t colour{};
            if(!reader.word("CHANNEL_STATE") || !reader.number(id) || id!=(channel?candidate.tracks[channel-1].id:0) || !reader.number(mode) || mode>2 || !reader.number(colour) || !reader.number(mask) || mask>(channel?7u:3u))return {Error::invalidProject};
            if(channel==0){if(colour)return {Error::invalidProject};candidate.master.automationMode=static_cast<model::AutomationMode>(mode);for(unsigned n=0;n<2;++n)candidate.master.automation[n].visible=(mask&(1u<<n))!=0;}
            else
            {
                auto& t=candidate.tracks[channel-1];t.automationMode=static_cast<model::AutomationMode>(mode);t.colour=colour;
                std::size_t count{};if(!reader.word("TRACK_EFFECTS") || !reader.number(count) || count>model::maxMasterEffects)return {Error::limitExceeded};
                for(std::size_t n=0;n<count;++n){model::EffectSlot e;unsigned bypass{};if(!reader.word("EFFECT") || !reader.number(e.id) || !reader.number(bypass) || bypass>1 || !reader.name(e.name) || !reader.name(e.identifier))return {Error::invalidProject};e.bypassed=bypass!=0;t.effects.push_back(std::move(e));}
                if(!reader.word("TRACK_AUTOMATION") || !reader.number(count) || count!=3)return {Error::invalidProject};
                for(unsigned n=0;n<3;++n)
                {
                    unsigned parameter{},enabled{};if(!reader.word("TRACK_CURVE") || !reader.number(parameter) || parameter!=n || !reader.number(enabled) || enabled>1 || !reader.number(count))return {Error::invalidProject};
                    if(count>model::maxAutomationPointsPerCurve || count>model::maxSongAutomationPoints-totalPoints)return {Error::limitExceeded};totalPoints+=count;
                    auto& c=t.automation[n];c.enabled=enabled!=0;c.visible=(mask&(1u<<n))!=0;
                    for(std::size_t a=0;a<count;++a){model::AutomationPoint point;if(!reader.word("POINT") || !reader.number(point.id) || !reader.number(point.tick) || !reader.number(point.value))return {Error::invalidProject};c.points.push_back(point);}
                    if(!reader.word("END_CURVE"))return {Error::invalidProject};
                }
            }
            if(!reader.word("END_CHANNEL"))return {Error::invalidProject};
        }
    }
    if(version>=9)
    {
        std::size_t count{},bytes=0,totalPoints=0;
        if(!reader.word("PLUGINS") || !reader.number(count) || count>model::maxPluginSlots)return {Error::invalidProject};
        for(std::size_t i=0;i<count;++i)
        {
            model::PluginSlot s;unsigned instrument{},enabled{},type{};std::size_t parameters{};
            auto& d=s.description;
            if(!reader.word("PLUGIN") || !reader.number(s.id) || !reader.number(s.channel) || !reader.number(instrument) || instrument>1 || !reader.number(enabled) || enabled>1
                || !reader.number(s.inputs) || !reader.number(s.outputs) || !reader.name(d.key) || !reader.name(d.name) || !reader.name(d.vendor) || !reader.name(d.path,true)
                || !reader.name(d.category) || !reader.number(d.uid) || !reader.number(type) || type>1 || !reader.number(d.inputs) || !reader.number(d.outputs))return {Error::invalidProject};
            s.instrument=instrument!=0;s.enabled=enabled!=0;d.instrument=type!=0;
            if(version>=22 && (!reader.word("PLUGIN_IDENTITY") || !reader.name(s.classId,false,true)))return {Error::invalidProject};
            std::size_t stateBytes{};
            if(!reader.word("PLUGIN_STATE") || !reader.number(s.stateCrc) || !reader.number(stateBytes))return {Error::pluginStateInvalid};
            if(auto bound=countPluginStateBytes(candidate,s,stateBytes,bytes);!bound.ok())return bound;
            if(!reader.hexPayload(s.state,stateBytes)
                || model::pluginStateCrc(s.state)!=s.stateCrc || !reader.word("PLUGIN_PARAMETERS") || !reader.number(parameters) || parameters>model::maxStoredPluginParameters)return {Error::pluginStateInvalid};
            for(std::size_t j=0;j<parameters;++j)
            {
                model::PluginParameter a;unsigned active{},visible{};std::size_t points{};
                if(!reader.word("PLUGIN_PARAMETER") || !reader.name(a.id) || !reader.name(a.name) || !reader.number(a.value) || !reader.number(active) || active>1 || !reader.number(visible) || visible>1 || !reader.number(points)
                    || points>model::maxAutomationPointsPerCurve || points>model::maxSongAutomationPoints-totalPoints)return {Error::invalidProject};
                totalPoints+=points;a.automation.enabled=active!=0;a.automation.visible=visible!=0;
                for(std::size_t k=0;k<points;++k){model::AutomationPoint p;if(!reader.word("POINT") || !reader.number(p.id) || !reader.number(p.tick) || !reader.number(p.value))return {Error::invalidProject};a.automation.points.push_back(p);}
                s.parameters.push_back(std::move(a));
            }
            if(!reader.word("END_PLUGIN"))return {Error::invalidProject};candidate.plugins.push_back(std::move(s));
        }
    }
    if(version>=10)
    {
        std::size_t count{};
        if(!reader.word("MIDI_TRANSPOSE") || !reader.number(count) || count!=candidate.tracks.size())return {Error::invalidProject};
        for(auto& track:candidate.tracks){model::ObjectId id{};if(!reader.word("TRACK_TRANSPOSE") || !reader.number(id) || id!=track.id || !reader.number(track.midiTranspose))return {Error::invalidProject};}
        if(!reader.word("INSTRUMENT_TRANSPOSE") || !reader.number(count) || count!=candidate.plugins.size())return {Error::invalidProject};
        for(auto& slot:candidate.plugins){model::ObjectId id{};if(!reader.word("SLOT_TRANSPOSE") || !reader.number(id) || id!=slot.id || !reader.number(slot.midiTranspose))return {Error::invalidProject};}
    }
    if(version>=11)
    {
        std::size_t count{};const auto expected=std::count_if(candidate.tracks.begin(),candidate.tracks.end(),[](const auto& t){return t.instrument.kind==model::InstrumentKind::sampler;});
        if(!reader.word("SAMPLERS") || !reader.number(count) || count!=static_cast<std::size_t>(expected))return {Error::invalidProject};
        for(auto& t:candidate.tracks)if(t.instrument.kind==model::InstrumentKind::sampler)
        {
            auto& s=t.instrument.sampler;model::ObjectId id{};unsigned mode{},loop{};
            if(!reader.word("SAMPLER") || !reader.number(id) || id!=t.id || !reader.name(s.path,true,true) || !reader.number(s.frames) || !reader.number(s.sampleRate) || !reader.number(s.channels) || !reader.number(s.rootKey) || !reader.number(s.semitones) || !reader.number(s.gain) || !reader.number(mode) || mode>1 || !reader.number(loop) || loop>1 || !reader.number(s.loopStart) || !reader.number(s.loopEnd) || !reader.number(s.voices) || !reader.number(s.loadSerial))return {Error::invalidProject};
            s.mode=static_cast<model::SamplerMode>(mode);s.loop=loop!=0;
        }
    }
    if(version>=12)
    {
        std::size_t count{};const auto expected=std::count_if(candidate.tracks.begin(),candidate.tracks.end(),[](const auto& t){return t.instrument.kind==model::InstrumentKind::sampler;});
        if(!reader.word("SAMPLE_MAPPINGS") || !reader.number(count) || count!=static_cast<std::size_t>(expected))return {Error::invalidProject};
        for(auto& t:candidate.tracks)if(t.instrument.kind==model::InstrumentKind::sampler)
        {
            auto& s=t.instrument.sampler;model::ObjectId track{};unsigned drum{},overlap{};std::size_t zones{};
            if(!reader.word("MAPPING") || !reader.number(track) || track!=t.id || !reader.number(drum) || drum>1 || !reader.number(overlap) || overlap>2 || !reader.number(s.nextZoneId) || !reader.number(zones) || zones>model::maxSamplerZones)return {Error::invalidProject};
            s.drumkit=drum!=0;s.overlap=static_cast<model::SamplerOverlap>(overlap);s.zones.resize(zones);
            for(auto& z:s.zones)
            {
                unsigned mode{},loop{},enabled{};
                if(!reader.word("ZONE") || !reader.number(z.id) || !reader.name(z.path,true,true) || !reader.number(z.frames) || !reader.number(z.sampleRate) || !reader.number(z.channels)
                    || !reader.number(z.rootKey) || !reader.number(z.semitones) || !reader.number(z.gain) || !reader.number(mode) || mode>1 || !reader.number(loop) || loop>1
                    || !reader.number(z.loopStart) || !reader.number(z.loopEnd) || !reader.number(z.loadSerial) || !reader.number(z.keyLow) || !reader.number(z.keyHigh)
                    || !reader.number(z.velocityLow) || !reader.number(z.velocityHigh) || !reader.number(z.pan) || !reader.number(z.fineTune)
                    || !reader.number(z.roundRobinGroup) || !reader.number(z.variant) || !reader.number(z.priority) || !reader.number(enabled) || enabled>1)return {Error::invalidProject};
                z.mode=static_cast<model::SamplerMode>(mode);z.loop=loop!=0;z.enabled=enabled!=0;
            }
        }
    }
    if(version>=15)
    {
        std::size_t count{};
        if(!reader.word("TIMECODE_FPS") || !reader.number(candidate.timecodeFps) || !model::validTimecodeRate(candidate.timecodeFps)
           || !reader.word("MARKERS") || !reader.number(count) || count>model::maxSongMarkers)return {Error::invalidProject};
        candidate.markers.resize(count);
        for(auto& marker:candidate.markers)
            if(!reader.word("MARKER") || !reader.number(marker.id) || !reader.name(marker.name) || !reader.number(marker.tick) || !reader.number(marker.colour))return {Error::invalidProject};
    }
    if(version>=16)
    {
        std::size_t count{},totalBytes{},totalEvents{};
        if(!reader.word("MIDI_IMPORTS") || !reader.number(count) || count>model::maxMidiImports)return {Error::invalidProject};
        candidate.midiImports.resize(count);
        for(auto& info:candidate.midiImports)
        {
            unsigned active{};std::size_t tracks{},events{};
            if(!reader.word("MIDI_SOURCE") || !reader.name(info.filename,true) || !reader.number(info.format) || !reader.number(info.sourceTracks)
               || !reader.number(info.ppq) || !reader.number(info.channelMask) || !reader.number(info.offset) || !reader.number(active) || active>1
               || !reader.number(tracks) || tracks>model::maxTracks)return {Error::invalidProject};
            info.mapsImported=active!=0;info.tracks.resize(tracks);
            for(auto& id:info.tracks)if(!reader.number(id))return {Error::invalidProject};
            if(!reader.number(events) || events>model::maxImportMetaEvents-totalEvents)return {Error::invalidProject};
            totalEvents+=events;totalBytes+=info.filename.size();if(totalBytes>model::maxImportMetadataBytes)return {Error::invalidProject};
            info.events.resize(events);
            for(auto& e:info.events)
                if(!reader.word("SOURCE_META") || !reader.number(e.track) || !reader.number(e.tick) || !reader.number(e.type)
                   || !reader.payload(e.payload,totalBytes,model::maxMidiPayload,model::maxImportMetadataBytes))return {Error::invalidProject};
        }
    }
    if(version>=17)
    {
        unsigned loop{};
        if(!reader.word("SONG_REGION") || !reader.number(candidate.songRegion.in) || !reader.number(candidate.songRegion.out)
           || !reader.number(loop) || loop>1)return {Error::invalidProject};
        candidate.songRegion.loop=loop!=0;
    }
    if(version>=18)
    {
        if(!reader.word("SONG_METADATA"))return {Error::invalidProject};std::size_t total=0;
        const auto fields=model::metadataFields(candidate.songMetadata);
        for(std::size_t i=0;i<fields.size();++i)
        {
            std::vector<std::uint8_t> bytes;
            if(!reader.word(model::songMetadataKeys[i]) || !reader.payload(bytes,total,i==9?model::maxMetadataCommentBytes:model::maxMetadataFieldBytes,model::maxSongMetadataBytes))return {Error::invalidProject};
            fields[i]->assign(bytes.begin(),bytes.end());
        }
        std::vector<std::uint8_t> cover;std::size_t coverBytes=0;
        if(!reader.word("COVER") || !reader.payload(cover,coverBytes,model::maxCoverBytes,model::maxCoverBytes))return {Error::invalidProject};
        if(!cover.empty()){candidate.songMetadata.cover=model::makeCoverImage(std::move(cover));if(!candidate.songMetadata.cover || !engine::decodableCover(*candidate.songMetadata.cover))return {Error::invalidProject};}
    }
    if(version>=19)
    {
        unsigned enabled{};std::size_t count{};
        if(!reader.word("KEYBOARD") || !reader.number(enabled) || enabled>1 || !reader.name(candidate.keyboard.name)
            || !reader.number(count) || count>model::maxKeyboardZones)return {Error::invalidProject};
        candidate.keyboard.enabled=enabled!=0;
        for(std::size_t i=0;i<count;++i)
        {
            model::KeyboardZone z;unsigned on{},curve{};
            if(!reader.word("KEY_ZONE") || !reader.number(z.id) || !reader.number(z.trackId) || !reader.name(z.name)
                || !reader.number(on) || on>1 || !reader.number(z.low) || !reader.number(z.high) || !reader.number(z.octave)
                || !reader.number(z.transpose) || !reader.number(z.velocityLow) || !reader.number(z.velocityHigh)
                || !reader.number(curve) || curve>3 || !reader.number(z.velocityGain) || !reader.number(z.fixedVelocity)
                || !reader.number(z.inputChannel) || !reader.number(z.outputChannel) || !reader.number(z.volume) || !reader.number(z.pan))return {Error::invalidProject};
            z.enabled=on!=0;z.curve=static_cast<model::VelocityCurve>(curve);candidate.keyboard.zones.push_back(std::move(z));
        }
    }
    if(version>=20)
    {
        auto& a=candidate.arranger;unsigned enabled{},sync{},intro{},hold{},stop{};int hasStyle{};
        if(!reader.word("KEYBOARD_ARRANGER")||!reader.number(enabled)||enabled>1||!reader.number(sync)||sync>1||!reader.number(intro)||intro>1||!reader.number(hold)||hold>1||!reader.number(stop)||stop>1||!reader.number(a.low)||!reader.number(a.high)||!reader.number(a.inputChannel)||!reader.number(a.variation)||!reader.number(a.volume)||!reader.number(hasStyle)||hasStyle<0||hasStyle>1)return {Error::invalidProject};
        a.enabled=enabled;a.syncStart=sync;a.startWithIntro=intro;a.holdLast=hold;a.stopOnRelease=stop;
        if(hasStyle&&(!model::readArrangerStyle(file,a.style)||(version<21&&a.style.version>1)))return {Error::invalidProject};
        for(std::size_t partIndex=0;partIndex<(a.style.version==3?a.style.parts.size():model::legacyArrangerParts);++partIndex){auto& p=a.parts[partIndex];unsigned on{};if(!reader.word("ARRANGER_PART")||!reader.number(p.trackId)||!reader.number(p.volume)||!reader.number(p.pan)||!reader.number(on)||on>1)return {Error::invalidProject};p.enabled=on;}
        std::size_t flags{};if(!reader.word("ARRANGER_INPUT_FLAGS")||!reader.number(flags)||flags!=candidate.tracks.size())return {Error::invalidProject};for(auto& t:candidate.tracks){model::ObjectId id{};unsigned control{};if(!reader.word("INPUT_CONTROL")||!reader.number(id)||id!=t.id||!reader.number(control)||control>1)return {Error::invalidProject};t.arrangerControlData=control!=0;}
    }
    if(version>=23)
    {
        std::size_t count{};if(!reader.word("AUTOMATION_SHAPES") || !reader.number(count) || count>model::maxSongAutomationPoints)return {Error::invalidProject};
        std::set<model::ObjectId> seen;
        for(std::size_t i=0;i<count;++i)
        {
            model::ObjectId id{};unsigned type{};double amount{};
            if(!reader.word("AUTOMATION_SHAPE") || !reader.number(id) || !reader.number(type) || !reader.number(amount) || !seen.insert(id).second
                || !model::validAutomationShape(static_cast<model::AutomationCurveType>(type),amount))return {Error::invalidProject};
            bool found=false;visitAutomationPoints(candidate,[&](auto& p){if(p.id==id){p.curveType=static_cast<model::AutomationCurveType>(type);p.curveAmount=amount;found=true;}});
            if(!found)return {Error::invalidProject};
        }
    }
    if(version>=24){std::size_t count{};std::set<model::ObjectId> seen;if(!reader.word("MIDI_WINDOWS") || !reader.number(count) || count>model::maxClips)return {Error::invalidProject};
        for(std::size_t i=0;i<count;++i){model::ObjectId id{};model::Tick offset{},length{};if(!reader.word("MIDI_WINDOW") || !reader.number(id) || !reader.number(offset) || !reader.number(length) || !seen.insert(id).second)return {Error::invalidProject};
            model::MidiClip* found=nullptr;for(auto& t:candidate.tracks)for(auto& c:t.clips)if(c.id==id)found=&c;if(!found)return {Error::invalidProject};found->sourceOffsetTicks=offset;found->contentLengthTicks=length;}}
    if(version>=28)
    {
        std::size_t count{};std::set<model::ObjectId> seen;
        if(!reader.word("CLUSTER_LEDGERS") || !reader.number(count) || count>model::maxTracks)return {Error::invalidProject};
        for(std::size_t i=0;i<count;++i)
        {
            model::ObjectId channel{};std::size_t entries{};std::uint64_t sequence{};
            if(!reader.word("CLUSTER_LEDGER") || !reader.number(channel) || !seen.insert(channel).second || !reader.number(sequence) || !reader.number(entries) || entries>(version>=29?model::maxClusterObjects:65536))return {Error::invalidProject};
            auto it=std::find_if(candidate.tracks.begin(),candidate.tracks.end(),[&](const auto& t){return t.id==channel && !t.clusterMaster.id.empty();});if(it==candidate.tracks.end())return {Error::invalidProject};
            it->clusterMaster.sequence=sequence;
            for(std::size_t n=0;n<entries;++n){model::ClusterPointIdentity a;if(!reader.word("CLUSTER_OBJECT") || !reader.number(a.localId) || a.localId>=candidate.nextId || !reader.name(a.key))return {Error::invalidProject};it->clusterMaster.objects.push_back(std::move(a));}
        }
    }
    if(version>=29)
    {
        std::size_t count{};std::set<model::ObjectId> seen;if(!reader.word("AUDIO_ASSETS") || !reader.number(count) || count>model::maxAudioClips)return {Error::invalidProject};
        for(std::size_t n=0;n<count;++n)
        {
            model::ObjectId id{};std::uint64_t bytes{};std::string hash;
            if(!reader.word("AUDIO_ASSET") || !reader.number(id) || !reader.number(bytes) || !reader.name(hash) || !seen.insert(id).second)return {Error::invalidProject};
            model::AudioClip* found=nullptr;for(auto& t:candidate.tracks)for(auto& c:t.audioClips)if(c.id==id)found=&c;if(!found)return {Error::invalidProject};found->mediaHash=std::move(hash);found->mediaBytes=bytes;
        }
    }
    if(version>=30)
    {
        std::size_t count{};std::set<model::ObjectId> seen;if(!reader.word("CLUSTER_PLAYBACKS") || !reader.number(count) || count>model::maxTracks)return {Error::invalidProject};
        for(std::size_t i=0;i<count;++i)
        {
            model::ObjectId channel{};unsigned mode{},rendered{};
            if(!reader.word("CLUSTER_PLAYBACK") || !reader.number(channel) || !seen.insert(channel).second || !reader.number(mode) || mode>2 || !reader.number(rendered) || rendered>1)return {Error::invalidProject};
            auto at=std::find_if(candidate.tracks.begin(),candidate.tracks.end(),[&](const auto& t){return t.id==channel;});if(at==candidate.tracks.end())return {Error::invalidProject};
            at->clusterPlayback.mode=static_cast<model::ClusterPlaybackMode>(mode);
            if(rendered)
            {
                model::ClusterRender r;unsigned stale{};if(!reader.number(r.id) || !reader.name(r.path,true) || !reader.name(r.hash) || !reader.name(r.sourceDigest) || !reader.number(r.bytes) || !reader.number(r.frames) || !reader.number(r.sampleRate) || !reader.number(r.channels) || !reader.number(stale) || stale>1)return {Error::invalidProject};r.stale=stale!=0;at->clusterPlayback.rendered=std::move(r);
            }
        }
    }
    if(version>=31)
    {
        auto& p=candidate.identity;unsigned type{};std::size_t count{};
        if(!reader.word("PROJECT_IDENTITY") || !reader.number(type) || type>1 || !reader.name(p.songId,false,version>=33)
           || !reader.name(p.songGeneration,false,version>=33) || !reader.name(p.coordinator,false,true) || !reader.number(count) || count>17)return {Error::invalidProject};
        p.type=static_cast<model::ProjectType>(type);
        for(std::size_t i=0;i<count;++i){std::string node;if(!reader.name(node))return {Error::invalidProject};p.participants.push_back(std::move(node));}
        if(!model::validProjectIdentity(p))return {Error::invalidProject};
    }
    if(version>=32)
    {
        std::size_t count{},total{};
        if(!reader.word("CLUSTER_CHECKPOINTS") || !reader.name(candidate.clusterSaveRevision,false,version>=33) || !reader.number(count) || count>17)return {Error::invalidProject};
        for(std::size_t i=0;i<count;++i)
        {
            model::ClusterCheckpoint c;std::vector<std::uint8_t> data,assets;
            if(!reader.word("CHECKPOINT") || !reader.name(c.nodeId) || !reader.number(c.localRevision) || !reader.name(c.sha256)
                || !reader.payload(data,total,model::maxClusterCheckpointBytes,model::maxClusterCheckpointTotal)
                || !reader.payload(assets,total,1024*1024,model::maxClusterCheckpointTotal))return {Error::invalidProject};
            c.data.assign(data.begin(),data.end());c.assets.assign(assets.begin(),assets.end());candidate.clusterCheckpoints.push_back(std::move(c));
        }
    }
    if (!reader.word("END_PROJECT")) return { Error::invalidProject };
    file >> std::ws;
    if (file.bad()) return { Error::ioFailure };
    if (!file.eof() || !model::validProject(candidate)) return { Error::invalidProject };
    destination = std::move(candidate);
    return {};
}

Result writeProjectFile(const std::filesystem::path& path, const model::ProjectState& project, model::ObjectId nextId)
{
    if (path.empty() || path.filename().empty()) return { Error::ioFailure };
    std::size_t pluginBytes{};
    for(const auto& slot:project.plugins)
        if(auto bound=countPluginStateBytes(project,slot,slot.state.size(),pluginBytes);!bound.ok())return bound;
    // An exclusively created sibling directory prevents temporary-file collisions.
    StagingFile staging;
    static std::atomic<std::uint64_t> sequence {};
    bool created = false;
    for (int attempt = 0; attempt < 8 && !created; ++attempt)
    {
        // A short exclusive sibling also works for long project/conflict names
        // on Windows; appending the destination name could exceed MAX_PATH.
        const auto directory = path.parent_path() / (".opendaw-save-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())
                   + "-" + std::to_string(sequence.fetch_add(1)));
        std::error_code error;
        created = std::filesystem::create_directory(directory, error);
        if (error) return { Error::ioFailure };
        if (created) staging.directory = std::move(directory);
    }
    if (!created) return { Error::ioFailure };
    staging.file = staging.directory / "song.tmp";
    model::DirectoryAccess::require(staging.file);
#ifdef _WIN32
    model::ExclusiveOutput file(staging.file);
#else
    std::ofstream file(staging.file, std::ios::binary | std::ios::trunc);
#endif
    if (!file) return { Error::ioFailure };
    file.imbue(std::locale::classic());
    const bool transposed=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.midiTranspose!=0;})
        || std::any_of(project.plugins.begin(),project.plugins.end(),[](const auto& s){return s.midiTranspose!=0;});
    const bool sampled=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.instrument.kind==model::InstrumentKind::sampler;});
    const bool mapped=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.instrument.kind==model::InstrumentKind::sampler && model::samplerHasMapping(t.instrument.sampler);});
    const bool phaseC=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.instrument.kind==model::InstrumentKind::sampler && model::samplerNeedsPhaseCFormat(t.instrument.sampler);});
    const bool editedAudio=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return std::any_of(t.audioClips.begin(),t.audioClips.end(),[](const auto& c){return c.sourceOffsetFrames || c.sourceLengthFrames || c.gain!=1 || !c.enabled;});});
    std::size_t shapedPoints{};visitAutomationPoints(project,[&](const auto& p){if(p.curveType!=model::AutomationCurveType::linear || p.curveAmount!=1)++shapedPoints;});
    const bool windows=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return std::any_of(t.clips.begin(),t.clips.end(),[](const auto& c){return c.sourceOffsetTicks || c.contentLengthTicks;});});
    const bool submix=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.kind==model::TrackKind::submix || t.submixId;});
    const bool cluster=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.kind==model::TrackKind::clusterHost || t.clusterHostId;});
    const bool coupled=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return !t.clusterMaster.id.empty() || t.kind==model::TrackKind::clusterHost && (t.mixer!=model::MixerState{} || t.submixCollapsed || t.automationMode!=model::AutomationMode::read || t.automation!=std::array<model::AutomationCurve,3>{});});
    const bool shared=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return !t.clusterMaster.objects.empty() || t.submixId && t.kind==model::TrackKind::submix;});
    const bool largeLedger=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.clusterMaster.objects.size()>65536;});
    const bool sharedMedia=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return std::any_of(t.audioClips.begin(),t.audioClips.end(),[](const auto& c){return !c.mediaHash.empty();});});
    const bool performance=std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.clusterPlayback!=model::ClusterPlayback{};});
    const bool fontIdentity=std::any_of(project.soundFonts.begin(),project.soundFonts.end(),[](const auto& f){return !f.contentHash.empty();});
    const unsigned version=fontIdentity?33:!project.clusterCheckpoints.empty()?32:project.identity!=model::ProjectIdentity{}?31:performance?30:(largeLedger || sharedMedia)?29:shared?28:coupled?27:cluster?26:submix?25:project.arranger.style.version==3?24:windows?24:shapedPoints?23:std::any_of(project.plugins.begin(),project.plugins.end(),[](const auto& s){return !s.classId.empty();})?22:project.arranger.style.version==2?21:(project.arranger!=model::ArrangerSettings{}||std::any_of(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.arrangerControlData;}))?20:project.keyboard!=model::KeyboardPerformance{}?19:!model::emptySongMetadata(project.songMetadata)?18:project.songRegion!=model::SongRegion{}?17:!project.midiImports.empty()?16:(!project.markers.empty() || project.timecodeFps!=25)?15:editedAudio?14:phaseC?13:mapped?12:sampled?11:(transposed?10:projectBaseFormatVersion);
    file << "OPENDAW_PROJECT " << version << "\nPPQ " << model::ticksPerQuarter
         << "\nNAME " << std::quoted(project.name) << "\nTEMPO " << std::setprecision(17) << project.tempoBpm
         << "\nMETER " << project.timeSignature.numerator << ' ' << project.timeSignature.denominator
         << "\nNEXT_ID " << nextId
         << "\nTEMPO_MAP " << project.tempoMap.size() << '\n';
    for(const auto& v:project.tempoMap)file<<"TEMPO_POINT "<<v.tick<<' '<<v.microseconds<<'\n';
    file<<"METER_MAP "<<project.meterMap.size()<<'\n';
    for(const auto& v:project.meterMap)file<<"METER_POINT "<<v.tick<<' '<<v.meter.numerator<<' '<<v.meter.denominator<<' '<<v.clocks<<' '<<v.thirtySeconds<<'\n';
    file << "MASTER " << project.master.volume << ' ' << project.master.pan << ' ' << project.master.arrangerVisible
         << "\nEFFECTS " << project.master.effects.size() << '\n';
    for (const auto& effect : project.master.effects)
        file << "EFFECT " << effect.id << ' ' << effect.bypassed << ' ' << std::quoted(effect.name) << ' ' << std::quoted(effect.identifier) << '\n';
    file << "AUTOMATION 2\n";
    for (std::size_t lane=0; lane<2; ++lane)
    {
        const auto& curve = project.master.automation[lane];
        file << "CURVE " << lane << ' ' << curve.enabled << ' ' << curve.points.size() << '\n';
        for (const auto& point : curve.points) file << "POINT " << point.id << ' ' << point.tick << ' ' << point.value << '\n';
        file << "END_CURVE\n";
    }
    file << "END_MASTER\nTRACKS " << project.tracks.size() << '\n';
    auto writeSequence=[&](const model::MidiClip& clip)
    {
            file << "CLIP " << clip.id << ' ' << std::quoted(clip.name) << ' ' << clip.position.bar
                 << ' ' << clip.position.beat << ' ' << clip.position.tick << ' ' << clip.lengthTicks << '\n';
            file << "NOTES " << clip.notes.size() << '\n';
            for(const auto& note:clip.notes)
                file << "NOTE " << note.id << ' ' << note.pitch << ' ' << note.startTick << ' ' << note.lengthTicks
                     << ' ' << note.velocity << ' ' << note.channel << ' ' << note.onOrder << ' ' << note.offOrder << ' ' << note.releaseVelocity << ' ' << note.zeroVelocityOff << '\n';
            file<<"END_TICK "<<clip.endOfTrackTick.value_or(-1)<<"\nEVENTS "<<clip.events.size()<<'\n';
            static constexpr char hex[]="0123456789abcdef";
            for(const auto& e:clip.events)
            {
                file<<"EVENT "<<e.id<<' '<<static_cast<unsigned>(e.kind)<<' '<<e.tick<<' '<<e.channel<<' '<<e.number<<' '<<e.value<<' '<<e.order<<' '<<e.payload.size()<<' ';
                for(auto b:e.payload)file<<hex[b>>4]<<hex[b&15];file<<'\n';
            }
    };
    for (const auto& track : project.tracks)
    {
        file << "TRACK " << track.id << ' ' << static_cast<unsigned>(track.kind)
             << ' ' << std::quoted(track.name) << ' ' << track.clips.size() << '\n';
        if(version>=26)file<<"CLUSTER "<<track.cluster.version<<' '<<static_cast<unsigned>(track.cluster.mode)<<' '<<std::quoted(track.cluster.nodeId)<<' '<<std::quoted(track.cluster.displayName)<<' '<<track.clusterHostId<<'\n';
        if(version>=27)
        {
            const auto& link=track.clusterMaster;
            file<<"HOST_MASTER "<<link.version<<' '<<std::quoted(link.id)<<' '<<std::quoted(link.masterNode)<<' '<<std::quoted(link.workerNode)<<' '<<link.masterTrack<<' '<<link.worker<<' '<<link.points.size()<<'\n';
            for(const auto& point:link.points)file<<"HOST_POINT "<<point.localId<<' '<<std::quoted(point.key)<<'\n';
        }
        if(version>=25)file<<"SUBMIX "<<track.submixId<<' '<<track.submixCollapsed<<'\n';
        file << "MIXER " << track.mixer.volume << ' ' << track.mixer.pan << ' ' << track.mixer.mute << ' ' << track.mixer.solo << '\n';
        file<<"INSTRUMENT "<<static_cast<unsigned>(track.instrument.kind)<<' '<<track.instrument.soundFontId<<' '<<track.instrument.bank<<' '<<track.instrument.program<<'\n';
        for (const auto& clip : track.clips)
        {
            writeSequence(clip);
        }
        file << "AUDIO_CLIPS " << track.audioClips.size() << '\n';
        for(const auto& clip:track.audioClips)
        {
            file << "AUDIO_CLIP " << clip.id << ' ' << std::quoted(clip.name) << ' ' << clip.position.bar << ' '
                 << clip.position.beat << ' ' << clip.position.tick << ' ' << clip.lengthTicks << ' ' << clip.sourceSampleRate
                 << ' ' << clip.sourceChannels << ' ' << clip.sourceFrames << ' ' << std::quoted(clip.sourcePath) << '\n';
            if(version>=14)file<<"AUDIO_EDIT "<<clip.sourceOffsetFrames<<' '<<clip.sourceLengthFrames<<' '<<clip.gain<<' '<<clip.enabled<<'\n';
        }
        file<<"INSTANCES "<<track.instances.size()<<'\n';
        for(const auto& v:track.instances)file<<"INSTANCE "<<v.id<<' '<<v.patternId<<' '<<v.position.bar<<' '<<v.position.beat<<' '<<v.position.tick<<' '<<v.lengthTicks<<'\n';
        file << "END_TRACK\n";
    }
    file<<"GROUPS "<<project.groups.size()<<'\n';
    for(const auto& g:project.groups){file<<"GROUP "<<g.id<<' '<<std::quoted(g.name)<<' '<<g.slots.size()<<'\n';for(const auto& slot:g.slots)file<<"SLOT "<<slot.id<<' '<<slot.trackId<<' '<<std::quoted(slot.name)<<' '<<slot.pitch<<' '<<slot.channel<<'\n';file<<"END_GROUP\n";}
    file<<"PATTERNS "<<project.patterns.size()<<'\n';
    for(const auto& a:project.patterns){file<<"PATTERN "<<a.id<<' '<<std::quoted(a.name)<<' '<<a.lengthTicks<<' '<<a.stepTicks<<' '<<a.groupId<<' '<<a.lanes.size()<<'\n';for(const auto& l:a.lanes){file<<"LANE "<<l.trackId<<' '<<l.stepPitch<<' '<<l.stepChannel<<'\n';writeSequence(l.sequence);}file<<"END_PATTERN\n";}
    file<<"SOUNDFONTS "<<project.soundFonts.size()<<'\n';for(const auto& f:project.soundFonts){file<<"FONT "<<f.id<<' '<<std::quoted(f.name)<<' '<<std::quoted(f.path)<<'\n';if(version>=33)file<<"FONT_IDENTITY "<<std::quoted(f.hostId)<<' '<<std::quoted(f.contentHash)<<'\n';}
    file<<"SCENES "<<project.scenes.size()<<'\n';for(const auto& s:project.scenes){file<<"SCENE "<<s.id<<' '<<std::quoted(s.name)<<' '<<s.slots.size()<<'\n';for(const auto& c:s.slots)file<<"SESSION_SLOT "<<c.id<<' '<<c.trackId<<' '<<c.patternId<<'\n';file<<"END_SCENE\n";}file<<"LAUNCH_QUANT "<<static_cast<unsigned>(project.launchQuantization)<<'\n';
    file<<"MIXER_LAYOUT "<<project.mixerLayout.visible<<' '<<project.mixerLayout.expanded<<' '<<project.mixerLayout.height<<"\nCHANNEL_STATES "<<project.tracks.size()+1<<'\n';
    auto mask=[](const auto& curves){unsigned m=0;for(std::size_t i=0;i<curves.size();++i)if(curves[i].visible)m|=1u<<i;return m;};
    file<<"CHANNEL_STATE 0 "<<static_cast<unsigned>(project.master.automationMode)<<" 0 "<<mask(project.master.automation)<<"\nEND_CHANNEL\n";
    for(const auto& t:project.tracks)
    {
        file<<"CHANNEL_STATE "<<t.id<<' '<<static_cast<unsigned>(t.automationMode)<<' '<<t.colour<<' '<<mask(t.automation)<<"\nTRACK_EFFECTS "<<t.effects.size()<<'\n';
        for(const auto& e:t.effects)file<<"EFFECT "<<e.id<<' '<<e.bypassed<<' '<<std::quoted(e.name)<<' '<<std::quoted(e.identifier)<<'\n';
        file<<"TRACK_AUTOMATION 3\n";
        for(unsigned n=0;n<3;++n){const auto& c=t.automation[n];file<<"TRACK_CURVE "<<n<<' '<<c.enabled<<' '<<c.points.size()<<'\n';for(const auto& a:c.points)file<<"POINT "<<a.id<<' '<<a.tick<<' '<<a.value<<'\n';file<<"END_CURVE\n";}
        file<<"END_CHANNEL\n";
    }
    file<<"PLUGINS "<<project.plugins.size()<<'\n';
    constexpr char hex[]="0123456789abcdef";
    for(const auto& s:project.plugins)
    {
        const auto& d=s.description;
        file<<"PLUGIN "<<s.id<<' '<<s.channel<<' '<<s.instrument<<' '<<s.enabled<<' '<<s.inputs<<' '<<s.outputs<<' '<<std::quoted(d.key)<<' '<<std::quoted(d.name)<<' '<<std::quoted(d.vendor)<<' '<<std::quoted(d.path)<<' '<<std::quoted(d.category.empty()?"VST3":d.category)<<' '<<d.uid<<' '<<d.instrument<<' '<<d.inputs<<' '<<d.outputs<<'\n';
        if(version>=22)file<<"PLUGIN_IDENTITY "<<std::quoted(s.classId)<<'\n';
        file<<"PLUGIN_STATE "<<s.stateCrc<<' '<<s.state.size()<<' ';for(const auto b:s.state){file.put(hex[b>>4]);file.put(hex[b&15]);}file<<"\nPLUGIN_PARAMETERS "<<s.parameters.size()<<'\n';
        for(const auto& a:s.parameters){file<<"PLUGIN_PARAMETER "<<std::quoted(a.id)<<' '<<std::quoted(a.name)<<' '<<a.value<<' '<<a.automation.enabled<<' '<<a.automation.visible<<' '<<a.automation.points.size()<<'\n';for(const auto& p:a.automation.points)file<<"POINT "<<p.id<<' '<<p.tick<<' '<<p.value<<'\n';}
        file<<"END_PLUGIN\n";
    }
    if(version>=10)
    {
        file<<"MIDI_TRANSPOSE "<<project.tracks.size()<<'\n';
        for(const auto& t:project.tracks)file<<"TRACK_TRANSPOSE "<<t.id<<' '<<t.midiTranspose<<'\n';
        file<<"INSTRUMENT_TRANSPOSE "<<project.plugins.size()<<'\n';
        for(const auto& s:project.plugins)file<<"SLOT_TRANSPOSE "<<s.id<<' '<<s.midiTranspose<<'\n';
    }
    if(version>=11)
    {
        file<<"SAMPLERS "<<std::count_if(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.instrument.kind==model::InstrumentKind::sampler;})<<'\n';
        for(const auto& t:project.tracks)if(t.instrument.kind==model::InstrumentKind::sampler)
        {const auto& s=t.instrument.sampler;file<<"SAMPLER "<<t.id<<' '<<std::quoted(s.path)<<' '<<s.frames<<' '<<s.sampleRate<<' '<<s.channels<<' '<<s.rootKey<<' '<<s.semitones<<' '<<s.gain<<' '<<static_cast<unsigned>(s.mode)<<' '<<s.loop<<' '<<s.loopStart<<' '<<s.loopEnd<<' '<<s.voices<<' '<<s.loadSerial<<'\n';}
    }
    if(version>=12)
    {
        file<<"SAMPLE_MAPPINGS "<<std::count_if(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.instrument.kind==model::InstrumentKind::sampler;})<<'\n';
        for(const auto& t:project.tracks)if(t.instrument.kind==model::InstrumentKind::sampler)
        {
            const auto& s=t.instrument.sampler;file<<"MAPPING "<<t.id<<' '<<s.drumkit<<' '<<static_cast<unsigned>(s.overlap)<<' '<<s.nextZoneId<<' '<<s.zones.size()<<'\n';
            for(const auto& z:s.zones)file<<"ZONE "<<z.id<<' '<<std::quoted(z.path)<<' '<<z.frames<<' '<<z.sampleRate<<' '<<z.channels<<' '<<z.rootKey<<' '<<z.semitones<<' '<<z.gain<<' '<<static_cast<unsigned>(z.mode)<<' '<<z.loop<<' '<<z.loopStart<<' '<<z.loopEnd<<' '<<z.loadSerial<<' '<<z.keyLow<<' '<<z.keyHigh<<' '<<z.velocityLow<<' '<<z.velocityHigh<<' '<<z.pan<<' '<<z.fineTune<<' '<<z.roundRobinGroup<<' '<<z.variant<<' '<<z.priority<<' '<<z.enabled<<'\n';
        }
    }
    if(version>=15)
    {
        file<<"TIMECODE_FPS "<<project.timecodeFps<<"\nMARKERS "<<project.markers.size()<<'\n';
        for(const auto& m:project.markers)file<<"MARKER "<<m.id<<' '<<std::quoted(m.name)<<' '<<m.tick<<' '<<m.colour<<'\n';
    }
    if(version>=16)
    {
        file<<"MIDI_IMPORTS "<<project.midiImports.size()<<'\n';
        constexpr char importHex[]="0123456789abcdef";
        for(const auto& info:project.midiImports)
        {
            file<<"MIDI_SOURCE "<<std::quoted(info.filename)<<' '<<info.format<<' '<<info.sourceTracks<<' '<<info.ppq<<' '<<info.channelMask<<' '<<info.offset<<' '<<info.mapsImported<<' '<<info.tracks.size();
            for(auto id:info.tracks)file<<' '<<id;file<<' '<<info.events.size()<<'\n';
            for(const auto& e:info.events){file<<"SOURCE_META "<<e.track<<' '<<e.tick<<' '<<e.type<<' '<<e.payload.size()<<' ';for(auto b:e.payload)file<<importHex[b>>4]<<importHex[b&15];file<<'\n';}
        }
    }
    if(version>=17)file<<"SONG_REGION "<<project.songRegion.in<<' '<<project.songRegion.out<<' '<<project.songRegion.loop<<'\n';
    if(version>=18)
    {
        file<<"SONG_METADATA\n";
        auto payload=[&](auto bytes){file<<bytes.size()<<' ';for(auto b:bytes){const auto value=static_cast<unsigned char>(b);file.put(hex[value>>4]);file.put(hex[value&15]);}file<<'\n';};
        const auto fields=model::metadataFields(project.songMetadata);for(std::size_t i=0;i<fields.size();++i){file<<model::songMetadataKeys[i]<<' ';payload(std::span(fields[i]->data(),fields[i]->size()));}
        file<<"COVER ";if(project.songMetadata.cover)payload(std::span(project.songMetadata.cover->data()));else payload(std::span<const std::uint8_t>{});
    }
    if(version>=19)
    {
        file<<"KEYBOARD "<<project.keyboard.enabled<<' '<<std::quoted(project.keyboard.name)<<' '<<project.keyboard.zones.size()<<'\n';
        for(const auto& z:project.keyboard.zones)file<<"KEY_ZONE "<<z.id<<' '<<z.trackId<<' '<<std::quoted(z.name)<<' '<<z.enabled<<' '
            <<z.low<<' '<<z.high<<' '<<z.octave<<' '<<z.transpose<<' '<<z.velocityLow<<' '<<z.velocityHigh<<' '<<int(z.curve)<<' '
            <<z.velocityGain<<' '<<z.fixedVelocity<<' '<<z.inputChannel<<' '<<z.outputChannel<<' '<<z.volume<<' '<<z.pan<<'\n';
    }
    if(version>=20)
    {
        const auto& a=project.arranger;
        file<<"KEYBOARD_ARRANGER "<<a.enabled<<' '<<a.syncStart<<' '<<a.startWithIntro<<' '<<a.holdLast<<' '<<a.stopOnRelease<<' '<<a.low<<' '<<a.high<<' '<<a.inputChannel<<' '<<a.variation<<' '<<a.volume<<' '<<!a.style.id.empty()<<'\n';
        if(!a.style.id.empty()&&!model::writeArrangerStyle(file,a.style))return {Error::invalidProject};
        for(std::size_t partIndex=0;partIndex<(a.style.version==3?a.style.parts.size():model::legacyArrangerParts);++partIndex){const auto& p=a.parts[partIndex];file<<"ARRANGER_PART "<<p.trackId<<' '<<p.volume<<' '<<p.pan<<' '<<p.enabled<<'\n';}
        file<<"ARRANGER_INPUT_FLAGS "<<project.tracks.size()<<'\n';for(const auto& t:project.tracks)file<<"INPUT_CONTROL "<<t.id<<' '<<t.arrangerControlData<<'\n';
    }
    if(version>=23)
    {
        file<<"AUTOMATION_SHAPES "<<shapedPoints<<'\n';
        visitAutomationPoints(project,[&](const auto& p){if(p.curveType!=model::AutomationCurveType::linear || p.curveAmount!=1)file<<"AUTOMATION_SHAPE "<<p.id<<' '<<static_cast<unsigned>(p.curveType)<<' '<<p.curveAmount<<'\n';});
    }
    if(version>=24){std::size_t count=0;for(const auto& t:project.tracks)for(const auto& c:t.clips)if(c.sourceOffsetTicks || c.contentLengthTicks)++count;
        file<<"MIDI_WINDOWS "<<count<<'\n';for(const auto& t:project.tracks)for(const auto& c:t.clips)if(c.sourceOffsetTicks || c.contentLengthTicks)file<<"MIDI_WINDOW "<<c.id<<' '<<c.sourceOffsetTicks<<' '<<c.contentLengthTicks<<'\n';}
    if(version>=28)
    {
        const auto count=std::count_if(project.tracks.begin(),project.tracks.end(),[](const auto& t){return !t.clusterMaster.objects.empty();});file<<"CLUSTER_LEDGERS "<<count<<'\n';
        for(const auto& t:project.tracks)if(!t.clusterMaster.objects.empty())
        {
            file<<"CLUSTER_LEDGER "<<t.id<<' '<<t.clusterMaster.sequence<<' '<<t.clusterMaster.objects.size()<<'\n';
            for(const auto& a:t.clusterMaster.objects)file<<"CLUSTER_OBJECT "<<a.localId<<' '<<std::quoted(a.key)<<'\n';
        }
    }
    if(version>=29)
    {
        std::size_t count{};for(const auto& t:project.tracks)for(const auto& c:t.audioClips)if(!c.mediaHash.empty())++count;
        file<<"AUDIO_ASSETS "<<count<<'\n';for(const auto& t:project.tracks)for(const auto& c:t.audioClips)if(!c.mediaHash.empty())file<<"AUDIO_ASSET "<<c.id<<' '<<c.mediaBytes<<' '<<std::quoted(c.mediaHash)<<'\n';
    }
    if(version>=30)
    {
        file<<"CLUSTER_PLAYBACKS "<<std::count_if(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.clusterPlayback!=model::ClusterPlayback{};})<<'\n';
        for(const auto& t:project.tracks)if(t.clusterPlayback!=model::ClusterPlayback{})
        {
            file<<"CLUSTER_PLAYBACK "<<t.id<<' '<<unsigned(t.clusterPlayback.mode)<<' '<<bool(t.clusterPlayback.rendered);
            if(t.clusterPlayback.rendered){const auto& r=*t.clusterPlayback.rendered;file<<' '<<r.id<<' '<<std::quoted(r.path)<<' '<<std::quoted(r.hash)<<' '<<std::quoted(r.sourceDigest)<<' '<<r.bytes<<' '<<r.frames<<' '<<r.sampleRate<<' '<<r.channels<<' '<<r.stale;}
            file<<'\n';
        }
    }
    if(version>=31)
    {
        const auto& p=project.identity;
        file<<"PROJECT_IDENTITY "<<unsigned(p.type)<<' '<<std::quoted(p.songId)<<' '<<std::quoted(p.songGeneration)<<' '<<std::quoted(p.coordinator)<<' '<<p.participants.size();
        for(const auto& node:p.participants)file<<' '<<std::quoted(node);file<<'\n';
    }
    if(version>=32)
    {
        file<<"CLUSTER_CHECKPOINTS "<<std::quoted(project.clusterSaveRevision)<<' '<<project.clusterCheckpoints.size()<<'\n';
        const char* hex="0123456789abcdef";const auto payload=[&](const std::string& data){file<<data.size()<<' ';for(unsigned char c:data){file.put(hex[c>>4]);file.put(hex[c&15]);}file<<'\n';};
        for(const auto& c:project.clusterCheckpoints){file<<"CHECKPOINT "<<std::quoted(c.nodeId)<<' '<<c.localRevision<<' '<<std::quoted(c.sha256)<<' ';payload(c.data);payload(c.assets);}
    }
    file << "END_PROJECT\n";
    file.flush();
    if (!file) return { Error::ioFailure };
    file.close();
    if (!file) return { Error::ioFailure };
    std::error_code sizeError;const auto size=std::filesystem::file_size(staging.file,sizeError);
    if(sizeError)return {Error::ioFailure};
    if(size>maxProjectFileBytes)return projectFileSizeError(size);
    auto publication=model::DirectoryAccess::publication(path);
#ifdef _WIN32
    if (!MoveFileExW(staging.file.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return { Error::ioFailure };
#else
    std::error_code error;
    std::filesystem::rename(staging.file, path, error);
    if (error) return { Error::ioFailure };
#endif
    return {};
}
}
