// Included after HostFixture in MidiPitchIntegrationTests.cpp (Windows QA).
struct ArrangerWireEvent
{
    ObjectId track{},id{};std::uint64_t frame{};int status{},pitch{},velocity{};
};
struct ArrangerWire:engine::MidiSink
{
    std::array<ArrangerWireEvent,8192> events{};std::size_t count{};bool overflow{};
    void processMidi(const engine::MidiOutput& e) noexcept override
    {
        if(e.data.size()!=2 || ((e.status&0xf0)!=0x90 && (e.status&0xf0)!=0x80))return;
        if(count==events.size()){overflow=true;return;}
        events[count++]={e.trackId,e.id,e.sampleFrame,e.status,e.data[0],e.data[1]};
    }
};
std::vector<arrangerqa::Event> readArrangerTrace(HostFixture& f,ObjectId slot,const std::filesystem::path& path)
{
    std::vector<std::uint8_t> state;check(f.host->capturePresetState(slot,state).ok(),"Capture actual processor trace off audio thread");
    const auto xml=juce::AudioProcessor::getXmlFromBinary(state.data(),int(state.size()));
    check(xml&&xml->getChildByName("IComponent"),"JUCE VST3 component state envelope");
    juce::MemoryBlock component;check(component.fromBase64Encoding(xml->getChildByName("IComponent")->getAllSubText()),"Decode native component state");
    const auto* bytes=static_cast<const std::uint8_t*>(component.getData());state.assign(bytes,bytes+component.getSize());
    const auto magic=std::search(state.begin(),state.end(),arrangerqa::traceMagic.begin(),arrangerqa::traceMagic.end());
    check(magic!=state.end(),"Actual VST3 processor supplied opt-in trace");
    const auto begin=std::size_t(magic-state.begin())+arrangerqa::traceMagic.size();
    juce::MemoryInputStream in(state.data()+begin,state.size()-begin,false);const auto count=in.readInt(),overflow=in.readInt();
    check(count>=0&&count<=8192&&!overflow&&in.getNumBytesRemaining()>=count*32,"Complete bounded native trace");
    std::vector<arrangerqa::Event> result;std::ofstream out(path);out<<"frame,offset,block_size,status,pitch,velocity,accepted\n";
    for(int i=0;i<count;++i){arrangerqa::Event e;e.frame=std::uint64_t(in.readInt64());e.offset=in.readInt();e.blockSize=in.readInt();e.status=in.readInt();e.first=in.readInt();e.second=in.readInt();e.accepted=in.readInt();result.push_back(e);out<<e.frame<<','<<e.offset<<','<<e.blockSize<<','<<e.status<<','<<e.first<<','<<e.second<<','<<e.accepted<<'\n';}
    return result;
}
void installedArrangerCases(HostFixture& f,const PluginDescription& description,const std::filesystem::path& directory)
{
    using O=engine::ArrangerOperation;
    const auto styles=f.commands.arrangerStyles();const auto pop=std::find_if(styles.begin(),styles.end(),[](const auto& s){return s.id=="pop";});check(pop!=styles.end(),"Installed VSTi style");f.command(LoadArrangerStyle{pop->path});f.command(SetTempo{400});auto config=f.commands.arrangerSettings();for(int i=0;i<5;++i)config.parts[i].enabled=i==2;f.command(ArrangerEdit{config});
    const auto slot=f.command(PluginTransaction{{LoadPlugin{config.parts[2].trackId,0,true,description}}});f.ready();
    std::array<float,256> l{},r{};double energy=0;std::uint64_t frames=0;
    auto render=[&](int n=256){f.audio->render(l.data(),r.data(),n);frames+=unsigned(n);for(int i=0;i<n;++i){check(std::isfinite(l[i]),"Installed VSTi finite PCM");energy+=double(l[i])*l[i];}};
    auto until=[&](double tick){int budget=0;while(f.audio->telemetry().positionTicks<tick&&budget++<20000)render();check(budget<20000,"Installed VSTi clock");render();};
    render(37);for(int n:{48,52,55})check(f.audio->sendLiveMidi(0,0x90,n,100,1),"Installed VSTi chord");f.command(ArrangerAction{O::start});render();
    std::ofstream report(directory/"installed-results.txt");report<<"plugin="<<description.name<<"\npath="<<description.path<<"\npreset=editorless initial plugin state; browser preset name not inferred\nstyle=Pop\npart=Chord 1\nmidi_channel=3\nmapping=pitched MIDI; no GM drum claim\nprocessor_internal_trace=not available for external plugin\nphysical_keyboard_test=OPEN\nhuman_listening_test=OPEN\n";
    double origin=0;
    for(int section:{1,2,3,4,0,5,6,7})
    {
        if(section!=1){origin=(std::floor(f.audio->telemetry().positionTicks/3840)+1)*3840;if(section>=2&&section<=4){config.variation=section-1;f.command(ArrangerEdit{config});f.ready();}else f.command(ArrangerAction{section==0?O::intro:section==5?O::fill:section==6?O::breakSection:O::ending});}
        const auto before=energy;until(origin+100);check(int(f.commands.arrangerStatus().section)==section,"Installed VSTi section acknowledged by scheduler");until(origin+3800);
        int ons=0,expected=0;for(const auto& e:config.style.sections[section].events)expected+=e.part==2;
        for(std::size_t i=0;i<f.capture.count;++i){const auto& e=f.capture.data[i];if(f.capture.tracks[i]==config.parts[2].trackId&&(e[0]&0xf0)==0x90&&e[2]&&f.capture.frames[i]>=37+std::uint64_t(std::llround(origin*7.5))&&f.capture.frames[i]<37+std::uint64_t(std::llround((origin+3840)*7.5))){check((e[0]&15)==2,"Installed VSTi channel three");++ons;}}
        check(ons==expected,"Installed VSTi scheduled pattern count");if(expected)check(energy>before+1e-8,"Installed VSTi section generates real PCM");report<<"section="<<section<<" note_ons="<<ons<<" energy="<<energy-before<<'\n';
    }
    until(origin+3940);check(!f.commands.arrangerStatus().running,"Installed VSTi Ending completes");f.command(ArrangerAction{O::stop});for(int i=0;i<100;++i)render();
    std::map<ObjectId,int> active;std::ofstream events(directory/"installed-scheduler-events.csv");events<<"id,frame,status,pitch,velocity\n";
    for(std::size_t i=0;i<f.capture.count;++i){const auto& e=f.capture.data[i];if(f.capture.tracks[i]!=config.parts[2].trackId||((e[0]&0xf0)!=0x90&&(e[0]&0xf0)!=0x80))continue;const bool on=(e[0]&0xf0)==0x90&&e[2];if(on){check(!active.contains(f.capture.ids[i]),"Installed VSTi no duplicated note identity");active[f.capture.ids[i]]=e[1];}else {check(active.contains(f.capture.ids[i])&&active[f.capture.ids[i]]==e[1],"Installed VSTi matching Note-Off");active.erase(f.capture.ids[i]);}events<<f.capture.ids[i]<<','<<f.capture.frames[i]<<','<<e[0]<<','<<e[1]<<','<<e[2]<<'\n';}
    check(active.empty(),"Installed VSTi no outstanding scheduled notes");for(const auto& status:f.host->statuses())if(status.slot==slot){report<<"host_skipped="<<status.skipped<<" dropped_midi="<<status.droppedMidi<<'\n';std::cout<<"installed_host_skipped="<<status.skipped<<" dropped_midi="<<status.droppedMidi<<'\n';check(status.loaded&&!status.skipped,"Installed VSTi has no skipped process calls; aggregate droppedMidi also includes unsupported CC and plugin output");}
    std::cout<<"PASS installed arranger "<<description.name<<" all eight sections; human listening remains OPEN\n";
}
void arrangerVst3Cases(HostFixture& f,const PluginDescription& description,const std::string& mode,const std::filesystem::path& directory)
{
    if(mode=="installed"){installedArrangerCases(f,description,directory);return;}
    using O=engine::ArrangerOperation;
    const auto styles=f.commands.arrangerStyles();const auto pop=std::find_if(styles.begin(),styles.end(),[](const auto& s){return s.id=="pop";});check(pop!=styles.end(),"Original Pop style available");
    f.command(LoadArrangerStyle{pop->path});f.command(SetTempo{400});auto config=f.commands.arrangerSettings();
    const bool edited=mode.starts_with("editor_");if(edited){config.style=model::editableStyle(config.style);config.style.parts[0].drumMap[38]=40;std::uint64_t id=1;for(const auto& section:config.style.sections)for(const auto& e:section.events)id=std::max(id,e.id+1);for(auto& section:config.style.sections){section.parts[0].velocityPercent=80;section.events.push_back({4,480,240,4,0,60,0,id++});section.events.push_back({4,960,240,5,0,71,1,id++});std::stable_sort(section.events.begin(),section.events.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});}}
    const bool shadowed=mode.starts_with("shadowed_");
    int section=1;if(mode=="main_b")section=2;else if(mode=="main_c")section=3;else if(mode=="main_d")section=4;else if(mode=="intro")section=0;else if(mode=="fill"||mode=="boundaries"||mode=="channels"||mode=="tempo"||mode=="drums"||mode=="compare"||mode=="swap"||shadowed)section=5;else if(mode=="break")section=6;else if(mode=="ending")section=7;
    if(mode=="shadowed_intro")section=0;else if(mode=="shadowed_break")section=6;else if(mode=="shadowed_ending")section=7;
    if(edited)section=mode=="editor_intro"?0:mode=="editor_main_b"?2:mode=="editor_main_c"?3:mode=="editor_main_d"?4:mode=="editor_ending"?7:mode=="editor_break"?6:5;
    if(mode=="instrument_switch")section=5;
    if(section>=1&&section<=4)config.variation=section-1;
    if(mode=="realtime")for(int i=0;i<5;++i)config.parts[i].enabled=i==2;
    if(mode=="drums")for(auto& s:config.style.sections)for(auto& e:s.events)if(e.part==0)e.degree=e.degree==38?40:e.degree==36?35:e.degree;
    f.command(ArrangerEdit{config});
    // A held note must be cut at the section boundary, including when its
    // pitch is immediately retriggered in the following pattern.
    if(mode=="boundaries"){config.style.sections[1].events.push_back({4,3800,40,0,0,80});f.command(ArrangerEdit{config});}
    const auto shadowPath=directory/(mode=="shadowed_sampler"?"shadowed.wav":"shadowed.sf2");
    if(mode=="shadowed_sampler"){auto data=samplerqa::tone();samplerqa::wave(shadowPath,*data);InstrumentState instrument;instrument.kind=InstrumentKind::sampler;instrument.sampler=samplerqa::settings(*data,shadowPath);for(int i=0;i<5;++i)f.command(SessionTransaction{{AssignInstrument{config.parts[i].trackId,instrument}}});}
    else if(shadowed){sfFixtures::write(shadowPath,sfFixtures::font(false,{}));const auto font=f.command(SessionTransaction{{LoadSoundFont{shadowPath,"Inactive base instrument"}}});for(int i=0;i<5;++i)f.command(SessionTransaction{{AssignInstrument{config.parts[i].trackId,{InstrumentKind::soundFont,font,config.style.parts[i].bank,config.style.parts[i].program}}}});}
    if(mode=="instrument_switch"){sfFixtures::write(shadowPath,sfFixtures::font(false,{}));const auto font=f.command(SessionTransaction{{LoadSoundFont{shadowPath,"Switch comparison"}}});f.command(SessionTransaction{{AssignInstrument{config.parts[2].trackId,{InstrumentKind::soundFont,font,0,0}}}});}
    std::array<ObjectId,5> slots{};for(int i=0;i<5;++i)if(config.parts[i].enabled)slots[i]=f.command(PluginTransaction{{LoadPlugin{config.parts[i].trackId,0,true,description}}});f.ready();
    if(mode=="unavailable_plugin"){f.commands.setPluginController(nullptr);const auto rejected=f.commands.execute(ArrangerAction{O::start});f.commands.setPluginController(f.host.get());check(rejected.error==Error::pluginUnavailable,"Unavailable VSTi is rejected, never validated using base instrument");return;}
    auto wire=std::make_unique<ArrangerWire>();
    std::array<float,256> l{},r{};double energy=0,maximum=0;std::vector<float> filteredAudio;std::uint64_t renderedFrames=0,oldSwitchFrame=0,newBirthFrame=0;std::vector<arrangerqa::Event> oldTrace;
    if(mode=="channels")filteredAudio.reserve(100000);
    auto render=[&](int frames=256){const auto start=std::chrono::steady_clock::now();f.audio->render(l.data(),r.data(),frames);maximum=std::max(maximum,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());renderedFrames+=unsigned(frames);for(int i=0;i<frames;++i){check(std::isfinite(l[i])&&std::isfinite(r[i]),"Finite native audio");energy+=double(l[i])*l[i];}if(mode=="channels")filteredAudio.insert(filteredAudio.end(),l.begin(),l.begin()+frames);};
    auto until=[&](double tick){int budget=0;while(f.audio->telemetry().positionTicks<tick&&budget++<20000)render();check(budget<20000,"Arranger follows shared clock");render();};
    render(37); // Deliberately misalign callback and 32-frame native quantum.
    for(int n:{48,52,55})check(f.audio->sendLiveMidi(0,0x90,n,100,1),"Chord input");
    f.command(ArrangerAction{O::start});render();
    double origin=0;
    if(section==0||section>=5)
    {
        until(500);
        if(shadowed){std::filesystem::rename(shadowPath,directory/("shadowed-moved-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+shadowPath.extension().string()));f.command(SetTempo{399});f.ready();render();const auto build=f.audio->buildStatus();check(mode=="shadowed_sampler"?std::any_of(build->samplers.begin(),build->samplers.end(),[](const auto& s){return !s.error.empty();}):std::any_of(build->fonts.begin(),build->fonts.end(),[](const auto& font){return !font.error.empty();}),"Inactive base instrument is unavailable while VSTi stays loaded");}
        const auto action=f.commands.execute(ArrangerAction{section==0?O::intro:section==5?O::fill:section==6?O::breakSection:O::ending});
        if(!action.ok()){std::ofstream failure(directory/"reproduction.txt");failure<<"operation="<<section<<"\nresult="<<errorMessage(action.error)<<"\nrunning="<<f.commands.arrangerStatus().running<<"\nsection="<<int(f.commands.arrangerStatus().section)<<"\npending="<<f.commands.arrangerStatus().pending<<"\n";double continued=0;for(int i=0;i<20;++i){render();for(float x:l)continued+=double(x)*x;}failure<<"continued_pcm_energy="<<continued<<'\n';for(int i=0;i<5;++i){const auto trace=readArrangerTrace(f,slots[i],directory/("before-processor-part-"+std::to_string(i)+".csv"));failure<<"part_"<<i<<"_processor_events="<<trace.size()<<'\n';}std::ofstream before(directory/"before-scheduler-events.csv");for(std::size_t i=0;i<f.capture.count;++i){const auto& e=f.capture.data[i];if((e[0]&0xf0)==0x80||(e[0]&0xf0)==0x90)before<<f.capture.tracks[i]<<','<<f.capture.frames[i]<<','<<e[0]<<','<<e[1]<<','<<e[2]<<'\n';}}
        check(action.ok(),errorMessage(action.error));render();
        check(f.commands.arrangerStatus().pending==section,"State machine acknowledges requested section");
        check(int(f.commands.arrangerStatus().section)==1,"Main continues before quantized transition");
        origin=3840;
    }
    until(origin+100);check(int(f.commands.arrangerStatus().section)==section,"Scheduler enters requested section");
    if(mode=="tempo"){until(origin+500);f.command(SetTempo{200});f.ready();render();check(int(f.commands.arrangerStatus().section)==section,"Tempo edit retains current section");}
    if(mode=="swap"){until(origin+500);f.command(SetTrackMidiTranspose{config.parts[2].trackId,12});f.ready();render();check(int(f.commands.arrangerStatus().section)==section,"Instrument routing edit retains Fill");}
    if(mode=="instrument_switch")
    {
        until(origin+500);oldSwitchFrame=renderedFrames;const auto oldSlot=slots[2];f.command(PluginTransaction{{RemovePlugin{oldSlot}}});
        // Reuse existing native instances without dispatching the host disposal
        // timer, so the OLD processor can report its actual boundary Note-Offs.
        check(f.audio->waitForGraph(f.commands.snapshot().revision),"SoundFont handoff graph");render(0);for(int i=0;i<12;++i)render();
        oldTrace=readArrangerTrace(f,oldSlot,directory/"old-processor-part-2.csv");
        check(int(f.commands.arrangerStatus().section)==section,"VSTi to SoundFont preserves Fill");
        slots[2]=f.command(PluginTransaction{{LoadPlugin{config.parts[2].trackId,0,true,description}}});f.ready();newBirthFrame=renderedFrames;render();
        check(int(f.commands.arrangerStatus().section)==section,"SoundFont to VSTi preserves Fill");
    }
    until(origin+3840-32);
    check(energy>1e-8,"Actual native processors produce nonzero PCM");
    until(origin+3840+100);
    if(section==7)check(!f.commands.arrangerStatus().running,"Ending stops accompaniment");else check(int(f.commands.arrangerStatus().section)==config.variation+1,"One-shot returns to selected main");
    f.command(ArrangerAction{O::stop});render();for(int i=0;i<12;++i)render();
    check(std::all_of(l.begin(),l.end(),[](float x){return std::abs(x)<1e-6f;}),"No hanging native notes after Stop");
    check(f.capture.count<f.capture.data.size(),"Complete sink trace");
    for(std::size_t i=0;i<f.capture.count;++i){const auto& e=f.capture.data[i];if((e[0]&0xf0)!=0x80&&(e[0]&0xf0)!=0x90)continue;wire->events[wire->count++]={f.capture.tracks[i],f.capture.ids[i],f.capture.frames[i],e[0],e[1],e[2]};}
    check(!wire->overflow,"No lost pre-instrument events");
    std::ofstream before(directory/"scheduler-events.csv");before<<"part,track,id,frame,status,pitch,velocity\n";
    unsigned nonzeroOffsets=0,total=0;std::array<int,5> counts{};
    for(int part=0;part<5;++part)
    {
        auto trace=slots[part]?readArrangerTrace(f,slots[part],directory/("processor-part-"+std::to_string(part)+".csv")):std::vector<arrangerqa::Event>{};
        if(mode=="instrument_switch"&&part==2){for(auto& e:trace)e.frame+=newBirthFrame;trace.insert(trace.begin(),oldTrace.begin(),oldTrace.end());}
        std::vector<ArrangerWireEvent> expected;
        std::map<ObjectId,ArrangerWireEvent> active;
        for(std::size_t i=0;i<wire->count;++i){const auto& e=wire->events[i];if(e.track!=config.parts[part].trackId)continue;expected.push_back(e);before<<part<<','<<e.track<<','<<e.id<<','<<e.frame<<','<<e.status<<','<<e.pitch<<','<<e.velocity<<'\n';
            if((e.status&0xf0)==0x90&&e.velocity){check(!active.contains(e.id),"No duplicate note identity");active[e.id]=e;++counts[part];}else {const auto held=active.find(e.id);check(held!=active.end()&&held->second.pitch==e.pitch&&(held->second.status&15)==(e.status&15),"Note-Off retains pitch and channel");active.erase(held);}}
        check(active.empty(),"Every generated note has matching Note-Off");
        if(mode=="instrument_switch"&&part==2)std::erase_if(expected,[&](const auto& e){const bool on=(e.status&0xf0)==0x90&&e.velocity;return !((e.frame<oldSwitchFrame||(e.frame==oldSwitchFrame&&!on))||(e.frame>newBirthFrame||(e.frame==newBirthFrame&&on)));});
        if(trace.size()!=expected.size())std::cerr<<"part="<<part<<" scheduler="<<expected.size()<<" processor="<<trace.size()<<'\n';
        check(trace.size()==expected.size(),"Native processor receives every event exactly once");
        for(std::size_t i=0;i<trace.size();++i){const auto& a=trace[i];const auto& b=expected[i];check(a.status==b.status&&a.first==b.pitch&&a.second==b.velocity,"VST3 event channel, pitch, velocity preserved");check(a.frame==b.frame,"Sample-exact delivery into native processBlock");check(a.offset>=0&&a.offset<a.blockSize,"Valid native sampleoffset");nonzeroOffsets+=a.offset!=0;
            if(mode=="channels")check(a.accepted==((a.status&15)==2),"Native channel filter is independent of scheduler section");else check(a.accepted,"Omni native instrument accepts all part channels");}
        total+=unsigned(trace.size());
    }
    if(mode!="tempo"&&mode!="swap"&&mode!="instrument_switch"&&!shadowed)
    {
        for(int part=0;part<5;++part){int heard=0,wanted=0;for(const auto& e:config.style.sections[section].events)wanted+=e.part==part&&config.parts[part].enabled;
            for(std::size_t i=0;i<wire->count;++i){const auto& e=wire->events[i];if(e.track==config.parts[part].trackId&&(e.status&0xf0)==0x90&&e.velocity&&e.frame>=37+std::uint64_t(std::llround(origin*7.5))&&e.frame<37+std::uint64_t(std::llround((origin+3840)*7.5)))++heard;}
            check(heard==wanted,"Requested pattern event count per part matches style, not previous Main");}
    }
    if(mode=="compare"||mode=="editor_compare")
    {
        auto sf=std::make_unique<HostFixture>(directory/"sf");sf->command(LoadArrangerStyle{pop->path});sf->command(SetTempo{400});auto sfConfig=sf->commands.arrangerSettings();if(edited){sfConfig.style=config.style;sf->command(ArrangerEdit{sfConfig});}
        const auto fontPath=directory/"comparison.sf2";sfFixtures::write(fontPath,sfFixtures::font(false,{}));const auto font=sf->command(SessionTransaction{{LoadSoundFont{fontPath,"Trace comparison"}}});
        for(int i=0;i<5;++i)sf->command(SessionTransaction{{AssignInstrument{sfConfig.parts[i].trackId,{InstrumentKind::soundFont,font,config.style.parts[i].bank,config.style.parts[i].program}}}});sf->ready();
        auto sfRender=[&](int frames=256){sf->audio->render(l.data(),r.data(),frames);};auto sfUntil=[&](double tick){int budget=0;while(sf->audio->telemetry().positionTicks<tick&&budget++<20000)sfRender();check(budget<20000,"SoundFont comparison clock");sfRender();};
        sfRender(37);for(int n:{48,52,55})check(sf->audio->sendLiveMidi(0,0x90,n,100,1),"SF comparison chord");sf->command(ArrangerAction{O::start});sfRender();sfUntil(500);sf->command(ArrangerAction{O::fill});sfRender();sfUntil(3940);sfUntil(7648);sfUntil(7780);sf->command(ArrangerAction{O::stop});sfRender();
        std::size_t compared=0;std::ofstream sfOut(directory/"soundfont-events.csv");sfOut<<"track,id,frame,status,pitch,velocity\n";
        for(std::size_t i=0;i<sf->capture.count;++i){const auto& e=sf->capture.data[i];if((e[0]&0xf0)!=0x80&&(e[0]&0xf0)!=0x90)continue;check(compared<wire->count,"SF has no extra events");const auto& v=wire->events[compared++];check(v.frame==sf->capture.frames[i]&&v.id==sf->capture.ids[i]&&v.track==sf->capture.tracks[i]&&v.status==e[0]&&v.pitch==e[1]&&v.velocity==e[2],"SoundFont and VSTi event sequences identical including sampleframe");sfOut<<sf->capture.tracks[i]<<','<<sf->capture.ids[i]<<','<<sf->capture.frames[i]<<','<<e[0]<<','<<e[1]<<','<<e[2]<<'\n';}
        check(compared==wire->count,"SF/VST comparison covers all notes");
    }
    check(total>0&&nonzeroOffsets>0,"Trace includes actual nonzero native sampleoffsets");
    if(mode=="channels")
    {
        check(filteredAudio.size()>37+57600,"Two complete filtered native bars captured");
        check(std::equal(filteredAudio.begin()+37,filteredAudio.begin()+37+28800,filteredAudio.begin()+37+28800),"Measured reproduction: channel-3-only output stays bit-identical although scheduler switches to Fill");
    }
    if(mode=="realtime")check(maximum<256000.0/48000,"VSTi callback deadline");
    std::ofstream report(directory/"results.txt");report<<"plugin="<<description.name<<"\nmode="<<mode<<"\nsection="<<section<<"\nprocessor_events="<<total<<"\nnonzero_offsets="<<nonzeroOffsets<<"\nenergy="<<energy<<"\nmax_callback_ms="<<maximum<<"\nphysical_keyboard_test=OPEN\nhuman_listening_test=OPEN\n";
    for(int i=0;i<5;++i)report<<"part_"<<i<<"_note_ons="<<counts[i]<<'\n';
    std::cout<<"PASS native arranger "<<mode<<" events="<<total<<" nonzero_offsets="<<nonzeroOffsets<<" max_callback_ms="<<maximum<<'\n';
}
