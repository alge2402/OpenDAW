#define main originalArrangerTestsEntry
#include "ArrangerTests.cpp"
#undef main
#include <set>

namespace
{
struct CaptureBackend final:PluginController
{
    std::function<void()> duringCapture;
    std::vector<PluginEntry> catalog() const override{return {};}
    std::uint64_t generation() const noexcept override{return 1;}
    std::string scanStatus() const override{return {};}
    Result action(const PluginAction&,std::uint64_t) override{return {};}
    std::vector<PluginStatus> statuses() const override{return {};}
    std::size_t parameterCount(ObjectId) const override{return 0;}
    std::vector<PluginParameterInfo> parameters(ObjectId,std::size_t,std::size_t) const override{return {};}
    std::optional<PluginParameterInfo> parameterInfo(ObjectId,const std::string&) const override{return {};}
    Result capture(ObjectId,std::vector<std::uint8_t>&) override{return {};}
    Result capturePresetState(ObjectId,std::vector<std::uint8_t>& state) override{if(duringCapture){auto action=std::move(duringCapture);duringCapture={};action();}state={1,2,3};return {};}
    std::vector<PluginWriteResult> pollWrites() override{return {};}
};
ArrangerPartsEdit addPart(std::string name,ArrangerRole role=ArrangerRole::chord)
{
    ArrangerPartsEdit c;c.name=std::move(name);c.value.role=role;c.value.channel=6;c.value.low=0;c.value.high=127;return c;
}
void populate(F& f,std::size_t count)
{
    while(f.config().style.parts.size()<count)f.command(addPart("Extra "+std::to_string(f.config().style.parts.size())));
    auto cfg=f.config();cfg.style=model::editableStyle(std::move(cfg.style));cfg.style.version=3;std::uint64_t id=1;
    for(auto& section:cfg.style.sections)
    {
        section.events.clear();section.bars=1;section.transition=0;section.next=-1;
        for(std::size_t n=0;n<count;++n)
        {
            const auto role=ArrangerRole(n%6);cfg.style.parts[n].role=role;cfg.style.parts[n].channel=int(n%16)+1;cfg.style.parts[n].low=0;cfg.style.parts[n].high=127;
            section.parts[n]={};section.events.push_back({int(n),0,960,role==ArrangerRole::drums?36:1,0,90,0,id++});
        }
    }
    f.config(cfg);
}
void balanced(const Sink& sink)
{
    std::map<ObjectId,int> active;
    for(std::size_t n=0;n<sink.count;++n)
    {
        const auto& event=sink.data[n];const auto kind=event.status&0xf0;
        if((event.id&0xc000000000000000ull)!=0x4000000000000000ull)continue;
        if(kind==0x90 && event.velocity){check(!active.contains(event.id),"no duplicate generated Note On");active[event.id]=event.pitch;}
        else if(kind==0x80 || (kind==0x90 && !event.velocity)){check(active.erase(event.id)==1,"generated Note Off belongs to one active voice");}
    }
    check(active.empty(),"all generated notes released");
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==4,"case directory assets");const std::string mode=argv[1];auto f=std::make_unique<F>(std::filesystem::absolute(std::filesystem::u8path(argv[2])),std::filesystem::u8path(argv[3]));
        using A=ArrangerPartsEdit::Action;using O=engine::ArrangerOperation;
        if(mode=="compatibility")
        {
            run("styles",*f);f->command(StyleLibrary{StyleLibrary::Action::begin});check(f->config().style.version==2,"existing five-part editor remains version two");
            f->command(StyleLibrary{StyleLibrary::Action::saveAs,f->dir/"legacy.odstyle"});std::ifstream in(f->dir/"legacy.odstyle");ArrangerStyle read;check(readArrangerStyle(in,read) && read.version==2 && read.parts.size()==5,"version two stays roundtrippable");
        }
        else if(mode=="crud")
        {
            const auto revision=f->api->snapshot().revision;const auto tracks=f->api->tracks().items.size();const auto id=f->command(addPart("Strings"));
            check(f->config().style.version==3 && f->config().style.parts.size()==6 && f->config().parts[5].trackId==id,"add creates bounded part and dedicated track");check(f->api->tracks().items.size()==tracks+1,"one part allocates one track");
            check(f->api->execute(addPart("Stale"),revision).error==Error::staleRevision,"common revision protects structural changes");
            ArrangerPartsEdit update;update.action=A::update;update.part=5;update.value=f->config().style.parts[5];update.value.name="Choir";update.value.role=ArrangerRole::pad;update.value.volume=.45;update.value.pan=-.6;update.value.channel=12;update.value.enabled=false;f->command(update);
            check(f->config().parts[5].volume==.45 && !f->config().parts[5].enabled && f->config().style.parts[5].name=="Choir","name role channel mix and enable share one history");
            const auto changed=f->config();f->command(ArrangerPartsEdit{A::remove,5});check(f->config().style.parts.size()==5 && f->api->tracks().items.size()==tracks,"remove unused part releases track resources");f->command(Undo{});check(f->config()==changed,"one Undo restores entire part");f->command(Redo{});check(f->config().style.parts.size()==5,"redo removes restored part");
        }
        else if(mode=="duplicate")
        {
            populate(*f,5);const auto original=f->config();ArrangerPartsEdit c;c.action=A::duplicate;c.part=2;c.name="Guitar";f->command(c);const auto cfg=f->config();check(cfg.style.parts.size()==6 && cfg.parts[5].trackId!=cfg.parts[2].trackId,"duplicate has independent instrument destination");
            std::set<std::uint64_t> ids;for(std::size_t section=0;section<8;++section)
            {
                std::size_t source{},copy{};for(const auto& e:cfg.style.sections[section].events){check(ids.insert(e.id).second,"duplicated pattern IDs globally unique");source+=e.part==2;copy+=e.part==5;}
                check(source==copy && copy>0,"duplicate copies the selected part in all eight sections");
            }
            f->command(Undo{});check(f->config()==original,"duplicate is atomic in Undo");
        }
        else if(mode=="reorder")
        {
            populate(*f,8);auto cfg=f->config();cfg.style.sections[5].parts[6].target=7;f->config(cfg);const auto original=f->config();f->command(ArrangerPartsEdit{A::move,6,1});cfg=f->config();
            check(cfg.parts[1].trackId==original.parts[6].trackId && cfg.style.parts[1].name==original.style.parts[6].name,"move preserves destination identity");
            for(std::size_t section=0;section<8;++section)for(const auto& old:original.style.sections[section].events)
            {const auto e=std::find_if(cfg.style.sections[section].events.begin(),cfg.style.sections[section].events.end(),[&](const auto& v){return v.id==old.id;});check(e!=cfg.style.sections[section].events.end() && cfg.parts[e->part].trackId==original.parts[old.part].trackId,"all section patterns follow their original part");}
            check(cfg.style.sections[5].parts[1].target==7,"section target survives permutation");f->command(ArrangerPartsEdit{A::remove,7});check(f->config().style.sections[5].parts[1].target==-1,"removed explicit destination falls back to own part");
        }
        else if(mode=="limits")
        {
            populate(*f,model::maxArrangerParts);const auto full=f->config();check(f->api->execute(addPart("Overflow")).error==Error::limitExceeded && f->config()==full,"seventeenth part is rejected without mutation");
            while(f->config().style.parts.size()>1)f->command(ArrangerPartsEdit{A::remove,int(f->config().style.parts.size()-1)});
            check(f->api->execute(ArrangerPartsEdit{A::remove,0}).error==Error::limitExceeded,"one retained part keeps style editor valid");
        }
        else if(mode=="persistence")
        {
            populate(*f,9);auto cfg=f->config();cfg.parts[8].enabled=false;cfg.style.parts[8].name="Brass & Choir";cfg.style.parts[8].channel=16;cfg.style.parts[8].pan=.3;cfg.parts[8].pan=.3;f->config(cfg);
            f->command(StyleLibrary{StyleLibrary::Action::saveAs,f->dir/"dynamic.odstyle"});std::ifstream in(f->dir/"dynamic.odstyle");ArrangerStyle copy;check(readArrangerStyle(in,copy) && copy==f->config().style && !copy.parts[8].enabled,"style v3 persists dynamic names roles routes mix and enable");
            ProjectSaveSnapshot snapshot;check(f->api->prepareProjectSave(snapshot).ok(),"project snapshot");check(writeProjectFile(f->dir/"dynamic.opendaw",*snapshot.project,snapshot.nextId).ok(),"save dynamic project");ProjectState reopened;check(readProjectFile(f->dir/"dynamic.opendaw",reopened).ok() && reopened==*snapshot.project,"embedded style v3 and part routes roundtrip");
            f->command(PerformancePreset{PerformancePreset::Action::save,"Dynamic preset"});f->command(LoadArrangerStyle{f->assets/"pop.odstyle"});f->command(PerformancePreset{PerformancePreset::Action::load,"Dynamic preset"});check(f->config().style.parts.size()==9 && f->config().style.parts[8].name=="Brass & Choir" && !f->config().parts[8].enabled,"performance preset restores every dynamic part");
        }
        else if(mode=="hostile")
        {
            const auto original=f->config();auto bad=original;while(bad.style.parts.size()<=model::maxArrangerParts)bad.style.parts.push_back(bad.style.parts.front());check(f->api->execute(ArrangerEdit{bad}).error==Error::limitExceeded && f->config()==original,"oversized direct settings are rejected before array access");
            auto old=model::editableStyle(original.style);old.parts.push_back(old.parts.back());check(!validArrangerStyle(old),"legacy version two cannot silently write six parts");
            auto destination=original.style;std::istringstream hostile("OPENDAW_STYLE 3 STYLE \"x\" \"x\" \"x\" \"x\" 100 4 4 META \"\" \"\" PARTS 999999999");check(!readArrangerStyle(hostile,destination) && destination==original.style,"hostile v3 count is bounded and leaves destination unchanged");
        }
        else if(mode=="capture_reentry")
        {
            CaptureBackend backend;f->api->setPluginController(&backend);struct Clear{CommandService& api;~Clear(){api.setPluginController(nullptr);}} clear{*f->api};
            PluginDescription description;description.key="dynamic-capture";description.name="Capture QA";description.vendor="OpenDAW QA";description.path=(f->dir/"qa.vst3").string();description.category="Instrument";description.instrument=true;description.outputs=2;
            f->command(PluginTransaction{{LoadPlugin{f->config().parts[2].trackId,0,true,description}}});const auto original=f->config();backend.duringCapture=[&]{f->command(SetTempo{390});};ArrangerPartsEdit duplicate;duplicate.action=A::duplicate;duplicate.part=2;
            check(f->api->execute(duplicate).error==Error::staleRevision && f->config()==original && f->api->snapshot().project.tempoBpm==390,"nested edit during native capture is retained and stale outer duplicate rejected");
        }
        else if(mode=="roles")
        {
            for(int root=0;root<12;++root)for(int type=0;type<10;++type)
            {
                Chord chord{root,root,ChordType(type),0,true};for(auto role:{ArrangerRole::bass,ArrangerRole::chord,ArrangerRole::pad,ArrangerRole::phrase,ArrangerRole::melodic})
                {const auto pitch=harmonizeArrangerPitch(chord,role,1,0,60,0,127);check(pitch==harmonizePitch(chord,1,60,0,127),"tonal roles follow chord quality without display offsets");}
                check(harmonizeArrangerPitch(chord,ArrangerRole::drums,36,0,60,0,127)==36,"percussion never follows chord transpose");
                const auto melody=harmonizeArrangerPitch(chord,ArrangerRole::melodic,5,1,60,0,127);check(melody==60+root+1,"melodic chromatic interval follows root");
                const auto phrase=harmonizeArrangerPitch(chord,ArrangerRole::phrase,5,1,60,0,127);bool tone=false;for(int degree=0;degree<4;++degree)tone|=(phrase%12)==harmonizePitch(chord,degree,60,0,127)%12;check(tone,"phrase passing step resolves to chord tone");
            }
        }
        else if(mode=="preserve_song")
        {
            f->command(addPart("Recorded part"));const auto track=f->config().parts[5].trackId;const auto clip=f->command(AddMidiClip{track,{1,1,0},3840});f->command(CreateNotes{clip,{{60,0,480,100,1}}});f->command(ArrangerPartsEdit{A::remove,5});check(f->api->clips(track).items.size()==1,"removing accompaniment preserves existing song data");
        }
        else
        {
            populate(*f,16);
            if(mode=="soundfont16" || mode=="sampler16")
            {
                InstrumentState instrument;
                if(mode=="soundfont16"){const auto path=f->dir/"sixteen.sf2";sfFixtures::write(path,sfFixtures::font(false,{}));const auto font=f->command(SessionTransaction{{LoadSoundFont{path,"Shared sixteen-part bank"}}});instrument={InstrumentKind::soundFont,font,0,0};}
                else{const auto pcm=samplerqa::tone();const auto path=f->dir/"sixteen.wav";samplerqa::wave(path,*pcm);instrument.kind=InstrumentKind::sampler;instrument.sampler=samplerqa::settings(*pcm,path);}
                for(std::size_t n=0;n<16;++n)f->command(SessionTransaction{{AssignInstrument{f->config().parts[n].trackId,instrument}}});f->ready();
                if(mode=="sampler16"){const auto before=f->api->snapshot().revision;check(!f->api->execute(SessionTransaction{{AssignInstrument{f->api->keyboardPerformance().zones.front().trackId,instrument}}}).ok() && f->api->snapshot().revision==before,"existing sixteen-sampler resource limit is preserved");}
                f->chord({48,52,55});f->action(O::start);double energy{};for(int n=0;n<30;++n){f->render();for(float value:f->l){check(std::isfinite(value),"finite multipart instrument PCM");energy+=value*value;}}check(energy>.0001,"sixteen prepared assigned instruments produce actual PCM");for(std::size_t n=0;n<16;++n)check(f->sink.ons(f->config().parts[n].trackId)==1,"one real instrument attack per part");f->action(O::stop);f->render(400);balanced(f->sink);std::cout<<"sixteen_instruments_energy="<<energy<<'\n';
            }
            else if(mode=="all_sections")
            {
                for(int section=0;section<8;++section)
                {f->sink.count=0;f->command(StylePreview{true,section,0,ChordType::major});f->render(50);for(std::size_t n=0;n<16;++n)check(f->sink.ons(f->config().parts[n].trackId)==1,"all sixteen parts play exactly once in each section");f->command(StylePreview{false});f->render(300);balanced(f->sink);}
            }
            else
            {
                f->chord({48,52,55});f->action(O::start);f->render(2);
                if(mode=="live_mutations")
                {f->command(ArrangerPartsEdit{A::move,15,0});f->ready();f->render(20);f->command(ArrangerPartsEdit{A::remove,5});f->ready();f->until(4100);f->release({48,52,55});f->chord({45,48,52});f->until(5000);}
                else if(mode=="realtime")
                {const auto before=diagnostics::realtimeViolations();double worst{};for(int n=0;n<1000;++n){const auto start=std::chrono::steady_clock::now();arrangerRT=true;f->render();arrangerRT=false;worst=std::max(worst,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());}check(!arrangerAllocations && !arrangerFrees && before==diagnostics::realtimeViolations(),"sixteen-part callback performs no heap or I/O");check(worst<256000./48000,"sixteen-part callback meets actual block deadline");std::cout<<"sixteen_part_worst_ms="<<worst<<'\n';}
                else if(mode=="capture_guards")
                {f->action(O::captureStart);check(f->api->execute(addPart("During capture")).error==Error::busy,"recording protects part structure");f->action(O::captureStop);check(f->api->execute(ArrangerPartsEdit{A::remove,1}).error==Error::busy,"uncommitted take protects destinations");f->action(O::discardTake);}
                else throw std::runtime_error("unknown dynamic arranger case");
                f->action(O::stop);f->render(300);balanced(f->sink);
            }
        }
        std::cout<<"PASS dynamic arranger "<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){arrangerRT=false;std::cerr<<e.what()<<'\n';return 1;}
}
