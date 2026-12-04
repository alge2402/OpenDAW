#pragma once
// Shares the existing SamplerTests.cpp real-time allocation hooks and engine fixture.
namespace multisampleqa
{
struct Mapping
{
    SamplerSettings state;std::vector<engine::PreparedSamplerZone> prepared;
    explicit Mapping(unsigned count=3)
    {
        state.nextZoneId=count+1;
        for(unsigned i=0;i<count;++i){auto a=tone();std::fill(a->samples.begin(),a->samples.end(),.05f*(i+1));auto z=legacySamplerZone(settings(*a,"zone-"+std::to_string(i)+".wav"));z.id=i+1;z.variant=static_cast<int>(i);state.zones.push_back(z);prepared.push_back({z,a});}
    }
    std::unique_ptr<engine::SamplerSynth> synth(){for(std::size_t i=0;i<prepared.size();++i)prepared[i].zone=state.zones[i];return std::make_unique<engine::SamplerSynth>(prepared,state);}
};
inline float level(engine::SamplerSynth& s){std::array<float,2> x{};for(int i=0;i<512;++i)x=s.render();return x[0];}
inline void zones()
{
    Mapping m(2);m.state.zones[0].keyHigh=63;m.state.zones[1].keyLow=64;auto s=m.synth();
    for(int n:{0,63,64,127}){s->silence();s->noteOn(1,1,n,127);check(s->voiceZone(1)==(n<64?1:2),"inclusive key-zone edges");check(std::abs(level(*s)-(n<64?.05f:.10f))<1e-6,"key-zone actual PCM");}
    for(auto& z:m.state.zones)z.keyLow=z.keyHigh=60;s=m.synth();s->noteOn(1,1,59,127);check(!s->activeVoices(),"unmapped note silent");
    auto bad=m.state;bad.zones[0].keyLow=-1;check(!validSampler(bad),"key -1 rejected");bad=m.state;bad.zones[0].keyHigh=128;check(!validSampler(bad),"key 128 rejected");bad=m.state;bad.zones[1].id=1;check(!validSampler(bad),"duplicate zone ID rejected");
}
inline void tuning()
{
    for(unsigned rate:{22050u,44100u,48000u,96000u}){Mapping m(1);auto a=tone(rate,2,rate*2);m.state.zones[0]=legacySamplerZone(settings(*a,"tuned.wav"));m.prepared[0].audio=a;m.state.zones[0].rootKey=72;m.state.zones[0].semitones=12;m.state.zones[0].fineTune=100;auto s=m.synth();s->sampleRate(48000);s->noteOn(1,1,60,127);check(std::abs(frequency(*s)-220*std::exp2(1/12.0))<3,"root semitones cents sample-rate");}
}
inline void velocityLayers()
{
    Mapping m;const int low[]={1,41,91},high[]={40,90,127};for(int i=0;i<3;++i){m.state.zones[i].velocityLow=low[i];m.state.zones[i].velocityHigh=high[i];}
    for(int v:{1,40,41,90,91,127}){auto s=m.synth();s->noteOn(1,1,60,v);const int z=v<=40?1:v<=90?2:3;check(s->voiceZone(1)==static_cast<ObjectId>(z),"velocity-layer boundaries");check(std::abs(level(*s)-.05f*z*v/127)<1e-6,"velocity still scales layer amplitude");}
    auto bad=m.state;bad.zones[0].velocityLow=0;check(!validSampler(bad),"velocity zero not a layer");
}
inline void overlap()
{
    Mapping m;auto s=m.synth();s->noteOn(1,1,60,127);check(s->activeVoices()==3 && std::abs(level(*s)-.3f)<1e-6,"distinct layers sum");
    m.prepared[1].audio=m.prepared[0].audio;s=m.synth();s->noteOn(1,1,60,127);check(s->activeVoices()==2,"identical PCM/playback deduplicated");
    m.state.overlap=SamplerOverlap::exclusive;m.state.zones[2].priority=9;s=m.synth();s->noteOn(1,1,60,127);check(s->activeVoices()==1 && s->voiceZone(1)==3,"exclusive priority");m.state.zones[2].priority=0;s=m.synth();s->noteOn(1,1,60,127);check(s->voiceZone(1)==1,"stable priority tie break");
}
inline void robin(bool reset)
{
    Mapping m;m.state.overlap=SamplerOverlap::roundRobin;for(auto& z:m.state.zones)z.roundRobinGroup=1;auto s=m.synth();
    for(int i=0;i<7;++i){s->noteOn(i+1,1,60,127);check(s->voiceZone(i+1)==static_cast<ObjectId>(i%3+1),"RR cycle with overlapping notes");}
    s->noteOn(20,2,60,127);check(s->voiceZone(20)==1,"RR channel isolation");s->noteOn(21,1,61,127);check(s->voiceZone(21)==1,"RR key isolation");
    if(reset){s->defaults();s->noteOn(30,1,60,127);check(s->voiceZone(30)==1,"defaults RR reset");s->silence();s->noteOn(31,1,60,127);check(s->voiceZone(31)==1,"transport panic RR reset");}
    m.state.zones[2].roundRobinGroup=2;s=m.synth();s->noteOn(1,1,60,127);check(s->activeVoices()==2 && std::abs(level(*s)-.2f)<1e-6,"RR groups layer independently");
    m.state.zones[0].velocityHigh=40;m.state.zones[1].velocityLow=41;s=m.synth();for(int i=1;i<=4;++i){s->noteOn(i,1,60,100);check(s->voiceZone(i)!=1,"RR never selects unmatched velocity");}
}
inline void drums()
{
    Mapping m;m.state.drumkit=true;for(int i=0;i<3;++i){auto& z=m.state.zones[i];z.rootKey=z.keyLow=z.keyHigh=36+i;z.mode=SamplerMode::oneShot;}check(validSampler(m.state),"drum mapping");auto s=m.synth();s->noteOn(1,1,35,127);check(!s->activeVoices(),"adjacent pad silent");
    for(int i=0;i<3;++i){s->noteOn(i+2,1,36+i,127);check(s->voiceZone(i+2)==static_cast<ObjectId>(i+1),"exact drum trigger");s->noteOff(i+2);}check(s->activeVoices()==3,"one-shot survives noteoff");m.state.zones[0].keyHigh=37;check(!validSampler(m.state),"drum cannot span adjacent pads");
}
inline void poly()
{
    Mapping m;m.state.voices=4;auto s=m.synth();s->noteOn(1,1,60,127);s->noteOn(2,1,60,127);check(s->activeVoices()==4,"layers share bounded pool");s->noteOff(1);s->noteOff(2);for(int i=0;i<2000;++i)s->render();check(!s->activeVoices(),"all layers released by note ID");
    s=m.synth();s->noteOn(1,1,60,127);s->noteOn(2,1,60,127);s->noteOn(3,1,60,127);s->noteOff(1);check(s->voiceZone(3)!=0,"old note cannot release stolen voice");m.state.voices=1;s=m.synth();s->noteOn(1,1,60,127);check(s->activeVoices()==1 && s->voiceZone(1)==1,"priority at incoming layer limit");
}
inline void midi()
{
    Mapping m(2);auto s=m.synth();s->noteOn(1,1,60,127);s->noteOn(2,2,60,127);s->midi(MidiEventKind::cc,1,64,127);s->noteOn(1,1,60,0);s->noteOff(2);for(int i=0;i<2000;++i)s->render();check(s->activeVoices()==2,"velocity-zero off plus channel sustain");s->midi(MidiEventKind::cc,2,64,0);check(s->activeVoices()==2,"sustain channel isolation");s->midi(MidiEventKind::cc,1,64,0);for(int i=0;i<2000;++i)s->render();check(!s->activeVoices(),"sustain releases all layers");
}
inline void files(const std::filesystem::path& d)
{
    Fixture f(d);auto s=f.state;auto z=legacySamplerZone(s);s.zones={z,z,z};s.nextZoneId=4;s.zones[1].id=2;s.zones[1].path=(d/"absent.wav").string();s.zones[2].id=3;s.zones[2].path=(d/"broken.wav").string();std::ofstream(d/"broken.wav")<<"broken";f.assign(s);const auto info=f.audio->buildStatus()->samplers[0];check(info.zones.size()==3 && info.zones[0].error.empty() && !info.zones[1].error.empty() && !info.zones[2].error.empty(),"missing/corrupt per-zone diagnostics");f.live(0x90,60,127);f.render(1024);check(f.peak()>.01,"healthy zone audible despite failures");s.zones[1].path=z.path;s.zones[2].enabled=false;f.assign(s);check(f.audio->buildStatus()->samplers[0].error.empty(),"relink and disable repair");
}
inline void processMemory()
{
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS_EX counters{};counters.cb=sizeof(counters);
    if(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),sizeof(counters)))std::cout<<"MULTISAMPLE_PROCESS private_bytes="<<counters.PrivateUsage<<" working_set_bytes="<<counters.WorkingSetSize<<" peak_working_set_bytes="<<counters.PeakWorkingSetSize<<'\n';
#endif
}
inline void memory(const std::filesystem::path& d)
{
    ProjectState p;p.nextId=2;Track t;t.id=1;t.name="Mapped budget";t.instrument.kind=InstrumentKind::sampler;auto& s=t.instrument.sampler;s.nextZoneId=8;engine::AssetCache cache;
    for(int i=0;i<6;++i){auto a=std::make_shared<engine::WaveData>();a->channels=1;a->sampleRate=48000;a->frames=i<4?engine::maxWaveDecodedBytes/4:2;a->samples.assign(static_cast<std::size_t>(a->frames),.01f);auto path=d/("mapped-budget-"+std::to_string(i)+".wav");std::ofstream(path)<<"cache fixture";auto z=legacySamplerZone(settings(*a,path));z.id=i+1;s.zones.push_back(z);cache.entries.emplace(engine::waveResourceKey(z.path),engine::AssetCache::Entry{std::filesystem::last_write_time(path),std::filesystem::file_size(path),a});}
    s.zones[5].path=s.zones[0].path;s.zones[5].frames=s.zones[0].frames;s.zones[5].loopEnd=s.zones[0].loopEnd;auto invalid=s.zones[0];invalid.id=7;invalid.frames-=2;invalid.loopEnd=invalid.frames;s.zones.insert(s.zones.begin()+5,invalid);p.tracks.push_back(t);auto result=engine::buildRenderGraph(p,1,cache);check(result.graph!=nullptr,"mapped memory graph");const auto& info=result.graph->samplers[0];check(info.decodedBytes==engine::maxGraphDecodedBytes,"256 MiB unique mapped PCM budget");check(!info.zones[4].error.empty() && !info.zones[5].error.empty() && info.zones[6].error.empty(),"overbudget zone silent, shared PCM admitted");std::cout<<"MULTISAMPLE_MEMORY admitted_pcm_bytes="<<info.decodedBytes<<" cap="<<engine::maxGraphDecodedBytes<<" duplicate_counted_once=1\n";processMemory();
}
inline void commands(const std::filesystem::path& d)
{
    Fixture f(d);auto z=legacySamplerZone(f.state);z.id=0;const auto added=f.command(SessionTransaction{{AddSamplerZone{f.track,z}}});auto s=f.api.tracks().items[0].instrument.sampler;check(s.zones.size()==2 && added!=s.zones[0].id,"legacy conversion and stable allocated ID");z=s.zones[1];z.velocityLow=41;z.roundRobinGroup=2;z.variant=3;f.command(SessionTransaction{{UpdateSamplerZone{f.track,z},SetSamplerMapping{f.track,true,SamplerOverlap::roundRobin}}});f.ready();s=f.api.tracks().items[0].instrument.sampler;check(s.drumkit && s.zones[1].keyLow==s.zones[1].keyHigh,"typed mapping command");
    const auto duplicate=f.command(SessionTransaction{{DuplicateSamplerZone{f.track,added}}});check(duplicate!=added && !f.api.tracks().items[0].instrument.sampler.zones.back().enabled,"disabled stable duplicate");f.command(Undo{});check(f.api.tracks().items[0].instrument.sampler==s,"mapping Undo");f.command(Redo{});check(f.api.tracks().items[0].instrument.sampler.zones.back().id==duplicate,"mapping Redo preserves ID");const auto revision=f.api.snapshot().revision;z.keyLow=127;z.keyHigh=0;check(!f.api.execute(SessionTransaction{{UpdateSamplerZone{f.track,z}}}).ok() && f.api.snapshot().revision==revision,"invalid edit atomically rejected");
    f.command(SessionTransaction{{RemoveSamplerZone{f.track,duplicate},RemoveSamplerZone{f.track,added},RemoveSamplerZone{f.track,s.zones[0].id}}});f.ready();f.live(0x90,60,127);f.render(4000);check(f.peak()<1e-6,"remove all does not resurrect legacy WAV");
}
inline void storage(const std::filesystem::path& d)
{
    Fixture f(d);auto z=legacySamplerZone(f.state);z.id=0;f.command(SessionTransaction{{AddSamplerZone{f.track,z},SetSamplerMapping{f.track,true,SamplerOverlap::roundRobin}}});auto extended=f.api.tracks().items[0].instrument.sampler.zones.back();extended.rootKey=extended.keyLow=extended.keyHigh=72;extended.semitones=-3;extended.fineTune=23.5;extended.pan=-.35;extended.gain=.45;extended.mode=SamplerMode::oneShot;extended.velocityLow=42;extended.velocityHigh=119;extended.roundRobinGroup=2;extended.variant=7;extended.priority=9;extended.enabled=false;extended.loadSerial=4;f.command(SessionTransaction{{UpdateSamplerZone{f.track,extended}}});const auto saved=f.api.tracks().items[0].instrument;f.command(SaveProject{d/"mapping.opendaw"});ProjectState p;check(readProjectFile(d/"mapping.opendaw",p).ok() && p.tracks[0].instrument==saved,"mapping project roundtrip");std::ifstream in(d/"mapping.opendaw");std::string header;std::getline(in,header);check(header=="OPENDAW_PROJECT 12","mapping uses 12");f.assign(f.state);f.command(SaveProject{d/"legacy.opendaw"});std::ifstream old(d/"legacy.opendaw");std::getline(old,header);check(header=="OPENDAW_PROJECT 11","phase A still writes 11");check(readProjectFile(d/"legacy.opendaw",p).ok() && p.tracks[0].instrument.sampler.zones.empty(),"legacy references retained");
    std::ifstream bytes(d/"mapping.opendaw");std::string text((std::istreambuf_iterator<char>(bytes)),{});text.replace(text.find("MAPPING "),7,"BROKEN ");std::ofstream(d/"invalid.opendaw")<<text;check(!readProjectFile(d/"invalid.opendaw",p).ok(),"invalid mapping rejected");
}
inline void transpose(const std::filesystem::path& d)
{
    Fixture f(d);auto s=f.state;auto z=legacySamplerZone(s);z.keyLow=z.keyHigh=z.rootKey=72;s.zones={z};s.nextZoneId=2;s.drumkit=true;f.assign(s);f.command(SetTrackMidiTranspose{f.track,12});f.ready();f.live(0x90,60,127);f.render(1024);check(f.peak()>.01,"track transpose selects pad once");f.live(0x80,60,0);f.render(2000);check(f.peak()<1e-6,"transposed noteoff");
}
inline void recording(const std::filesystem::path& d)
{
    Fixture f(d);auto s=f.state;auto z=legacySamplerZone(s);z.keyLow=60;z.keyHigh=80;s.zones={z};s.nextZoneId=2;f.assign(s);f.command(SetTrackMidiTranspose{f.track,12});f.ready();f.api.setMidiInputRoute(f.track,true);f.command(SetRecordArm{f.track,1});f.command(Record{});f.render(256);f.live(0x90,60,101);f.live(0x90,64,80);f.render(10000);f.live(0xb0,64,127);f.live(0x80,60,0);f.live(0x80,64,0);f.render(2000);check(f.peak()>.001,"mapped recording monitor sustain");f.live(0xb0,64,0);f.render(1500);const auto clip=f.command(Stop{});f.ready();const auto notes=f.api.notes(clip).items;check(notes.size()==2 && notes[0].pitch==60 && notes[0].velocity==101 && notes[1].pitch==64,"mapped recorded Piano Roll notes remain raw");check(f.api.midiEvents(clip).items.size()>=2,"mapped sustain recorded");f.command(Seek{0});f.command(Play{});f.render(3000);check(f.peak()>.001,"mapped recorded replay");std::array<engine::MidiRecord,1024> events{};const auto count=f.audio->drainMidi(events);check(std::any_of(events.begin(),events.begin()+count,[](const auto& e){return e.on && e.pitch==72;}),"mapped recording transpose once");f.command(Stop{});f.render(4000);check(f.peak()<1e-6,"mapped playback stop");
}
inline void workflows(const std::filesystem::path& d)
{
    auto a=tone();wave(d/"zones.wav",*a);ProjectState p;p.nextId=20;Track t;t.id=1;t.name="Mapped session";t.instrument.kind=InstrumentKind::sampler;auto z=legacySamplerZone(settings(*a,d/"zones.wav"));z.keyLow=z.keyHigh=60;t.instrument.sampler.zones={z};t.instrument.sampler.nextZoneId=2;p.tracks.push_back(t);Pattern pattern;pattern.id=2;pattern.name="Mapped pattern";PatternLane lane;lane.trackId=1;lane.sequence.id=3;MidiNote n;n.id=4;n.pitch=60;n.velocity=100;n.lengthTicks=240;lane.sequence.notes.push_back(n);pattern.lanes.push_back(lane);p.patterns.push_back(pattern);p.scenes.push_back({5,"Scene",{{6,1,2}}});p.launchQuantization=LaunchQuantization::immediate;check(validProject(p),"mapped session model");auto audio=std::make_unique<engine::AudioEngine>();audio->prepare(48000);audio->submitProject(std::make_shared<ProjectState>(p),1);check(audio->waitForGraph(1),"mapped pattern graph");std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);audio->launch(engine::LaunchAction::clip,6,1,LaunchQuantization::immediate);audio->setPlaying(true);bool heard=false;for(int i=0;i<25;++i){audio->render(l.data(),r.data(),256);for(auto x:l)heard|=std::abs(x)>.001;}check(heard,"mapped session routes through existing engine");audio->setPlaying(false);for(int i=0;i<20;++i)audio->render(l.data(),r.data(),256);check(std::all_of(l.begin(),l.end(),[](float x){return std::abs(x)<1e-6;}),"mapped session stop");
}
inline void budget(const std::filesystem::path& d)
{
    Fixture f(d);auto s=f.state;s.voices=64;s.overlap=SamplerOverlap::roundRobin;
    std::vector<engine::PreparedSamplerZone> prepared;
    for(unsigned i=0;i<maxSamplerZones;++i)
    {
        auto a=tone(48000,1,4096);const auto path=d/("rt-zone-"+std::to_string(i)+".wav");wave(path,*a);auto z=legacySamplerZone(settings(*a,path));z.id=i+1;z.roundRobinGroup=static_cast<int>(i/4)+1;z.variant=i%4;z.loop=true;s.zones.push_back(z);prepared.push_back({z,a});
    }
    s.nextZoneId=maxSamplerZones+1;
    auto probe=std::make_unique<engine::SamplerSynth>(prepared,s);allocations=0;frees=0;realtime=true;probe->noteOn(1,1,60,40);probe->noteOn(2,1,60,40);realtime=false;
    check(probe->activeVoices()==64 && !allocations && !frees,"64 distinct zone voices, allocation-free layered note dispatch");probe.reset();prepared.clear();
    f.assign(s);f.live(0x90,60,40);check(f.audio->sendLiveMidi(f.track,0x90,60,40,0),"independent second live source");
    const auto attackStart=std::chrono::steady_clock::now();f.render();const auto attackUs=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-attackStart).count();f.render(1024);std::array<double,400> times{};allocations=0;frees=0;
    for(auto& us:times){const auto start=std::chrono::steady_clock::now();f.render();us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();}check(!allocations && !frees,"multisample zero RT allocations/frees");std::sort(times.begin(),times.end());const auto misses=std::count_if(times.begin(),times.end(),[](double x){return x>256e6/48000;});
    std::ofstream(d/"realtime.txt")<<"zones=128 voices=64 distinct_active_resources=64 attack_callback_us="<<attackUs<<" p99_us="<<times[396]<<" max_us="<<times.back()<<" deadline_us="<<256e6/48000<<" misses="<<misses<<" allocations="<<allocations<<" frees="<<frees<<" decoded_pcm_bytes="<<f.audio->buildStatus()->samplers[0].decodedBytes<<'\n';std::cout<<"MULTISAMPLE_RT zones=128 voices=64 distinct_active_resources=64 attack_callback_us="<<attackUs<<" p99_us="<<times[396]<<" max_us="<<times.back()<<" budget_misses="<<misses<<" allocations="<<allocations<<" frees="<<frees<<'\n';processMemory();check(times[396]<256e6/48000,"multisample p99 budget");
}
inline void transportReset(const std::filesystem::path& d)
{
    Fixture f(d);auto s=f.state;s.overlap=SamplerOverlap::roundRobin;s.nextZoneId=3;
    for(int i=0;i<2;++i){auto a=tone();std::fill(a->samples.begin(),a->samples.end(),.05f*(i+1));const auto path=d/("reset-"+std::to_string(i)+".wav");wave(path,*a);auto z=legacySamplerZone(settings(*a,path));z.id=i+1;z.roundRobinGroup=1;z.variant=i;s.zones.push_back(z);}f.assign(s);
    const auto clip=f.command(AddMidiClip{f.track,{1,1,0},960,"RR reset"});f.command(CreateNotes{clip,{{60,0,960,127,1}}});f.ready();f.command(Play{});f.render(1024);const auto first=f.peak();check(first>.001,"RR initial transport audio");
    f.command(Stop{});f.render(2000);f.live(0x90,60,127);f.render(512);f.live(0x80,60,0);f.render(1500);f.command(Play{});f.render(1024);check(std::abs(f.peak()-first)<1e-5,"Play restarts RR after live notes advanced it");
}
inline void run(const std::string& c,const std::filesystem::path& d)
{
    if(c=="zones")zones();else if(c=="tuning")tuning();else if(c=="velocity")velocityLayers();else if(c=="overlap")overlap();else if(c=="round_robin" || c=="reset"){robin(c=="reset");if(c=="reset")transportReset(d);}else if(c=="drums")drums();else if(c=="polyphony")poly();else if(c=="midi")midi();else if(c=="missing")files(d);else if(c=="memory")memory(d);else if(c=="commands")commands(d);else if(c=="storage")storage(d);else if(c=="transpose")transpose(d);else if(c=="recording")recording(d);else if(c=="workflows")workflows(d);else if(c=="realtime")budget(d);else throw std::runtime_error("unknown multisample case");
}
}
