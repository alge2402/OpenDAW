#pragma once
#include "ClusterMasterFixture.h"
#include "PluginTestFixtures.h"
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/engine/WaveFile.h>
#include <cmath>
namespace opendaw::tests::c34
{
inline bool nativePerformance(const std::filesystem::path& root,const juce::String& instrument,const juce::String& effect)
{
    Pair p(root);auto host=std::make_shared<plugins::Vst3Host>(root/"native-worker",std::filesystem::u8path(fixtures::scannerExecutable().getFullPathName().toStdString()));
    host->connect(&p.worker);p.worker.setPluginController(host.get());p.wa->setPluginFactory(host);
    struct Close
    {
        Pair& p;std::shared_ptr<plugins::Vst3Host> host;
        ~Close(){if(p.bus)p.ws.detach(p.bus);p.worker.setPluginController(nullptr);host->closeEditors();host->connect(nullptr);p.wa->setPlaying(false);p.wa->shutdown();host->drainDisposals();}
    } close{p,host};
    auto wait=[&](auto done,const char* reason,int seconds=30)
    {const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);while(std::chrono::steady_clock::now()<end){juce::MessageManager::getInstance()->runDispatchLoopUntil(2);p.cycle();if(done())return;}throw std::runtime_error(reason);};
    p.link();const auto scan=host->generation();run(p.worker,control::PluginAction{control::PluginActionKind::rescan,0,{instrument.toStdString(),effect.toStdString()}});
    wait([&]{return host->generation()!=scan && p.worker.pluginScanStatus().find("Scan beendet")!=std::string::npos;},"Native cluster fixture scan");
    const auto entries=host->catalog();const auto find=[&](const juce::String& path)->control::PluginEntry
    {for(const auto& entry:entries){std::error_code ec;if(entry.status=="OK" && std::filesystem::equivalent(std::filesystem::u8path(entry.description.path),std::filesystem::u8path(path.toStdString()),ec) && !ec)return entry;}throw std::runtime_error("Requested exact native cluster fixture not found");};
    const auto synth=find(instrument),fx=find(effect);
    const auto track=p.shared(p.master,model::TrackKind::midi,"Native worker MIDI");wait([&]{return p.named(p.worker,"Native worker MIDI")!=0;},"Native MIDI track shared");const auto remote=p.named(p.worker,"Native worker MIDI");
    const auto clip=run(p.master,control::AddMidiClip{track,{},7680,"Native A4"});run(p.master,control::CreateNotes{clip,{{69,0,3840,100,1}}});wait([&]{return p.track(p.worker,remote).clips.size()==1;},"Native clip shared");
    run(p.worker,control::PluginTransaction{{control::LoadPlugin{remote,0,true,synth.description,synth.classId},control::LoadPlugin{remote,0,false,fx.description,fx.classId}}});p.volume(p.master,p.host,.5);wait([&]{return p.wt().mixer.volume==.5;},"Native shared gain");
    check(p.ms.setPlayback(p.host,model::ClusterPlaybackMode::render).isEmpty(),"Native render mode");wait([&]{return p.wt().clusterPlayback.mode==model::ClusterPlaybackMode::render;},"Native render mode confirmed");check(p.ms.render(p.host).isEmpty(),"Native worker render request");
    wait([&]{return p.mt().clusterPlayback.rendered.has_value();},"Native worker result transferred",60);const auto rendered=*p.mt().clusterPlayback.rendered;
    const auto pcm=engine::readWaveFile(std::filesystem::u8path(rendered.path));check(pcm.audio && pcm.audio->channels==2,"Native worker WAV validated");double energy{};for(unsigned i=1024;i<48000;++i)energy+=double(pcm.audio->samples[i*2])*pcm.audio->samples[i*2];check(energy>1e-4,"Real native VST instrument/effect produced PCM");
    check(p.master.pluginSlots().items.empty() && p.worker.pluginSlots().items.size()==2,"Real VST instances and state remain exclusively on worker");
    check(p.ma->prepare(48000) && p.ma->waitForGraph(p.master.snapshot().revision),"Native cached master graph");run(p.master,control::Play{});std::array<float,512> left{},right{};
    for(unsigned b=0;b<8;++b){p.ma->render(left.data(),right.data(),512);for(unsigned n=0;n<left.size();++n)check(std::abs(left[n]-.5f*pcm.audio->samples[(b*512+n)*2])<2e-4,"Real native render plays once through master shared controls");}
    run(p.master,control::Stop{});p.ma->render(left.data(),right.data(),512);run(p.master,control::Seek{0});
    check(p.ms.setPlayback(p.host,model::ClusterPlaybackMode::live).isEmpty(),"Native live mode");wait([&]{return p.wt().clusterPlayback.mode==model::ClusterPlaybackMode::live;},"Native live mode confirmed");check(p.ma->waitForGraph(p.master.snapshot().revision),"Native live master graph");run(p.master,control::Play{});
    double liveEnergy{},difference{};std::uint64_t frames{};
    for(int b=0;b<64;++b)
    {
        const auto received=p.ma->clusterStream().stats().received;p.ma->render(left.data(),right.data(),512);
        for(unsigned n=0;n<left.size();++n,++frames)if(frames>11000 && frames<30000){const auto expected=.5f*pcm.audio->samples[(frames-9728)*2];liveEnergy+=double(left[n])*left[n];difference+=double(left[n]-expected)*(left[n]-expected);}
        wait([&]{return p.ma->clusterStream().stats().received>received;},"Real native live audio packet",30);
    }
    check(liveEnergy>1e-4 && difference/liveEnergy<.001,"Real worker VST live PCM matches its offline render after latency compensation");
    for(unsigned iteration=0;iteration<6;++iteration)
    {
        for(auto mode:{model::ClusterPlaybackMode::render,model::ClusterPlaybackMode::disabled,model::ClusterPlaybackMode::live})
        {
            const bool worker=iteration%2;auto& sync=worker?p.ws:p.ms;const auto channel=worker?p.bus:p.host;
            check(sync.setPlayback(channel,mode).isEmpty(),"Repeated native Live/Render/Off switch accepted from either host");
            wait([&]{return p.mt().clusterPlayback.mode==mode && p.wt().clusterPlayback.mode==mode;},"Repeated native mode change converges");
            check(p.ma->waitForGraph(p.master.snapshot().revision),"Master graph for repeated mode change");
            p.ma->render(left.data(),right.data(),512);
            if(mode!=model::ClusterPlaybackMode::live)wait([&]{return p.ws.status()["processing"].size()==0;},"Disabled/native cached mode releases the live DSP session");
            else for(unsigned b=0;b<4;++b)
            {
                const auto before=p.ma->clusterStream().stats().received;p.ma->render(left.data(),right.data(),512);
                wait([&]{return p.ma->clusterStream().stats().received>before;},"Native live restarts after releasing its previous factory");
            }
        }
    }
    std::ofstream(root/"native-performance.json")<<bridge::encode(bridge::object({{"render",true},{"live",true},{"workerOnlyPlugins",true},{"liveEnergy",liveEnergy},{"relativeDifference",difference/liveEnergy},{"humanListening",false},{"physicalLan",false},{"status",p.ms.status()}}));
    return true;
}
}
