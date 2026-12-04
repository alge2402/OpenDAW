#include "ClusterProcessing.h"
#include <opendaw/model/ProjectState.h>
#include <fstream>
#include <iostream>
#include <thread>
#include <cmath>
using namespace opendaw;
using namespace bridge::cluster;
int main(int argc,char** argv)
{
    try
    {
        if(argc!=2)throw std::runtime_error("Isolated output required");
        const auto root=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(root);
        auto project=std::make_shared<model::ProjectState>();project->nextId=5;
        model::Track bus;bus.id=1;bus.kind=model::TrackKind::submix;bus.name="Worker loop bus";
        model::Track track;track.id=2;track.submixId=1;track.name="Worker loop instrument";track.instrument.kind=model::InstrumentKind::sine;
        model::MidiClip clip;clip.id=3;clip.lengthTicks=1024;model::MidiNote note;note.id=4;note.pitch=60;note.velocity=100;note.lengthTicks=1024;clip.notes.push_back(note);track.clips.push_back(clip);
        project->tracks={bus,track};if(!model::validProject(*project))throw std::runtime_error("Valid worker MIDI project required");
        Processing worker(root/"dsp");if(!worker.configure("loop",{project,{},1,"worker-loop"}))throw std::runtime_error("Worker configure");
        std::array<double,4> energy{};std::array<unsigned,4> samples{};std::uint64_t blocks{};
        // Four real MIDI passes on a continuous network sample timeline. Only
        // the musical position wraps; the PCM epoch and frame stay monotonic.
        for(unsigned n=0;n<200;++n)
        {
            const std::uint64_t frame=std::uint64_t(n)*engine::clusterBlockFrames;
            const double tick=double(frame%25600)/25.;
            if(!worker.live("loop",{1,7,frame,tick,48000,true}))throw std::runtime_error("Worker request rejected");
            const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);bool received=false;
            while(!received && std::chrono::steady_clock::now()<end)
            {
                for(const auto& out:worker.drain())
                {
                    if(out.error.isNotEmpty())throw std::runtime_error(out.error.toStdString());
                    if(!out.audio)continue;
                    if(out.audio->epoch!=7 || out.audio->frame!=frame)throw std::runtime_error("PCM timeline changed at musical loop");
                    for(float sample:out.audio->pcm){if(!std::isfinite(sample))throw std::runtime_error("Non-finite worker PCM");energy[n/50]+=double(sample)*sample;++samples[n/50];}
                    ++blocks;received=true;
                }
                if(!received)std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if(!received)throw std::runtime_error("Worker response deadline");
        }
        worker.revoke();std::ofstream output(root/"result.json");output<<"{\"blocks\":"<<blocks<<",\"epoch\":7,\"loop_rms\":[";
        bool audible=true;for(unsigned i=0;i<energy.size();++i){const auto rms=std::sqrt(energy[i]/samples[i]);output<<(i?",":"")<<rms;audible&=rms>.001;}
        output<<"]}\n";output.close();
        if(blocks!=200 || !audible)throw std::runtime_error("Worker stops producing MIDI audio after musical loop with continuous PCM epoch");
        std::cout<<"PASS worker MIDI remains audible on all four loops with monotonic PCM frames\n";return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
