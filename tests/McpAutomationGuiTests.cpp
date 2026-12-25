#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "McpAutomationGuiTests.h"
#include "WaveFixtures.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/engine/WaveFile.h>
#include <opendaw/control/ProjectFile.h>
#include "../src/engine/AudioFileDecoder.h"
#include <future>
#include <fstream>
#include <iostream>
#include <cmath>

namespace
{
using namespace opendaw;using namespace model;using namespace control;using namespace bridge;
void check(bool b,const char* message){if(!b)throw std::runtime_error(message);}
template<class F>void until(F done,const char* message,int timeout=60000)
{const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeout);do{juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(done())return;}while(std::chrono::steady_clock::now()<end);throw std::runtime_error(message);}
Json textPath(const std::filesystem::path& p){return juce::String::fromUTF8(fixtures::utf8(p).c_str());}
ObjectId number(const Json& v){std::uint64_t id{};check(unsignedId(v,id),"Stable returned ID");return id;}
struct Window:juce::DocumentWindow{Window():DocumentWindow("OpenDAW - MCP Automation QA",juce::Colour(0xff171a20),allButtons){setUsingNativeTitleBar(true);}void closeButtonPressed()override{setVisible(false);}};
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService api;
    std::shared_ptr<plugins::Vst3Host> host;Bridge bridge;Window window;std::unique_ptr<ui::MainComponent> view;ObjectId track{},slot{};std::string parameter;int sequence{};
    explicit Fixture(const std::filesystem::path& dir):api(*audio,dir/"instruments",dir/"samplers"),bridge(api)
    {
        check(audio->prepare(48000),"Prepare QA audio");bridge.setPolicy({true,true,true,true,dir});check(bridge.policy().enabled,"Isolated QA bridge binds");
        view=std::make_unique<ui::MainComponent>(api,dir/"view.workspace");window.setContentNonOwned(view.get(),false);window.centreWithSize(1280,1050);window.setVisible(true);
    }
    ~Fixture(){bridge.shutdown();window.clearContentComponent();view.reset();if(host){host->connect(nullptr);api.setPluginController(nullptr);audio->setPluginFactory({});audio->shutdown();host->drainDisposals();}}
    Json call(const char* name,Json args=object({}),bool success=true)
    {
        const auto* definition=tool(name);check(definition,"Known MCP tool");const auto request="qa-"+juce::String(++sequence);
        if(definition->access){args.getDynamicObject()->setProperty("request_id",request);args.getDynamicObject()->setProperty("expected_revision",id(api.snapshot().revision));args.getDynamicObject()->setProperty("bridge_epoch",bridge.epoch());}
        Request r;r.clientId="gui-qa";r.requestId=request;r.name=name;r.arguments=args;auto p=bridge.post(requestJson(r));bridge.pump(8);auto result=p->wait();
        if(success && !bool(result["ok"]))throw std::runtime_error(encode(result).toStdString());return result;
    }
    ObjectId command(const Command& command){const auto r=api.execute(command);check(r.ok(),errorMessage(r.error));return r.id;}
    void ready(){const auto revision=api.snapshot().revision;until([&]{auto s=audio->buildStatus();return s->revision==revision && !s->building && !s->pluginsPending;},"QA graph and plugin readiness deadline");check(audio->buildStatus()->error.empty(),"QA graph build error");audio->render(nullptr,nullptr,0);}
    Json target(const char* kind,const char* name)
    {for(int at=0;;){auto r=call("list_automation_targets",object({{"track_id",id(kind==std::string("master")?0:track)},{"target_type",kind},{"offset",at}}));for(const auto& v:*r["data"]["items"].getArray())if(v["parameter_name"].toString()==name)return v;if(r["data"]["next_offset"].isVoid())break;at=int(r["data"]["next_offset"]);}throw std::runtime_error("Discovered automation target absent");}
    void batch(Json target,Json points,const char* strategy="insert",int end=0)
    {auto a=object({{"target_id",target},{"strategy",strategy},{"points",points}});if(std::string(strategy)=="replace_range"){a.getDynamicObject()->setProperty("start_tick",0);a.getDynamicObject()->setProperty("end_tick",end);}call("set_automation_points",a);}
    void strings(const std::filesystem::path& font)
    {
        track=command(AddTrack{TrackKind::midi,"SoundFont Strings MCP QA"});check(api.configureDefaultSoundFont({},font),"Prepare real SoundFont");until([&]{return api.defaultSoundFont().phase!=DefaultFontPhase::loading;},"SoundFont deadline");check(api.defaultSoundFont().phase==DefaultFontPhase::ready,"Real SoundFont ready");command(AssignDefaultSoundFont{track,0,48});
        auto clip=command(AddMidiClip{track,{1,1,0},15360,"Four bars of strings"});command(CreateNotes{clip,{{60,0,15360,100,1},{64,0,15360,80,1},{67,0,15360,85,1}}});
    }
    void signal(const std::filesystem::path& dir)
    {
        track=command(AddTrack{TrackKind::audio,"MCP native signal"});const auto path=dir/"signal.wav";std::vector<float> pcm(144000);for(std::size_t i=0;i<pcm.size();++i)pcm[i]=float(.1*std::cos(2*3.141592653589793*1000*i/48000));fixtures::wave(path,48000,1,pcm);
        AudioClip clip;clip.name="Signal";clip.sourcePath=fixtures::utf8(path);clip.sourceFrames=pcm.size();clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=5760;command(AttachAudioClip{track,clip});
    }
    void native(const std::filesystem::path& dir,const std::filesystem::path& plugin,bool load=true)
    {
        const auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("OpenDAWPluginScanner.exe");host=std::make_shared<plugins::Vst3Host>(dir/"registry",std::filesystem::u8path(scanner.getFullPathName().toStdString()));host->connect(&api);api.setPluginController(host.get());audio->setPluginFactory(host);
        if(load){signal(dir);command(PluginAction{PluginActionKind::rescan,0,{fixtures::utf8(plugin)}});until([&]{return host->scanProgress().state==PluginOperationState::completed;},"Native scan deadline");auto catalog=host->catalog();auto found=std::find_if(catalog.begin(),catalog.end(),[](const auto& e){return e.processValidated&&!e.description.instrument;});check(found!=catalog.end(),"Actual VST3 QA effect");slot=command(PluginTransaction{{LoadPlugin{track,0,false,found->description}}});ready();auto t=target("vst3","Gain");parameter=t["parameter"].toString().toStdString();check(double(t["minimum"])==0 && double(t["maximum"])==1 && t["value_domain"]==Json("normalized"),"Discovered normalized native domain");}
    }
    std::vector<float> render(int frames)
    {command(Stop{});command(Seek{0});audio->render(nullptr,nullptr,0);command(Play{});std::vector<float> out(frames);std::array<float,256> l{},r{};for(int at=0;at<frames;){int n=std::min(256,frames-at);audio->render(l.data(),r.data(),n);std::copy_n(l.begin(),n,out.begin()+at);at+=n;}command(Stop{});return out;}
    void show(bool plugin=false){view->showMcpAutomationForTest(track,plugin);until([&]{return view->matchesMcpAutomationForTest();},"GUI consumes MCP project revision");}
    void picture(const std::filesystem::path& file){juce::PNGImageFormat png;juce::FileOutputStream stream(juce::File(juce::String::fromUTF8(fixtures::utf8(file).c_str())));check(stream.openedOk()&&png.writeImageToStream(view->createComponentSnapshot(view->getLocalBounds()),stream),"QA screenshot");}
};
std::vector<float> offlineReference(std::shared_ptr<ProjectState> p,int frames)
{auto audio=std::make_unique<engine::AudioEngine>();check(audio->prepare(48000)&&audio->submitProject(p,1)&&audio->waitForGraph(1,std::chrono::seconds(30)),"Reference graph");audio->setPlaying(true);std::vector<float> out(frames);std::array<float,256> l{},r{};for(int at=0;at<frames;){int n=std::min(256,frames-at);audio->render(l.data(),r.data(),n);std::copy_n(l.begin(),n,out.begin()+at);at+=n;}return out;}
void stringsTest(Fixture& f,const std::filesystem::path& dir,const std::filesystem::path& font)
{
    f.strings(font);auto target=f.target("track","Volume");auto points=array();constexpr double values[]{.25,.45,.70,.90,1};constexpr int types[]{0,1,3,4,5};
    for(int i=0;i<5;++i){const auto tick=*toTicks({i+1,1,0},f.api.snapshot().project.timeSignature);points.append(object({{"tick",double(tick)},{"value",values[i]},{"curve_type",types[i]}}));}f.batch(target["target_id"],points);f.ready();
    auto listed=f.call("list_automation_points",object({{"target_id",target["target_id"]}}))["data"]["items"];check(listed.size()==5,"Five MCP string points");for(int i=0;i<5;++i)check(double(listed[i]["tick"])==i*3840 && double(listed[i]["value"])==values[i] && int(listed[i]["curve_type"])==types[i],"Exact musical ticks, values and forms");
    ProjectSaveSnapshot saved;check(f.api.prepareProjectSave(saved).ok(),"Strings snapshot");auto dry=std::make_shared<ProjectState>(*saved.project);dry->tracks.front().automation[0].enabled=false;auto reference=offlineReference(dry,384000);auto actual=f.render(384000);
    const auto curve=saved.project->tracks.front().automation[0];double gain=0;const double coefficient=1-std::exp(-1/(48000*.005));std::vector<double> expected(actual.size());for(std::size_t n=0;n<actual.size();++n){const auto targetValue=automationValue(curve,AutomationTarget::volume,n/25.,1);gain=n?gain+(targetValue-gain)*coefficient:targetValue;expected[n]=reference[n]*gain;}
    for(int at:{24000,96000,192000,288000,360000}){double expectedEnergy=0,actualEnergy=0;for(int n=at;n<at+12000;++n){expectedEnergy+=expected[n]*expected[n];actualEnergy+=double(actual[n])*actual[n];}check(expectedEnergy>1e-8 && std::abs(std::sqrt(actualEnergy/expectedEnergy)-1)<.04,"Actual SoundFont PCM follows MCP gain envelope");}
    f.show();f.picture(dir/"strings.png");
    for(const char* format:{"wav","flac","mp3"})for(bool stems:{false,true})
    {
        const auto path=dir/(std::string("strings-")+format+(stems?"-stems-":"-")+std::to_string(GetCurrentProcessId())+(stems?"":"."+std::string(format)));
        auto args=object({{"path",textPath(path)},{"format",format},{"bits",24},{"realtime_pacing",false}});if(stems)args.getDynamicObject()->setProperty("processing","track");
        const auto started=f.call(stems?"export_stems":"export_audio",args);const auto operation=started["data"]["operation_id"];Json status;
        until([&]{status=f.call("get_export_status",object({{"operation_id",operation}}));return status["data"]["status"]!=Json("running");},"MCP offline export deadline");check(status["data"]["status"]==Json("completed") && bool(status["data"]["ok"]),"MCP export completes with real encoder");
        auto file=stems?path/std::filesystem::u8path(status["data"]["files"][0].toString().toStdString()):path;auto decoded=engine::openAudioFile(file,{});check(bool(decoded.decoder),"Decode exported string audio");std::vector<float> pcm(384000*2);for(int at=0;at<384000;at+=4096)check(decoded.decoder->read(at,std::min(4096,384000-at),pcm.data()+2*at,{}),"Read bounded decoded export");
        double difference=0,energy=0;for(int n=24000;n<360000;++n){difference+=std::abs(double(pcm[2*n])-actual[n]);energy+=std::abs(actual[n]);}check(energy>1 && difference/energy<(std::string(format)=="mp3"?.08:.005),"Encoded MCP automation matches real-time PCM");
    }
    check(f.api.execute(SaveProject{dir/"strings.opendaw"}).ok(),"Persist MCP strings");check(f.view->editMcpAutomationForTest(number(listed[0]["point_id"])),"Manual GUI point drag");auto read=f.call("list_automation_points",object({{"target_id",target["target_id"]}}));check(read["data"]["items"][0]["point_id"]==listed[0]["point_id"] && double(read["data"]["items"][0]["tick"])==960,"MCP observes manual GUI edit with stable ID");f.call("undo");check(!f.api.snapshot().dirty,"Undo GUI drag restores saved MCP project");
}
void nativeTest(Fixture& f,const std::filesystem::path& dir)
{
    const auto target=f.target("vst3","Gain");auto values=array();values.append(object({{"tick",0},{"value",0}}));values.append(object({{"tick",960},{"value",1}}));f.batch(target["target_id"],values);
    const auto before=f.api.snapshot().revision;check(!bool(f.call("add_automation_point",object({{"target_id",target["target_id"]},{"tick",480},{"value",1.5}}),false)["ok"]) && f.api.snapshot().revision==before,"Reject non-normalized VST3 values");
    for(unsigned type=0;type<6;++type)
    {
        auto points=f.call("list_automation_points",object({{"target_id",target["target_id"]}}))["data"]["items"];
        f.call("set_automation_segment_curve",object({{"slot_id",id(f.slot)},{"parameter",target["parameter"]},{"first_point_id",points[0]["point_id"]},{"last_point_id",points[1]["point_id"]},{"curve_type",int(type)}}));f.ready();const auto audio=f.render(48000);
        for(int frame:{6032,12032,18032}){int source=frame-32,end=(source/32)*32+31;auto gain=std::round(automationShape(static_cast<AutomationCurveType>(type),end/24000.)*100)/100;auto expected=.2*std::cos(2*3.141592653589793*1000*source/48000)*gain;check(std::abs(audio[frame]-expected)<3e-4,"Actual 32-frame VST3 DSP follows MCP points and existing shape tool");}
        const auto offset=f.host->parameterInfo(f.slot,f.api.pluginParameters(f.slot).items[1].id);check(offset && offset->value==0,"Unrelated native Offset parameter unchanged");
    }
    f.show(true);f.picture(dir/"native.png");
}
void panTest(Fixture& f,const std::filesystem::path& dir)
{
    f.signal(dir);const auto target=f.target("master","Panorama");auto points=array();for(int i=0;i<3;++i)points.append(object({{"tick",i*960},{"value",double(i-1)},{"curve_type",3}}));f.batch(target["target_id"],points);f.ready();f.command(Play{});std::array<float,256> l{},r{};double left=0,right=0;
    for(int at=0;at<48000;at+=256){f.audio->render(l.data(),r.data(),256);for(int n=0;n<256;++n){const int frame=at+n;if(frame%48!=0 || frame>=48000)continue;const auto pan=frame<=24000?-1+automationShape(AutomationCurveType::sCurve,frame/24000.):automationShape(AutomationCurveType::sCurve,(frame-24000)/24000.);check(std::abs(l[n]-.1*std::min(1.,1-pan))<2e-5 && std::abs(r[n]-.1*std::min(1.,1+pan))<2e-5,"Actual left/right PCM follows MCP Smooth S pan");left+=std::abs(l[n]);right+=std::abs(r[n]);}}check(left>0 && right>0,"Both pan channels render");f.command(Stop{});
}
}
bool runMcpAutomationGuiTests(const juce::StringArray& args)
{
    try
    {
        check(args.size()==5,"MCP QA mode, directory, SoundFont and VST3 arguments");const auto mode=args[1].unquoted().toStdString();const auto dir=std::filesystem::u8path(args[2].unquoted().toStdString());std::filesystem::create_directories(dir);
        if(juce::SystemStats::getEnvironmentVariable("OPENDAW_AI_PIPE_SUFFIX",{}).isEmpty())SetEnvironmentVariableA("OPENDAW_AI_PIPE_SUFFIX",("mcp-qa-"+std::to_string(GetCurrentProcessId())).c_str());
        Fixture f(dir);const auto font=std::filesystem::u8path(args[3].unquoted().toStdString()),plugin=std::filesystem::u8path(args[4].unquoted().toStdString());
        if(mode=="strings")stringsTest(f,dir,font);else if(mode=="pan")panTest(f,dir);else if(mode=="native"){f.native(dir,plugin);nativeTest(f,dir);}
        else if(mode=="seed")
        {
            f.native(dir,plugin);auto target=f.target("vst3","Gain");auto points=array();for(int i=0;i<7;++i)points.append(object({{"tick",i*480},{"value",i%2?.8:.2},{"curve_type",i%6}}));f.batch(target["target_id"],points);f.ready();check(f.api.execute(SaveProject{dir/"native.opendaw"}).ok(),"Save native MCP project");auto data=f.render(48000);std::ofstream out(dir/"reference.f32",std::ios::binary);out.write(reinterpret_cast<const char*>(data.data()),data.size()*sizeof(float));std::ofstream(dir/"seed-pid.txt")<<GetCurrentProcessId();
        }
        else if(mode=="reopen")
        {
            unsigned pid{};std::ifstream(dir/"seed-pid.txt")>>pid;check(pid && pid!=GetCurrentProcessId(),"Fresh native application process");f.native(dir/"fresh",plugin,false);f.command(LoadProject{dir/"native.opendaw"});f.track=f.api.tracks().items[0].id;f.slot=f.api.pluginSlots().items[0].id;f.ready();auto target=f.target("vst3","Gain");auto points=f.call("list_automation_points",object({{"target_id",target["target_id"]}}))["data"]["items"];check(points.size()==7,"Native MCP curve restored");for(int i=0;i<6;++i)check(int(points[i]["curve_type"])==i,"All six restored native shapes");auto actual=f.render(48000);std::vector<float> reference(48000);std::ifstream in(dir/"reference.f32",std::ios::binary);check(bool(in.read(reinterpret_cast<char*>(reference.data()),reference.size()*sizeof(float))),"Native reference");for(int i=128;i<48000;++i)check(std::abs(reference[i]-actual[i])<2e-6,"Native state and MCP automation survive independent reopen");f.show(true);f.picture(dir/"reopen.png");
        }
        else if(mode=="serve")
        {
            f.strings(font);f.ready();std::ofstream(dir/"ready.txt")<<GetCurrentProcessId();const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(110);
            while(!std::filesystem::exists(dir/"stop.txt") && std::chrono::steady_clock::now()<end)
            {
                f.bridge.pump(8);juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
                if(std::filesystem::exists(dir/"show.txt") && !std::filesystem::exists(dir/"shown.txt")){f.show();f.picture(dir/"mcp-to-gui.png");std::ofstream(dir/"shown.txt")<<"PASS";}
                if(std::filesystem::exists(dir/"edit.txt") && !std::filesystem::exists(dir/"edited.txt")){ObjectId id{};std::ifstream edit(dir/"edit.txt");if((edit>>id) && id){check(f.view->editMcpAutomationForTest(id),"Real GUI drag in stdio session");std::ofstream(dir/"edited.txt")<<"PASS";}}
            }
            check(std::filesystem::exists(dir/"stop.txt"),"QA stdio session completed");
        }
        else throw std::runtime_error("Unknown MCP GUI mode");std::ofstream(dir/(mode+"-result.txt"))<<"PASS process "<<GetCurrentProcessId()<<'\n';return true;
    }
    catch(const std::exception& e){std::cerr<<"MCP Automation QA: "<<e.what()<<'\n';return false;}
}
