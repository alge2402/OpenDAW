#pragma once
#include <opendaw/bridge/ClusterMasterSync.h>
#include <opendaw/control/ProjectFile.h>
#include "ClusterC32Fixture.h"
#include <fstream>
#include <iostream>
namespace opendaw::tests::c34
{
using namespace opendaw;using namespace control;using namespace model;using namespace bridge;using namespace bridge::cluster;
inline void check(bool b,const char* reason){if(!b)throw std::runtime_error(reason);}
inline ObjectId run(CommandService& c,const Command& command){const auto r=c.execute(command);check(r.ok(),errorMessage(r.error));return r.id;}
inline std::uint64_t value(const Json& v){std::uint64_t n{};check(unsignedId(v,n),"Unsigned identity");return n;}
struct Pair
{
    std::filesystem::path root;juce::String masterId=juce::Uuid().toString(),workerId=juce::Uuid().toString();
    std::unique_ptr<engine::AudioEngine> ma=std::make_unique<engine::AudioEngine>(),wa=std::make_unique<engine::AudioEngine>();
    CommandService master{*ma},worker{*wa};
    std::shared_ptr<MasterSyncWire> mw=std::make_shared<MasterSyncWire>(false),ww=std::make_shared<MasterSyncWire>(true);
    MasterSync ms,ws;ObjectId host{},bus{};bool direct=true,pumpWorker=true;std::function<void()> secondary;std::function<Json()> networkDiagnostics;
    explicit Pair(std::filesystem::path p,bool transport=false):root(std::move(p)),ms(master,masterId,false,root/"master-conflicts",mw,transport),ws(worker,workerId,true,root/"worker-conflicts",ww,transport)
    {std::filesystem::create_directories(root);mw->connected(workerId,ww->capabilities());ww->connected(masterId,mw->capabilities());}
    void transfer(std::shared_ptr<MasterSyncWire> a,std::shared_ptr<MasterSyncWire> b,const juce::String& destination,const juce::String& origin,bool duplicate=false)
    {for(int i=0;i<256;++i){auto next=a->outgoing(destination);if(!next)break;check(b->receive(origin,*next),"Bounded authenticated mailbox accepts frame");if(duplicate)check(b->receive(origin,*next),"Repeated frame admitted without application duplication");}}
    void cycle(int count=4)
    {for(int i=0;i<count;++i){ms.pump();if(pumpWorker)ws.pump();if(secondary)secondary();if(direct){transfer(mw,ww,workerId,masterId);transfer(ww,mw,masterId,workerId);}else std::this_thread::sleep_for(std::chrono::milliseconds(10));}}
    template<class F>void wait(F f,const char* reason,int milliseconds=5000)
    {
        try{c32test::wait([&]{cycle();return f();},reason,milliseconds);}
        catch(...)
        {
            std::ofstream(root/"sync-failure.json")<<juce::JSON::toString(object({{"master",ms.status()},{"worker",ws.status()}}),true,17);
            for(auto* c:{&master,&worker}){ProjectSaveSnapshot save;if(c->prepareProjectSave(save).ok())(void)writeProjectFile(root/(c==&master?"master-failure.opendaw":"worker-failure.opendaw"),*save.project,save.nextId);}
            std::cerr<<"Failure evidence: "<<root<<'\n';throw;
        }
    }
    void link()
    {
        host=run(master,AddTrack{TrackKind::clusterHost,"Cluster - QA worker"});ClusterAssignment a;a.mode=ClusterExecution::worker;a.nodeId=workerId.toStdString();
        run(master,ConfigureClusterTrack{host,a,{}});check(ms.offer(host).isEmpty(),"Master explicitly offers channel");
        wait([&]{return ws.status()["offers"].size()==1;},"Offer arrives");
        check(worker.snapshot().trackCount==0,"Offer alone never changes worker project");
        check(ws.accept(ws.status()["offers"][0]["id"].toString()).isEmpty(),"Worker explicitly accepts");
        bus=worker.tracks().items.at(0).id;
        wait([&]{return ws.channelState(bus)=="synchronized";},"Initial canonical channel received");
    }
    Track mt(){return *master.clusterMasterTrack(host);}Track wt(){return *worker.clusterMasterTrack(bus);}
    void volume(CommandService& c,ObjectId channel,double v){run(c,SetTrackMixerParameter{channel,MixerParameter::volume,v});}
    void equal(double v){wait([&]{return mt().mixer.volume==v && wt().mixer.volume==v;},"Bidirectional gain converges");}
    ObjectId named(CommandService& c,const std::string& name)
    {for(const auto& t:c.clusterProject()->tracks)if(t.name==name)return t.id;return 0;}
    Track track(CommandService& c,ObjectId id)
    {for(const auto& t:c.clusterProject()->tracks)if(t.id==id)return t;throw std::runtime_error("Missing shared test track");}
    MidiNote note(CommandService& c,ObjectId trackId,ObjectId id)
    {for(const auto& clip:track(c,trackId).clips)for(const auto& n:clip.notes)if(n.id==id)return n;throw std::runtime_error("Missing shared test note");}
    ObjectId shared(CommandService& c,TrackKind kind,const std::string& name)
    {
        const auto id=run(c,AddTrack{kind,name});
        if(&c==&master)run(c,ConfigureClusterTrack{id,{},host});else run(c,MixerTransaction{{SetSubmixParent{id,bus}}});
        return id;
    }
};
}
