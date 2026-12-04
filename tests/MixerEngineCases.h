// Included inside AudioEngineTests' test namespace to share fixtures/RT instrumentation.
void mixerAutomationRendering(const std::filesystem::path& dir)
{
    std::vector<float> source(48000*2);for(std::size_t n=0;n<48000;++n){source[2*n]=.5f;source[2*n+1]=-.25f;}
    const auto path=dir/"meter-stereo.wav";fixtures::wave(path,48000,2,source);
    auto p=waveSong(path,48000,2,48000);p.tracks[0].mixer.volume=2;p.master.volume=2;
    auto meter=std::make_unique<AudioEngine>();publish(*meter,p,1,48000);meter->setPlaying(true);std::array<float,8192> left{},right{};
    auto render=[&](AudioEngine& e,int frames){realtime=true;e.render(left.data(),right.data(),frames);realtime=false;};
    render(*meter,4800);MixerChannelState track,master;check(meter->mixerChannel(0,track) && meter->mixerChannel(1,master),"Published track and master measurements");
    near(track.meter.peak[0],1,"Track peak uses actual post-fader samples");near(track.meter.peak[1],.5,"Stereo right channel independent");near(track.meter.rms[0],1,"100 ms rectangular RMS");near(track.meter.rms[1],.5,"Stereo RMS");near(master.meter.peak[0],2,"Master measures before output limiter");near(master.meter.rms[0],2,"Unclamped master RMS");
    check(track.meter.clipping[0] && !track.meter.clipping[1] && master.meter.clipping[0] && master.meter.clipping[1],"Clip detection at and above 0 dBFS");near(left[0],1,"Output remains limited");near(right[0],-1,"Output limiter right");
    near(track.meter.peakDbFS()[0],0,"Peak dBFS query");near(track.meter.rmsDbFS()[1],-6.0206,"RMS dBFS query",1e-4);near(StereoMeter::dbFS(0),-120,"Finite serialization floor for silence");
    meter->setPlaying(false);render(*meter,4800);check(meter->mixerChannel(0,track),"Stopped meter");near(track.meter.rms[0],0,"Silence clears completed RMS window");near(track.meter.hold[0],1,"Peak hold persists for one second");check(track.meter.peak[0]<1 && track.meter.peak[0]>.7,"Peak decays with sample-based ballistics");check(track.meter.clipping[0],"Clip remains latched through stop");
    check(meter->mixerGesture({0,1,1,{},0,WritePhase::clearClip}),"Reset meter queue");render(*meter,1);check(meter->mixerChannel(0,track) && !track.meter.clipping[0],"Explicit clip reset");
    const auto mono=dir/"meter-mono.wav";fixtures::wave(mono,48000,1,std::vector<float>(48000,.25f));auto one=waveSong(mono,48000,1,48000);one.tracks[0].mixer.pan=-1;
    auto monoEngine=std::make_unique<AudioEngine>();publish(*monoEngine,one,1,48000);monoEngine->setPlaying(true);render(*monoEngine,4800);check(monoEngine->mixerChannel(0,track),"Mono post-fader meter");near(track.meter.rms[0],.25,"Mono routed left");near(track.meter.rms[1],0,"Hard pan suppresses right measurement");
    p=waveSong(path,48000,2,48000);p.tracks[0].automation[0].points={{101,0,.25},{102,960,1}};p.tracks[0].automation[1].points={{103,0,-1},{104,960,1}};p.tracks[0].automation[2].points={{105,480,1},{106,720,0}};p.master.automation[0].points={{107,0,.8},{108,960,.4}};
    auto automated=std::make_unique<AudioEngine>();publish(*automated,p,1,48000);automated->setPlaying(true);render(*automated,6000);
    check(automated->mixerChannel(0,track) && automated->mixerChannel(1,master),"Effective automation parameters published");check(track.volume>.4 && track.volume<.44 && track.pan>-.6 && track.pan<-.49,"Smoothed volume/pan follow linear targets");
    const auto gains=panGains(track.volume,track.pan);near(left[5999],.5*gains[0]*master.volume,"Published effective gain equals actual audio application",1e-6);near(right[5999],-.25*gains[1]*master.volume,"Pan applied once",1e-6);
    std::vector<float> artifact;artifact.reserve(24000);artifact.insert(artifact.end(),left.begin(),left.begin()+6000);
    double maxJump=0;float previous=left[5999];for(int block=0;block<3;++block){render(*automated,6000);for(int n=0;n<6000;++n){maxJump=std::max(maxJump,double(std::abs(left[n]-previous)));previous=left[n];artifact.push_back(left[n]);}}
    check(maxJump<.01,"Mute and parameter transitions are smoothed");
    check(automated->seek(500),"Seek into mute automation");render(*automated,1);check(automated->mixerChannel(0,track) && track.mute && left[0]==0,"Seek snaps consistently to mute state");
    auto off=p;off.tracks[0].automationMode=AutomationMode::off;off.master.automationMode=AutomationMode::off;
    check(automated->submitProject(std::make_shared<ProjectState>(off),2) && automated->waitForGraph(2),"Automation mode graph exchange");automated->seek(500);render(*automated,1);near(left[0],.5,"Off uses stored base gain");near(right[0],-.25,"Off ignores stored pan and mute");check(automated->mixerChannel(0,track) && track.volume==1 && track.pan==0 && !track.mute,"Published Off parameters");
    std::atomic<bool> done{};std::atomic<std::size_t> allocationCount{},freeCount{};
    std::thread readerTest([&]{std::array<float,64> l{},r{};for(int n=0;n<1000;++n){realtime=true;automated->render(l.data(),r.data(),64);realtime=false;}allocationCount=rtAllocations;freeCount=rtFrees;done=true;});
    while(!done.load()){MixerChannelState state;if(automated->mixerChannel(0,state))check(std::isfinite(state.volume) && state.volume>=0 && state.volume<=2,"Coherent nonblocking published parameters");}
    readerTest.join();check(allocationCount==0 && freeCount==0,"Concurrent RT metering does not allocate/free");
    const auto fontPath=dir/"automation.sf2";sfFixtures::write(fontPath,sfFixtures::font(false,OPENDAW_TEST_FIXTURE_DIR));auto session=sessionSong();session.soundFonts={{90,"QA font",fixtures::utf8(fontPath)}};session.tracks[0].instrument={InstrumentKind::soundFont,90,0,0};
    auto reference=session;session.tracks[0].automation[0].points={{91,0,.5}};
    auto a=std::make_unique<AudioEngine>(),b=std::make_unique<AudioEngine>();publish(*a,session,1,48000);publish(*b,reference,1,48000);
    a->setPlaying(true);b->setPlaying(true);check(a->launch(LaunchAction::scene,20,1,LaunchQuantization::immediate) && b->launch(LaunchAction::scene,20,1,LaunchQuantization::immediate),"Session font launch");render(*a,2048);const auto automatedSample=left[1000];render(*b,2048);check(std::abs(left[1000])>1e-5,"Actual font signal");near(automatedSample,left[1000]*.5,"Session SoundFont shares exactly one automation/mixer stage",1e-6);
    check(rtAllocations==0 && rtFrees==0,"Meter, automation, graph swaps and session render are heap-free");fixtures::wave(dir/"automation-transitions.wav",48000,1,artifact,16,false);
}
