// Focused reproduction with a real bank. No devices, sockets, or user profiles.
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/AudioExport.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/model/Diagnostics.h>
#include "ClusterProcessing.h"
#include <fstream>
#include <iostream>
#include <thread>
#include <cmath>
using namespace opendaw;using namespace bridge;using namespace bridge::cluster;
int main(int argc,char** argv)
{
    try
    {
        if(argc!=4)throw std::runtime_error("Font, isolated output and baseline/fixed mode required");
        const auto font=std::filesystem::absolute(argv[1]),root=std::filesystem::absolute(argv[2]);std::filesystem::create_directories(root);
        diagnostics::configure(root/"diagnostics");
        auto bank=instruments::loadSoundFont(font);if(!bank.bank)throw std::runtime_error(bank.error);
        bool preset=false;for(const auto& p:bank.bank->presets)if(p.bank==0 && p.program==0)preset=true;
        if(!preset)throw std::runtime_error("Real bank lacks expected bank 0/program 0");
        model::ProjectState project;project.name="HF2 Fluid reproduction";project.nextId=6;
        project.soundFonts.push_back({1,"FluidR3_GM2-2",font.string()});
        model::Track bus;bus.id=2;bus.kind=model::TrackKind::submix;bus.name="Cluster 2";project.tracks.push_back(bus);
        model::Track track;track.id=3;track.name="MIDI 3";track.submixId=2;track.instrument={model::InstrumentKind::soundFont,1,0,0};
        model::MidiClip clip;clip.id=4;clip.name="Fluid QA";clip.lengthTicks=7680;
        model::MidiNote note;note.id=5;note.pitch=60;note.lengthTicks=7680;note.velocity=100;clip.notes.push_back(note);track.clips.push_back(clip);project.tracks.push_back(track);
        if(!model::validProject(project))throw std::runtime_error("Invalid reproduction project");
        if(!control::writeProjectFile(root/"test-project.opendaw",project,project.nextId).ok())throw std::runtime_error("Save isolated project copy");
        auto projected=engine::clusterProcessingProject(project,2,false);engine::AssetCache cache;
        auto graph=engine::buildRenderGraph(projected,39,cache);if(!graph.graph)throw std::runtime_error(graph.error);
        auto warnings=array();for(const auto& w:graph.graph->warnings)warnings.append(juce::String(w));
        auto audio=std::make_unique<engine::AudioEngine>();if(!audio->prepare(48000) || !audio->installOfflineGraph(std::move(graph.graph)))throw std::runtime_error("Local graph installation");
        audio->setPlaying(true);double peak=0,energy=0;std::uint64_t samples=0;std::array<float,512> l{},r{};
        for(int n=0;n<94;++n){audio->render(l.data(),r.data(),l.size());for(unsigned i=0;i<l.size();++i){peak=std::max({peak,std::abs(double(l[i])),std::abs(double(r[i]))});energy+=double(l[i])*l[i]+double(r[i])*r[i];samples+=2;}}
        const auto fallback=audio->telemetry().fontFallbackStarts;audio.reset();
        Processing backend(root/"backend");if(!backend.configure("fluid",{std::make_shared<model::ProjectState>(project),{},2,"fluid-real-bank"}))throw std::runtime_error("Backend configure");
        std::uint64_t blocks=0,failures=0;double backendPeak=0;
        for(unsigned frame=0;frame<10*engine::clusterBlockFrames;frame+=engine::clusterBlockFrames)
        {
            if(!backend.live("fluid",{2,1,frame,double(frame)/25,48000,true}))throw std::runtime_error("Backend request");
            const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);bool received=false;
            do{for(const auto& o:backend.drain()){if(o.audio){++blocks;for(float v:o.audio->pcm)backendPeak=std::max(backendPeak,std::abs(double(v)));received=true;}if(o.error.isNotEmpty()){++failures;received=true;}}if(!received)std::this_thread::sleep_for(std::chrono::milliseconds(2));}while(!received && std::chrono::steady_clock::now()<until);
            if(!received)throw std::runtime_error("Backend response timeout");
        }
        const bool fixed=std::string(argv[3])=="fixed";
        const bool passed=peak>.0001 && fallback==0 && (fixed?blocks==10 && failures==0 && backendPeak>.0001:blocks==0 && failures==10 && warnings.size()>0);
        const auto result=object({{"passed",passed},{"baseline",!fixed},{"track",3},{"instrument","soundFont"},{"font",juce::String(font.filename().string())},{"bank",0},{"program",0},{"presets",int(bank.bank->presets.size())},{"warnings",warnings},{"localPeak",peak},{"localRms",std::sqrt(energy/samples)},{"localFallbackStarts",id(fallback)},{"backendBlocks",id(blocks)},{"backendFailures",id(failures)},{"backendPeak",backendPeak}});
        std::ofstream(root/"result.json")<<juce::JSON::toString(result,true,17);std::cout<<juce::JSON::toString(result,true,17)<<'\n';backend.revoke();diagnostics::shutdown();return passed?0:1;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
