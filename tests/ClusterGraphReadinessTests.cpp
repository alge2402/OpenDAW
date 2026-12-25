#include "../src/bridge/ClusterProcessing.h"
#include <opendaw/engine/AudioExport.h>
#include "SoundFontFixtures.h"
#include "WaveFixtures.h"
#include <iostream>
#include <thread>
#include <algorithm>
#include <cmath>
using namespace opendaw;using namespace bridge;using namespace bridge::cluster;
namespace
{
void check(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
model::ProjectState project(const std::filesystem::path& font)
{
    model::ProjectState p;p.nextId=6;p.soundFonts.push_back({1,"QA bank",fixtures::utf8(font)});
    model::Track bus;bus.id=2;bus.kind=model::TrackKind::submix;bus.name="Cluster 2";p.tracks.push_back(bus);
    model::Track t;t.id=3;t.name="MIDI 3";t.submixId=2;t.instrument={model::InstrumentKind::soundFont,1,0,0};
    model::MidiClip c;c.id=4;c.name="QA note";c.lengthTicks=76800;model::MidiNote n;n.id=5;n.pitch=60;n.velocity=100;n.lengthTicks=c.lengthTicks;c.notes.push_back(n);t.clips.push_back(c);p.tracks.push_back(t);return p;
}
engine::GraphReadiness readiness(const model::ProjectState& p)
{
    engine::AssetCache cache;auto g=engine::buildRenderGraph(p,39,cache);if(!g.graph){engine::GraphReadiness r;r.failure=g.category;return r;}engine::compilePlugins(*g.graph,p,nullptr,48000,{});return g.graph->readiness;
}
void expect(const model::ProjectState& p,const char* category)
{
    const auto r=readiness(p);check(!r.ready() && r.failure==category,"Exact typed media failure");
    for(const auto& issue:r.issues)check(issue.asset.find('/')==std::string::npos && issue.asset.find('\\')==std::string::npos,"Graph evidence contains basenames only");
}
std::vector<Processing::Output> request(Processing& dsp,std::uint64_t frame,double rate=48000)
{
    check(dsp.live("qa",{2,1,frame,double(frame)/25,rate,true}),"Bounded request admitted");
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    do
    {
        auto out=dsp.drain();
        // The worker can report graph progress before the sink submits PCM.
        std::erase_if(out,[](const auto& event){return event.livePhase.isNotEmpty();});
        if(!out.empty())return out;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }while(std::chrono::steady_clock::now()<until);
    throw std::runtime_error("DSP response timeout");
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==2,"Isolated QA output required");const auto root=std::filesystem::absolute(argv[1])/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);
        const auto font=root/"qa.sf2";const auto bytes=sfFixtures::font(false,{});sfFixtures::write(font,bytes);const auto valid=project(font);
        check(readiness(valid).ready(),"Valid instrument ready");
        auto bad=valid;bad.soundFonts[0].path=fixtures::utf8(root/"absent.sf2");expect(bad,"fontUnavailable");
        bad=valid;bad.tracks[1].instrument.bank=127;expect(bad,"fontPresetMissing");
        const auto invalid=root/"invalid.sf2";sfFixtures::write(invalid,{1,2,3});bad=valid;bad.soundFonts[0].path=fixtures::utf8(invalid);expect(bad,"fontInvalid");
        bad=valid;bad.soundFonts.clear();expect(bad,"fontReferenceMissing");
        bad=valid;bad.nextId=7;model::AudioClip clip;clip.id=6;clip.name="QA invalid";clip.sourcePath=fixtures::utf8(root/"invalid.wav");clip.sourceFrames=48000;clip.sourceSampleRate=48000;clip.sourceChannels=2;clip.lengthTicks=1920;bad.tracks[1].kind=model::TrackKind::audio;bad.tracks[1].clips.clear();bad.tracks[1].instrument={};bad.tracks[1].audioClips.push_back(clip);sfFixtures::write(root/"invalid.wav",{1,2,3});expect(bad,"audioInvalid");
        bad=valid;bad.nextId=7;model::PluginSlot slot;slot.id=6;slot.channel=3;slot.instrument=true;slot.inputs=0;slot.description={"qa:missing","Missing plugin","QA","absent.vst3","Instrument",0,true,0,2};bad.plugins.push_back(slot);expect(bad,"pluginInitialization");
        auto notice=bytes;const std::string shdr="shdr";const auto header=std::search(notice.begin(),notice.end(),shdr.begin(),shdr.end());check(header!=notice.end(),"Fixture sample table");const auto offset=std::size_t(header-notice.begin())+8+28;
        for(unsigned i=0;i<4;++i)notice[offset+i]=std::uint8_t(999999u>>(i*8));const auto advisory=root/"advisory.sf2";sfFixtures::write(advisory,notice);auto warned=project(advisory);const auto safe=readiness(warned);check(safe.ready() && !safe.issues.empty() && safe.issues[0].category=="fontMetadataNotice","Unsafe raw loop is advisory after effective-zone validation");
        auto exported=warned;exported.tracks[1].clips[0].lengthTicks=1920;exported.tracks[1].clips[0].notes[0].lengthTicks=1920;engine::AudioExportOptions options;options.path=root/"advisory.wav";
        check(engine::exportAudio(exported,options,nullptr).ok,"Export uses the same safe advisory policy");
        exported.tracks[1].instrument.bank=127;options.path=root/"rejected.wav";const auto rejected=engine::exportAudio(exported,options,nullptr);check(!rejected.ok && rejected.message.find("fontPresetMissing")!=std::string::npos && !std::filesystem::exists(options.path),"Export rejects missing presets without a partial result");
        engine::GraphReadiness bounded;for(int i=0;i<129;++i)bounded.add(3,1,"soundFont","qa.sf2","notice",false);bounded.add(3,1,"soundFont","qa.sf2","resourceLimit",true);check(!bounded.ready() && bounded.issues.size()==128 && bounded.omitted==2,"Diagnostic truncation cannot hide fatal errors");
        Processing dsp(root/"dsp");check(dsp.configure("qa",{std::make_shared<model::ProjectState>(warned),{},2,"warned"}),"Advisory configuration");
        const auto output=request(dsp,0);check(output.size()==1 && output[0].audio && output[0].error.isEmpty(),"Advisory bank produces PCM");double peak=0;for(auto x:output[0].audio->pcm)peak=std::max(peak,std::abs(double(x)));check(peak>.0001,"Actual sample PCM, not just graph readiness");
        for(const auto rate:{44100.,48000.,96000.}){const auto out=request(dsp,std::uint64_t(rate)*512,rate);check(!out.empty() && out.back().audio,"Rate change restarts offline graph");}
        auto missing=valid;missing.soundFonts[0].path=fixtures::utf8(root/"recover.sf2");check(dsp.configure("qa",{std::make_shared<model::ProjectState>(missing),{},2,"missing"}),"Missing configuration");
        // New stream generation, monotonic frame; failure response is one precise code.
        auto out=request(dsp,100000000);check(out[0].error=="fontUnavailable" && !out[0].audio,"No silent sine fallback on cluster");
        std::uint64_t frame=100000512;for(int n=0;n<150;++n,frame+=512){check(dsp.live("qa",{2,1,frame,0,48000,true}),"Repeated requests remain bounded");std::this_thread::sleep_for(std::chrono::milliseconds(2));dsp.drain();}
        std::uint64_t suppressed{};check(unsignedId(dsp.diagnostics()[0]["suppressedRequests"],suppressed) && suppressed>100,"Persistent failure is throttled and counted");
        sfFixtures::write(root/"recover.sf2",bytes);bool recovered=false;const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(8);
        while(!recovered && std::chrono::steady_clock::now()<until){frame+=512;check(dsp.live("qa",{2,1,frame,0,48000,true}),"Recovery request");for(const auto& o:dsp.drain())if(o.audio)recovered=true;std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        check(recovered,"Repaired file recovers without reconfigure or pairing");
        std::this_thread::sleep_for(std::chrono::milliseconds(100));dsp.drain();
        const auto invalidRate=request(dsp,frame+512,0);check(invalidRate[0].error=="sampleRate","Unsupported rate classified");
        const auto measured=dsp.diagnostics();dsp.revoke();
        std::atomic<unsigned> sent{};auto sink=[&](const engine::ClusterAudioBlock&){++sent;return true;};
        check(dsp.configure("qa",{std::make_shared<model::ProjectState>(valid),{},2,"sink",sink}),"Sink configuration");check(request(dsp,0)[0].error.isEmpty() && sent==1,"Initial sink readiness");
        missing.soundFonts[0].path=fixtures::utf8(root/"still-missing.sf2");check(dsp.configure("qa",{std::make_shared<model::ProjectState>(missing),{},2,"sink-failed",sink}),"Fail previously healthy sink");check(request(dsp,512)[0].error=="fontUnavailable","Exact sink failure");
        check(dsp.configure("qa",{std::make_shared<model::ProjectState>(valid),{},2,"sink-repaired",sink}),"Repair sink configuration");check(request(dsp,1024)[0].error.isEmpty() && sent==2,"Recovery publishes cleared status to the master");
        std::ofstream(root/"result.json")<<juce::JSON::toString(object({{"passed",true},{"processing",measured},{"suppressedRequests",id(suppressed)},{"advisoryPcmPeak",peak},{"validRates",juce::var(juce::Array<juce::var>{44100,48000,96000})},{"intentionalRateErrors",1},{"recoveredWithoutPairing",recovered},{"sinkRecoveryStatusCleared",true},{"exportAdvisoryAccepted",true},{"exportInvalidPresetRejected",true}}),true,17);
        dsp.revoke();std::cout<<"HF2 readiness, PCM, failures, backoff, recovery and rates PASS\n";return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
