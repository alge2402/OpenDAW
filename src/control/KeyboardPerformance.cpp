#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <algorithm>
#include <fstream>
#include <limits>
#include <unordered_map>

namespace opendaw::control
{
Result applyKeyboardCommand(model::ProjectState& p,const KeyboardCommand& c)
{
    using A=KeyboardCommand::Action;auto& k=p.keyboard;
    if(c.action==A::mode){k.enabled=c.enabled;p.arranger.enabled=false;return {};}
    if(c.action==A::rename){if(!model::validName(c.name))return {Error::invalidName};k.name=c.name;return {};}
    if(c.action==A::split)
    {
        if(c.split<1 || c.split>127 || k.zones.size()<2)return {Error::invalidPosition};
        k.zones[0].low=0;k.zones[0].high=c.split-1;
        for(std::size_t i=1;i<k.zones.size();++i){k.zones[i].low=c.split;k.zones[i].high=127;}
        return {};
    }
    auto found=std::find_if(k.zones.begin(),k.zones.end(),[&](const auto& z){return z.id==c.zone.id;});
    if(c.action==A::remove){if(found==k.zones.end())return {Error::trackNotFound};k.zones.erase(found);return {};}
    auto zone=c.zone;
    if(c.action==A::create)
    {
        if(k.zones.size()>=model::maxKeyboardZones || p.nextId>std::numeric_limits<model::ObjectId>::max()-2)return {Error::limitExceeded};
        zone.id=p.nextId++;
        if(!zone.trackId)
        {
            if(p.tracks.size()>=model::maxTracks)return {Error::limitExceeded};
            model::Track t;t.id=p.nextId++;t.name=zone.name;t.kind=model::TrackKind::midi;zone.trackId=t.id;p.tracks.push_back(std::move(t));
        }
        k.zones.push_back(zone);
    }
    else {if(found==k.zones.end())return {Error::trackNotFound};*found=zone;}
    if(!model::validKeyboardPerformance(k,p.tracks))return {Error::invalidInstrument};
    auto& t=*std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==zone.trackId;});
    t.mixer.volume=zone.volume;t.mixer.pan=zone.pan;
    return {Error::none,zone.id};
}
namespace
{
bool safeName(const std::string& s)
{
    return model::validName(s) && s!="." && s!=".." && s.find_first_of("/\\:<>\"|?*")==std::string::npos && s.back()!='.' && s.back()!=' ';
}
}
std::filesystem::path CommandService::performancePresetDirectory() const
{return instrumentPresetDirectory().parent_path()/"keyboard-performances";}
std::vector<std::string> CommandService::performancePresets() const
{
    std::vector<std::string> out;std::error_code ec;
    for(const auto& e:std::filesystem::directory_iterator(performancePresetDirectory(),ec))
    {if(out.size()>=256)break;if(e.is_regular_file(ec) && !e.is_symlink(ec) && e.path().extension()==".opendaw-performance"){auto s=e.path().stem().u8string();out.emplace_back(s.begin(),s.end());}}
    std::sort(out.begin(),out.end());return out;
}
Result CommandService::executePerformancePreset(const PerformancePreset& c)
{
    if(!safeName(c.name) || ((!c.other.empty()) && !safeName(c.other)))return {Error::invalidName};
    const auto directory=performancePresetDirectory();std::error_code ec;std::filesystem::create_directories(directory,ec);if(ec)return {Error::ioFailure};
    auto path=[&](const std::string& n){return directory/std::filesystem::u8path(n+".opendaw-performance");};
    const auto source=path(c.name);
    if(std::filesystem::is_symlink(source,ec))return {Error::ioFailure};
    using A=PerformancePreset::Action;
    if(c.action==A::rename || c.action==A::duplicate)
    {
        if(c.other.empty() || std::filesystem::exists(path(c.other)))return {Error::invalidName};
        model::ProjectState renamed;auto read=readProjectFile(source,renamed);if(!read.ok())return read;
        renamed.keyboard.name=c.other;
        auto written=writeProjectFile(path(c.other),renamed,renamed.nextId);if(!written.ok())return written;
        if(c.action==A::rename)
        {
            std::filesystem::remove(source,ec);
            if(ec){std::error_code cleanup;std::filesystem::remove(path(c.other),cleanup);return {Error::ioFailure};}
        }
        return {};
    }
    if(c.action==A::save)
    {
        if(std::filesystem::exists(source))return {Error::ioFailure}; // Duplicate/rename are explicit; never overwrite a live preset.
        model::ProjectState saved;saved.nextId=nextId_;saved.keyboard=history_.current()->keyboard;saved.keyboard.name=c.name;saved.arranger=history_.current()->arranger;
        if(saved.keyboard.zones.empty()&&saved.arranger.style.id.empty())return {Error::invalidInstrument};
        std::vector<model::ObjectId> targets;for(const auto& z:saved.keyboard.zones)targets.push_back(z.trackId);for(std::size_t i=0;i<saved.arranger.style.parts.size();++i)if(saved.arranger.parts[i].trackId)targets.push_back(saved.arranger.parts[i].trackId);
        for(const auto target:targets)
        {
            auto t=*std::find_if(history_.current()->tracks.begin(),history_.current()->tracks.end(),[&](const auto& t){return t.id==target;});
            t.clips.clear();t.audioClips.clear();t.instances.clear();t.effects.clear();t.automation={};saved.tracks.push_back(std::move(t));
            for(auto slot:history_.current()->plugins)if(slot.channel==target && slot.instrument)
            {
                if(!plugins_)return {Error::pluginUnavailable};
                auto result=plugins_->capturePresetState(slot.id,slot.state);if(!result.ok())return result;
                slot.stateCrc=model::pluginStateCrc(slot.state);saved.plugins.push_back(std::move(slot));
            }
        }
        for(const auto& f:history_.current()->soundFonts)if(std::any_of(saved.tracks.begin(),saved.tracks.end(),[&](const auto& t){return t.instrument.soundFontId==f.id;}))saved.soundFonts.push_back(f);
        return writeProjectFile(source,saved,saved.nextId);
    }
    model::ProjectState saved;auto result=readProjectFile(source,saved);if(!result.ok())return result;
    if(saved.keyboard.zones.empty()&&saved.arranger.style.id.empty())return {Error::invalidInstrument};
    // Validate external references before disturbing held notes or the current project.
    for(const auto& f:saved.soundFonts)
    {
        if(!std::filesystem::is_regular_file(std::filesystem::u8path(f.path)))return {Error::fontNotFound};
        auto font=instruments::loadSoundFont(std::filesystem::u8path(f.path));if(!font.bank)return {Error::invalidInstrument};
        for(const auto& t:saved.tracks)if(t.instrument.soundFontId==f.id && std::none_of(font.bank->presets.begin(),font.bank->presets.end(),[&](const auto& p){return p.bank==t.instrument.bank && p.program==t.instrument.program;}))return {Error::presetNotFound};
    }
    for(const auto& t:saved.tracks)if(t.instrument.kind==model::InstrumentKind::sampler)
    {const auto& s=t.instrument.sampler;if(!s.path.empty() && !std::filesystem::is_regular_file(std::filesystem::u8path(s.path)))return {Error::invalidInstrument};for(const auto& z:s.zones)if(z.enabled && !std::filesystem::is_regular_file(std::filesystem::u8path(z.path)))return {Error::invalidInstrument};}
    for(const auto& s:saved.plugins)if(!plugins_ || !std::filesystem::exists(std::filesystem::u8path(s.description.path)))return {Error::pluginUnavailable};
    auto candidate=std::make_shared<model::ProjectState>(*history_.current());candidate->nextId=nextId_;
    std::unordered_map<model::ObjectId,model::ObjectId> fonts;
    for(auto f:saved.soundFonts)
    {
        const auto old=f.id;auto found=std::find_if(candidate->soundFonts.begin(),candidate->soundFonts.end(),[&](const auto& x){return x.path==f.path;});
        if(found!=candidate->soundFonts.end())fonts[old]=found->id;
        else {f.id=candidate->nextId++;fonts[old]=f.id;candidate->soundFonts.push_back(std::move(f));}
    }
    const auto previous=candidate->keyboard.zones;const auto previousArranger=candidate->arranger;
    candidate->keyboard=saved.keyboard;candidate->keyboard.enabled=true;candidate->arranger=saved.arranger;
    std::vector<model::ObjectId> used;
    auto restore=[&](model::ObjectId original,model::ObjectId preferred)->model::ObjectId
    {
        auto source=*std::find_if(saved.tracks.begin(),saved.tracks.end(),[&](const auto& t){return t.id==original;});
        auto target=std::find_if(candidate->tracks.begin(),candidate->tracks.end(),[&](const auto& t){return t.id==preferred;});
        model::ObjectId id=preferred;
        if(target==candidate->tracks.end()||std::find(used.begin(),used.end(),id)!=used.end())
        {id=candidate->nextId++;source.id=id;candidate->tracks.push_back(source);target=candidate->tracks.end()-1;}
        else {target->instrument=source.instrument;target->midiTranspose=source.midiTranspose;target->mixer.volume=source.mixer.volume;target->mixer.pan=source.mixer.pan;}
        used.push_back(id);if(target->instrument.kind==model::InstrumentKind::soundFont)target->instrument.soundFontId=fonts.at(target->instrument.soundFontId);
        std::erase_if(candidate->plugins,[&](const auto& p){return p.instrument&&p.channel==id;});
        for(auto slot:saved.plugins)if(slot.channel==original){slot.id=candidate->nextId++;slot.channel=id;for(auto& p:slot.parameters)p.automation={};candidate->plugins.push_back(std::move(slot));}
        return id;
    };
    for(std::size_t i=0;i<candidate->keyboard.zones.size();++i)
    {
        auto& z=candidate->keyboard.zones[i];z.id=i<previous.size()?previous[i].id:candidate->nextId++;
        z.trackId=restore(z.trackId,i<previous.size()?previous[i].trackId:0);
    }
    for(std::size_t i=0;i<candidate->arranger.style.parts.size();++i)
    {auto& part=candidate->arranger.parts[i];if(part.trackId)part.trackId=restore(part.trackId,previousArranger.parts[i].trackId);}
    if(!model::validProject(*candidate))return {Error::limitExceeded};
    engine_.panicLiveMidi();history_.commit(candidate);nextId_=candidate->nextId;++revision_;
    if(plugins_)plugins_->slotsChanged(*candidate);
    if(!engine_.submitProject(history_.current(),revision_))return {Error::engineUnavailable};
    return {};
}
}
