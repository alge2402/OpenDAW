#include "GraphInstruments.h"
#include <algorithm>
#include <unordered_set>
namespace opendaw::engine
{
void compileInstruments(RenderGraph& graph,const model::ProjectState& p,AssetCache& cache,bool reload)
{
    auto refs=p.soundFonts;
    for(auto& ref:refs)if(!ref.contentHash.empty()){const auto path=instruments::soundFontLocation(ref.hostId,ref.contentHash);if(!path.empty())ref.path=path;}
    std::unordered_set<std::string> used;
    for(const auto& ref:refs)used.insert(ref.path);
    // Release unreferenced decoded banks before loading replacements. Old render
    // graphs retain their own ownership until off-thread retirement.
    std::erase_if(cache.fonts,[&](const auto& e){return !used.contains(e.first);});
    for(const auto& ref:refs)
    {
        std::error_code ec;const auto path=std::filesystem::u8path(ref.path);const auto stamp=std::filesystem::last_write_time(path,ec);const auto size=ec?0:std::filesystem::file_size(path,ec);
        auto found=cache.fonts.find(ref.path);bool identityValid=true;
        if(!ref.contentHash.empty())
            try{identityValid=instruments::soundFontContentHash(path)==ref.contentHash;}catch(...){identityValid=false;}
        if(!identityValid)
            found=cache.fonts.insert_or_assign(ref.path,AssetCache::FontEntry{stamp,size,{},"SoundFont-Identität fehlt oder wurde geändert",instruments::FontError::io}).first;
        else if(found==cache.fonts.end() || found->second.modified!=stamp || found->second.size!=size || !found->second.bank || reload)
        {
            auto loaded=instruments::loadSoundFont(path,!reload);found=cache.fonts.insert_or_assign(ref.path,AssetCache::FontEntry{stamp,size,std::move(loaded.bank),std::move(loaded.error),loaded.code}).first;
        }
        auto& entry=found->second;
        instruments::FontCatalog info{ref.id,ref.name,ref.path,entry.error};
        if(entry.bank)
        {
            // The process-wide allocator also counts default preparation, old
            // graphs and synth clones; per-graph sums miss those live owners.
            info.bytes=entry.bank->bytes;info.presets=entry.bank->presets;info.warnings=entry.bank->warnings;
        }
        for(const auto& warning:info.warnings)if(graph.warnings.size()<32)graph.warnings.push_back(ref.name+": "+warning);
        if(!info.error.empty() && graph.warnings.size()<32)graph.warnings.push_back(ref.name+": "+info.error+" (Referenz bleibt erhalten; Instrument stumm)");graph.fonts.push_back(std::move(info));
    }
    for(std::size_t t=0;t<p.tracks.size();++t)
    {
        const auto& track=p.tracks[t];const auto& selected=track.instrument;if(selected.kind!=model::InstrumentKind::soundFont)continue;
        const auto info=std::find_if(graph.fonts.begin(),graph.fonts.end(),[&](const auto& i){return i.id==selected.soundFontId;});if(info==graph.fonts.end())
        {graph.readiness.add(track.id,selected.soundFontId,"soundFont",{},"fontReferenceMissing",true,false);continue;}
        const auto& entry=cache.fonts.at(info->path);
        if(!entry.bank || !info->error.empty())
        {
            const auto category=entry.code==instruments::FontError::io?"fontUnavailable":entry.code==instruments::FontError::memory || entry.code==instruments::FontError::tooLarge?"resourceLimit":"fontInvalid";
            graph.readiness.add(track.id,selected.soundFontId,"soundFont",info->path,category,true,false);continue;
        }
        if(!info->warnings.empty())graph.readiness.add(track.id,selected.soundFontId,"soundFont",info->path,"fontMetadataNotice",false);
        const auto& source=cache.fonts.at(info->path).bank;
        if(std::none_of(source->presets.begin(),source->presets.end(),[&](const auto& preset){return preset.bank==selected.bank && preset.program==selected.program;}))
        {graph.readiness.add(track.id,selected.soundFontId,"soundFont",info->path,"fontPresetMissing",true,false);if(graph.warnings.size()<32)graph.warnings.push_back(track.name+": Preset fehlt; Instrument bleibt bis zu einem gültigen Program Change stumm");}
        auto& old=cache.runtimes[track.id];auto runtime=old.source==source.get() && old.state==selected?old.runtime.lock():nullptr;
        if(!runtime){runtime=std::make_shared<instruments::SoundFontSynth>(source,selected.bank,selected.program);old={selected,source.get(),runtime};}
        if(!runtime->valid())graph.readiness.add(track.id,selected.soundFontId,"soundFont",info->path,"instrumentInitialization",true,false);
        graph.tracks[t].instrument=std::move(runtime);
    }
    std::erase_if(cache.runtimes,[&](const auto& r){return std::none_of(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==r.first;});});
}
}
