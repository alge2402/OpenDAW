#include "PluginTestFixtures.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "InstrumentPresetIntegrationTests.h"
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/bridge/Bridge.h>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/model/Diagnostics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_cryptography/juce_cryptography.h>
#include <fstream>
#include <future>
#include <chrono>
#include <cmath>
#include <source_location>
#include <cstring>
#if JUCE_WINDOWS
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace
{
std::vector<juce::Component*> scrollDescendants(juce::Component& root){std::vector<juce::Component*> out;for(auto* c:root.getChildren()){out.push_back(c);auto nested=scrollDescendants(*c);out.insert(out.end(),nested.begin(),nested.end());}return out;}

using namespace opendaw;using namespace control;using namespace model;
void check(bool ok,const std::string& text){if(!ok)throw std::runtime_error(text);}
double now(){return juce::Time::getMillisecondCounterHiRes();}
void pump(int ms=5){check(juce::MessageManager::getInstance()->runDispatchLoopUntil(ms),"Message dispatch stopped");}
template<class F> void until(F done,int ms=30000,std::source_location caller=std::source_location::current())
{const auto end=now()+ms;while(!done() && now()<end)pump();check(done(),"Instrument preset integration deadline exceeded at line "+std::to_string(caller.line()));}
struct Pulse:juce::Timer
{
    double last=now(),gap{};std::uint64_t count{};Pulse(){startTimer(5);}~Pulse() override{stopTimer();}
    void reset(){last=now();gap=0;count=0;}
    void timerCallback() override{const auto time=now();gap=std::max(gap,time-last);last=time;++count;}
};
void environment(const char* key,const char* value)
{
#if JUCE_WINDOWS
    SetEnvironmentVariableA(key,value);
#else
    if(value)setenv(key,value,1);else unsetenv(key);
#endif
}
template<class T> T* component(juce::Component& root,const juce::String& id)
{for(auto* child:root.getChildren()){if(auto* c=dynamic_cast<T*>(child);c && c->getComponentID()==id)return c;if(auto* c=component<T>(*child,id))return c;}return nullptr;}
juce::TextButton& button(juce::Component& root,const juce::String& text)
{for(auto* child:scrollDescendants(root))if(auto* b=dynamic_cast<juce::TextButton*>(child);b && b->getButtonText()==text)return *b;throw std::runtime_error("UI button missing: "+text.toStdString());}
juce::AudioPluginInstance* nativePlugin(juce::Component& root)
{
    if(auto* editor=dynamic_cast<juce::AudioProcessorEditor*>(&root))if(auto* plugin=dynamic_cast<juce::AudioPluginInstance*>(editor->getAudioProcessor()))return plugin;
    for(auto* child:root.getChildren())if(auto* plugin=nativePlugin(*child))return plugin;return nullptr;
}
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService api;
    std::shared_ptr<plugins::Vst3Host> host;std::unique_ptr<ui::PluginBrowser> browser;
    ObjectId track{},clip{};Pulse pulse;std::vector<std::string> phases;
    explicit Fixture(const std::filesystem::path& data,const std::filesystem::path& presets):api(*audio,presets)
    {
        const auto scanner=fixtures::scannerExecutable();
        host=std::make_shared<plugins::Vst3Host>(data/"host",std::filesystem::u8path(scanner.getFullPathName().toStdString()));host->connect(&api);api.setPluginController(host.get());audio->setPluginFactory(host);audio->prepare(48000);
        track=command(AddTrack{TrackKind::midi,"Preset QA MIDI instrument"});clip=command(AddMidiClip{track,{1,1,0},15360,"Controlled preset notes"});
        command(CreateNotes{clip,{{48,960,960,64,1},{64,2880,480,100,1},{67,3840,960,120,1},{60,5760,1440,90,1},{64,5760,1440,90,1},{67,5760,1440,90,1}}});ready();
    }
    ~Fixture(){browser.reset();host->closeEditors();api.setPluginController(nullptr);host->connect(nullptr);audio->setPluginFactory({});audio->shutdown();host->drainDisposals();}
    ObjectId command(const Command& c){const auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
    void adopt(){std::array<float,128> l{},r{};audio->render(l.data(),r.data(),128);}
    void ready(){until([&]{const auto b=audio->buildStatus();return !b->building && !b->pluginsPending && b->revision==api.snapshot().revision;},70000);check(audio->buildStatus()->error.empty(),audio->buildStatus()->error);until([&]{adopt();return audio->telemetry().activeRevision==api.snapshot().revision;});}
    void poll()
    {api.pollInstrumentPresets();adopt();const auto s=api.instrumentPresetStatus();if(phases.empty() || phases.back()!=s.phase)phases.push_back(s.phase);}
    InstrumentPresetStatus wait(){until([&]{poll();return !api.instrumentPresetBusy();},70000);return api.instrumentPresetStatus();}
    PluginDescription scan(const std::string& path)
    {
        command(PluginAction{PluginActionKind::scan,0,{path}});
        until([&]{return !ui::pluginOperationActive(host->scanProgress().state);},70000);
        for(const auto& e:host->catalog())if(e.status=="OK" && e.description.instrument)return e.description;
        throw std::runtime_error("No validated VST3 instrument in registry");
    }
    void requestButton(juce::Component& view,const juce::String& text,const juce::String& confirmation={})
    {
        auto& b=button(view,text);until([&]{return b.isEnabled();},3000);
        const auto old=api.instrumentPresetStatus().operationId;b.triggerClick();
        if(confirmation.isNotEmpty())
        {
            auto* manager=juce::ModalComponentManager::getInstance();until([&]{return manager->getNumModalComponents()>0;},3000);
            auto* alert=dynamic_cast<juce::AlertWindow*>(manager->getModalComponent(0));check(alert!=nullptr,"Expected replacement confirmation");
            button(*alert,confirmation).triggerClick();
        }
        until([&]{return api.instrumentPresetStatus().operationId!=old;},3000);
    }
    ui::InstrumentPresetPanel& openBrowser()
    {
        browser=std::make_unique<ui::PluginBrowser>(api,track);browser->addToDesktop(0);browser->setVisible(true);pump(40);
        requestButton(*browser,"Meine Instrumentenpresets");check(wait().result.ok(),"Browser list failed");
        for(auto* child:scrollDescendants(*browser))if(auto* panel=dynamic_cast<ui::InstrumentPresetPanel*>(child))return *panel;
        throw std::runtime_error("Instrument preset browser missing");
    }
    std::string saveViaBrowser(const std::string& name)
    {
        auto& panel=openBrowser();auto* text=component<juce::TextEditor>(panel,"preset-name");check(text!=nullptr,"Preset name input missing");text->setText(name);
        component<juce::TextEditor>(panel,"preset-library")->setText("The Grandeur / QA");
        requestButton(panel,"Aktuelles Instrument speichern");check(wait().result.ok(),"Browser save failed");
        return api.instrumentPresetStatus().presetId;
    }
    void choose(ui::InstrumentPresetPanel& panel,const std::string& id)
    {
        // Stable ID is part of the visible item label; names may be duplicated.
        auto* box=component<juce::ComboBox>(panel,"saved-presets");check(box!=nullptr,"Preset selector missing");
        int selected=-1;
        until([&]{for(int i=0;i<box->getNumItems();++i)if(box->getItemText(i).contains(id.substr(0,8))){selected=i;return true;}return false;},3000);
        box->setSelectedItemIndex(selected,juce::sendNotificationSync);
    }
    std::vector<float> render(const std::filesystem::path& data,const std::string& label)
    {
        command(Stop{});command(Seek{0});command(Play{});std::vector<float> samples(48000*8*2);std::atomic<bool> done{};std::exception_ptr failure;
        std::jthread worker([&]{try{const int sizes[]={32,128,256,511};std::array<float,511> l{},r{};int block=0;
            for(int at=0;at<48000*8;){const int size=std::min(sizes[block++%4],48000*8-at);audio->render(l.data(),r.data(),size);for(int i=0;i<size;++i){check(std::isfinite(l[i]) && std::isfinite(r[i]),"Nonfinite restored audio");samples[(at+i)*2]=l[i];samples[(at+i)*2+1]=r[i];}at+=size;}}
            catch(...){failure=std::current_exception();}done=true;});
        until([&]{return done.load();},30000);worker.join();if(failure)std::rethrow_exception(failure);command(Stop{});
        {std::ofstream out(data/(label+".f32"),std::ios::binary);out.write(reinterpret_cast<const char*>(samples.data()),samples.size()*sizeof(float));}
        juce::WavAudioFormat format;auto stream=std::make_unique<juce::FileOutputStream>(juce::File(juce::String((data/(label+".wav")).string())));
        std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(stream.get(),48000,2,24,{},0));check(writer!=nullptr,"WAV writer failed");stream.release();
        juce::AudioBuffer<float> buffer(2,48000*8);for(int i=0;i<48000*8;++i)for(int ch=0;ch<2;++ch)buffer.setSample(ch,i,samples[i*2+ch]);check(writer->writeFromAudioSampleBuffer(buffer,0,buffer.getNumSamples()),"WAV write failed");
        return samples;
    }
};
double peak(const std::vector<float>& samples){double p=0;for(float x:samples)p=std::max(p,std::abs(double(x)));return p;}
double rms(const std::vector<float>& samples){double e=0;for(float x:samples)e+=double(x)*x;return std::sqrt(e/samples.size());}
void audioRecord(juce::DynamicObject& report,const std::string& name,const std::vector<float>& samples)
{auto* value=new juce::DynamicObject;value->setProperty("peak",peak(samples));value->setProperty("rms",rms(samples));value->setProperty("sha256",juce::SHA256(samples.data(),samples.size()*sizeof(float)).toHexString());report.setProperty(juce::Identifier(name),juce::var(value));}
}

namespace
{
void exerciseMcpVst3(Fixture& f,const std::filesystem::path& data,juce::DynamicObject& report)
{
    using namespace opendaw::bridge;
    const auto files=data/"approved";
    std::filesystem::create_directories(files);
    Bridge bridge(f.api,data/"identity.json");
    Policy policy;
    policy.enabled=policy.allowEdit=policy.allowExternal=policy.sessionGate=true;
    policy.writeMode=2;
    policy.directories={files};
    bridge.setPolicy(policy);
#if JUCE_WINDOWS
    const auto pid=static_cast<std::uint64_t>(GetCurrentProcessId());
#else
    const auto pid=static_cast<std::uint64_t>(getpid());
#endif
    unsigned serial{};
    const auto token=juce::String::repeatedString("1",64);
    const auto call=[&](const char* name,Json arguments=object({}),bool other=false,bool approve=false)
    {
        const auto requestId="vst3-qa-"+juce::String(++serial);
        if(tool(name)->access)
        {
            arguments.getDynamicObject()->setProperty("request_id",requestId);
            arguments.getDynamicObject()->setProperty("expected_revision",id(f.api.snapshot().revision));
            arguments.getDynamicObject()->setProperty("bridge_epoch",bridge.epoch());
        }
        const auto session=object({{"token",other?juce::String::repeatedString("2",64):token},
            {"name","VST3 QA"},{"readOnly",false}});
        Request request{other?"vst3-other":"vst3-qa",requestId,name,{},arguments,{},session};
        const auto send=[&]
        {
            const auto result=bridge.post(requestJson(request),std::chrono::seconds(3),pid);
            bridge.pump();
            return result->wait();
        };
        auto result=send();
        if(approve && result["code"].toString()=="approval_required")
        {
            check(bridge.decideMcpOperation(result["approval_id"].toString(),true),"Exact file approval failed");
            result=send();
        }
        return result;
    };
    const auto require=[](const Json& response)
    {
        check(bool(response["ok"]),encode(response).toStdString());
        return response["data"];
    };

    const auto catalog=require(call("list_vst3_instruments",object({{"query","QA Sine"},{"available",true}})));
    const auto entries=catalog["items"];
    check(entries.size()==1,"Expected one scanner-validated QA instrument");
    const auto entry=entries[0];
    const auto classId=entry["class_id"].toString();
    check(classId.length()==32,"Missing scanner FUID");
    const auto trackId=id(f.track);
    const auto target=object({{"track_id",trackId},{"class_id",classId},
        {"plugin_key",entry["plugin_key"]},{"version",entry["version"]}});
    check(call("attach_vst3_instrument",target.clone())["code"].toString()=="permission_denied","Attach without a grant passed");
    const auto permission=require(call("get_application_info"))["mcp_permissions"];
    check(bridge.grantMcpSession(permission["session_id"].toString(),8|128|32),"QA session grant failed");
    const auto attached=require(call("attach_vst3_instrument",target.clone()));
    check(attached["state"].toString()=="loading","Expected exactly one new instrument");
    f.ready();
    check(f.api.clusterProject()->tracks.size()==1,"Unexpected track creation");
    check(require(call("attach_vst3_instrument",target.clone()))["state"].toString()=="reused","Matching instrument was not reused");

    const auto slotId=attached["slot_id"];
    std::uint64_t slot{};
    check(unsignedId(slotId,slot),"Missing plugin slot");
    const auto address=object({{"track_id",trackId},{"slot_id",slotId}});
    const auto capabilities=require(call("get_vst3_capabilities",address.clone()));
    const auto instance=capabilities["instance_id"];
    check(bool(capabilities["editor_available"]) && bool(capabilities["state_capture_available"])
        && bool(capabilities["program_lists"]),"QA host capabilities incomplete");
    const auto programs=require(call("list_vst3_programs",address.clone()))["items"];
    check(programs.size()==2 && programs[1]["name"].toString()=="Soft","Live program names do not match the QA instrument");
    const auto program=[&](int index,bool other=false)
    {
        auto args=address.clone();
        args.getDynamicObject()->setProperty("instance_id",instance);
        args.getDynamicObject()->setProperty("program_index",index);
        return call("load_vst3_program",args,other);
    };
    check(!bool(program(1,true)["ok"]),"Different session changed a program");
    const auto switched=require(program(1));
    check(bool(switched["state_changed"]) && bool(switched["program_confirmed"]),"Program switch lacks native evidence");
    f.ready();
    check(require(call("get_vst3_current_preset",address.clone()))["program_name"].toString()=="Soft","Current program readback failed");

    const auto parameters=f.api.pluginParameters(slot).items;
    const auto gain=std::find_if(parameters.begin(),parameters.end(),[](const auto& parameter){return parameter.name=="Gain";});
    check(gain!=parameters.end(),"Missing QA gain parameter");
    f.command(PluginTransaction{{SetPluginParameter{slot,gain->id,gain->name,.83}}});
    f.ready();
    f.command(PluginAction{PluginActionKind::editor,slot});
    juce::AudioPluginInstance* native{};
    for(int index=0;index<juce::Desktop::getInstance().getNumComponents();++index)
        if(auto* candidate=nativePlugin(*juce::Desktop::getInstance().getComponent(index)))native=candidate;
    check(native && native->getVST3Client(),"QA native editor is unavailable");
    const auto bytes=native->getVST3Client()->getPreset();
    check(bytes.getSize()>56,"Failed to export a native Steinberg preset");
    check(std::string(static_cast<const char*>(bytes.getData())+8,32)==classId.toStdString(),"Scanner and file FUID differ");
    {
        std::ofstream output(files/"Piano QA.vstpreset",std::ios::binary);
        output.write(static_cast<const char*>(bytes.getData()),static_cast<std::streamsize>(bytes.getSize()));
        check(bool(output),"Could not write fixture preset");
    }
    {
        auto other=bytes;
        auto& byte=static_cast<char*>(other.getData())[8];
        byte=byte=='A'?'B':'A';
        std::ofstream output(files/"Other Class.vstpreset",std::ios::binary);
        output.write(static_cast<const char*>(other.getData()),static_cast<std::streamsize>(other.getSize()));
    }
    {
        auto corrupt=bytes;
        std::memset(static_cast<char*>(corrupt.getData())+40,0xff,8);
        std::ofstream output(files/"Broken.vstpreset",std::ios::binary);
        output.write(static_cast<const char*>(corrupt.getData()),static_cast<std::streamsize>(corrupt.getSize()));
    }
    f.host->closeEditors();
    require(program(0));
    f.ready();
    f.command(PluginTransaction{{SetPluginParameter{slot,gain->id,gain->name,.2}}});
    f.ready();

    const auto root=juce::String(files.generic_string());
    check(call("search_vst3_presets",object({{"root",juce::String(data.generic_string())},{"class_id",classId}}))
        ["code"].toString()=="path_denied","Unapproved directory was searched");
    Json results;
    const auto search=object({{"root",root},{"class_id",classId}});
    until([&]{results=require(call("search_vst3_presets",search.clone()));return results["state"].toString()=="ready";},25000);
    const auto items=results["items"];
    check(items.size()==1 && items[0]["name"].toString()=="Piano QA","Invalid or incompatible preset was listed");
    check(items[0]["category"].toString().isEmpty(),"Category was guessed from the file name");
    Json prepared;
    const auto details=object({{"preset_id",items[0]["preset_id"]}});
    until([&]{prepared=require(call("get_vst3_preset_info",details.clone()));return prepared["state"].toString()=="ready";},25000);
    auto load=address.clone();
    load.getDynamicObject()->setProperty("instance_id",instance);
    load.getDynamicObject()->setProperty("preset_token",prepared["preset_token"]);
    const auto stale=load.clone();
    stale.getDynamicObject()->setProperty("instance_id","18446744073709551615");
    const auto rejected=call("load_vst3_preset",stale,false,true);
    check(rejected["code"].toString()=="plugin_identity_mismatch","Stale instance response: "+encode(rejected).toStdString());
    const auto before=f.api.snapshot().revision;
    check(call("load_vst3_preset",load.clone())["code"].toString()=="approval_required","File preset skipped exact approval");
    const auto applied=require(call("load_vst3_preset",load.clone(),false,true));
    check(bool(applied["state_changed"]) && !bool(applied["preset_name_verified"]),"File preset verification overstated");
    check(f.api.snapshot().revision==before+1 && f.api.snapshot().dirty,"File preset did not make one dirty edit");
    f.ready();
    const auto parameter=[&]()
    {
        const auto values=f.api.pluginParameters(slot).items;
        const auto current=std::find_if(values.begin(),values.end(),[&](const auto& p){return p.id==gain->id;});
        check(current!=values.end(),"Gain vanished after preset");
        return current->value;
    };
    until([&]{f.adopt();return std::abs(parameter()-.83)<.001;},3000);
    check(f.api.vst3Instance(slot)==std::stoull(instance.toString().toStdString()),"Preset replaced the existing instance");
    const auto current=require(call("get_vst3_current_preset",address.clone()));
    check(bool(current["state_matches_project"]) && current["preset_file_name"].isVoid(),"Native capture disagrees with project");
    f.command(Undo{});
    f.ready();
    check(std::abs(parameter()-.2)<.001,"Undo lost the previous live state");
    f.command(Redo{});
    f.ready();
    check(std::abs(parameter()-.83)<.001,"Redo lost the file state");
    const auto saved=data/"vst3-preset.opendaw";
    f.command(SaveProject{saved});
    f.command(LoadProject{saved});
    f.ready();
    check(std::abs(parameter()-.83)<.001,"Project reopen did not restore the preset state");
    check(bool(require(call("get_vst3_current_preset",address.clone()))["state_matches_project"]),"Reloaded state could not be verified");
    report.setProperty("vst3_mcp_scanner_assignment_program_file_undo_reopen",true);
}
#if JUCE_WINDOWS
void exerciseKontaktResume(Fixture& f,const std::filesystem::path& data,
    const std::filesystem::path& library,juce::DynamicObject& report)
{
    using namespace opendaw::bridge;
    const auto pid=static_cast<std::uint64_t>(GetCurrentProcessId());
    Bridge bridge(f.api,data/"identity.json");
    Policy policy;
    policy.enabled=policy.allowEdit=policy.allowExternal=policy.sessionGate=true;
    policy.writeMode=2;
    policy.directories={library};
    bridge.setPolicy(policy);
    const auto first=bridge.issueStdioMcpKey(), stranger=bridge.issueStdioMcpKey();
    check(first.length()==64 && stranger.length()==64,"Could not issue isolated QA credentials");
    unsigned serial{};
    const auto call=[&](const char* name,int connection,const juce::String& key,Json args=object({}))
    {
        const auto requestId="kontakt-resume-qa-"+juce::String(++serial);
        if(const auto* definition=tool(name);definition && definition->access)
        {
            args.getDynamicObject()->setProperty("request_id",requestId);
            args.getDynamicObject()->setProperty("expected_revision",id(f.api.snapshot().revision));
            args.getDynamicObject()->setProperty("bridge_epoch",bridge.epoch());
        }
        const auto session=object({{"token",juce::String::repeatedString(juce::String(connection),64)},
            {"name","Kontakt resume QA"},{"readOnly",false},{"stdioCredential",key}});
        Request request{"kontakt-qa-"+juce::String(connection),requestId,name,{},args,{},session};
        const auto pending=bridge.post(requestJson(request),std::chrono::seconds(3),pid);
        bridge.pump();
        return pending->wait();
    };
    const auto require=[](const Json& response)
    {
        check(bool(response["ok"]),encode(response).toStdString());
        return response["data"];
    };
    const auto enroll=[&](int connection,const juce::String& key)
    {
        const auto current=require(call("get_application_info",connection,key))["mcp_permissions"];
        const auto identity=current["stdio_client_id"].toString();
        check(bridge.saveStdioMcpGrant(identity,current["session_id"].toString(),8|128|32,0,false,true),
            "Could not grant the isolated QA credential");
        return identity;
    };
    const auto owner=enroll(1,first);
    check(owner!=enroll(2,stranger),"QA credentials did not produce distinct identities");
    const auto target=object({{"track_id",id(f.track)}});
    require(call("kontakt8_attach",1,first,target.clone()));
    f.ready();
    check(bool(require(call("kontakt8_get_status",1,first,target.clone()))["instance_ready"]),"Kontakt instance failed to load");
    Json catalogue;
    const auto search=object({{"root",juce::String(library.generic_string())},{"query","The Grandeur"}});
    until([&]{catalogue=require(call("kontakt8_search_instruments",1,first,search.clone()));
        return catalogue["state"].toString()=="ready";},25000);
    check(catalogue["items"].size()>0,"The Grandeur was absent from the approved local catalogue");
    auto prepare=target.clone();
    prepare.getDynamicObject()->setProperty("instrument_id",catalogue["items"][0]["instrument_id"]);
    const auto prepared=require(call("kontakt8_prepare_load",1,first,prepare));
    const auto operation=prepared["operation_id"];
    check(operation.isString(),"Missing prepared Kontakt operation");
    auto finish=target.clone();
    finish.getDynamicObject()->setProperty("operation_id",operation);
    require(call(closeLocalMcp,1,first));
    const auto wrong=call("kontakt8_finish_load",2,stranger,finish.clone());
    check(wrong["code"].toString()=="kontakt_operation_unavailable","Different verified client response: "+encode(wrong).toStdString());
    require(call(closeLocalMcp,2,stranger));
    const auto resumed=require(call("kontakt8_get_status",3,first,target.clone()));
    check(resumed["operation_id"]==operation,"The same verified client could not rediscover its pending operation");
    const auto waiting=call("kontakt8_finish_load",3,first,finish.clone());
    check(waiting["code"].toString()=="kontakt_waiting_for_user","Resumed operation response: "+encode(waiting).toStdString());
    if(juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_KONTAKT_RUN_LUA",{})=="1")
    {
        const auto runLua=[&](const Json& status,int connection,const Json& arguments)
        {
            const auto script=status["local_script"].toString();
            auto receipt=std::filesystem::u8path(script.toStdString());
            receipt.replace_extension(".receipt");
            std::cout<<"RUN KONTAKT LUA "<<script<<std::endl;
            until([&]
            {
                std::ifstream input(receipt,std::ios::binary);
                std::string line;
                while(std::getline(input,line))if(line=="END" || line=="END\r")return true;
                return false;
            },60000);
            return require(call("kontakt8_finish_load",connection,first,arguments.clone()));
        };
        const auto instrument=runLua(resumed,3,finish);
        check(instrument["instrument"].toString()=="The Grandeur" && bool(instrument["project_state_captured"]),
            "The Grandeur native Lua receipt could not be verified");
        report.setProperty("kontakt_native_lua_instrument_confirmed",true);
        const auto snapshots=require(call("kontakt8_list_snapshots",3,first,object({
            {"instrument_id",prepare["instrument_id"]},{"query","Concert Hall"}})))["items"];
        check(snapshots.size()==1,"Expected the Concert Hall snapshot");
        prepare.getDynamicObject()->setProperty("snapshot_id",snapshots[0]["snapshot_id"]);
        prepare.getDynamicObject()->setProperty("snapshot_only",true);
        const auto snapshot=require(call("kontakt8_prepare_load",3,first,prepare));
        require(call(closeLocalMcp,3,first));
        finish.getDynamicObject()->setProperty("operation_id",snapshot["operation_id"]);
        const auto changed=runLua(snapshot,4,finish);
        check(changed["snapshot_applied"].toString()=="Concert Hall" && bool(changed["project_state_captured"]),
            "Resumed native snapshot operation could not be verified");
        report.setProperty("kontakt_native_lua_snapshot_after_reconnect",true);
    }
    check(bridge.revokeStdioMcpGrant(owner),"Could not revoke the isolated QA credential");
    const auto revoked=call("kontakt8_finish_load",3,first,finish);
    check(revoked["code"].toString()=="stdio_client_credential_invalid","Revoked operation response: "+encode(revoked).toStdString());
    report.setProperty("kontakt_native_instance_library_reconnect_and_revocation",true);
}
#endif
}

bool runInstrumentPresetIntegrationTests(const juce::StringArray& args)
{
    using namespace opendaw;
    auto* report=new juce::DynamicObject;juce::var result(report);
    std::filesystem::path data;
    try
    {
        check(args.size()>=4,"Expected mode plugin output [preset directory] [reference project]");const auto mode=args[1].unquoted().toStdString();const auto source=args[2].unquoted().toStdString();data=std::filesystem::u8path(args[3].unquoted().toStdString());if(args.size()==4)data/=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());std::filesystem::create_directories(data);
        const auto presets=args.size()>4 && mode!="kontakt_mcp"?std::filesystem::u8path(args[4].unquoted().toStdString()):data/"presets";
        diagnostics::configure(data/"diagnostics");Fixture f(data,presets);const auto plugin=f.scan(source);
        report->setProperty("mode",juce::String(mode));report->setProperty("editor_requested",false);
#if JUCE_WINDOWS
        report->setProperty("pid",static_cast<juce::int64>(GetCurrentProcessId()));
#endif
        auto saveReport=[&]{std::ofstream out(data/"result.json");out<<juce::JSON::toString(result,true);};
        if(mode=="vst3_mcp")
            exerciseMcpVst3(f,data,*report);
#if JUCE_WINDOWS
        else if(mode=="kontakt_mcp")
        {
            check(args.size()==5,"Kontakt MCP QA requires an approved local library path");
            exerciseKontaktResume(f,data,std::filesystem::u8path(args[4].unquoted().toStdString()),*report);
        }
#endif
        else if(mode.starts_with("seed_"))
        {
            check(args.size()==6,"Seed needs the known isolated reference project");ProjectState reference;check(readProjectFile(std::filesystem::u8path(args[5].unquoted().toStdString()),reference).ok() && reference.plugins.size()==1,"Reference project invalid");
            const auto slot=f.command(PluginTransaction{{LoadPlugin{f.track,0,true,plugin}}});f.command(PluginTransaction{{SetPluginState{slot,reference.plugins[0].state}}});f.ready();
            const auto wait=now();until([&]{return now()-wait>=5000;},5100);
            audioRecord(*report,"reference",f.render(data,"reference"));const auto reference2=f.render(data,"reference2");check(peak(reference2)>1e-4,"Reference is silent");audioRecord(*report,"reference2",reference2);
            f.pulse.reset();const auto begin=now();const auto id=f.saveViaBrowser(mode=="seed_basic"?"QA Basic Grandeur":"QA Concert Hall");
            report->setProperty("preset_id",juce::String(id));report->setProperty("save_ms",now()-begin);report->setProperty("save_gui_gap_ms",f.pulse.gap);
            InstrumentPreset p;check(InstrumentPresetStore(presets).read(id,p).ok(),"Saved state parser failed");report->setProperty("state_bytes",static_cast<juce::int64>(p.stateBytes));report->setProperty("state_crc",static_cast<juce::int64>(p.stateCrc));report->setProperty("class_id",juce::String(p.identity.classId));report->setProperty("plugin_version",juce::String(p.identity.version));
            f.command(SaveProject{data/"temporary-reference.opendaw"});
        }
        else if(mode.starts_with("kontakt_restart"))
        {
            auto& panel=f.openBrowser();const auto entries=f.api.savedInstrumentPresets().items;check(entries.size()==2,"Expected exactly two named test presets");
            for(int index=0;index<3;++index)
            {
                const auto& entry=entries[(index+(mode=="kontakt_restart_concert"?1:0))%2];const auto& id=entry.preset.id;f.choose(panel,id);f.pulse.reset();const auto begin=now();
                f.requestButton(panel,"Preset auf Zielspur laden",index==0?juce::String{}:juce::String("Preset laden"));
                const auto status=f.wait();check(status.result.ok(),status.message);
                report->setProperty("load_"+juce::String(index)+"_ms",now()-begin);report->setProperty("load_"+juce::String(index)+"_gui_gap_ms",f.pulse.gap);
                const auto wait=now();until([&]{return now()-wait>=5000;},5100);
                const auto label=(entry.preset.name=="QA Basic Grandeur"?"basic_":"concert_")+std::to_string(index);
                const auto samples=f.render(data,label);check(peak(samples)>1e-4 && f.audio->telemetry().fontFallbackStarts==0,"Kontakt restore silent or fallback");audioRecord(*report,label,samples);
                check(f.api.notes(f.clip).items.size()==6 && f.api.notes(f.clip).items.front().pitch==48,"MIDI clip changed");
                f.command(SaveProject{data/(label+".opendaw")});f.ready();
            }
            const auto finalSlot=f.api.pluginSlots().items.front().id;f.command(PluginTransaction{{EnablePlugin{finalSlot,false}}});f.ready();
            const auto disabled=f.render(data,"disabled-control");double tailPeak=0;for(std::size_t i=4800;i<disabled.size();++i)tailPeak=std::max(tailPeak,std::abs(double(disabled[i])));check(tailPeak<1e-7,"Disabled Kontakt negative control produced audio");report->setProperty("disabled_peak_after_50ms",tailPeak);
            const auto image=f.browser->createComponentSnapshot(f.browser->getLocalBounds());juce::PNGImageFormat png;juce::FileOutputStream stream(juce::File(juce::String((data/"browser.png").string())));png.writeImageToStream(image,stream);
        }
        else
        {
            auto slot=f.command(PluginTransaction{{LoadPlugin{f.track,0,true,plugin}}});f.ready();
            auto params=f.api.pluginParameters(slot).items;const auto gain=std::find_if(params.begin(),params.end(),[](const auto& p){return p.name=="Gain";});check(gain!=params.end(),"QA gain parameter missing");
            f.command(PluginTransaction{{SetPluginParameter{slot,gain->id,gain->name,.2}}});f.ready();const auto first=f.saveViaBrowser("QA named low");
            f.command(PluginTransaction{{SetPluginParameter{slot,gain->id,gain->name,.8}}});f.ready();const auto second=f.saveViaBrowser("QA named high");
            if(mode=="qa_success")
            {
                f.command(PluginAction{PluginActionKind::editor,slot});juce::AudioPluginInstance* native{};
                for(int i=0;i<juce::Desktop::getInstance().getNumComponents();++i)if(auto* plugin=nativePlugin(*juce::Desktop::getInstance().getComponent(i)))native=plugin;
                check(native!=nullptr,"QA native editor processor missing");juce::AudioProcessorParameter* offset{};
                for(auto* parameter:native->getParameters())if(parameter->getName(100)=="Offset")offset=parameter;check(offset!=nullptr,"Untracked QA parameter missing");
                const auto unchanged=f.api.snapshot().revision;offset->setValueNotifyingHost(.25f);f.adopt();pump(100);f.host->closeEditors();
                check(f.api.snapshot().revision==unchanged,"Untracked native change created a model override");
                // Exercise the post-stop MIDI gate in both renders. Only the first-ever play can bypass it.
                f.command(Seek{960});f.command(Play{});f.adopt();f.command(Stop{});
                std::vector<std::uint8_t> beforeState,afterState;
                check(f.host->capturePresetState(slot,beforeState).ok() && !beforeState.empty(),"Capture the live state before saving");
                const auto before=f.render(data,"untracked-before-save");
                const auto saved=f.saveViaBrowser("QA untracked native state");
                InstrumentPreset stored;
                check(InstrumentPresetStore(presets).read(saved,stored).ok() && stored.state==beforeState,"Preset contains the live state");
                f.command(SetTrackMixerParameter{f.track,MixerParameter::volume,.5});f.ready();
                check(f.host->capturePresetState(slot,afterState).ok() && afterState==beforeState,"An unrelated mixer edit preserves the live state");
                const auto after=f.render(data,"untracked-after-mixer");
                check(rms(before)>1e-4 && std::equal(before.begin(),before.end(),after.begin(),
                    [](float original,float mixed){return std::abs(original*.5f-mixed)<1e-6f;}),"Mixer gain scales the restored PCM sample by sample");
                f.command(SetTrackMixerParameter{f.track,MixerParameter::volume,1});f.ready();offset->setValueNotifyingHost(0);f.adopt();pump(50);
                report->setProperty("untracked_native_state_preserved",true);report->setProperty("qa_editor_used_for_setup",true);report->setProperty("editor_closed_before_restore",true);
            }
            // Loading onto a fresh MIDI track uses the actual new browser load button.
            const auto target=f.command(AddTrack{TrackKind::midi,"Fresh preset target"});const auto targetClip=f.command(AddMidiClip{target,{1,1,0},3840});f.command(CreateNotes{targetClip,{{69,0,1920,100,1}}});f.command(DeleteTrack{f.track});f.track=target;f.clip=targetClip;f.ready();
            auto& panel=f.openBrowser();f.choose(panel,first);f.requestButton(panel,"Preset auf Zielspur laden");check(f.wait().result.ok(),"QA browser load failed");slot=f.api.pluginSlots().items.front().id;
            const auto revision=f.api.snapshot().revision;const auto previous=f.api.pluginState(slot).items;
            if(mode=="qa_cancel" || mode=="qa_failure" || mode=="qa_incomplete")
            {
                environment(mode=="qa_incomplete"?"OPENDAW_QA_PRESET_INIT":"OPENDAW_QA_LIFECYCLE_FAULT",mode=="qa_incomplete"?"incomplete":"state");
                if(mode!="qa_cancel")f.host->preflightTimeout(std::chrono::milliseconds(1000));
                f.command(LoadInstrumentPreset{second,f.track});
                if(mode=="qa_cancel")
                {until([&]{f.poll();return f.host->activeLoadProcessId()!=0;});f.command(CancelInstrumentPreset{f.api.instrumentPresetStatus().operationId});}
                const auto status=f.wait();environment("OPENDAW_QA_LIFECYCLE_FAULT",nullptr);environment("OPENDAW_QA_PRESET_INIT",nullptr);
                check(status.state==(mode=="qa_cancel"?PluginOperationState::cancelled:PluginOperationState::failed),"Bad native initialization reported success");
                if(mode=="qa_failure")check(status.message.find("state_restore")!=std::string::npos,"Native failure phase lost from command status");
                check(f.api.snapshot().revision==revision && f.api.pluginState(slot).items==previous,"Failed native load changed previous state");
                check(f.host->activeLoadProcessId()==0,"Preflight helper survived cancellation/failure");report->setProperty("failure_message",juce::String(status.message));report->setProperty("failure_report",juce::String(status.reportId));
            }
            else if(mode=="qa_identity")
            {
                InstrumentPreset changed;InstrumentPresetStore store(presets);check(store.read(second,changed).ok(),"Identity fixture read");changed.identity.classId[0]=changed.identity.classId[0]=='A'?'B':'A';check(store.save(changed).ok(),"Identity fixture save");
                f.command(LoadInstrumentPreset{changed.id,f.track});check(!f.wait().result.ok() && f.api.snapshot().revision==revision,"Wrong full class ID restored");
                f.command(LoadInstrumentPreset{second,f.track});check(f.wait().result.ok(),"Invalid identity poisoned a valid preset retry");
            }
            else
            {
                const auto low=f.render(data,"low");f.command(LoadInstrumentPreset{second,f.track});check(f.wait().result.ok(),"Second state load");const auto high=f.render(data,"high");
                check(rms(high)>rms(low)*3.8 && rms(high)<rms(low)*4.2,"Different saved states did not change actual audio");audioRecord(*report,"low",low);audioRecord(*report,"high",high);
                f.command(Undo{});f.ready();const auto restored=f.render(data,"undo");check(std::abs(rms(restored)/rms(low)-1)<.001,"Native undo audio mismatch");f.command(Redo{});f.ready();
                f.command(SaveProject{data/"qa-preset-project.opendaw"});f.command(LoadProject{data/"qa-preset-project.opendaw"});f.ready();const auto reloaded=f.render(data,"project-reload");check(std::abs(rms(reloaded)/rms(high)-1)<.001,"Project reload audio mismatch");
                if(mode=="qa_gui")
                {
                    auto& reopened=f.openBrowser();auto* list=component<juce::ComboBox>(reopened,"saved-presets");check(list->getNumItems()==2,"Browser reopen lost saved presets");
                    auto* search=component<juce::TextEditor>(reopened,"preset-search");search->setText("low");until([&]{return list->getNumItems()==1;},3000);
                    // TextEditor::clear() does not send onTextChange. Waiting
                    // for a coincidental panel refresh made this test flaky.
                    search->setText({},true);until([&]{return list->getNumItems()==2;},3000);
                    auto* filter=component<juce::ComboBox>(reopened,"preset-plugin-filter");filter->setSelectedId(2,juce::sendNotificationSync);check(list->getNumItems()==2,"Plugin filter excluded matching plugin");
                    f.choose(reopened,second);component<juce::TextEditor>(reopened,"preset-name")->setText("QA renamed high");
                    f.requestButton(reopened,"Umbenennen...","Umbenennen");check(f.wait().result.ok(),"UI rename failed");f.choose(reopened,second);pump(120);
                    check(!component<juce::Label>(reopened,"preset-progress")->getText().contains("%"),"Native progress fabricated a percentage");
                    const auto image=f.browser->createComponentSnapshot(f.browser->getLocalBounds());juce::PNGImageFormat png;juce::FileOutputStream out(juce::File(juce::String((data/"browser.png").string())));check(png.writeImageToStream(image,out),"Browser snapshot failed");
                    f.requestButton(reopened,juce::String::fromUTF8("Löschen..."),juce::String::fromUTF8("Löschen"));check(f.wait().result.ok(),"UI delete failed");
                    check(f.api.savedInstrumentPresets().items.size()==1,"UI delete removed wrong entry");check(std::abs(rms(f.render(data,"after-library-delete"))/rms(high)-1)<.001,"Library deletion changed project audio");
                }
            }
            report->setProperty("max_gui_gap_ms",f.pulse.gap);report->setProperty("heartbeat_count",static_cast<juce::int64>(f.pulse.count));check(f.pulse.gap<2000 && f.pulse.count>5,"QA heartbeat failed unchanged 2000ms budget");
        }
        juce::Array<juce::var> phases;for(const auto& phase:f.phases)phases.add(juce::String(phase));report->setProperty("phases",phases);report->setProperty("completed",true);saveReport();std::cout<<"PASS preset integration "<<mode<<std::endl;return true;
    }
    catch(const std::exception& e)
    {
        environment("OPENDAW_QA_LIFECYCLE_FAULT",nullptr);environment("OPENDAW_QA_PRESET_INIT",nullptr);report->setProperty("completed",false);report->setProperty("failure",e.what());
        if(!data.empty()){std::ofstream out(data/"result.json");out<<juce::JSON::toString(result,true);}std::cerr<<"FAIL preset integration "<<e.what()<<std::endl;return false;
    }
}
