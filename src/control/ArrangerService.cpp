#include <opendaw/control/CommandService.h>
#include <opendaw/model/MidiPitch.h>
#include <fstream>
#include <algorithm>
#include <map>
#include <limits>
namespace opendaw::control
{
std::filesystem::path CommandService::arrangerStyleDirectory() const
{return arrangerStyleDirectory_.empty()?std::filesystem::u8path(OPENDAW_STYLE_DIRECTORY):arrangerStyleDirectory_;}
std::vector<ArrangerStyleEntry> CommandService::arrangerStyles() const
{
    std::vector<ArrangerStyleEntry> result;std::error_code ec;
    for(const auto& directory:{arrangerStyleDirectory(),userStyleDirectory()})for(const auto& f:std::filesystem::directory_iterator(directory,ec))
    {
        if(result.size()>=128)break;if(f.path().extension()!=".odstyle"||f.is_symlink(ec)||!f.is_regular_file(ec)||f.file_size(ec)>1024*1024)continue;
        std::ifstream in(f.path());in.imbue(std::locale::classic());model::ArrangerStyle style;
        if(model::readArrangerStyle(in,style)){const auto name=f.path().stem().u8string();if(style.id==std::string(name.begin(),name.end()))result.push_back({style.id,style.name,style.category,style.tempo,f.path()});}
    }
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.name<b.name;});return result;
}
Result CommandService::loadArrangerStyle(const LoadArrangerStyle& request)
{
    if(midiCapture_||audioBusy_||engine_.arrangerStatus().recording||instrumentPresetBusy()||samplerPresetLoading())return {Error::busy};
    model::ArrangerStyle style;
    if(request.path.empty()&&request.newParts){style=history_.current()->arranger.style;if(!model::validArrangerStyle(style))return {Error::invalidProject};}
    else
    {
        std::error_code ec;if(!std::filesystem::is_regular_file(request.path,ec)||std::filesystem::is_symlink(request.path,ec)||std::filesystem::file_size(request.path,ec)>1024*1024)return {Error::ioFailure};
        std::ifstream file(request.path);file.imbue(std::locale::classic());if(!model::readArrangerStyle(file,style))return {Error::invalidProject};file>>std::ws;if(!file.eof())return {Error::invalidProject};
    }
    return installArrangerStyle(std::move(style),request.newParts);
}
Result CommandService::installArrangerStyle(model::ArrangerStyle style,bool newParts)
{
    if(!model::validArrangerStyle(style))return {Error::invalidProject};
    if(midiCapture_||audioBusy_||engine_.arrangerStatus().recording||instrumentPresetBusy()||samplerPresetLoading())return {Error::busy};
    if(history_.current()->timeSignature!=model::TimeSignature{4,4}||std::any_of(history_.current()->meterMap.begin(),history_.current()->meterMap.end(),[](const auto& p){return p.meter!=model::TimeSignature{4,4};}))return {Error::invalidTimeSignature};
    auto candidate=std::make_shared<model::ProjectState>(*history_.current());candidate->nextId=nextId_;const auto standard=defaultFont_.status();model::ObjectId fontId=0;
    if(standard.bank)
    {
        auto encoded=standard.settings.path.u8string();std::string path(encoded.begin(),encoded.end());
        auto found=std::find_if(candidate->soundFonts.begin(),candidate->soundFonts.end(),[&](const auto& f){return f.path==path;});
        if(found!=candidate->soundFonts.end())fontId=found->id;
        else {fontId=candidate->nextId++;candidate->soundFonts.push_back({fontId,"Arranger GM",path});}
    }
    const auto assign=[&](model::Track& t,int bank,int program)
    {
        if(fontId&&std::any_of(standard.bank->presets.begin(),standard.bank->presets.end(),[&](const auto& p){return p.bank==bank&&p.program==program;}))t.instrument={model::InstrumentKind::soundFont,fontId,bank,program};
    };
    if(candidate->keyboard.zones.empty())
    {
        KeyboardCommand c;c.action=KeyboardCommand::Action::create;c.zone.name="Right Hand";c.zone.low=60;
        auto result=applyKeyboardCommand(*candidate,c);if(!result.ok())return result;assign(candidate->tracks.back(),0,0);
    }
    auto& a=candidate->arranger;a.enabled=true;candidate->keyboard.enabled=true;
    for(std::size_t i=0;i<style.parts.size();++i)
    {
        auto& part=a.parts[i];if(style.version==3)part.enabled=style.parts[i].enabled;if(style.version>=2){part.volume=style.parts[i].volume;part.pan=style.parts[i].pan;}auto t=std::find_if(candidate->tracks.begin(),candidate->tracks.end(),[&](const auto& t){return t.id==part.trackId;});
        if(t!=candidate->tracks.end()&&style.version>=2){t->mixer.volume=part.volume*a.volume;t->mixer.pan=part.pan;}
        if(newParts||t==candidate->tracks.end())
        {
            if(newParts&&t!=candidate->tracks.end()&&(!t->clips.empty()||!t->instances.empty()))t->mixer.mute=true;
            if(candidate->tracks.size()>=model::maxTracks)return {Error::limitExceeded};if(style.version>=2){part.volume=style.parts[i].volume;part.pan=style.parts[i].pan;}model::Track fresh;fresh.id=candidate->nextId++;fresh.name="Arranger "+style.parts[i].name;part.trackId=fresh.id;fresh.mixer.volume=part.volume*a.volume;fresh.mixer.pan=part.pan;assign(fresh,style.parts[i].bank,style.parts[i].program);candidate->tracks.push_back(std::move(fresh));
        }
    }
    for(std::size_t i=style.parts.size();i<a.parts.size();++i)a.parts[i]={};
    a.style=std::move(style);
    if(!model::validProject(*candidate))return {Error::limitExceeded};
    history_.commit(candidate);nextId_=candidate->nextId;++revision_;if(plugins_)plugins_->slotsChanged(*candidate);
    return {engine_.submitProject(history_.current(),revision_)?Error::none:Error::engineUnavailable};
}
Result CommandService::arrangerAction(const ArrangerAction& action)
{
    using O=engine::ArrangerOperation;const auto status=engine_.arrangerStatus();
    if(action.operation==O::discardTake)
    {
        if(status.recording)return {Error::busy};std::array<engine::ArrangerRecord,256> stale;while(engine_.drainArrangerTake(stale)){}arrangerTake_.clear();return {engine_.requestArranger({O::discardTake})?Error::none:Error::busy};
    }
    if(action.operation==O::stop||action.operation==O::captureStop)return {engine_.requestArranger({action.operation})?Error::none:Error::busy};
    if(midiCapture_||audioBusy_||status.takeReady)return {Error::busy};
    const auto& p=*history_.current();if(!p.arranger.enabled||p.arranger.style.id.empty())return {Error::invalidProject};
    const auto telemetry=engine_.telemetry();if(!telemetry.prepared||telemetry.activeRevision!=revision_||telemetry.fault!=engine::RenderFault::none)return {Error::engineUnavailable};
    if(p.timeSignature!=model::TimeSignature{4,4}||std::any_of(p.meterMap.begin(),p.meterMap.end(),[](const auto& m){return m.meter!=model::TimeSignature{4,4};}))return {Error::invalidTimeSignature};
    for(const auto& zone:p.keyboard.zones)if(zone.enabled)for(const auto& t:p.tracks)if(t.id==zone.trackId&&(!t.clips.empty()||!t.instances.empty()))return {Error::launchRejected};
    std::array<bool,model::maxArrangerParts> needed{};for(std::size_t i=0;i<p.arranger.style.parts.size();++i)for(const auto& section:p.arranger.style.sections)if(p.arranger.parts[i].enabled&&section.parts[i].enabled){const auto mapped=section.parts[i].target;needed[mapped<0?i:std::size_t(mapped)]=true;}
    for(std::size_t i=0;i<p.arranger.style.parts.size();++i)if(needed[i])
    {
        const auto target=p.arranger.parts[i].trackId;auto t=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==target;});if(t==p.tracks.end())return {Error::trackNotFound};
        if(!t->clips.empty()||!t->instances.empty())return {Error::launchRejected};
#if defined(_WIN32)
        // Match compilePlugins: a prepared VST3 instrument replaces the base
        // SoundFont/sampler on this track. An unavailable, inactive base must
        // not reject section commands while that VST3 keeps playing the Main.
        const auto hosted=std::find_if(p.plugins.begin(),p.plugins.end(),[&](const auto& plugin){return plugin.instrument&&plugin.channel==target;});
        if(hosted!=p.plugins.end())
        {
            const auto states=pluginStatuses();
            if(std::none_of(states.begin(),states.end(),[&](const auto& s){return s.slot==hosted->id&&s.loaded;}))return {Error::pluginUnavailable};
            continue;
        }
#endif
        const auto build=engine_.buildStatus();
        if(t->instrument.kind==model::InstrumentKind::soundFont){auto font=std::find_if(build->fonts.begin(),build->fonts.end(),[&](const auto& f){return f.id==t->instrument.soundFontId;});if(font==build->fonts.end()||!font->error.empty())return {Error::invalidInstrument};if(std::none_of(font->presets.begin(),font->presets.end(),[&](const auto& p){return p.bank==t->instrument.bank&&p.program==t->instrument.program;}))return {Error::presetNotFound};}
        if(t->instrument.kind==model::InstrumentKind::sampler){auto sample=std::find_if(build->samplers.begin(),build->samplers.end(),[&](const auto& f){return f.trackId==target;});if(sample==build->samplers.end()||!sample->error.empty()||std::any_of(sample->zones.begin(),sample->zones.end(),[](const auto& z){return !z.error.empty();}))return {Error::invalidInstrument};}
        for(const auto& plugin:p.plugins)if(plugin.instrument&&plugin.channel==target){const auto states=pluginStatuses();if(std::none_of(states.begin(),states.end(),[&](const auto& s){return s.slot==plugin.id&&s.loaded;}))return {Error::pluginUnavailable};}
    }
    if(action.operation==O::captureStart){if(p.songRegion.loop)return {Error::launchRejected};if(status.recording||status.takeReady)return {Error::busy};arrangerTake_.clear();arrangerCommit_={};}
    const bool owns=!engine_.isPlaying();
    if(!engine_.requestArranger({action.operation,action.operation==O::previewSection?action.data:owns?1:0}))return {Error::busy};
    if(action.operation!=O::syncStart && !(action.operation==O::captureStart&&p.arranger.syncStart))engine_.setPlaying(true);
    return {};
}
Result CommandService::commitArrangerTake()
{
    const auto status=engine_.arrangerStatus();if(status.recording||status.running||!status.takeReady)return {Error::busy};if(status.captureFailed)return {Error::limitExceeded};
    std::array<engine::ArrangerRecord,512> page;for(std::size_t count;(count=engine_.drainArrangerTake(page));){if(arrangerTake_.size()+count>65536)return {Error::limitExceeded};arrangerTake_.insert(arrangerTake_.end(),page.begin(),page.begin()+count);}
    if(arrangerTake_.empty())return {Error::invalidNote};
    auto candidate=std::make_shared<model::ProjectState>(*history_.current());candidate->nextId=nextId_;
    std::array<model::MidiClip,7> clips;std::array<model::ObjectId,7> targets{};std::array<std::map<std::uint64_t,std::size_t>,7> pending;
    const auto start=std::min_element(arrangerTake_.begin(),arrangerTake_.end(),[](const auto& a,const auto& b){return a.tick<b.tick;})->tick;
    if(start<0||start>=model::maxTimelineTicks)return {Error::invalidPosition};
    for(std::size_t i=0;i<7;++i){clips[i].name=i==0?"Chord control input":i==1?"Melody input":"Generated "+std::to_string(i-1);clips[i].position=model::fromTicks(start,candidate->timeSignature);clips[i].lengthTicks=1;}
    ArrangerCommitInfo info;std::uint32_t order=0;
    for(const auto& r:arrangerTake_)
    {
        const auto group=r.group==2?std::size_t(r.part+2):std::size_t(r.group);if(group>=7||r.tick<start||r.tick>=model::maxTimelineTicks)return {Error::invalidProject};
        auto& clip=clips[group];auto local=r.tick-start;clip.lengthTicks=std::max(clip.lengthTicks,local+1);const auto kind=r.status&0xf0;const auto channel=(r.status&15)+1;++order;
        int pitch=r.first;if(group>=2){targets[group]=r.track;const auto t=std::find_if(candidate->tracks.begin(),candidate->tracks.end(),[&](const auto& t){return t.id==r.track;});if(t==candidate->tracks.end())return {Error::trackNotFound};if(kind==0x80||kind==0x90||kind==0xa0)pitch-=model::effectiveMidiTranspose(*candidate,*t);}
        if(kind==0x80||kind==0x90)
        {
            auto& table=pending[group];auto held=table.find(r.id);
            if(kind==0x90&&r.second)
            {
                if(pitch<0||pitch>127)return {Error::invalidNote};model::MidiNote n;n.pitch=pitch;n.channel=channel;n.velocity=r.second;n.startTick=local;n.lengthTicks=1;n.onOrder=order;table[r.id]=clip.notes.size();clip.notes.push_back(n);if(group>=2)++info.generatedNotes;else ++info.inputNotes;
            }
            else if(held!=table.end()){auto& n=clip.notes[held->second];n.lengthTicks=std::max(model::Tick{1},local-n.startTick);n.releaseVelocity=r.second;n.zeroVelocityOff=kind==0x90;n.offOrder=order;table.erase(held);}
        }
        else
        {
            model::MidiEvent e;e.channel=channel;e.tick=local;e.number=r.first;e.value=r.second;e.order=order;
            switch(kind){case 0xb0:e.kind=model::MidiEventKind::cc;break;case 0xe0:e.kind=model::MidiEventKind::pitchBend;e.number=0;e.value=r.first+(r.second<<7);break;case 0xc0:e.kind=model::MidiEventKind::programChange;e.value=r.first;e.number=0;break;case 0xd0:e.kind=model::MidiEventKind::channelPressure;e.value=r.first;e.number=0;break;case 0xa0:e.kind=model::MidiEventKind::polyPressure;e.number=pitch;break;default:continue;}
            clip.events.push_back(e);++info.controllerEvents;
        }
    }
    if(!info.generatedNotes)return {Error::invalidNote};
    for(std::size_t group=0;group<7;++group)
    {
        auto& clip=clips[group];if(clip.notes.empty()&&clip.events.empty())continue;
        // Refuse an incomplete/truncated take rather than silently discarding events.
        if(!pending[group].empty()||clip.notes.size()>model::maxNotesPerClip||clip.events.size()>model::maxMidiEventsPerClip)return {Error::limitExceeded};
        if(group<2){if(candidate->tracks.size()>=model::maxTracks)return {Error::limitExceeded};model::Track t;t.id=candidate->nextId++;t.name=group?"Melody input (control data)":"Chord input (control data)";t.mixer.mute=true;t.arrangerControlData=true;targets[group]=t.id;candidate->tracks.push_back(std::move(t));}
        clip.id=candidate->nextId++;for(auto& note:clip.notes){note.id=candidate->nextId++;clip.lengthTicks=std::max(clip.lengthTicks,note.startTick+note.lengthTicks);}for(auto& e:clip.events)e.id=candidate->nextId++;
        std::sort(clip.notes.begin(),clip.notes.end(),[](const auto& a,const auto& b){return std::tie(a.startTick,a.pitch,a.id)<std::tie(b.startTick,b.pitch,b.id);});
        clip.endOfTrackTick=clip.lengthTicks;auto t=std::find_if(candidate->tracks.begin(),candidate->tracks.end(),[&](const auto& t){return t.id==targets[group];});if(t==candidate->tracks.end())return {Error::trackNotFound};t->clips.push_back(clip);++info.clips;
    }
    // Reconstruct the actually played performance-zone notes from immutable raw
    // input/config snapshots. Track/plugin offsets remain applied once on replay.
    for(const auto& zone:candidate->keyboard.zones)if(zone.enabled)
    {
        model::MidiClip played;played.name="Keyboard "+zone.name;played.position=model::fromTicks(start,candidate->timeSignature);played.lengthTicks=1;
        for(std::size_t input=0;input<2;++input)for(const auto& source:clips[input].notes)
        {
            if(source.pitch<zone.low||source.pitch>zone.high||(zone.inputChannel&&zone.inputChannel!=source.channel))continue;
            const int velocity=model::keyboardVelocity(zone,source.velocity),pitch=source.pitch+zone.octave*12+zone.transpose;if(!velocity||pitch<0||pitch>127)continue;
            auto n=source;n.id=candidate->nextId++;n.pitch=pitch;n.velocity=velocity;if(zone.outputChannel)n.channel=zone.outputChannel;played.lengthTicks=std::max(played.lengthTicks,n.startTick+n.lengthTicks);played.notes.push_back(n);++info.keyboardNotes;
        }
        // Controller records are intentionally present in both raw input groups;
        // consume group B once for each routed performance destination.
        for(auto source:clips[1].events)
        {
            if(zone.inputChannel&&zone.inputChannel!=source.channel)continue;
            if(source.kind==model::MidiEventKind::polyPressure){if(source.number<zone.low||source.number>zone.high)continue;source.number+=zone.octave*12+zone.transpose;if(source.number<0||source.number>127)continue;}
            if(zone.outputChannel)source.channel=zone.outputChannel;source.id=candidate->nextId++;played.lengthTicks=std::max(played.lengthTicks,source.tick+1);played.events.push_back(std::move(source));
        }
        if(played.notes.empty()&&played.events.empty())continue;
        if(played.notes.size()>model::maxNotesPerClip||played.events.size()>model::maxMidiEventsPerClip)return {Error::limitExceeded};
        std::sort(played.notes.begin(),played.notes.end(),[](const auto& a,const auto& b){return std::tie(a.startTick,a.pitch,a.id)<std::tie(b.startTick,b.pitch,b.id);});played.id=candidate->nextId++;played.endOfTrackTick=played.lengthTicks;
        auto target=std::find_if(candidate->tracks.begin(),candidate->tracks.end(),[&](const auto& t){return t.id==zone.trackId;});if(target==candidate->tracks.end())return {Error::trackNotFound};target->clips.push_back(std::move(played));++info.clips;
    }
    candidate->arranger.enabled=false;candidate->keyboard.enabled=false;
    if(!model::validProject(*candidate)||!model::validPatternPlaybackBudget(*candidate))return {Error::limitExceeded};
    engine_.setPlaying(false);history_.commit(candidate);nextId_=candidate->nextId;++revision_;arrangerCommit_=info;arrangerTake_.clear();(void)engine_.requestArranger({engine::ArrangerOperation::discardTake});
    return {engine_.submitProject(history_.current(),revision_)?Error::none:Error::engineUnavailable};
}
}
