#define main originalTrackFxMain
#include "TrackFxTests.cpp"
#undef main

int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"submix case and own QA path");const std::string mode=argv[1];Fixture f(std::filesystem::absolute(argv[2])/juce::Uuid().toString().toStdString());
        const auto group=f.run(AddTrack{TrackKind::submix,"STRINGS"});
        f.run(MixerTransaction{{SetSubmixParent{f.track,group}}});
        if(mode=="create"||mode=="membership") {const auto p=f.project();check(p.tracks[1].kind==TrackKind::submix && p.tracks[0].submixId==group && p.tracks[1].clips.empty(),"Stable group and audio membership");return 0;}
        if(mode=="invalid"||mode=="cycles")
        {
            const auto before=f.project();check(!f.api.execute(MixerTransaction{{SetSubmixParent{group,group}}}).ok(),"Self-group rejected");
            const auto other=f.run(AddTrack{TrackKind::submix,"BRASS"});check(f.api.execute(MixerTransaction{{SetSubmixParent{group,other}}}).ok(),"Acyclic nested groups supported");
            check(!f.api.execute(MixerTransaction{{SetSubmixParent{other,group}}}).ok(),"Nested cycle rejected atomically");
            check(!f.api.execute(MixerTransaction{{SetSubmixParent{f.track,999999}}}).ok(),"Missing group rejected");auto p=before;p.tracks[1].submixId=f.track;check(!validProject(p),"Cyclic/corrupt persistence rejected");p=before;p.tracks[0].submixId=f.track;check(!validProject(p),"Self reference rejected by model");return 0;
        }
        if(mode=="undo") {f.run(MixerTransaction{{SetSubmixParent{f.track,0}}});check(f.project().tracks[0].submixId==0,"Ungroup");f.run(Undo{});check(f.project().tracks[0].submixId==group,"Undo routing");f.run(Redo{});check(f.project().tracks[0].submixId==0,"Redo routing");return 0;}
        if(mode=="nested" || mode=="nested_latency")
        {
            const auto outer=f.run(AddTrack{TrackKind::submix,"Outer"});f.run(MixerTransaction{{SetSubmixParent{group,outer}}});
            f.run(SetTrackMixerParameter{group,MixerParameter::volume,.5});f.run(SetTrackMixerParameter{outer,MixerParameter::volume,.25});
            check(std::abs(f.render().back()-.0125)<1e-6,"Each nested bus applies its gain exactly once");
            f.run(SetTrackMixerParameter{f.track,MixerParameter::solo,1});check(std::abs(f.render().back()-.0125)<1e-6,"Child Solo opens every ancestor");
            f.run(SetTrackMixerParameter{f.track,MixerParameter::solo,0});f.run(SetTrackMixerParameter{outer,MixerParameter::solo,1});check(std::abs(f.render().back()-.0125)<1e-6,"Ancestor Solo opens complete descendant chain");
            if(mode=="nested_latency")
            {
                f.add(7);f.run(PluginTransaction{{LoadPlugin{group,0,false,description(11),identity}}});f.run(PluginTransaction{{LoadPlugin{outer,0,false,description(13),identity}}});
                const auto project=f.project();engine::AssetCache cache;auto graph=engine::buildRenderGraph(project,1,cache);check(bool(graph.graph),"Nested graph prepared");engine::compilePlugins(*graph.graph,project,f.factory.get(),48000,{});check(graph.graph->pluginLatency==31,"Latency sums all nested processing stages");
            }
            f.ready();std::array<float,256> l{},r{};fxAlloc=0;fxFree=0;for(int n=0;n<32;++n){fxRealtime=true;f.audio->render(l.data(),r.data(),256);fxRealtime=false;}check(fxAlloc==0 && fxFree==0,"Nested routing never allocates/frees in audio callback");
            return 0;
        }
        if(mode=="collapse") {const auto before=f.project();f.run(MixerTransaction{{SetSubmixCollapsed{group,true}}});const auto after=f.project();check(after.tracks[0]==before.tracks[0] && after.tracks[1].submixCollapsed,"Collapse preserves all musical data");return 0;}
        if(mode=="persist") {auto p=f.project();f.run(SaveProject{f.dir/"group.opendaw"});ProjectState restored;check(readProjectFile(f.dir/"group.opendaw",restored).ok() && restored==p,"Format 25 exact roundtrip");return 0;}
        if(mode=="dissolve_fx") {const auto fx=f.run(PluginTransaction{{LoadPlugin{group,0,false,description(),identity}}});f.parameter(fx,"gain",.25);check(std::abs(f.render().back()-.05)<1e-6,"Group FX before dissolve");f.run(DeleteTrack{group});check(std::abs(f.render().back()-.1)<1e-6,"Dissolve removes bus FX");f.run(Undo{});check(f.api.channelEffects(group).items.at(0).id==fx && std::abs(f.render().back()-.05)<1e-6,"Undo restores original FX identity/state and routing");f.run(Redo{});check(std::abs(f.render().back()-.1)<1e-6,"Redo dissolves with correct master routing");return 0;}
        if(mode=="dissolve") {f.run(DeleteTrack{group});check(f.project().tracks.size()==1 && f.project().tracks[0].submixId==0,"Dissolve keeps clips and returns member to master");check(std::abs(f.render().back()-.1)<1e-6,"Master restored once");return 0;}
        if(mode=="reorder") {const auto child=f.run(AddTrack{TrackKind::midi,"Cello"});f.run(MixerTransaction{{SetSubmixParent{child,group},MoveTrack{child,0}}});check(f.project().tracks[0].id==child,"Sibling reorder");f.run(Undo{});check(f.project().tracks[0].id==f.track,"Atomic undo of drop and order");return 0;}
        if(mode=="route"||mode=="double_route") {check(std::abs(f.render().back()-.1)<1e-6,"Member emitted exactly once");f.run(SetTrackMixerParameter{group,MixerParameter::volume,.5});check(std::abs(f.render().back()-.05)<1e-6,"Group fader applied once");return 0;}
        if(mode=="remove") {f.run(SetTrackMixerParameter{group,MixerParameter::mute,1});check(f.render().back()==0,"Group mute");f.run(MixerTransaction{{SetSubmixParent{f.track,0}}});check(std::abs(f.render().back()-.1)<1e-6,"Ungroup immediately restores master path");return 0;}
        if(mode=="mute"||mode=="solo")
        {
            f.run(SetTrackMixerParameter{group,MixerParameter::solo,1});check(std::abs(f.render().back()-.1)<1e-6,"Group solo includes children");
            if(mode=="solo")
            {
                const auto midi=f.run(AddTrack{TrackKind::midi,"Sampler audition child"});InstrumentState instrument;instrument.kind=InstrumentKind::sampler;instrument.sampler.path=fixtures::utf8(f.dir/"input.wav");instrument.sampler.frames=48000;instrument.sampler.loopEnd=48000;instrument.sampler.sampleRate=48000;instrument.sampler.channels=1;
                f.run(SessionTransaction{{AssignInstrument{midi,instrument}}});f.run(MixerTransaction{{SetSubmixParent{midi,group}}});f.run(Stop{});f.ready();
                check(f.api.auditionNote(midi,60,100),"Piano Roll sampler preview queued under group Solo");std::array<float,256> left{},right{};f.audio->render(left.data(),right.data(),256);
                check(f.api.auditionState()==engine::AuditionState::playing,"Group Solo permits child Piano Roll audition");check(std::abs(left.back())>1e-5,"Grouped sampler audition produces actual PCM");f.api.stopAudition();
            }
            f.run(SetTrackMixerParameter{group,MixerParameter::solo,0});f.run(SetTrackMixerParameter{f.track,MixerParameter::solo,1});check(std::abs(f.render().back()-.1)<1e-6,"Child solo opens parent path");
            f.run(SetTrackMixerParameter{group,MixerParameter::mute,1});check(f.render().back()==0,"Muted parent gates solo child");return 0;
        }
        if(mode=="pan") {f.run(SetTrackMixerParameter{group,MixerParameter::pan,1});check(f.render().back()==0,"Group hard right removes left");engine::MixerChannelState s;check(f.audio->mixerChannel(1,s) && s.id==group && s.meter.peak[1]>.09,"Stereo group meter measures right");return 0;}
        if(mode=="automation") {f.run(MixerTransaction{{AddAutomationPoint{group,AutomationTarget::volume,0,.25}}});check(std::abs(f.render().back()-.025)<1e-6,"Group automation uses shared sample-accurate mixer");return 0;}
        if(mode=="offline" || mode=="stems" || mode=="analyzer")
        {
            f.run(SetTrackMixerParameter{group,MixerParameter::volume,.5});
            if(mode=="analyzer"){analyzer::Options options;options.mode=analyzer::Mode::audio;const auto job=f.api.startAnalysis(options);check(job.ok(),"Group Analyzer starts");const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);while(!f.api.analyzer().status(job.id).done && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));const auto status=f.api.analyzer().status(job.id);check(status.done && status.error.empty() && status.report && status.report->audio.size()==3,"Actual individual, group and master Analyzer signals");return 0;}
            engine::AudioExportOptions options;options.path=f.dir/(mode=="stems"?"stems":"master.wav");options.encoding=engine::WaveEncoding::float32;options.stems=mode=="stems";options.tracks={group};const auto result=engine::exportAudio(f.project(),options,nullptr);check(result.ok,result.message.c_str());const auto path=mode=="stems"?options.path/std::filesystem::u8path(result.files.at(0)):options.path;const auto pcm=engine::readWaveFile(path);check(pcm.audio && std::abs(pcm.audio->samples[1024]-.05)<1e-6,"Group offline/stem PCM follows actual bus processing");return 0;
        }
        if(mode=="fx"||mode=="latency"||mode=="realtime")
        {
            const auto source=f.add(mode=="latency"?7:0);f.parameter(source,"offset",.5);
            const auto bus=f.run(PluginTransaction{{LoadPlugin{group,0,false,description(mode=="latency"?11:0),identity}}});f.parameter(bus,"gain",.25);
            check(std::abs(f.render().back()-.075)<1e-6,"Child FX -> child fader -> group FX -> group fader");
            f.run(SetTrackMixerParameter{f.track,MixerParameter::volume,.5});check(std::abs(f.render().back()-.0375)<1e-6,"Child fader precedes group FX");
            const auto p=f.project();engine::AssetCache cache;auto graph=engine::buildRenderGraph(p,1,cache);check(bool(graph.graph),"Prepared group graph");engine::compilePlugins(*graph.graph,p,f.factory.get(),48000,{});check(graph.graph->pluginLatency==(mode=="latency"?18:0),"Serial path latency sums both stages");
            std::array<float,256> l{},r{};fxAlloc=0;fxFree=0;const auto start=std::chrono::steady_clock::now();for(int n=0;n<300;++n){fxRealtime=true;f.audio->render(l.data(),r.data(),256);fxRealtime=false;}check(fxAlloc==0 && fxFree==0,"No allocations or destruction in submix callback");check(std::chrono::steady_clock::now()-start<std::chrono::seconds(2),"Existing realtime budget retained");return 0;
        }
        throw std::runtime_error("Unknown submix case");
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
