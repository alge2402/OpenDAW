#include "SessionCommands.h"
#include <algorithm>
#include <limits>
namespace opendaw::control
{
using namespace model;
namespace
{
struct Failure{Error error;};
void need(bool ok,Error error){if(!ok)throw Failure{error};}
std::string checkedFontPath(const std::filesystem::path& input)
{
    need(!input.empty(),Error::ioFailure);
    std::error_code ec;
    const auto path=std::filesystem::absolute(input,ec).lexically_normal();
    need(!ec,Error::ioFailure);
    const auto size=std::filesystem::file_size(path,ec);
    need(!ec && size>0,Error::ioFailure);
    need(size<=instruments::maxFontFileBytes,Error::soundFontTooLarge);
    const auto u8=path.u8string();
    std::string utf8(reinterpret_cast<const char*>(u8.data()),u8.size());
    need(validSourcePath(utf8),Error::invalidName);
    const auto decoded=instruments::loadSoundFont(path);
    need(decoded.bank!=nullptr,decoded.code==instruments::FontError::memory?Error::allocationFailure:decoded.code==instruments::FontError::io?Error::ioFailure:Error::invalidSoundFont);
    return utf8;
}
ObjectId allocate(ProjectState& p){need(p.nextId<std::numeric_limits<ObjectId>::max(),Error::idExhausted);return p.nextId++;}
Scene& scene(ProjectState& p,ObjectId id){for(auto& s:p.scenes)if(s.id==id)return s;throw Failure{Error::sceneNotFound};}
Track& track(ProjectState& p,ObjectId id){for(auto& t:p.tracks)if(t.id==id){need(t.kind==TrackKind::midi,Error::midiTrackRequired);return t;}throw Failure{Error::trackNotFound};}
Result edit(ProjectState& p,const SessionEdit& e,const std::vector<instruments::FontCatalog>* catalogs)
{
    return std::visit([&](const auto& v)->Result
    {
        using T=std::decay_t<decltype(v)>;
        auto presetExists=[&](ObjectId font,int bank,int program)
        {
            const auto ref=std::find_if(p.soundFonts.begin(),p.soundFonts.end(),[&](const auto& f){return f.id==font;});
            // A relink earlier in this transaction invalidates the old catalog.
            if(catalogs && ref!=p.soundFonts.end())for(const auto& c:*catalogs)
                if(c.id==font && c.path==ref->path && c.error.empty())
                    need(std::any_of(c.presets.begin(),c.presets.end(),[&](const auto& preset){return preset.bank==bank && preset.program==program;}),Error::invalidInstrument);
        };
        if constexpr(std::is_same_v<T,AddSamplerZone> || std::is_same_v<T,UpdateSamplerZone> || std::is_same_v<T,RemoveSamplerZone> || std::is_same_v<T,DuplicateSamplerZone> || std::is_same_v<T,SetSamplerMapping>)
        {
            auto& instrument=track(p,v.trackId).instrument;need(instrument.kind==InstrumentKind::sampler,Error::invalidInstrument);auto& s=instrument.sampler;
            // Convert the legacy sample exactly once when entering zone editing.
            if(s.zones.empty() && !s.path.empty() && s.nextZoneId==1)
            {auto z=legacySamplerZone(s);z.id=s.nextZoneId++;s.zones.push_back(std::move(z));}
            auto append=[&](SamplerZone z)
            {need(s.zones.size()<maxSamplerZones && s.nextZoneId<std::numeric_limits<ObjectId>::max(),Error::limitExceeded);z.id=s.nextZoneId++;s.zones.push_back(std::move(z));return s.zones.back().id;};
            ObjectId id{};
            if constexpr(std::is_same_v<T,AddSamplerZone>){need(!v.zone.id,Error::invalidInstrument);id=append(v.zone);}
            else if constexpr(std::is_same_v<T,SetSamplerMapping>)
            {s.drumkit=v.drumkit;s.overlap=v.overlap;if(s.drumkit)for(auto& z:s.zones)z.keyLow=z.keyHigh=z.rootKey;}
            else
            {
                const auto zoneId=[&]{if constexpr(std::is_same_v<T,UpdateSamplerZone>)return v.zone.id;else return v.zoneId;}();
                auto at=std::find_if(s.zones.begin(),s.zones.end(),[&](const auto& z){return z.id==zoneId;});need(at!=s.zones.end(),Error::invalidInstrument);id=zoneId;
                if constexpr(std::is_same_v<T,UpdateSamplerZone>)*at=v.zone;
                else if constexpr(std::is_same_v<T,RemoveSamplerZone>)s.zones.erase(at);
                else {auto copy=*at;copy.enabled=false;if(copy.variant<127)++copy.variant;id=append(std::move(copy));}
            }
            need(validSampler(s),Error::invalidInstrument);return {Error::none,id};
        }
        else if constexpr(std::is_same_v<T,BindSoundFontIdentity>)
        {
            need(projectUuid(v.host) && v.hash.size()==64 && v.hash.find_first_not_of("0123456789abcdef")==v.hash.npos,Error::invalidSoundFont);
            const auto f=std::find_if(p.soundFonts.begin(),p.soundFonts.end(),[&](const auto& f){return f.id==v.id;});need(f!=p.soundFonts.end(),Error::fontNotFound);f->hostId=v.host;f->contentHash=v.hash;return {Error::none,v.id};
        }
        else if constexpr(std::is_same_v<T,LoadSoundFont>)
        {
            need(p.soundFonts.size()<maxSoundFonts,Error::limitExceeded);
            auto utf8=checkedFontPath(v.path);
            std::string name=v.name;if(name.empty()){auto n=std::filesystem::u8path(utf8).stem().u8string();name.assign(reinterpret_cast<const char*>(n.data()),n.size());}need(validName(name),Error::invalidName);
            const auto id=allocate(p);p.soundFonts.push_back({id,name,std::move(utf8)});return {Error::none,id};
        }
        else if constexpr(std::is_same_v<T,RelinkSoundFont>)
        {
            const auto ref=std::find_if(p.soundFonts.begin(),p.soundFonts.end(),[&](const auto& f){return f.id==v.id;});
            need(ref!=p.soundFonts.end(),Error::fontNotFound);
            ref->path=checkedFontPath(v.path);ref->hostId.clear();ref->contentHash.clear();
            return {Error::none,ref->id};
        }
        else if constexpr(std::is_same_v<T,UnloadSoundFont>)
        {
            need(std::any_of(p.soundFonts.begin(),p.soundFonts.end(),[&](const auto& f){return f.id==v.id;}),Error::fontNotFound);
            for(auto& t:p.tracks)if(t.instrument.soundFontId==v.id){need(v.useFallback,Error::fontInUse);t.instrument={};}
            std::erase_if(p.soundFonts,[&](const auto& f){return f.id==v.id;});return {};
        }
        else if constexpr(std::is_same_v<T,AssignInstrument>)
        {auto& t=track(p,v.trackId);const auto& i=v.instrument;need(i.bank>=0 && i.bank<=16383 && i.program>=0 && i.program<=127,Error::invalidInstrument);if(i.kind==InstrumentKind::soundFont)need(std::any_of(p.soundFonts.begin(),p.soundFonts.end(),[&](const auto& f){return f.id==i.soundFontId;}),Error::fontNotFound);else need((i.kind==InstrumentKind::sine || (i.kind==InstrumentKind::sampler && validSampler(i.sampler))) && i.soundFontId==0 && i.bank==0 && i.program==0,Error::invalidInstrument);if(i.kind==InstrumentKind::soundFont)presetExists(i.soundFontId,i.bank,i.program);std::erase_if(p.plugins,[&](const auto& s){return s.instrument && s.channel==t.id;});t.instrument=i;return {Error::none,t.id};}
        else if constexpr(std::is_same_v<T,SelectPreset>) {auto& t=track(p,v.trackId);need(t.instrument.kind==InstrumentKind::soundFont && v.bank>=0 && v.bank<=16383 && v.program>=0 && v.program<=127,Error::invalidInstrument);presetExists(t.instrument.soundFontId,v.bank,v.program);std::erase_if(p.plugins,[&](const auto& s){return s.instrument && s.channel==t.id;});t.instrument.bank=v.bank;t.instrument.program=v.program;return {Error::none,t.id};}
        else if constexpr(std::is_same_v<T,CreateScene>) {need(validName(v.name),Error::invalidName);need(p.scenes.size()<maxScenes,Error::limitExceeded);const auto id=allocate(p);p.scenes.push_back({id,v.name,{}});return {Error::none,id};}
        else if constexpr(std::is_same_v<T,RenameScene>){need(validName(v.name),Error::invalidName);scene(p,v.sceneId).name=v.name;return {Error::none,v.sceneId};}
        else if constexpr(std::is_same_v<T,DuplicateScene>) {need(validName(v.name),Error::invalidName);need(p.scenes.size()<maxScenes,Error::limitExceeded);auto copy=scene(p,v.sceneId);copy.id=allocate(p);copy.name=v.name;for(auto& s:copy.slots)s.id=allocate(p);const auto id=copy.id;p.scenes.push_back(std::move(copy));return {Error::none,id};}
        else if constexpr(std::is_same_v<T,DeleteScene>) {(void)scene(p,v.sceneId);std::erase_if(p.scenes,[&](const auto& s){return s.id==v.sceneId;});return {};}
        else if constexpr(std::is_same_v<T,AssignSceneSlot>)
        {
            auto& s=scene(p,v.sceneId);(void)track(p,v.trackId);const auto a=std::find_if(p.patterns.begin(),p.patterns.end(),[&](const auto& a){return a.id==v.patternId;});need(a!=p.patterns.end(),Error::patternNotFound);need(std::any_of(a->lanes.begin(),a->lanes.end(),[&](const auto& l){return l.trackId==v.trackId;}),Error::invalidScene);
            for(auto& cell:s.slots)if(cell.trackId==v.trackId){cell.patternId=v.patternId;return {Error::none,cell.id};}need(s.slots.size()<maxSceneSlots,Error::limitExceeded);const auto id=allocate(p);s.slots.push_back({id,v.trackId,v.patternId});return {Error::none,id};
        }
        else if constexpr(std::is_same_v<T,ClearSceneSlot>) {for(auto& s:p.scenes)for(const auto& c:s.slots)if(c.id==v.slotId){std::erase_if(s.slots,[&](const auto& c){return c.id==v.slotId;});return {};}return {Error::slotNotFound};}
        else if constexpr(std::is_same_v<T,SetLaunchQuantization>) {need(static_cast<unsigned>(v.value)<=3,Error::invalidScene);p.launchQuantization=v.value;return {};}
        return {};
    },e);
}
}
Result applySessionTransaction(ProjectState& p,const SessionTransaction& tx,const std::vector<instruments::FontCatalog>* catalogs)
{
    if(tx.edits.size()>64)return {Error::batchTooLarge};
    try {Result result;for(const auto& e:tx.edits){result=edit(p,e,catalogs);if(!result.ok())return result;std::size_t slots=0;for(const auto& s:p.scenes)slots+=s.slots.size();if(slots>maxSessionSlots)return {Error::limitExceeded};}return {validProject(p)?Error::none:Error::invalidProject,result.id};}
    catch(const Failure& e){return {e.error};}
}
}
