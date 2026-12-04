#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/engine/AudioExport.h>
#include "../src/engine/AudioFileDecoder.h"
#include "WaveFixtures.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#include <stdexcept>

thread_local bool curveRealtime{};std::atomic<unsigned> curveAllocations{},curveFrees{};
void* operator new(std::size_t n){if(curveRealtime)++curveAllocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{if(curveRealtime&&p)++curveFrees;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
namespace
{
using namespace opendaw;using namespace model;using namespace control;
void check(bool b,const char* message){if(!b)throw std::runtime_error(message);}
void near(double a,double b,double tolerance,const char* message){check(std::isfinite(a)&&std::abs(a-b)<=tolerance,message);}
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService api;
    explicit Fixture(const std::filesystem::path& dir):api(*audio,dir/"presets",dir/"samplers"){}
    Result edit(MixerEdit e){auto r=api.execute(MixerTransaction{{std::move(e)}});check(r.ok(),errorMessage(r.error));return r;}
    void ready(){check(audio->waitForGraph(api.snapshot().revision),"Prepared graph deadline");std::array<float,1> l{},r{};audio->render(l.data(),r.data(),0);}
};
void math(unsigned type)
{
    const auto curve=static_cast<AutomationCurveType>(type);
    for(const auto range:std::array<std::array<double,2>,4>{{{0,2},{2,0},{-1,1},{1,-1}}})
    {
        AutomationCurve c{true,{{1,9,range[0],curve},{2,10,range[1]}}};const auto target=range[0]<0||range[1]<0?AutomationTarget::pan:AutomationTarget::volume;
        check(automationValue(c,target,9,0)==range[0]&&automationValue(c,target,10,0)==range[1],"Exact endpoints in one-tick segment");
        double previous=range[0];for(int i=0;i<=10000;++i){const double t=i/10000.0;const auto value=automationValue(c,target,9+t,0);check(std::isfinite(value)&&value>=std::min(range[0],range[1])&&value<=std::max(range[0],range[1]),"Bounded finite interpolation");check(range[0]<range[1]?value>=previous:value<=previous,"Monotone rising/falling curve");previous=value;}
    }
    check(automationShape(curve,0)==0&&automationShape(curve,1)==1,"Normalized exact endpoints");
    if(type==1)near(automationShape(curve,.5),.25,1e-15,"Quadratic Ease In");
    if(type==2)near(automationShape(curve,.5),.75,1e-15,"Quadratic Ease Out");
    if(type==3)near(automationShape(curve,.25),.15625,1e-15,"Smoothstep");
    if(type==4)near(automationShape(curve,.5),1/(1+std::exp(2.0)),1e-15,"Normalized exponential");
    if(type==5)near(automationShape(curve,.5),std::log1p(std::expm1(4.0)*.5)/4,1e-15,"Normalized logarithm");
}
void numeric()
{
    check(automationShape(AutomationCurveType::easeIn,.5)!=automationShape(AutomationCurveType::exponential,.5),"Ease In differs from exponential");
    check(automationShape(AutomationCurveType::easeOut,.5)!=automationShape(AutomationCurveType::logarithmic,.5),"Ease Out differs from logarithm");
    for(unsigned i=0;i<6;++i)for(const double t:{-1.,2.,double(NAN),double(INFINITY),double(-INFINITY)})check(std::isfinite(automationShape(static_cast<AutomationCurveType>(i),t)),"Invalid normalized coordinates remain finite");
    AutomationCurve c{true,{{1,0,0,AutomationCurveType::exponential},{2,100,1}}};check(automationValue(c,AutomationTarget::mute,99,0)==0&&automationValue(c,AutomationTarget::mute,100,0)==1,"Discrete hold independent of shape");
    check(automationValue(c,AutomationTarget::volume,NAN,.7)==.7,"NaN tick fallback");check(!validAutomationShape(static_cast<AutomationCurveType>(6),1)&&!validAutomationShape(AutomationCurveType::linear,NAN)&&!validAutomationShape(AutomationCurveType::linear,2),"Invalid type/amount rejected");
}
void editing(const std::filesystem::path& dir,bool storage)
{
    Fixture f(dir);const auto track=f.api.execute(AddTrack{TrackKind::midi,"Curve history"}).id;
    auto first=f.edit(AddAutomationPoint{track,AutomationTarget::volume,0,.2}).id;auto last=f.edit(AddAutomationPoint{track,AutomationTarget::volume,960,1.7}).id;
    for(unsigned i=0;i<6;++i){check(f.api.execute(SaveProject{dir/("history"+std::to_string(i)+".opendaw")}).ok(),"Saved marker");f.edit(SetAutomationSegmentCurve{track,AutomationTarget::volume,first,last,static_cast<AutomationCurveType>(i)});check(f.api.automationPoints(track,AutomationTarget::volume).items.front().curveType==static_cast<AutomationCurveType>(i),"Set outgoing shape");if(i){check(f.api.snapshot().dirty,"Modified shape");check(f.api.execute(Undo{}).ok()&&!f.api.snapshot().dirty,"Undo restores saved marker and shape");check(f.api.execute(Redo{}).ok(),"Redo shape");}}
    const auto points=f.api.automationPoints(track,AutomationTarget::volume).items;
    check(f.api.execute(MixerTransaction{{SetAutomationSegmentCurve{track,AutomationTarget::volume,last,first,AutomationCurveType::sCurve}}}).error==Error::automationConflict,"Reject non-adjacent/reversed endpoints");
    check(f.api.execute(MixerTransaction{{SetAutomationSegmentCurve{track,AutomationTarget::mute,first,last,AutomationCurveType::sCurve}}}).error==Error::invalidAutomationPoint,"Mute cannot become continuous");
    const auto middle=f.edit(AddAutomationPoint{track,AutomationTarget::volume,480,.9}).id;auto split=f.api.automationPoints(track,AutomationTarget::volume).items;
    check(split[0].curveType==AutomationCurveType::logarithmic&&split[1].curveType==split[0].curveType,"Split inherits outgoing type on both parts");
    f.edit(DeleteAutomationPoint{track,AutomationTarget::volume,middle});check(f.api.automationPoints(track,AutomationTarget::volume).items==points,"Delete retains surviving left shape");
    check(f.api.execute(Undo{}).ok()&&f.api.automationPoints(track,AutomationTarget::volume).items==split,"Undo restores split point and shape");
    const auto copy=f.edit(CopyAutomationPoint{track,AutomationTarget::volume,first,240}).id;check(copy!=first&&f.api.automationPoints(track,AutomationTarget::volume).items[1].curveType==points[0].curveType,"Copy outgoing shape with new ID");
    f.edit(EditAutomationPoint{track,AutomationTarget::volume,copy,300,.4});check(f.api.automationPoints(track,AutomationTarget::volume).items[1].curveType==points[0].curveType,"Move retains shape");
    auto segments=f.api.automationSegments(track,AutomationTarget::volume);check(segments.items.size()==3&&segments.items[0].first.id==first&&segments.items[0].last.id==copy,"Stable adjacent segment query");check(f.api.automationSegments(track,AutomationTarget::volume,0,{},0,129).result.error==Error::invalidPage,"Bounded segments");check(f.api.automationSegments(track,AutomationTarget::volume,0,{},0,128,0).result.error==Error::staleRevision,"Revision-safe query");
    if(!storage)return;
    PluginDescription description{"vst3:curve:fixture","Missing state retained","OpenDAW QA","absent.vst3","Instrument",7,true,0,2};auto slot=f.api.execute(PluginTransaction{{LoadPlugin{track,0,true,description}}}).id;
    check(f.api.execute(PluginTransaction{{SetPluginState{slot,{1,2,3,4}},SetPluginParameter{slot,"p","Parameter",.3},SetPluginCurve{slot,"p",true,true,{{0,0,.1,AutomationCurveType::easeIn},{0,960,.9}}}}}).ok(),"Plugin state and curved parameter");
    f.edit(AddAutomationPoint{0,AutomationTarget::pan,0,-1});f.edit(AddAutomationPoint{0,AutomationTarget::pan,960,1});const auto master=f.api.automationSegments(0,AutomationTarget::pan).items[0];f.edit(SetAutomationSegmentCurve{0,AutomationTarget::pan,master.first.id,master.last.id,AutomationCurveType::sCurve});
    const auto file=dir/std::filesystem::u8path(u8"Kurven – 日本.opendaw");check(f.api.execute(SaveProject{file}).ok(),"Save format23");ProjectState saved;check(readProjectFile(file,saved).ok(),"Read shapes");
    {Fixture fresh(dir/"fresh");check(fresh.api.execute(LoadProject{file}).ok(),"Independent project lifecycle");ProjectSaveSnapshot loaded;check(fresh.api.prepareProjectSave(loaded).ok()&&*loaded.project==saved,"Every project field and shape survives full reopen");}
    std::ifstream in(file,std::ios::binary);const std::string text((std::istreambuf_iterator<char>(in)),{});check(text.starts_with("OPENDAW_PROJECT 23")&&text.find("AUTOMATION_SHAPES ")!=text.npos,"Versioned stable-ID extension");
    auto bad=text;const auto pos=bad.find("AUTOMATION_SHAPE ");bad.replace(pos,bad.find('\n',pos)-pos,"AUTOMATION_SHAPE 999999 4 1");std::ofstream(dir/"bad.opendaw",std::ios::binary)<<bad;ProjectState unchanged;unchanged.name="Untouched";check(!readProjectFile(dir/"bad.opendaw",unchanged).ok()&&unchanged.name=="Untouched","Unknown shape point rejected atomically");
    for(auto& t:saved.tracks)for(auto& c:t.automation)for(auto& p:c.points)p.curveType=AutomationCurveType::linear;for(auto& c:saved.master.automation)for(auto& p:c.points)p.curveType=AutomationCurveType::linear;for(auto& s:saved.plugins)for(auto& a:s.parameters)for(auto& p:a.automation.points)p.curveType=AutomationCurveType::linear;
    check(writeProjectFile(dir/"legacy.opendaw",saved,saved.nextId).ok(),"Legacy writer remains conditional");ProjectState legacy;check(readProjectFile(dir/"legacy.opendaw",legacy).ok()&&legacy==saved,"Old format defaults to linear");
}
std::shared_ptr<ProjectState> audioProject(const std::filesystem::path& dir,AutomationCurveType type,bool pan=false,bool tone=false)
{
    const auto wave=dir/"constant.wav";std::vector<float> source(48000,.1f);if(tone)for(std::size_t i=0;i<source.size();++i)source[i]=float(.1*std::cos(2*3.141592653589793*1000*i/48000));fixtures::wave(wave,48000,1,source);
    auto p=std::make_shared<ProjectState>();p->nextId=100;Track t;t.id=1;t.name="Signal";t.kind=TrackKind::audio;AudioClip clip;clip.id=2;clip.name="Constant";clip.sourcePath=fixtures::utf8(wave);clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.sourceFrames=48000;clip.lengthTicks=1920;t.audioClips.push_back(clip);p->tracks.push_back(t);
    p->master.automation[pan?1:0].points={{3,0,pan?-1.:0.,type},{4,960,pan?1.:2.}};check(validProject(*p),"Valid render project");return p;
}
std::vector<float> render(const std::shared_ptr<ProjectState>& p,int block)
{
    check(validProject(*p),"Valid transport/render model");auto audio=std::make_unique<engine::AudioEngine>();check(audio->prepare(48000),"Render prepare");check(audio->submitProject(p,1),"Render submit");if(!audio->waitForGraph(1))throw std::runtime_error("Render graph: "+audio->buildStatus()->error);std::vector<float> data(48000*2);audio->setPlaying(true);std::array<float,1024> l{},r{};
    for(int at=0;at<48000;){const int n=std::min(block,48000-at);audio->render(l.data(),r.data(),n);for(int i=0;i<n;++i){data[2*(at+i)]=l[i];data[2*(at+i)+1]=r[i];}at+=n;}return data;
}
void playback(const std::filesystem::path& dir,bool pan,bool realtime)
{
    for(unsigned type=0;type<6;++type)
    {
        auto p=audioProject(dir,static_cast<AutomationCurveType>(type),pan);auto reference=render(p,127),split=render(p,1024);check(reference==split,"Device block partition does not change automation");
        for(int frame:{6000,12000,18000})
        {
            const auto v=automationShape(static_cast<AutomationCurveType>(type),frame/24000.0);
            near(reference[2*frame],pan?.1*std::min(1.,2*(1-v)):.2*v,2e-6,"Rendered left follows curve");near(reference[2*frame+1],pan?.1*std::min(1.,2*v):.2*v,2e-6,"Rendered right follows curve");
        }
        auto engine=std::make_unique<engine::AudioEngine>();check(engine->prepare(48000)&&engine->submitProject(p,7)&&engine->waitForGraph(7),"Seek graph");std::array<float,256> l{},r{};engine->render(l.data(),r.data(),1);check(engine->seek(480),"Seek curved lane");engine->setPlaying(true);engine->render(l.data(),r.data(),1);near(l[0],pan?.1*std::min(1.,2*(1-automationShape(static_cast<AutomationCurveType>(type),.5))):.2*automationShape(static_cast<AutomationCurveType>(type),.5),2e-5,"Seek uses same global curve");
        if(realtime)
        {
            curveAllocations=curveFrees=0;curveRealtime=true;const auto start=std::chrono::steady_clock::now();for(int i=0;i<200;++i)engine->render(l.data(),r.data(),256);const auto elapsed=std::chrono::steady_clock::now()-start;curveRealtime=false;
            check(curveAllocations==0&&curveFrees==0,"No callback allocations or frees");check(elapsed<std::chrono::seconds(1),"200 curved callback blocks exceed realtime budget");
        }
    }
}
void transport(const std::filesystem::path& dir,bool trackAutomation)
{
    for(unsigned type=0;type<6;++type)
    {
        auto p=audioProject(dir,static_cast<AutomationCurveType>(type));
        if(trackAutomation)
        {
            p->tracks[0].automation[0]=p->master.automation[0];p->master.automation={};const auto pcm=render(p,256);double gain=0;const double smoothing=1-std::exp(-1/(48000*.005));
            for(int i=0;i<24000;++i){const auto target=2*automationShape(static_cast<AutomationCurveType>(type),i/24000.0);gain=i?gain+(target-gain)*smoothing:target;near(pcm[2*i],.1*gain,2e-6,"Track output follows shape plus existing 5ms smoothing");}continue;
        }
        p->songRegion={0,960,true};auto pcm=render(p,127);for(int frame:{1000,6000,12000,18000})near(pcm[2*frame],pcm[2*(frame+24000)],3e-6,"Loop repeats absolute musical curve");
        p->songRegion={};p->tempoMap={{0,500000},{480,1000000}};p->tracks[0].audioClips[0].lengthTicks=*audioDurationTicks(*p,{},48000,48000);pcm=render(p,256);near(pcm[48000],.2*automationShape(static_cast<AutomationCurveType>(type),.75),3e-6,"Tempo change retains musical curve position");
        auto audio=std::make_unique<engine::AudioEngine>();check(audio->prepare(48000)&&audio->submitProject(p,1)&&audio->waitForGraph(1)&&audio->seek(480),"Stopped seek fixture");std::array<float,256> l{},r{};audio->render(l.data(),r.data(),256);check(audio->telemetry().positionTicks==480 && std::all_of(l.begin(),l.end(),[](float x){return x==0;}),"Stop holds position and produces no clip audio");
    }
}
void exports(const std::filesystem::path& dir,engine::AudioExportFormat format,bool stems,bool trackAutomation=false)
{
    for(unsigned type=0;type<6;++type)
    {
        auto p=audioProject(dir,static_cast<AutomationCurveType>(type),false,true);if(trackAutomation){p->tracks[0].automation[0]=p->master.automation[0];p->master.automation={};}engine::AudioExportOptions o;o.format=format;o.encoding=format==engine::AudioExportFormat::wave?engine::WaveEncoding::float32:engine::WaveEncoding::pcm24;o.path=dir/("curve-"+std::to_string(type)+(stems?"-stems":engine::exportExtension(format)));o.stems=stems;o.stemProcessing=trackAutomation?engine::StemProcessing::track:engine::StemProcessing::master;
        // Existing outputs are never overwritten, including on repeated QA runs.
        if(std::filesystem::exists(o.path))o.path=dir/("curve-"+std::to_string(type)+"-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+(stems?"-stems":engine::exportExtension(format)));
        const auto result=engine::exportAudio(*p,o,nullptr);check(result.ok,result.message.c_str());const auto file=stems?o.path/result.files.front():o.path;auto decoded=engine::openAudioFile(file,{});check(bool(decoded.decoder),"Decode actual export");std::vector<float> pcm(48000*2);for(std::size_t at=0;at<48000;){const auto count=std::min<std::size_t>(4096,48000-at);check(decoded.decoder->read(at,count,pcm.data()+2*at,{}),"Read exported audio in bounded decoder blocks");at+=count;}auto expected=render(p,256);
        double error=0;for(int i=1000;i<46000;++i)error+=std::abs(pcm[2*i]-expected[2*i]);error/=45000;
        check(error<(format==engine::AudioExportFormat::mp3?.002:2e-6),"Export PCM differs from realtime curve (including encoder delay compensation)");
    }
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"Mode and QA directory");const std::string mode=argv[1];const std::filesystem::path dir=argv[2];std::filesystem::create_directories(dir);
        if(mode.starts_with("math"))math(unsigned(std::stoi(mode.substr(4))));else if(mode=="numeric")numeric();else if(mode=="editing"||mode=="storage")editing(dir,mode=="storage");else if(mode=="playback"||mode=="pan"||mode=="realtime")playback(dir,mode=="pan",mode=="realtime");else if(mode=="transport"||mode=="track")transport(dir,mode=="track");else if(mode=="wav"||mode=="flac"||mode=="mp3"||mode=="stems"||mode=="stems_flac"||mode=="stems_mp3"||mode=="track_stems")exports(dir,mode=="flac"||mode=="stems_flac"?engine::AudioExportFormat::flac:mode=="mp3"||mode=="stems_mp3"?engine::AudioExportFormat::mp3:engine::AudioExportFormat::wave,mode.find("stems")!=mode.npos,mode=="track_stems");else throw std::runtime_error("Unknown curve case");std::cout<<"PASS automation curves "<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){curveRealtime=false;std::cerr<<e.what()<<'\n';return 1;}
}
