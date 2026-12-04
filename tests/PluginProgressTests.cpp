#include "PluginTestFixtures.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "PluginProgressTests.h"
#include "../src/plugins/PluginLoadProgress.h"
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/model/Diagnostics.h>
#include <fstream>
#include <future>
#include <iostream>
#include <set>
#include <thread>
#include <cmath>
#if JUCE_WINDOWS
#include <windows.h>
#endif
namespace
{
std::vector<juce::Component*> scrollDescendants(juce::Component& root){std::vector<juce::Component*> out;for(auto* c:root.getChildren()){out.push_back(c);auto nested=scrollDescendants(*c);out.insert(out.end(),nested.begin(),nested.end());}return out;}

using namespace opendaw;using State=control::PluginOperationState;
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
void pump(int ms){check(juce::MessageManager::getInstance()->runDispatchLoopUntil(ms),"Progress test dispatch loop stopped");}
template<class F> void until(F done,int ms=30000)
{const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);while(!done() && std::chrono::steady_clock::now()<end)pump(3);check(done(),"Progress operation exceeded bounded QA wait");}
struct Pulse:juce::Timer
{
    std::vector<double> gaps;double last=juce::Time::getMillisecondCounterHiRes();
    Pulse(){startTimer(5);}~Pulse() override{stopTimer();}
    void timerCallback() override{const auto now=juce::Time::getMillisecondCounterHiRes();gaps.push_back(now-last);last=now;}
};
void copyModule(const std::filesystem::path& source,const std::filesystem::path& target)
{
    // A linker .ilk is not a plugin runtime asset; exclude it only from these
    // controlled QA copies. Production signatures still cover every file.
    auto file=[](const auto& from,const auto& to){std::filesystem::create_directories(to.parent_path());std::error_code ec;std::filesystem::create_hard_link(from,to,ec);if(ec)std::filesystem::copy_file(from,to);};
    if(std::filesystem::is_directory(source))
    {std::filesystem::create_directories(target);for(const auto& entry:std::filesystem::recursive_directory_iterator(source))if(entry.is_regular_file() && entry.path().extension()!=".ilk")file(entry.path(),target/entry.path().lexically_relative(source));}
    else file(source,target);
    fixtures::renameCopiedVst3Binary(source,target);
}
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> engine=std::make_unique<engine::AudioEngine>();control::CommandService commands{*engine};
    std::shared_ptr<plugins::Vst3Host> host;std::unique_ptr<ui::PluginBrowser> browser;
    std::jthread audio;std::atomic<unsigned> blocks{},audible{},bad{},overruns{};std::atomic<std::uint64_t> maxRenderUs{};
    model::ObjectId target{};std::vector<control::PluginScanProgress> history;
    Fixture(const std::filesystem::path& data)
    {
        const auto scanner=fixtures::scannerExecutable();
        host=std::make_shared<plugins::Vst3Host>(data/"host",std::filesystem::u8path(scanner.getFullPathName().toStdString()));
        host->scanTimeout(std::chrono::seconds(15));host->connect(&commands);commands.setPluginController(host.get());engine->setPluginFactory(host);
        const auto track=commands.execute(control::AddTrack{model::TrackKind::midi,"Progress audio control"}).id;
        const auto clip=commands.execute(control::AddMidiClip{track,{1,1,0},3840}).id;
        check(commands.execute(control::CreateNotes{clip,{{69,0,3840,100,1}}}).ok(),"Progress MIDI fixture failed");
        engine->prepare(48000);until([&]{const auto s=engine->buildStatus();return s->revision==commands.snapshot().revision && !s->building;});engine->setPlaying(true);
        audio=std::jthread([this](std::stop_token stop){std::array<float,128> l{},r{};while(!stop.stop_requested()){
            const auto start=diagnostics::monotonicMicroseconds();engine->seek(0);{diagnostics::RealtimeScope rt;engine->render(l.data(),r.data(),128);}const auto us=diagnostics::monotonicMicroseconds()-start;maxRenderUs.store(std::max(maxRenderUs.load(),us));if(us>2666)++overruns;
            for(float s:l){if(!std::isfinite(s))++bad;if(std::abs(s)>1e-6f)++audible;}++blocks;std::this_thread::sleep_for(std::chrono::milliseconds(2));}});
        target=commands.execute(control::AddTrack{model::TrackKind::midi,"Progress plugin target"}).id;
        browser=std::make_unique<ui::PluginBrowser>(commands,target);browser->addToDesktop(0);browser->setVisible(true);pump(40);
    }
    ~Fixture(){browser.reset();audio.request_stop();if(audio.joinable())audio.join();engine->suspend();host->closeEditors();commands.setPluginController(nullptr);host->connect(nullptr);engine->setPluginFactory({});engine->shutdown();host->drainDisposals();}
    void sample()
    {
        const auto p=host->scanProgress();check(p.processed==p.successful+p.failed+p.skipped,"Incoherent scan counters in published snapshot");check(!p.totalKnown || p.processed<=p.total,"Processed count exceeded known total");
        if(!history.empty() && history.back().operationId==p.operationId)check(p.processed>=history.back().processed,"Scan count regressed within an operation");history.push_back(p);
    }
    control::PluginScanProgress scan(const std::vector<std::string>& paths,bool force=true)
    {
        check(host->action({force?control::PluginActionKind::rescan:control::PluginActionKind::scan,0,paths},commands.snapshot().revision).ok(),"Progress scan rejected");sample();
        until([&]{sample();return !ui::pluginOperationActive(history.back().state);},60000);return history.back();
    }
    model::PluginDescription sine(const std::string& source)
    {scan({source});for(const auto& e:host->catalog())if(e.status=="OK" && e.description.instrument)return e.description;throw std::runtime_error("QA sine missing");}
    model::ObjectId load(const model::PluginDescription& description)
    {const auto r=commands.execute(control::PluginTransaction{{control::LoadPlugin{target,0,true,description}}});check(r.ok(),"Progress load rejected");return r.id;}
    control::PluginLoadProgress progress(model::ObjectId slot)
    {const auto p=host->loadProgress();for(const auto& v:*p)if(v.slot==slot)return v;throw std::runtime_error("Progress load snapshot missing");}
    void loaded(model::ObjectId slot){until([&]{return progress(slot).state==State::completed;});check(progress(slot).phase=="GRAPH_PUBLISHED","Load completed before graph publication");const auto b=engine->buildStatus();check(!b->building && b->revision>=progress(slot).revision,"Published progress has no matching graph");}
};
struct ProgressBackend final:control::PluginController
{
    mutable unsigned reads{};control::PluginScanProgress value;
    std::vector<control::PluginEntry> catalog() const override{return {};}
    std::uint64_t generation() const noexcept override{return 1;}
    std::string scanStatus() const override{return {};}
    control::PluginScanProgress scanProgress() const override{++reads;return value;}
    control::Result action(const control::PluginAction&,std::uint64_t) override{return {};}
    std::vector<control::PluginStatus> statuses() const override{return {};}
    std::size_t parameterCount(model::ObjectId) const override{return 0;}
    std::vector<control::PluginParameterInfo> parameters(model::ObjectId,std::size_t,std::size_t) const override{return {};}
    std::optional<control::PluginParameterInfo> parameterInfo(model::ObjectId,const std::string&) const override{return {};}
    control::Result capture(model::ObjectId,std::vector<std::uint8_t>&) override{return {};}
    std::vector<control::PluginWriteResult> pollWrites() override{return {};}
};
void snapshots()
{
    plugins::LoadProgress store;store.queued(7,"QA",10);store.begin(7,"QA","old");store.phase(7,"old","PLUGIN_CREATE_BEGIN");store.native(7,"old",true);
    const auto retained=store.snapshot();store.model(model::ProjectState{});store.workerEnded(7,"old",true);
    check(store.snapshot()->front().state==State::cancelling,"Active synchronous call falsely reported cancelled");
    store.native(7,"old",false);check(store.snapshot()->front().state==State::cancelled,"Native return did not confirm cancellation");
    check(retained->front().state==State::running && retained->front().nativeCallActive,"Published snapshot mutated in place");
    store.queued(7,"QA",11);store.begin(7,"QA","new");store.phase(7,"old","GRAPH_HANDOFF");store.fail(7,"old","late","stale-report");
    check(store.snapshot()->front().operationId=="new" && store.snapshot()->front().state==State::running,"Stale completion replaced a newer operation");
    store.fail(7,"new","timeout","qa-report");store.phase(7,"new","GRAPH_HANDOFF");store.workerEnded(7,"new",true);store.native(7,"new",false);
    check(store.snapshot()->front().state==State::failed && store.snapshot()->front().reportId=="qa-report","Timeout was overwritten by cancellation/completion");
    std::jthread writer([&]{for(int i=0;i<1500;++i){store.queued(9,"QA",i);store.begin(9,"QA",std::to_string(i));store.phase(9,std::to_string(i),"PREFLIGHT_BEGIN");}});
    for(int i=0;i<1500;++i){const auto view=store.snapshot();for(const auto& p:*view)check(!p.operationId.empty(),"Torn progress snapshot");}writer.join();
    auto engine=std::make_unique<engine::AudioEngine>();control::CommandService commands(*engine);ProgressBackend backend;commands.setPluginController(&backend);
    {
        backend.value.state=State::running;backend.value.phase="SCAN_SEARCH";backend.value.startedMs=control::pluginProgressClock();
        ui::PluginProgressView view(commands,true);view.setSize(900,70);
        auto title=[&]{for(auto* child:view.getChildren())if(auto* label=dynamic_cast<juce::Label*>(child))return label->getText();return juce::String{};};
        check(title().contains("?") && !title().contains("%"),"Unknown total displayed an invented percentage");
        backend.value.totalKnown=true;backend.value.total=4;backend.value.processed=1;backend.value.successful=1;backend.value.phase="PLUGIN_CACHE_HIT";pump(160);
        check(title().contains("25 %") && title().contains("Cache"),"Known total/cache phase did not update");
        backend.value.phase="PLUGIN_SKIPPED";pump(160);check(title().contains(opendaw::ui::l10n::tr("plugins.skipped").render()) && !title().contains("4/5"),"Skipped scanner phase incorrectly labelled as a load phase");
        backend.value.state=State::cancelling;pump(160);check(title().contains("Abbruch angefordert") && !title().contains("Abgebrochen"),"View prematurely confirmed cancellation");
        backend.value.state=State::cancelled;backend.value.phase="SCAN_CANCELLED";backend.value.finishedMs=control::pluginProgressClock();pump(160);check(title().contains("Abgebrochen"),"Confirmed cancellation not shown");
        check(backend.reads>=4 && backend.reads<=9,"Progress view exceeded 10-Hz polling allowance");
    }
    commands.setPluginController(nullptr);engine->shutdown();
}
}
bool runPluginProgressTests(const juce::StringArray& args)
{
    using namespace opendaw;
    try
    {
        check(args.size()==6,"Expected progress mode, sine/hang/crash paths and output directory");
        const auto mode=args[1].unquoted();const auto source=args[2].unquoted().toStdString();const auto hang=args[3].unquoted().toStdString();const auto crash=args[4].unquoted().toStdString();
        const auto directory=std::filesystem::absolute(std::filesystem::u8path(args[5].unquoted().toStdString())).lexically_normal();
        const auto relative=directory.lexically_relative(std::filesystem::path(OPENDAW_PROJECT_DIRECTORY));check(!relative.empty() && *relative.begin()!="..","QA output must remain inside OpenDAW");
        std::filesystem::create_directories(directory);diagnostics::configure(directory/"diagnostics");Pulse pulse;
        if(mode=="snapshots")snapshots();
        else
        {
            Fixture f(directory);
            if(mode=="scan_many" || mode=="scan_cache")
            {
                const auto root=directory/"scan-fixture";
                auto setup=std::async(std::launch::async,[&]{check(root.parent_path()==directory && root.filename()=="scan-fixture","Unsafe QA fixture target");std::filesystem::remove_all(root);for(int n=0;n<32;++n)copyModule(std::filesystem::u8path(source),root/std::to_string(n)/std::filesystem::u8path(source).filename());});
                until([&]{return setup.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;});setup.get();
                auto p=f.scan({root.string()});
                std::cout<<"Full scan totals: known="<<p.totalKnown<<" total="<<p.total<<" processed="<<p.processed
                         <<" successful="<<p.successful<<" failed="<<p.failed<<" skipped="<<p.skipped
                         <<" state="<<static_cast<int>(p.state)<<" phase="<<p.phase<<std::endl;
                check(p.totalKnown && p.total==32 && p.processed==32 && p.successful==32 && p.failed==0 && p.state==State::completed,"Full scan totals do not match validated modules");
                if(mode=="scan_cache"){p=f.scan({root.string()},false);check(p.cached==32 && p.successful==32 && p.processed==32,"Incremental progress lost cache hits");}
            }
            else if(mode=="scan_timeout" || mode=="scan_cancel" || mode=="scan_failure")
            {
                f.host->scanTimeout(std::chrono::milliseconds(mode=="scan_cancel"?5000:750));
                check(f.host->action({control::PluginActionKind::rescan,0,{mode=="scan_failure"?crash:hang}},0).ok(),"Fault scan rejected");
                until([&]{f.sample();return f.history.back().phase=="PLUGIN_VALIDATION" || f.history.back().state==State::failed;});
                if(mode=="scan_cancel")
                {
                    juce::TextButton* cancel=nullptr;for(auto* child:scrollDescendants(*f.browser))if(auto* b=dynamic_cast<juce::TextButton*>(child);b && b->getButtonText()=="Scan abbrechen")cancel=b;
                    check(cancel!=nullptr,"Production cancel button missing");until([&]{return cancel->isEnabled();});const auto click=cancel->onClick;click();
                    check(f.host->scanProgress().state==State::cancelling || f.host->scanProgress().state==State::cancelled,"Cancel button did not request cancellation");
                }
                until([&]{f.sample();return !ui::pluginOperationActive(f.history.back().state);});const auto p=f.history.back();
                check(p.state==(mode=="scan_cancel"?State::cancelled:State::failed),"Fault/cancellation progress state incorrect");
                check(!p.reportId.empty() && p.finishedMs>=p.startedMs,"Fault progress missing report or completion timestamp");
                if(mode!="scan_cancel")check(p.failed==1 && p.processed==1,"Failure counters incorrect");
                auto report=std::async(std::launch::async,[&]{return diagnostics::readReport(p.reportId);});until([&]{return report.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;});check(!report.get().empty(),"Progress report link has no existing report");
            }
            else if(mode=="remove")
            {
                f.host->preflightTimeout(std::chrono::seconds(5));model::PluginDescription d{"vst3:qa:progress-hang","QA progress hang","OpenDAW QA",hang,"Instrument",1,true,0,2};const auto undone=f.load(d);check(f.commands.execute(control::Undo{}).ok(),"Undo pending load failed");until([&]{return f.progress(undone).state==State::cancelled;});
                const auto slot=f.load(d);
                until([&]{return f.host->activeLoadProcessId()!=0;});check(f.commands.execute(control::PluginTransaction{{control::RemovePlugin{slot}}}).ok(),"Remove while loading failed");
                const auto immediate=f.progress(slot);check(immediate.state==State::cancelling || (immediate.state==State::cancelled && !f.host->activeLoadProcessId()),"Removed load has no cancellation acknowledgement");
                until([&]{return f.progress(slot).state==State::cancelled;});check(!f.host->activeLoadProcessId(),"Cancellation completed while helper still active");
            }
            else
            {
                const auto description=f.sine(source);const auto slot=f.load(description);
                if(mode=="concurrent")
                {
                    f.host->scanTimeout(std::chrono::milliseconds(1000));check(f.host->action({control::PluginActionKind::rescan,0,{hang}},0).ok(),"Concurrent scan rejected");
                    check(ui::pluginOperationActive(f.host->scanProgress().state) && ui::pluginOperationActive(f.progress(slot).state),"Scan and loading do not expose independent active snapshots");
                    check(f.host->scanProgress().operationId!=f.progress(slot).operationId,"Scan and load operation IDs conflated");
                }
                f.loaded(slot);
                if(mode=="load")
                {check(f.commands.execute(control::PluginTransaction{{control::RelinkPlugin{slot,description}}}).ok(),"Same-description retry rejected");check(f.progress(slot).state==State::running,"No-op relink failed to publish a new load request");f.loaded(slot);}
                if(mode=="editor")
                {
                    juce::TextButton* editor=nullptr;for(auto* child:scrollDescendants(*f.browser))if(auto* b=dynamic_cast<juce::TextButton*>(child);b && b->getButtonText()==opendaw::ui::l10n::tr("plugins.open_editor").render())editor=b;
                    check(editor!=nullptr,"Production editor button missing");until([&]{return editor->isEnabled();});
                    for(int n=0;n<3;++n){const auto click=editor->onClick;click();check(f.progress(slot).editorState==State::running && f.progress(slot).editorPhase=="EDITOR_REQUESTED","Editor queue phase not visible before native call");until([&]{return f.progress(slot).editorState==State::completed;});check(f.progress(slot).state==State::completed,"Editor phase overwrote loading state");f.host->closeEditors();pump(20);}
                    const auto alternate=f.commands.execute(control::AddTrack{model::TrackKind::midi,"Progress alternate"}).id;
                    const auto second=f.commands.execute(control::PluginTransaction{{control::LoadPlugin{alternate,0,true,description}}});check(second.ok(),"Alternate editor slot load failed");f.loaded(second.id);
                    juce::ComboBox* channelBox=nullptr;int alternateItem{};
                    // The production browser refreshes on its existing 10 Hz
                    // timer. Wait before queuing the editor: pumping after the
                    // queue request would execute it before we can cancel it.
                    until([&]{for(auto* child:scrollDescendants(*f.browser))if(auto* box=dynamic_cast<juce::ComboBox*>(child))for(int n=0;n<box->getNumItems();++n)if(box->getItemText(n)=="Progress alternate"){channelBox=box;alternateItem=box->getItemId(n);return true;}return false;});
                    check(channelBox!=nullptr,"Production channel selector did not expose alternate slot");
                    const auto firstClick=editor->onClick;firstClick();
                    channelBox->setSelectedId(alternateItem,juce::sendNotificationSync);
                    until([&]{return f.progress(slot).editorState==State::cancelled;});check(editor->isEnabled(),"Queued editor cancellation left the new slot disabled");
                    const auto click=editor->onClick;click();f.browser.reset();check(f.progress(second.id).editorState==State::cancelled,"Closing browser did not cancel queued editor creation");pump(250);
                }
                if(mode=="concurrent")until([&]{return !ui::pluginOperationActive(f.host->scanProgress().state);});
            }
            pump(130);check(f.blocks>0 && f.audible>0 && f.bad==0 && diagnostics::realtimeViolations()==0,"Progress corrupted concurrent MIDI/audio output or logged on audio callback");
            std::ofstream(directory/"audio.json")<<"{\"blocks\":"<<f.blocks<<",\"audible_samples\":"<<f.audible<<",\"bad_samples\":"<<f.bad<<",\"offline_deadline_overruns\":"<<f.overruns<<",\"max_render_us\":"<<f.maxRenderUs<<",\"hardware_xruns\":null}\n";
            auto* json=new juce::DynamicObject;juce::var result(json);juce::Array<juce::var> history;
            for(const auto& p:f.history){auto* row=new juce::DynamicObject;juce::var v(row);row->setProperty("phase",juce::String(p.phase));row->setProperty("state",static_cast<int>(p.state));row->setProperty("total",static_cast<int>(p.total));row->setProperty("processed",static_cast<int>(p.processed));row->setProperty("successful",static_cast<int>(p.successful));row->setProperty("failed",static_cast<int>(p.failed));row->setProperty("cached",static_cast<int>(p.cached));row->setProperty("skipped",static_cast<int>(p.skipped));history.add(v);}json->setProperty("scan_samples",history);std::ofstream(directory/"progress.json")<<juce::JSON::toString(result).toStdString();
        }
        pump(20);std::sort(pulse.gaps.begin(),pulse.gaps.end());check(!pulse.gaps.empty(),"No GUI heartbeat samples");const auto maximum=pulse.gaps.back();
        auto percentile=[&](double q){return pulse.gaps[std::min(pulse.gaps.size()-1,static_cast<std::size_t>(q*pulse.gaps.size()))];};
        std::ofstream(directory/"heartbeat.json")<<"{\"samples\":"<<pulse.gaps.size()<<",\"p50_ms\":"<<percentile(.5)<<",\"p95_ms\":"<<percentile(.95)<<",\"max_ms\":"<<maximum<<"}\n";
        check(maximum<2000,"Progress GUI heartbeat exceeded unchanged production threshold");std::cout<<"PASS plugin progress "<<mode<<" max_heartbeat_ms="<<maximum<<std::endl;return true;
    }
    catch(const std::exception& e){std::cerr<<"FAIL plugin progress: "<<e.what()<<std::endl;return false;}
}
