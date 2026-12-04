#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "TrackFxGuiTests.h"
#include "WaveFixtures.h"
#include <opendaw/ui/ChannelEffectsView.h>
#include <opendaw/ui/AiSettings.h>
#include <opendaw/ui/ArrangerView.h>
#include <opendaw/ui/MixerView.h>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/ui/PluginUtilityWindow.h>
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/bridge/Bridge.h>
#include <opendaw/control/ProjectFile.h>
#include "../src/engine/AudioFileDecoder.h"
#include <fstream>
#include <future>
#include <iostream>
#include <cmath>
#include <source_location>
namespace
{
using namespace opendaw;using namespace model;using namespace control;using namespace bridge;
void check(bool ok,const std::string& why){if(!ok)throw std::runtime_error(why);}
template<class F>void until(F done,const char* why,int ms=60000){const auto end=juce::Time::getMillisecondCounterHiRes()+ms;do{juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(done())return;}while(juce::Time::getMillisecondCounterHiRes()<end);throw std::runtime_error(why);}
std::uint64_t number(const Json& v){std::uint64_t n{};check(unsignedId(v,n),"Stable returned ID");return n;}
Json path(const std::filesystem::path& p){return juce::String::fromUTF8(fixtures::utf8(p).c_str());}
std::vector<juce::Component*> descendants(juce::Component& root){std::vector<juce::Component*> out;for(auto* child:root.getChildren()){out.push_back(child);auto nested=descendants(*child);out.insert(out.end(),nested.begin(),nested.end());}return out;}
juce::Button* button(juce::Component& root,const juce::String& text){for(auto* child:descendants(root))if(auto* b=dynamic_cast<juce::Button*>(child);b && b->getButtonText()==text)return b;throw std::runtime_error("Production button missing: "+text.toStdString());}
void picture(juce::Component& root,const std::filesystem::path& file){juce::PNGImageFormat png;juce::FileOutputStream stream(juce::File(path(file).toString()));check(stream.openedOk()&&png.writeImageToStream(root.createComponentSnapshot(root.getLocalBounds()),stream),"Screenshot");}
struct Heartbeat:juce::Timer{double last=juce::Time::getMillisecondCounterHiRes(),maximum{};int count{};Heartbeat(){startTimer(10);}void timerCallback()override{const auto now=juce::Time::getMillisecondCounterHiRes();maximum=std::max(maximum,now-last);last=now;++count;}};
struct Window:juce::DocumentWindow{Window():DocumentWindow("OpenDAW Track FX QA",juce::Colour(0xff171a20),allButtons){setUsingNativeTitleBar(true);}void closeButtonPressed()override{setVisible(false);}};
struct Fixture
{
    std::filesystem::path dir;std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService api;
    std::shared_ptr<plugins::Vst3Host> host;Bridge bridge;Window window;std::unique_ptr<ui::ChannelEffectsView> view;
    PluginEntry entry;ObjectId track{},first{},second{};std::string gain,offset;int sequence{};Heartbeat heartbeat;
    explicit Fixture(std::filesystem::path root,const std::filesystem::path& plugin,bool reopen=false):dir(std::move(root)),api(*audio,dir/"instruments",dir/"samplers"),bridge(api)
    {
        check(audio->prepare(48000),"Prepare");
        const auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("OpenDAWPluginScanner.exe");
        host=std::make_shared<plugins::Vst3Host>(dir/"registry",std::filesystem::u8path(scanner.getFullPathName().toStdString()));host->connect(&api);api.setPluginController(host.get());audio->setPluginFactory(host);
        check(bridge.policy().directories.empty() && bridge.policy().directory.empty(),"New application Bridge starts with no external directory grants");
        bridge.setPolicy({true,true,true,true,dir});check(bridge.policy().enabled,"Isolated QA bridge");
        if(reopen){command(LoadProject{dir/"native.opendaw"});track=api.tracks().items[0].id;ready();const auto fx=api.channelEffects(track).items;check(fx.size()==2,"Reopened two inserts");first=fx[0].id;second=fx[1].id;}
        else
        {
            track=command(AddTrack{TrackKind::audio,"Native Track FX QA"});
            const auto wave=dir/"input.wav";fixtures::wave(wave,48000,1,std::vector<float>(48000,.1f));AudioClip clip;clip.name="Native constant";clip.sourcePath=fixtures::utf8(wave);clip.sourceFrames=48000;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=1920;command(AttachAudioClip{track,clip});
            command(PluginAction{PluginActionKind::rescan,0,{fixtures::utf8(plugin)}});until([&]{auto s=host->scanProgress();return s.state==PluginOperationState::completed || s.state==PluginOperationState::failed;},"Native scan deadline");
        }
        for(const auto& e:host->catalog())if(e.processValidated && !e.description.instrument)entry=e;check(!entry.classId.empty(),"Actual validated FX class");
        view=std::make_unique<ui::ChannelEffectsView>(api,track);window.setContentNonOwned(view.get(),false);window.centreWithSize(840,720);window.setVisible(true);
        if(!reopen){first=add();second=add();ready();}for(const auto& p:api.pluginParameters(first).items){if(p.name=="Gain")gain=p.id;if(p.name=="Offset")offset=p.id;}check(!gain.empty()&&!offset.empty(),"Native stable parameter IDs");
    }
    ~Fixture(){bridge.shutdown();window.clearContentComponent();view.reset();host->connect(nullptr);api.setPluginController(nullptr);audio->setPluginFactory({});audio->shutdown();host->drainDisposals();}
    ObjectId command(const Command& c,std::source_location where=std::source_location::current()){const auto r=api.execute(c);check(r.ok(),std::string(errorMessage(r.error))+" at test line "+std::to_string(where.line()));return r.id;}
    Json request(const char* name,Json a=object({}),juce::String client="fx-qa")
    {
        auto token="fx-"+juce::String(++sequence);const auto* t=tool(name);check(t,"Known tool");if(t->access){a.getDynamicObject()->setProperty("request_id",token);a.getDynamicObject()->setProperty("expected_revision",id(api.snapshot().revision));a.getDynamicObject()->setProperty("bridge_epoch",bridge.epoch());}
        return object({{"apiVersion",apiVersion},{"clientId",client},{"requestId",token},{"command",name},{"arguments",a}});
    }
    Json send(Json r,bool success=true){auto p=bridge.post(r);bridge.pump(8);auto result=p->wait();if(success)check(bool(result["ok"]),encode(result).toStdString());return result;}
    Json call(const char* n,Json a=object({}),bool success=true){return send(request(n,a),success);}
    Json args(ObjectId slot){return object({{"track_id",id(track)},{"slot_id",id(slot)}});}
    ObjectId add(){return number(call("add_track_fx",object({{"track_id",id(track)},{"plugin_class_id",juce::String(entry.classId)}}))["data"]["id"]);}
    void ready(){const auto revision=api.snapshot().revision;until([&]{auto s=audio->buildStatus();return s->revision==revision && !s->building;},"Native graph deadline");check(audio->buildStatus()->error.empty(),audio->buildStatus()->error);audio->render(nullptr,nullptr,0);}
    void values(double a=.25,double b=.75){command(PluginTransaction{{SetPluginParameter{first,gain,"Gain",a},SetPluginParameter{second,gain,"Gain",b}}});ready();}
    std::vector<float> render(int count=8192){command(Stop{});command(Seek{0});audio->render(nullptr,nullptr,0);command(Play{});std::vector<float> pcm(count);std::array<float,256> right{};for(int at=0;at<count;at+=256)audio->render(pcm.data()+at,right.data(),std::min(256,count-at));command(Stop{});return pcm;}
    Json params(ObjectId slot){return call("get_track_fx_parameters",args(slot))["data"]["items"];}
    std::string target(ObjectId slot,const std::string& parameter){const auto parameterPage=params(slot);for(const auto& p:*parameterPage.getArray())if(p["parameter"].toString().toStdString()==parameter)return p["target_id"].toString().toStdString();throw std::runtime_error("Automation target absent");}
};

void installedTest(const std::string& mode,Fixture& f,const std::filesystem::path& font)
{
    const bool reopen=mode=="installed_reopen";const auto project=f.dir/"WindowsMaster-Piano-Track-FX.opendaw";
    if(!reopen)check(std::filesystem::copy_file(f.dir/"piano-source.opendaw",project,std::filesystem::copy_options::overwrite_existing),"Separate practical project copy");
    f.command(LoadProject{project});f.track=f.api.tracks().items.front().id;f.ready();
    f.window.clearContentComponent();f.view=std::make_unique<ui::ChannelEffectsView>(f.api,f.track);f.window.setContentNonOwned(f.view.get(),false);f.window.centreWithSize(840,720);
    auto realtime=[&](const char* name)
    {
        f.ready();f.command(Stop{});f.command(Seek{0});f.audio->render(nullptr,nullptr,0);f.command(Play{});
        auto work=std::async(std::launch::async,[&]{std::vector<float> pcm(192000);std::array<float,256> right{};for(int at=0;at<int(pcm.size());at+=256)f.audio->render(pcm.data()+at,right.data(),std::min(256,int(pcm.size())-at));return pcm;});
        until([&]{return work.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;},"Installed FX realtime PCM",120000);auto pcm=work.get();f.command(Stop{});fixtures::wave(f.dir/(std::string(name)+".wav"),48000,1,pcm);double energy=0;for(float value:pcm){check(std::isfinite(value),"Installed finite realtime PCM");energy+=double(value)*value;}check(energy>1e-6,"Installed actual realtime audio");return pcm;
    };
    Json report=object({{"computer","WindowsMaster"},{"mode",juce::String(mode)},{"process_id",int(GetCurrentProcessId())},{"human_listening",false}});
    if(!reopen)
    {
        f.command(RenameTrack{f.track,"Piano - Solid EQ / Solid Bus Comp / Raum"});
        check(f.api.configureDefaultSoundFont({},font),"Prepare practical SoundFont");until([&]{return f.api.defaultSoundFont().phase!=DefaultFontPhase::loading;},"Practical SoundFont ready");f.command(AssignDefaultSoundFont{f.track,0,0});
        f.command(MixerTransaction{{SetAutomationLane{f.track,AutomationTarget::volume,false,false}}});auto dry=realtime("dry-piano-realtime");
        std::vector<ObjectId> slots;
        for(const char* name:{"Solid EQ","Solid Bus Comp","Raum","Raum"})
        {
            const auto catalog=f.host->catalog();const auto e=std::find_if(catalog.begin(),catalog.end(),[&](const auto& e){return e.description.name==name && e.processValidated && !e.classId.empty();});check(e!=catalog.end(),"Installed validated EQ/compressor/reverb in isolated registry");
            const auto slot=number(f.call("add_track_fx",object({{"track_id",id(f.track)},{"plugin_class_id",juce::String(e->classId)}}))["data"]["id"]);slots.push_back(slot);f.ready();
        }
        for(auto slot:slots){const auto data=f.call("get_track_fx",f.args(slot));check(bool(data["data"]["loaded"]),encode(data).toStdString());}
        for(const auto& p:f.api.pluginParameters(slots[0],0,128).items)if(p.automatable && juce::String(p.name).containsIgnoreCase("gain")){f.command(PluginTransaction{{SetPluginParameter{slots[0],p.id,p.name,.65}}});break;}
        for(const auto& p:f.api.pluginParameters(slots[1],0,128).items)if(p.automatable && juce::String(p.name).containsIgnoreCase("threshold")){f.command(PluginTransaction{{SetPluginParameter{slots[1],p.id,p.name,.35}}});break;}
        auto automation=array();
        for(int instance=0;instance<2;++instance)
        {
            const auto slot=slots[2+instance];std::optional<PluginParameterInfo> mix;
            for(const auto& p:f.api.pluginParameters(slot,0,128).items)if(p.automatable && juce::String(p.name).containsIgnoreCase("mix")){mix=p;break;}
            check(mix.has_value(),"Installed Raum Wet/Mix parameter discovered by native metadata");const auto target=f.target(slot,mix->id);auto points=array();points.append(object({{"tick",0},{"value",instance?.5:.1},{"curve_type",3}}));points.append(object({{"tick",15360},{"value",instance?.15:.45}}));
            f.call("set_automation_points",object({{"target_id",juce::String(target)},{"strategy","insert"},{"points",points}}));automation.append(object({{"target_id",juce::String(target)},{"points",f.call("list_automation_points",object({{"target_id",juce::String(target)}}))["data"]["items"]}}));
        }
        check(automation[0]["target_id"]!=automation[1]["target_id"],"Installed duplicate Raum targets remain independent");f.ready();auto wet=realtime("wet-piano-realtime");
        double difference=0,reference=0;for(std::size_t i=24000;i<wet.size();++i){const auto d=double(wet[i])-dry[i];difference+=d*d;reference+=double(dry[i])*dry[i];}check(difference>reference*.001,"Installed EQ/compressor/reverb actually change piano PCM");
        report.getDynamicObject()->setProperty("relative_difference_energy",difference/reference);report.getDynamicObject()->setProperty("automation",automation);f.command(SaveProject{project});f.ready();std::ofstream(f.dir/"installed-seed-pid.txt")<<GetCurrentProcessId();
        report.getDynamicObject()->setProperty("fx",f.call("list_track_fx",object({{"track_id",id(f.track)}}))["data"]["items"]);picture(*f.view,f.dir/"installed-fx-chain.png");
    }
    else
    {
        unsigned prior{};std::ifstream(f.dir/"installed-seed-pid.txt")>>prior;check(prior && prior!=GetCurrentProcessId(),"Full independent application restart with installed plugins");
        const auto previous=juce::JSON::parse(juce::File(path(f.dir/"installed-seed.json").toString()).loadFileAsString());const auto current=f.call("list_track_fx",object({{"track_id",id(f.track)}}))["data"]["items"];
        check(current.size()==4 && previous["fx"].size()==4,"Installed four-slot chain restored");
        for(int i=0;i<4;++i)for(const char* key:{"slot_id","plugin_class_id","state_crc","bypass"})check(current[i][key]==previous["fx"][i][key],"Installed order, identity, State and bypass survive restart");
        for(const auto& target:*previous["automation"].getArray())check(f.call("list_automation_points",object({{"target_id",target["target_id"]}}))["data"]["items"]==target["points"],"Both installed Raum Smooth S curves and point IDs survive restart");
        realtime("reopened-wet-piano-realtime");report.getDynamicObject()->setProperty("fx",current);report.getDynamicObject()->setProperty("restored_state_and_curves",true);picture(*f.view,f.dir/"installed-reopen.png");
    }
    for(const char* format:{"wav","flac"})
    {
        const auto destination=f.dir/(std::string(reopen?"reopened-":"seed-")+format+"-"+std::to_string(GetCurrentProcessId())+"."+format);auto started=f.call("export_audio",object({{"path",path(destination)},{"format",format},{"bits",24},{"realtime_pacing",false}}));const auto operation=started["data"]["operation_id"];Json status;
        until([&]{status=f.call("get_export_status",object({{"operation_id",operation}}));return status["data"]["status"]!=Json("running");},"Installed real WAV/FLAC export",120000);check(status["data"]["status"]==Json("completed") && bool(status["data"]["ok"]),encode(status).toStdString());auto decoder=engine::openAudioFile(destination,{});check(bool(decoder.decoder),"Actual installed FX export decodes");
    }
    analyzer::Options options;options.mode=analyzer::Mode::combined;const auto analysis=f.api.startAnalysis(options);check(analysis.ok(),"Installed combined Analyzer starts");until([&]{return f.api.analyzer().status(analysis.id).done;},"Installed combined Analyzer deadline",120000);const auto status=f.api.analyzer().status(analysis.id);check(status.report && status.error.empty() && status.report->audio.size()==2,"Installed FX: actual track and master analyzed");
    auto measured=array();for(const auto& m:status.report->audio){check(m.samplePeakDb>-100 && m.integratedLufs.has_value(),"Installed measured audible piano");measured.append(analyzer::metricsJson(m));}report.getDynamicObject()->setProperty("audio_metrics",measured);report.getDynamicObject()->setProperty("heartbeat_maximum_ms",f.heartbeat.maximum);
    check(f.heartbeat.maximum<2000,"Installed practical GUI heartbeat");const auto destination=f.dir/(reopen?"installed-reopen.json":"installed-seed.json");std::ofstream(destination)<<encode(report);std::cout<<"PASS installed WindowsMaster piano / EQ / compressor / two Raum / Smooth S / realtime PCM / state / WAV / FLAC / Analyzer\n";
}

void nativeTest(const std::string& mode,Fixture& f,const std::filesystem::path& font)
{
    if(mode=="mcp_directories")
    {
        auto policy=f.bridge.policy();policy.directory.clear();policy.directories.clear();
        for(int i=0;i<24;++i){const auto root=f.dir/("approved-"+std::to_string(i));std::filesystem::create_directory(root);policy.directories.push_back(root);}
        f.bridge.setPolicy(policy);ui::AiSettings settings(f.bridge);f.window.setContentNonOwned(&settings,true);f.window.setVisible(true);
        juce::ListBox* folders{};for(auto* child:descendants(settings))if(auto* list=dynamic_cast<juce::ListBox*>(child))folders=list;
        check(folders && folders->getModel()->getNumRows()==24,"Production GUI shows every approved folder");
        until([&]{return folders->getVerticalScrollBar().isVisible();},"Folder list remains scrollable");
        picture(settings,f.dir/"mcp-directories-gui.png");folders->selectRow(1);button(settings,"Ordner entfernen")->onClick();check(f.bridge.policy().directories.size()==23,"Production Remove revokes one root immediately");
        button(settings,"Alle Ordner widerrufen")->onClick();check(f.bridge.policy().directories.empty(),"Production Revoke all clears roots");f.window.clearContentComponent();return;
    }
    if(mode=="submix" || mode=="submix_installed")
    {
        ui::ArrangerView arranger(f.api);arranger.setSize(1280,800);f.window.clearContentComponent();f.window.setContentNonOwned(&arranger,false);f.window.centreWithSize(1280,800);
        const bool gestures=arranger.runSubmixSmokeTest();picture(arranger,f.dir/"submix-arranger.png");f.window.clearContentComponent();check(gestures,"Production submix drag/drop, collapse, ungroup and MIDI-open gestures");
        const auto tracks=f.api.tracks().items;ObjectId group{};for(const auto& t:tracks)if(t.kind==TrackKind::submix)group=t.id;check(group!=0,"Native group created");
        f.command(MixerTransaction{{SetSubmixParent{f.track,group}}});const auto fx=f.command(PluginTransaction{{LoadPlugin{group,0,false,f.entry.description,f.entry.classId}}});f.ready();const auto parameters=f.api.pluginParameters(fx).items;check(!parameters.empty(),"Group has actual native plugin processor");
        if(mode=="submix_installed")
        {
            const std::array<std::filesystem::path,2> paths{std::filesystem::path(L"C:/Program Files/Common Files/VST3/Solid EQ.vst3"),std::filesystem::path(L"C:/Program Files/Common Files/VST3/Raum.vst3")};std::vector<std::string> roots;for(const auto& path:paths){check(std::filesystem::exists(path),"Installed EQ and reverb available for WindowsMaster QA");roots.push_back(fixtures::utf8(path));}
            f.command(PluginAction{PluginActionKind::rescan,0,roots});until([&]{const auto s=f.host->scanProgress();return s.state==PluginOperationState::completed || s.state==PluginOperationState::failed;},"Installed group EQ/reverb scan",120000);
            for(const auto& path:paths){std::optional<PluginEntry> selected;for(const auto& e:f.host->catalog())if(e.description.path==fixtures::utf8(path) && !e.description.instrument && e.processValidated && e.status=="OK")selected=e;check(selected.has_value(),"Validated installed group effect");f.command(PluginTransaction{{LoadPlugin{group,0,false,selected->description,selected->classId}}});f.ready();}
            check(f.api.channelEffects(group).items.size()==3,"Group has actual native EQ and reverb after QA insert");
        }
        auto pcm=f.render();check(std::abs(pcm.back())>1e-5,"Native track and bus plugin PCM");
        if(mode=="submix_installed")
        {
            for(float value:pcm)check(std::isfinite(value),"Installed EQ/reverb PCM finite");fixtures::wave(f.dir/"group-EQ-reverb.wav",48000,1,pcm);
            f.command(MixerTransaction{{SetSubmixParent{f.track,0}}});f.command(SetTrackMixerParameter{group,MixerParameter::mute,1});f.ready();const auto direct=f.render();check(std::abs(direct.back()-.1)<1e-5,"Removed source bypasses muted group and returns once to master");f.command(Undo{});f.command(Undo{});f.ready();
            std::ofstream(f.dir/"submix-installed-native.json")<<"{\"actual_windows_vst3\":true,\"eq\":\"Solid EQ\",\"reverb\":\"Raum\",\"group_pcm\":true,\"ungroup_pcm\":true,\"human_listening\":false}";
        }
        ui::MixerView mixer(f.api);mixer.setSize(1280,720);mixer.refresh();picture(mixer,f.dir/"submix-mixer.png");f.command(SaveProject{f.dir/"STRINGS-submix.opendaw"});return;
    }
    if(mode=="serve" || mode=="serve_mcp")
    {
        // Fixture setup used its own MCP client; give the real stdio client
        // a fresh policy epoch and unclaimed production write lease.
        auto policy=f.bridge.policy();
        if(mode=="serve_mcp"){check(f.api.configureDefaultSoundFont({},font),"QA default SoundFont preparation");until([&]{return f.api.defaultSoundFont().phase!=DefaultFontPhase::loading;},"QA SoundFont ready");check(f.api.defaultSoundFont().phase==DefaultFontPhase::ready,"QA default font loaded");policy.directory.clear();policy.directories.clear();for(const auto* name:{"projects","fonts","exports"}){const auto root=f.dir/name;std::filesystem::create_directories(root);policy.directories.push_back(root);}const auto source=f.dir/"projects/input.wav";std::filesystem::copy_file(f.dir/"input.wav",source,std::filesystem::copy_options::overwrite_existing);f.command(RelinkAudioClip{f.api.audioClips(f.track).items.front().id,fixtures::utf8(source),48000,48000,1});f.ready();}
        f.bridge.setPolicy(policy);
        std::ofstream(f.dir/"ready.txt")<<f.track;const auto end=juce::Time::getMillisecondCounterHiRes()+150000;while(!std::filesystem::exists(f.dir/"stop.txt")&&juce::Time::getMillisecondCounterHiRes()<end){f.bridge.pump();juce::MessageManager::getInstance()->runDispatchLoopUntil(5);}check(std::filesystem::exists(f.dir/"stop.txt"),"stdio serve deadline");return;
    }
    if(mode=="gui")
    {
        // Exercise the production add browser twice on a nonempty chain.
        auto before=f.api.channelEffects(f.track).items.size();button(*f.view,opendaw::ui::l10n::tr("fx.add"))->onClick();juce::DialogWindow* browser=nullptr;
        until([&]{auto& desktop=juce::Desktop::getInstance();for(int i=0;i<desktop.getNumComponents();++i)if(auto* w=dynamic_cast<juce::DialogWindow*>(desktop.getComponent(i));w&&w->getName()==juce::String::fromUTF8("VST3-FX hinzufügen"))browser=w;return browser!=nullptr;},"Real FX browser");
        juce::ComboBox* choices=nullptr;for(auto* c:descendants(*browser))if(auto* box=dynamic_cast<juce::ComboBox*>(c);box && box->getNumItems()>0 && box->getItemText(0).contains(juce::String(f.entry.description.name)) && box->getItemText(0).contains(" | "))choices=box;
        check(choices,"FX-only registry selection");choices->setSelectedId(1,juce::sendNotificationSync);button(*browser,opendaw::ui::l10n::tr("fx.add"))->onClick();f.ready();check(f.api.channelEffects(f.track).items.size()==before+1,"GUI appends rather than replacing selected instance");browser->closeButtonPressed();
        f.view->refresh();f.view->setSize(420,300);juce::Viewport* viewport=nullptr;for(auto* c:f.view->getChildren())if(auto* v=dynamic_cast<juce::Viewport*>(c))viewport=v;check(viewport && viewport->getViewedComponent()->getHeight()>viewport->getHeight(),"Small-window FX viewport");
        viewport->setViewPosition(250,390);check(viewport->getViewPositionY()>0 && viewport->getViewPositionX()>0,"Both axes scroll");f.view->setSize(820,700);picture(*f.view,f.dir/"fx-manager.png");
        button(*f.view,"Editor")->onClick();bool editor=false;auto& desktop=juce::Desktop::getInstance();for(int i=0;i<desktop.getNumComponents();++i)if(auto* w=dynamic_cast<juce::DocumentWindow*>(desktop.getComponent(i));w && w->getName()==juce::String(f.entry.description.name)){check(!w->isCurrentlyBlockedByAnotherModalComponent(),"FX editor accepts independent input");editor=true;}check(editor,"Actual FX editor opens from manager");f.host->closeEditors();
        check(f.heartbeat.count>4&&f.heartbeat.maximum<1500,"GUI heartbeat through native initialization");return;
    }
    if(mode=="permissions")
    {
        auto policy=f.bridge.policy();policy.allowDestructive=false;f.bridge.setPolicy(policy);auto revision=f.api.snapshot().revision;
        check(f.call("remove_track_fx",f.args(f.first),false)["code"]==Json("permission_denied"),"Remove requires Destructive");
        auto replace=f.args(f.first);replace.getDynamicObject()->setProperty("plugin_class_id",juce::String(f.entry.classId));check(f.call("replace_track_fx",replace,false)["code"]==Json("permission_denied"),"Replace requires Destructive");check(f.api.snapshot().revision==revision,"Denied destructive calls immutable");
        auto bypass=f.args(f.first);bypass.getDynamicObject()->setProperty("bypass",true);auto stale=f.request("set_track_fx_bypass",bypass);f.command(SetTempo{121});check(f.send(stale,false)["code"]==Json("stale_revision"),"Expected revision required");
        auto epoch=f.request("set_track_fx_bypass",bypass);epoch["arguments"].getDynamicObject()->setProperty("bridge_epoch","expired");check(f.send(epoch,false)["code"]==Json("stale_epoch"),"Epoch enforced");
        auto duplicate=f.request("set_track_fx_bypass",bypass);f.send(duplicate);revision=f.api.snapshot().revision;f.send(duplicate);check(f.api.snapshot().revision==revision,"Request ID idempotent");
        auto foreign=f.request("set_track_fx_bypass",bypass,"other-client");check(f.send(foreign,false)["code"]==Json("writer_conflict"),"Write lease enforced");
        policy.allowEdit=false;f.bridge.setPolicy(policy);check(f.call("set_track_fx_bypass",bypass,false)["code"]==Json("permission_denied"),"Edit required");f.call("list_track_fx",object({{"track_id",id(f.track)}}));
        policy.allowEdit=policy.allowDestructive=true;f.bridge.setPolicy(policy);auto wrong=f.args(f.first);wrong.getDynamicObject()->setProperty("track_id","0");check(!bool(f.call("get_track_fx",wrong,false)["ok"]),"Master cannot alias track");const auto another=f.command(AddTrack{TrackKind::audio,"Other"});wrong.getDynamicObject()->setProperty("track_id",id(another));check(!bool(f.call("remove_track_fx",wrong,false)["ok"]),"Cross-track slot rejected");return;
    }
    f.values();
    if(mode=="bypass")
    {
        auto pcm=f.render();check(std::abs(pcm.back()-.075)<3e-6,"Native wet chain");auto a=f.args(f.first);a.getDynamicObject()->setProperty("bypass",true);f.call("set_track_fx_bypass",a);f.ready();pcm=f.render();check(std::abs(pcm.back()-.15)<3e-6,"Native bypass preserves second effect and dry alignment");check(int(f.call("list_track_fx",object({{"track_id",id(f.track)}}))["data"]["chain_latency_samples"])==64,"Bypass preserves chain latency");f.command(Undo{});f.ready();pcm=f.render();check(std::abs(pcm.back()-.075)<3e-6,"Undo restores native wet chain");return;
    }
    if(mode=="latency")
    {
        std::string parameter;for(const auto& p:f.api.pluginParameters(f.first).items)if(p.name=="Latency (16 samples)")parameter=p.id;check(!parameter.empty(),"Actual native latency parameter");
        f.command(PluginTransaction{{SetPluginParameter{f.first,parameter,"Latency",1},SetPluginParameter{f.second,parameter,"Latency",1}}});f.ready();f.command(Play{});std::array<float,256> l{},r{};
        until([&]{f.audio->render(l.data(),r.data(),256);auto statuses=f.api.pluginStatuses();int count=0;for(const auto& s:statuses)if((s.slot==f.first||s.slot==f.second)&&s.latency==48)++count;return count==2;},"Safe graph rebuild for changed native latencies");f.command(Stop{});f.ready();auto pcm=f.render();check(std::abs(pcm.back()-.075)<3e-6,"Native serial processing survives dynamic latency rebuild");check(int(f.call("list_track_fx",object({{"track_id",id(f.track)}}))["data"]["chain_latency_samples"])==96,"Dynamic native chain latency sums both adapters and processors");return;
    }
    if(mode=="seed"||mode=="reopen")
    {
        if(mode=="seed")
        {
            f.command(PluginTransaction{{SetPluginCurve{f.first,f.gain,true,true,{{0,0,.2,AutomationCurveType::sCurve},{0,1920,.8}}}}});f.ready();f.command(SaveProject{f.dir/"native.opendaw"});f.ready();auto pcm=f.render();std::ofstream out(f.dir/"native.f32",std::ios::binary);out.write(reinterpret_cast<const char*>(pcm.data()),pcm.size()*sizeof(float));std::ofstream(f.dir/"seed-pid.txt")<<GetCurrentProcessId();picture(*f.view,f.dir/"seed.png");
        }
        else
        {
            unsigned prior{};std::ifstream(f.dir/"seed-pid.txt")>>prior;check(prior&&prior!=GetCurrentProcessId(),"Independent fresh application process");auto pcm=f.render();std::vector<float> before(pcm.size());std::ifstream in(f.dir/"native.f32",std::ios::binary);check(bool(in.read(reinterpret_cast<char*>(before.data()),before.size()*sizeof(float))),"Seed PCM");
            for(std::size_t i=128;i<pcm.size();++i)check(std::abs(pcm[i]-before[i])<2e-6,"Native state and shaped automation match independent restart");
            check(f.api.pluginPoints(f.first,f.gain).items[0].curveType==AutomationCurveType::sCurve,"Shape persisted");picture(*f.view,f.dir/"reopen.png");
        }return;
    }
    if(mode=="automation")
    {
        const auto a=f.target(f.first,f.gain),b=f.target(f.second,f.gain);check(a!=b,"Duplicate plugins have distinct target IDs");
        for(int shape=0;shape<6;++shape)
        {
            auto points=array();points.append(object({{"tick",0},{"value",.2},{"curve_type",shape}}));points.append(object({{"tick",960},{"value",.8}}));
            f.call("set_automation_points",object({{"target_id",juce::String(a)},{"strategy","replace_range"},{"start_tick",0},{"end_tick",960},{"points",points}}));f.ready();auto pcm=f.render(24000);
            // The original QA plugin quantizes its native gain to 0.01;
            // retain the exact DSP assertion against that published behavior.
            for(int n:{3200,8000,14400,20800}){const auto tick=(int((n-64)/32)*32+31)/25.;const auto value=.2+.6*automationShape(static_cast<AutomationCurveType>(shape),tick/960);const auto expected=.3*std::round(value*100)/100;check(std::abs(pcm[n]-expected)<3e-6,"Native PCM follows shaped first FX on 32-frame DSP grid: shape="+std::to_string(shape)+" frame="+std::to_string(n)+" actual="+std::to_string(pcm[n])+" expected="+std::to_string(expected));}
            auto reorder=f.args(f.first);reorder.getDynamicObject()->setProperty("index",1);f.call("move_track_fx",reorder);check(f.api.pluginPoints(f.first,f.gain).items.size()==2,"Native automation remains on moved slot");f.command(Undo{});f.ready();
        }
        f.call("add_automation_point",object({{"target_id",juce::String(b)},{"tick",0},{"value",.4}}));check(f.api.pluginPoints(f.second,f.gain).items.size()==1&&f.api.pluginPoints(f.first,f.gain).items.size()==2,"Second native instance automation independent");
        f.view->refresh();picture(*f.view,f.dir/"automation.png");return;
    }
    if(mode=="reorder")
    {
        f.command(PluginTransaction{{SetPluginParameter{f.second,f.gain,"Gain",.5},SetPluginParameter{f.second,f.offset,"Offset",.5}}});f.ready();auto pcm=f.render();check(std::abs(pcm.back()-.1)<2e-6,"Real native serial order");
        auto move=f.args(f.second);move.getDynamicObject()->setProperty("index",0);f.call("move_track_fx",move);f.ready();pcm=f.render();check(std::abs(pcm.back()-.075)<2e-6,"Real native reorder changes PCM");f.command(Undo{});f.ready();pcm=f.render();check(std::abs(pcm.back()-.1)<2e-6,"Undo native order");return;
    }
    if(mode=="replace"||mode=="remove")
    {
        const auto target=f.target(f.first,f.gain);f.call("add_automation_point",object({{"target_id",juce::String(target)},{"tick",0},{"value",.3}}));f.ready();
        if(mode=="replace"){auto a=f.args(f.first);a.getDynamicObject()->setProperty("plugin_class_id",juce::String(f.entry.classId));const auto replacement=number(f.call("replace_track_fx",a)["data"]["id"]);check(replacement!=f.first,"Replacement instance identity fresh");f.ready();}
        else{f.call("remove_track_fx",f.args(f.first));f.ready();}
        check(!bool(f.call("list_automation_points",object({{"target_id",juce::String(target)}}),false)["ok"]),"Old MCP automation target fails closed");f.command(Undo{});f.ready();check(!f.api.pluginState(f.first).items.empty(),"Undo snapshot captured actual native component/controller state");check(f.api.pluginPoints(f.first,f.gain).items.size()==1,"Undo restores correct automation target");
        auto state=f.call("get_track_fx_state",f.args(f.first))["data"];check(int(state["size_bytes"])>17&&state["source"]==Json("saved_project_state"),"Bounded saved native state available");return;
    }
    if(mode=="mono")
    {
        auto d=f.entry.description;d.inputs=d.outputs=1;const auto mono=f.command(PluginTransaction{{LoadPlugin{f.track,0,false,d,f.entry.classId}}});f.ready();auto status=f.call("get_track_fx",f.args(mono));check(bool(status["data"]["loaded"])&&int(status["data"]["inputs"])==1,"Negotiated actual native mono bus");auto pcm=f.render();check(std::abs(pcm.back()-.075)<3e-6,"Mono insert preserves duplicated mono signal");return;
    }
    if(mode=="piano")
    {
        f.command(DeleteAudioClip{f.api.audioClips(f.track).items[0].id}); // separate MIDI track below
        const auto midi=f.command(AddTrack{TrackKind::midi,"SoundFont Piano FX QA"});check(f.api.configureDefaultSoundFont({},font),"Prepare existing SoundFont");until([&]{return f.api.defaultSoundFont().phase!=DefaultFontPhase::loading;},"SoundFont");f.command(AssignDefaultSoundFont{midi,0,0});auto clip=f.command(AddMidiClip{midi,{1,1,0},3840,"Piano"});f.command(CreateNotes{clip,{{60,0,3000,100,1},{64,0,3000,90,1},{67,0,3000,90,1}}});
        for(int i=0;i<3;++i)f.command(PluginTransaction{{LoadPlugin{midi,0,false,f.entry.description,f.entry.classId}}});f.ready();const auto pcm=f.render(48000);double energy=0;for(float x:pcm)energy+=x*x;check(energy>.01,"Actual SoundFont piano through three native VST3 inserts");return;
    }
    if(mode=="exports"||mode=="analyzer")
    {
        const auto master=f.command(PluginTransaction{{LoadPlugin{0,0,false,f.entry.description,f.entry.classId}}});f.command(PluginTransaction{{SetPluginParameter{master,f.gain,"Gain",.25}}});f.ready();auto pcm=f.render();check(std::abs(pcm.back()-.0375)<3e-6,"Master processes track chain exactly once");
        if(mode=="analyzer")
        {
            // An editor-only value is retained in opaque state, without a
            // stored parameter override. Analysis must not promote the live
            // reuse fingerprint and reset that value on the next mixer edit.
            f.command(PluginAction{PluginActionKind::editor,f.first});juce::AudioPluginInstance* native{};
            auto& desktop=juce::Desktop::getInstance();for(int i=0;i<desktop.getNumComponents();++i)for(auto* c:descendants(*desktop.getComponent(i)))if(auto* editor=dynamic_cast<juce::AudioProcessorEditor*>(c))if(auto* p=dynamic_cast<juce::AudioPluginInstance*>(editor->getAudioProcessor()))native=p;
            check(native,"Actual native editor for opaque-state regression");juce::AudioProcessorParameter* offset{};for(auto* p:native->getParameters())if(p->getName(100)=="Offset")offset=p;check(offset,"Native untracked Offset");
            const auto unchanged=f.api.snapshot().revision;offset->setValueNotifyingHost(.4f);f.render();const auto startedAt=juce::Time::getMillisecondCounterHiRes();until([&]{return juce::Time::getMillisecondCounterHiRes()-startedAt>=100;},"Native change observed");f.host->closeEditors();check(f.api.snapshot().revision==unchanged,"Native untracked value creates no model override");
            analyzer::Options options;options.mode=analyzer::Mode::audio;const auto started=f.api.startAnalysis(options);check(started.ok(),"Native FX analysis");until([&]{return f.api.analyzer().status(started.id).done;},"Analyzer native render",120000);const auto status=f.api.analyzer().status(started.id);check(status.report && status.error.empty(),"Native analysis report");check(status.report->audio.size()==2,"One actual stem plus master");
            for(const auto& m:status.report->audio){const auto expected=m.track==f.track?.135:.0675;check(std::abs(m.samplePeakDb-20*std::log10(expected))<.02,"Analyzer measures track FX and master with distinct processing");}
            f.command(SetTempo{121});f.ready();const auto after=f.render();check(std::abs(after.back()-.0675)<3e-6,"Read-only analysis preserves editor-only native state through subsequent graph edits");return;
        }
        for(const char* format:{"wav","flac","mp3"})for(bool stems:{false,true})
        {
            const auto destination=f.dir/(std::string(format)+(stems?"-stems-":"-mix-")+std::to_string(GetCurrentProcessId())+(stems?"":"."+std::string(format)));
            auto a=object({{"path",path(destination)},{"format",format},{"bits",24},{"realtime_pacing",false}});if(stems)a.getDynamicObject()->setProperty("processing","track");auto started=f.call(stems?"export_stems":"export_audio",a);const auto op=started["data"]["operation_id"];Json state;
            until([&]{state=f.call("get_export_status",object({{"operation_id",op}}));return state["data"]["status"]!=Json("running");},"Native export deadline");
            check(bool(state["data"]["ok"])&&state["data"]["status"]==Json("completed"),encode(state).toStdString());auto file=stems?destination/std::filesystem::u8path(state["data"]["files"][0].toString().toStdString()):destination;
            auto decoded=engine::openAudioFile(file,{});check(bool(decoded.decoder),"Real encoded FX audio decodes");std::vector<float> samples(8192*2);check(decoded.decoder->read(12000,8192,samples.data(),{}),"Read actual encoded samples");double mean=0;for(float x:samples)mean+=x;mean/=samples.size();const double expected=stems?.075:.0375;check(std::abs(mean-expected)<(std::string(format)=="mp3"?.008:.00001),"Encoded master/stem includes track FX without doubled master");
        }return;
    }
    throw std::runtime_error("Unknown native FX test");
}
}
bool runTrackFxGuiTests(const juce::StringArray& args)
{
    try
    {
        check(args.size()==5,"FX mode, directory, plugin and SoundFont");const auto mode=args[1].unquoted().toStdString();const auto dir=std::filesystem::u8path(args[2].unquoted().toStdString());std::filesystem::create_directories(dir);const auto plugin=std::filesystem::u8path(args[3].unquoted().toStdString());const auto font=std::filesystem::u8path(args[4].unquoted().toStdString());
        if(juce::SystemStats::getEnvironmentVariable("OPENDAW_AI_PIPE_SUFFIX",{}).isEmpty())SetEnvironmentVariableA("OPENDAW_AI_PIPE_SUFFIX",("track-fx-"+std::to_string(GetCurrentProcessId())).c_str());
        Fixture f(dir,plugin,mode=="reopen");if(mode=="installed" || mode=="installed_reopen")installedTest(mode,f,font);else nativeTest(mode,f,font);std::ofstream(dir/(mode+"-heartbeat.json"))<<"{\"maximum_gap_ms\":"<<f.heartbeat.maximum<<",\"callbacks\":"<<f.heartbeat.count<<"}";std::cout<<"PASS native track FX "<<mode<<'\n';return true;
    }catch(const std::exception& e){std::cerr<<"FAIL native track FX: "<<e.what()<<'\n';return false;}
}
