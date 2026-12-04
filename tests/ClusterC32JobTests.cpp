#include "ClusterC32Fixture.h"
#include <opendaw/bridge/ClusterAudio.h>
#include "WaveFixtures.h"
using namespace c32test;
int main(int argc,char** argv)
{
    try
    {
        require(argc==3,"case and isolated root required");const std::string mode=argv[1];
        const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]))/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);
        const std::array<juce::String,3> ids={juce::Uuid().toString(),juce::Uuid().toString(),juce::Uuid().toString()};
        auto context=[&](int n){return object({{"version",1},{"nodeId",ids[std::size_t(n)]},{"master",n==0},{"generation","1"},{"epoch",juce::Uuid().toString()}});};
        const auto masterControl=context(0),firstControl=context(1),secondControl=context(2);
        JobLimits limits;auto real=audioJobExecutor(std::filesystem::u8path(OPENDAW_C2_COMPUTE),limits);
        std::atomic<bool> release{},firstStarted{},secondStarted{};std::atomic<int> firstCalls{},secondCalls{};
        auto gated=[&](bool first)->JobExecutor{return [&,first](const Json& spec,const auto& inputs,const auto& output,std::stop_token stop,auto progress)
        {
            if(first){++firstCalls;firstStarted=true;}else{++secondCalls;secondStarted=true;}
            const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(15);
            while(!release&&!stop.stop_requested()&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(10));
            if(!release)throw std::runtime_error("Controlled compute gate cancelled or expired");real(spec,inputs,output,stop,progress);
        };};
        auto master=std::make_shared<Jobs>(root/"master-jobs",ids[0],false,real,validateAudioJobResult,limits,masterControl);
        auto first=std::make_shared<Jobs>(root/"first-jobs",ids[1],true,gated(true),validateAudioJobResult,limits,firstControl);
        auto second=std::make_shared<Jobs>(root/"second-jobs",ids[2],true,gated(false),validateAudioJobResult,limits,secondControl);
        std::filesystem::create_directories(root/"network");Fixture f(root/"network",ids,{master,first,second});
        wait([&]{return master->status()["workers"].size()==1;},"First authenticated C3 compute capability");
        const auto source=root/"input.wav";fixtures::wave(source,48000,1,std::vector<float>(48000,.125f));
        auto request=[&](const juce::String& worker){JobRequest r;r.type="analysis";r.worker=worker;r.inputs={source};r.parameters=object({{"pitch",false}});r.projectRevision=7;return r;};
        const auto a=master->submit(request(ids[1]));require(a.isNotEmpty(),"Submit first real remote job");
        wait([&]{return firstStarted.load();},"First job is actively executing before peer update",10000);
        const auto authority=contentHash(root/"first-jobs/authority.json",65536);
        f.both();require(master->get(a)["state"].toString()!="WorkerLost","Active job is not lost by second peer registration");
        require(contentHash(root/"first-jobs/authority.json",65536)==authority,"C3 owner/generation/epoch and project revision survive unrelated update");
        wait([&]{return master->status()["workers"].size()==2;},"Two independently authenticated compute capabilities");
        const auto b=master->submit(request(ids[2]));require(b.isNotEmpty()&&b!=a,"Distinct job ID for second worker");
        wait([&]{return secondStarted.load();},"Second job executes in parallel",10000);
        require(first->hasActiveJobs()&&second->hasActiveJobs(),"Both worker jobs are active simultaneously");
        if(mode=="other_worker_loss")
        {
            auto off=f.b.configuration();off.enabled=false;f.b.configure(off);wait([&]{return !bool(node(f.master,ids[2])["online"]);},"Controlled second-worker outage");f.preserved();
            require(master->get(a)["state"].toString()!="WorkerLost","Other worker failure cannot lose first job");
        }
        release=true;
        wait([&]{return master->get(a)["state"].toString()=="Completed";},"First real compute result validates",20000);
        const auto aResult=master->get(a);require(!bool(aResult["local"])&&aResult["workerId"].toString()==ids[1]&&aResult["controllerId"].toString()==ids[0]&&aResult["jobId"].toString()==a,"Original job assignment and ID preserved without local fallback");
        if(mode!="other_worker_loss")
        {wait([&]{return master->get(b)["state"].toString()=="Completed";},"Second real compute result validates",20000);require(!bool(master->get(b)["local"])&&master->get(b)["workerId"].toString()==ids[2],"Second worker returns its own validated result");}
        require(firstCalls==1&&secondCalls==1,"Exactly one computation per job on its selected worker");f.preserved();
        std::ofstream(root/"evidence.json")<<encode(object({{"first",master->get(a)},{"second",master->get(b)},{"network",f.master.status()}}));
        f.b.stop();f.a.stop();f.master.stop();second->shutdown();first->shutdown();master->shutdown();
        std::cout<<"PASS C3.2 real compute "<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
