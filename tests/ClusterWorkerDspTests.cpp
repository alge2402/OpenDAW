#include "ClusterProcessing.h"
#include "WaveFixtures.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>

using namespace opendaw;
using namespace bridge::cluster;
using namespace std::chrono_literals;

namespace
{
void check(bool success, const char* message)
{
    if(!success)throw std::runtime_error(message);
}

auto makeProject(const std::filesystem::path& output)
{
    constexpr auto rate=48000;
    const auto source=output/"worker-dsp.wav";
    fixtures::wave(source,rate,1,std::vector<float>(rate,.01f));
    auto project=std::make_shared<model::ProjectState>();
    model::Track bus;bus.id=1;bus.kind=model::TrackKind::submix;bus.name="Worker DSP bus";
    project->tracks.push_back(bus);
    project->nextId=2;
    for(unsigned index=0;index<8;++index)
    {
        model::Track track;
        track.id=project->nextId++;
        track.kind=model::TrackKind::audio;
        track.name="Worker source "+std::to_string(index);
        track.submixId=1;
        model::AudioClip clip;
        clip.id=project->nextId++;
        clip.name="Worker DSP PCM";
        clip.sourcePath=fixtures::utf8(source);
        clip.sourceSampleRate=rate;
        clip.sourceFrames=rate;
        clip.sourceChannels=1;
        clip.lengthTicks=*model::audioDurationTicks(rate,rate,120);
        track.audioClips.push_back(std::move(clip));
        project->tracks.push_back(std::move(track));
    }
    check(model::validProject(*project),"Valid detached worker project");
    return project;
}
}

int main(int argc,char** argv)
{
    try
    {
        check(argc==2,"Isolated output required");
        const auto output=std::filesystem::absolute(argv[1]);
        std::filesystem::create_directories(output);
        auto project=makeProject(output);
        Processing worker(output/"processing");
        engine::AudioEngine topology;
        const auto available=topology.dspCapabilities().realtimeWorkerLimit;
        if(!available)
        {
            std::cout<<"Insufficient logical CPUs for a Worker DSP pool\n";
            return 77;
        }
        const auto wanted=std::min(available,2u);
        worker.setLocalDspConfiguration({{engine::DspMode::manual,wanted},{},{}});
        check(worker.configure("worker-dsp",{project,{},1,"qa-worker-dsp"}),"Configure existing worker");
        std::uint64_t frame{};
        auto block=[&](bool playing)
        {
            check(worker.live("worker-dsp",{1,1,frame,double(frame)/25.,48000,playing}),"Enqueue block");
            const auto deadline=std::chrono::steady_clock::now()+5s;
            do
            {
                for(const auto& result:worker.drain())
                {
                    if(result.error.isNotEmpty())throw std::runtime_error(result.error.toStdString());
                    if(!result.audio)continue;
                    check(result.audio->frame==frame && result.audio->epoch==1,"Master PCM coordinates");
                    check(std::all_of(result.audio->pcm.begin(),result.audio->pcm.end(),[](float sample){
                        return std::isfinite(sample);
                    }),"Finite PCM");
                    if(playing)check(std::any_of(result.audio->pcm.begin(),result.audio->pcm.end(),[](float sample){
                        return std::abs(sample)>.01f;
                    }),"Non-silent detached PCM");
                    frame+=engine::clusterBlockFrames;
                    return;
                }
                std::this_thread::sleep_for(1ms);
            }while(std::chrono::steady_clock::now()<deadline);
            throw std::runtime_error("Worker response timed out");
        };
        block(true);
        auto status=worker.diagnostics()[0];
        check(int(status["active_local_dsp_workers"])==int(wanted) &&
              status["local_dsp_tasks"].toString().getLargeIntValue()>0,"The actual returning graph used its worker pool");
        worker.setLocalDspConfiguration({});
        block(true);
        status=worker.diagnostics()[0];
        check(int(status["requested_local_dsp_mode"])==0 &&
              int(status["active_local_dsp_mode"])==2,"Defer detached pool replacement while playing");
        block(false);
        status=worker.diagnostics()[0];
        check(int(status["active_local_dsp_mode"])==0 && int(status["active_local_dsp_workers"])==0,
              "Apply SERIAL at the stopped boundary");
        block(true);
        worker.revoke();
        std::cout<<"PASS worker DSP renders returned PCM and applies mode changes at Stop\n";
        return 0;
    }
    catch(const std::exception& error)
    {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
