#include <opendaw/engine/AudioEngine.h>
#include <opendaw/instruments/InternalInstrument.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <iostream>
#include <latch>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>

using namespace opendaw;
using namespace opendaw::engine;
using namespace opendaw::model;

namespace
{
void check(bool value, const char* message)
{
    if (!value)
        throw std::runtime_error(message);
}

struct Instrument : instruments::InternalInstrument
{
    void sampleRate(double) noexcept override {}
    bool noteOn(ObjectId,int,int,int) noexcept override { return true; }
    void noteOff(ObjectId) noexcept override {}
    void midi(MidiEventKind,int,int,int) noexcept override {}
    void silence(int) noexcept override {}
    void defaults() noexcept override {}
    void releaseAll() noexcept override {}
    std::array<float,2> render() noexcept override { return {}; }
    bool handles(MidiEventKind,int) const noexcept override { return true; }
};

struct Processor : PluginProcessor
{
    int parameterIndex(const std::string&) const override { return -1; }
    void parameter(int,double) noexcept override {}
    void midi(std::uint8_t,std::span<const std::uint8_t>) noexcept override {}
    void process(float&,float&,const PluginContext&) noexcept override { ++calls; }
    void stop() noexcept override { ++stops; }
    int latency() const noexcept override { return 0; }

    std::atomic<unsigned> calls{}, stops{};
};

std::size_t node(const DspExecutionPlan& plan,DspNodeKind kind,std::size_t track,std::uint64_t slot=0)
{
    const auto at=std::find_if(plan.nodes.begin(),plan.nodes.end(),[&](const auto& entry)
        {return entry.kind==kind && entry.track==track && entry.slot==slot;});
    check(at!=plan.nodes.end(),"Node is present");
    return static_cast<std::size_t>(at-plan.nodes.begin());
}

bool contains(const std::vector<std::size_t>& values,std::size_t value)
{
    return std::find(values.begin(),values.end(),value)!=values.end();
}

void routing()
{
    RenderGraph graph;
    graph.revision=41;
    graph.tracks.resize(8);
    graph.mixerOrder={0,1,2,7,3,4,5,6};
    for (std::size_t i=0; i<3; ++i)
        graph.tracks[i].output=3;
    graph.tracks[0].midiInput=true;
    graph.tracks[0].baseInstrument.kind=InstrumentKind::sampler;
    graph.tracks[0].instrument=std::make_shared<Instrument>();
    graph.tracks[1].midiInput=true;
    graph.tracks[1].baseInstrument.kind=InstrumentKind::soundFont;
    graph.tracks[1].instrument=std::make_shared<Instrument>();
    graph.tracks[2].midiInput=true;
    graph.tracks[2].pluginInstrument.id=80;
    graph.tracks[2].pluginInstrument.processor=std::make_shared<Processor>();
    graph.tracks[3].submix=true;
    graph.tracks[3].output=4;
    graph.tracks[3].plugins.resize(2);
    graph.tracks[3].plugins[0].id=81;
    graph.tracks[3].plugins[0].processor=std::make_shared<Processor>();
    graph.tracks[3].plugins[1].id=82;
    graph.tracks[3].plugins[1].processor=std::make_shared<Processor>();
    graph.tracks[4].submix=true;
    graph.tracks[5].clusterLive=true;
    graph.tracks[6].clusterExternal=true;
    graph.tracks[7].output=3;
    graph.masterPlugins.resize(1);
    graph.masterPlugins[0].id=83;
    graph.masterPlugins[0].processor=std::make_shared<Processor>();

    const auto execution=makeDspExecution(graph);
    const auto& plan=execution->plan();
    check(plan.revision==41 && execution->summary().largestWorkerGroup>=3,"Prepared groups contain independent work");
    const auto sampler=node(plan,DspNodeKind::sampler,0);
    const auto soundFont=node(plan,DspNodeKind::soundFont,1);
    const auto vsti=node(plan,DspNodeKind::vst3Instrument,2,80);
    check(std::any_of(plan.groups.begin(),plan.groups.end(),[&](const auto& group)
        {return contains(group,sampler) && contains(group,soundFont) && contains(group,vsti);}),"Independent instruments share one group");

    const auto input=node(plan,DspNodeKind::submixInput,3);
    const auto outer=node(plan,DspNodeKind::submixInput,4);
    const auto first=node(plan,DspNodeKind::insert,3,81);
    const auto second=node(plan,DspNodeKind::insert,3,82);
    const auto innerOutput=node(plan,DspNodeKind::trackOutput,3);
    check(plan.nodes[first].audioInputs==std::vector{input} &&
          plan.nodes[second].audioInputs==std::vector{first} &&
          plan.nodes[outer].audioInputs==std::vector{innerOutput},"Serial inserts and nested bus dependencies");
    const auto cluster=node(plan,DspNodeKind::clusterMix,noDspNode);
    const auto masterInsert=node(plan,DspNodeKind::insert,noDspNode,83);
    check(plan.nodes[masterInsert].audioInputs==std::vector{cluster} &&
          contains(plan.nodes[cluster].audioInputs,node(plan,DspNodeKind::clusterReturn,5)), "Cluster return precedes master FX");
    check(std::none_of(plan.nodes.begin(),plan.nodes.end(),[](const auto& n){return n.track==6;}),"Remote shadow not rendered locally");

    check(execution->beginBlock(8),"Reserve prepared quantum");
    check(!execution->tryClaim(input),"Bus cannot execute before its sources");
    const auto sourceA=node(plan,DspNodeKind::midiSource,0);
    const auto sourceB=node(plan,DspNodeKind::midiSource,1);
    const auto sourceC=node(plan,DspNodeKind::midiSource,2);
    check(contains(plan.nodes[input].audioInputs,node(plan,DspNodeKind::trackOutput,7)) &&
          plan.nodes[node(plan,DspNodeKind::audioSource,7)].audioInputs.empty(),
          "Local audio source feeds the same bus");
    {
        auto a=execution->tryClaim(sourceA);
        auto b=execution->tryClaim(sourceB);
        check(a && b && a.output().data()!=b.output().data(),"Independent buffers and simultaneous claims");
        check(!execution->tryClaim(sourceA),"Same task cannot be dispatched twice");
    }
    check(!execution->tryClaim(sampler),"A dropped source lease fails closed");
    execution->abandonBlock();
    check(execution->beginBlock(8),"Failed quantum can be rebuilt after release");
    for (const auto& group:plan.groups)
        for (auto at=group.rbegin(); at!=group.rend(); ++at)
        {
            auto task=execution->tryClaim(*at);
            check(bool(task),"Group is executable in reverse dispatch order");
            if (*at==sourceA || *at==sourceB || *at==sourceC)
            {
                const double value=*at==sourceA?1e20:*at==sourceB?-1e20:1;
                for (auto& sample:task.output())sample={value,-value};
            }
            else task.sumAudioInputs();
            task.complete();
        }
    check(execution->result().size()==8 &&
          std::all_of(execution->result().begin(),execution->result().end(),
            [](const auto& value){return value==DspFrame{1,-1};}),"Fixed reduction order preserves low contribution");
}

void ownership()
{
    RenderGraph graph;
    graph.tracks.resize(2);
    graph.mixerOrder={0,1};
    const auto commonSynth=std::make_shared<Instrument>();
    const auto commonEffect=std::make_shared<Processor>();
    for (std::size_t i=0; i<graph.tracks.size(); ++i)
    {
        auto& track=graph.tracks[i];
        track.midiInput=true;
        track.baseInstrument.kind=InstrumentKind::soundFont;
        track.instrument=commonSynth;
        track.plugins.resize(1);
        track.plugins[0].id=91+i;
        track.plugins[0].processor=commonEffect;
    }
    const auto e=makeDspExecution(graph);
    const auto& p=e->plan();
    const auto a=node(p,DspNodeKind::soundFont,0),b=node(p,DspNodeKind::soundFont,1);
    const auto x=node(p,DspNodeKind::insert,0,91),y=node(p,DspNodeKind::insert,1,92);
    check(p.nodes[a].resourceOwner==p.nodes[b].resourceOwner &&
          p.nodes[x].resourceOwner==p.nodes[y].resourceOwner,"Aliases get one resource owner");
    check(contains(p.nodes[b].prerequisites,a) && !contains(p.nodes[b].audioInputs,a) &&
          contains(p.nodes[y].prerequisites,x) && !contains(p.nodes[y].audioInputs,x),
          "Resource edges sequence state access only");
    check(e->beginBlock(1),"Begin owner test");
    e->tryClaim(node(p,DspNodeKind::midiSource,0)).complete();
    e->tryClaim(node(p,DspNodeKind::midiSource,1)).complete();
    auto delayed=e->tryClaim(a);
    check(delayed && !e->tryClaim(b),"Shared synthesizer is unavailable while in use");
    delayed.complete();
    check(bool(e->tryClaim(b)),"Shared synthesizer can be used after finish");
}

void cycles()
{
    RenderGraph graph;
    graph.tracks.resize(2);
    for(auto& t:graph.tracks)t.submix=true;
    graph.mixerOrder={0,1};
    graph.tracks[0].output=1;
    graph.tracks[1].output=0;
    const auto rejects=[&]
    {
        try{(void)makeDspExecution(graph);}
        catch(const std::invalid_argument&){return true;}
        return false;
    };
    check(rejects(),"Routing loop rejected");
    graph.tracks[1].output=7;
    check(rejects(),"Unknown bus rejected");
    graph.tracks[1].output=model::maxTracks;
    graph.mixerOrder={1,0};
    check(rejects(),"Parent cannot precede child in serial reduction");
    graph.mixerOrder={0,1};
    check(makeDspExecution(graph)->summary().nodes>0,"Legal nested routing accepted");
}

void publicationAndLateCall()
{
    auto audio=std::make_unique<AudioEngine>();
    auto graph=std::make_unique<RenderGraph>();
    graph->revision=10;
    graph->tracks.resize(1);
    graph->tracks[0].id=100;
    graph->tracks[0].midiInput=true;
    graph->mixerOrder={0};
    auto processor=std::make_shared<Processor>();
    const std::weak_ptr lifetime=processor;
    graph->tracks[0].pluginInstrument.processor=std::move(processor);
    graph->tracks[0].pluginInstrument.id=101;
    graph->hasPlugins=true;
    graph->dsp=makeDspExecution(*graph);
    auto* active=graph->dsp.get();
    auto* plugin=static_cast<Processor*>(graph->tracks[0].pluginInstrument.processor.get());
    check(audio->prepare(48000) && audio->installOfflineGraph(std::move(graph)) &&
          audio->telemetry().activeRevision==10,"First graph active at a render boundary");

    check(active->beginBlock(16),"Begin simulated DSP quantum");
    auto source=active->tryClaim(node(active->plan(),DspNodeKind::midiSource,0));
    check(bool(source),"Source claimed");
    source.complete();
    const auto slot=node(active->plan(),DspNodeKind::vst3Instrument,0,101);
    auto deferred=active->tryClaim(slot);
    check(bool(deferred),"Instrument call claimed");
    auto* const reserved=deferred.output().data();
    std::latch entered(1), release(1);
    std::jthread worker([task=std::move(deferred),plugin,&entered,&release]() mutable
    {
        entered.count_down();
        release.wait();
        float left=0,right=0;
        plugin->process(left,right,{});
        task.output()[0]={0.5,-0.5};
        task.complete();
    });
    entered.wait();

    auto replacement=std::make_shared<ProjectState>();
    replacement->tracks.push_back({200,TrackKind::audio,"Replacement"});
    replacement->nextId=201;
    PreparedAsset newProject;
    newProject.newPluginSession=true;
    const auto prepared=audio->submitProject(replacement,11,newProject) &&
                        audio->waitForGraph(11,std::chrono::seconds(3));
    audio->setPlaying(false);
    std::array<float,16> left,right;
    left.fill(1);
    right.fill(1);
    audio->render(left.data(),right.data(),16);
    const auto blocked=audio->telemetry().activeRevision==10 && plugin->calls==0 && plugin->stops==0
        && !lifetime.expired() && !active->beginBlock(16) && !active->tryClaim(slot)
        && std::all_of(left.begin(),left.end(),[](auto n){return n==0;})
        && std::all_of(right.begin(),right.end(),[](auto n){return n==0;});

    release.count_down();
    worker.join();
    check(prepared && audio->buildStatus()->dspPlan.nodes>0,"Replacement compiled away from callback");
    check(blocked && reserved[0]==DspFrame{0.5,-0.5} && active->quiescent() &&
          active->result().empty() && plugin->calls==1,"Late task alone owns old state and its unpublished buffer");

    audio->render(left.data(),right.data(),16);
    check(audio->telemetry().activeRevision==11 && !lifetime.expired(),
          "New graph adopted while the previous transition is retained");
    // At 48 kHz the legacy transition is 960 frames. Advance beyond
    // that sample boundary before expecting off-thread destruction.
    std::array<float,256> fadeLeft{},fadeRight{};
    for(unsigned i=0; i<5; ++i)
        audio->render(fadeLeft.data(),fadeRight.data(),256);
    for(unsigned i=0; i<250 && !lifetime.expired(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    check(audio->telemetry().activeRevision==11 && lifetime.expired(),
          "Replace graph at boundary and retire plugin after task and transition end");
}
}

int main(int argc,char** argv)
{
    try
    {
        const std::string_view test=argc==2?argv[1]:"";
        if(test=="routing")routing();
        else if(test=="ownership")ownership();
        else if(test=="cycles")cycles();
        else if(test=="publication")publicationAndLateCall();
        else throw std::runtime_error("Select routing, ownership, cycles or publication");
        std::cout<<"PASS DSP scheduler "<<test<<'\n';
        return 0;
    }
    catch(const std::exception& e)
    {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
