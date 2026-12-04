#pragma once
#include "../src/plugins/PluginScanner.h"
#include "WaveFixtures.h"
#include "PluginTestFixtures.h"
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/model/Diagnostics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <fstream>
#include <iostream>
#include <set>
#include <map>
#include <stdexcept>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif JUCE_LINUX || JUCE_MAC
#include <csignal>
#include <cerrno>
#endif

inline void multicoreScannerTest(const juce::StringArray& args,const std::filesystem::path& directory,const std::filesystem::path& executable)
{
    using opendaw::plugins::Scanner;
    auto require=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    auto utf8=[](const auto& path){const auto u=path.u8string();return std::string(reinterpret_cast<const char*>(u.data()),u.size());};
    const auto mode=args[6];const bool benchmark=mode=="multicore_benchmark";
    const int workers=benchmark?args[8].getIntValue():mode=="multicore_1"?1:mode=="multicore_4"?4:2;
    struct Pulse:juce::Timer
    {
        Pulse(){startTimer(10);}~Pulse() override{stopTimer();}
        std::chrono::steady_clock::time_point last{std::chrono::steady_clock::now()};std::chrono::milliseconds::rep gap{};int ticks{};
        void timerCallback() override{const auto now=std::chrono::steady_clock::now();gap=std::max(gap,std::chrono::duration_cast<std::chrono::milliseconds>(now-last).count());last=now;++ticks;}
    } pulse;
    // recent() is a bounded live view, not a cumulative event counter. Harvest
    // identities while pumping so additional cursor diagnostics cannot evict
    // cold-scan evidence before the warm/recovery assertions inspect it.
    std::vector<std::string> observedEvents;std::set<std::string> observedIds;
    auto lastObservation=std::chrono::steady_clock::time_point{};
    auto observe=[&](bool force=false)
    {
        const auto now=std::chrono::steady_clock::now();
        if(!force && now-lastObservation<std::chrono::milliseconds(20))return;
        lastObservation=now;
        for(const auto& line:opendaw::diagnostics::recent())
        {
            if(line.find("\"code\":\"HELPER_")==line.npos && line.find("\"code\":\"SIGNATURE_REUSED\"")==line.npos)continue;
            const auto event=juce::JSON::parse(juce::String::fromUTF8(line.c_str()));
            const auto key=event["code"].toString().toStdString()+"|"+event["operation_id"].toString().toStdString();
            if(observedIds.insert(key).second)observedEvents.push_back(line);
        }
        require(observedEvents.size()<=4096,"Multicore test evidence exceeded its own bound");
    };
    auto wait=[&](auto condition,int ms=15000)
    {
        const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
        do{observe();if(condition()){observe(true);return;}juce::MessageManager::getInstance()->runDispatchLoopUntil(2);}while(std::chrono::steady_clock::now()<end);
        require(condition(),"Multicore scan did not finish in budget");
    };
    auto root=directory/"pool-fixture";
    if(benchmark)root=std::filesystem::u8path(args[7].unquoted().toStdString());
    else
    {
        const auto base=std::filesystem::weakly_canonical(directory);root=base/"pool-fixture";
        require(root.is_absolute() && root.parent_path()==base && root.filename()=="pool-fixture","Unsafe multicore fixture path");
        const auto registry=base/"registry";require(registry.parent_path()==base && registry.filename()=="registry","Unsafe multicore registry path");std::filesystem::remove_all(registry);
        std::filesystem::remove_all(root);std::filesystem::create_directories(root);
        for(int i=0;i<6;++i)
        {
            const auto parent=root/std::to_string(i);std::filesystem::create_directories(parent);
            const auto source=std::filesystem::u8path(args[1].unquoted().toStdString());
            const auto target=parent/source.filename();
            std::filesystem::copy(source,target,std::filesystem::copy_options::recursive);
#if JUCE_MAC
            // These healthy fixtures never modify their Mach-O bytes. Reuse the
            // validated inode (as the progress fixtures do), so Darwin's first-
            // load code validation of a new copy does not consume the 1200 ms
            // isolation deadline. Resource files remain independent for edits.
            const auto from=fixtures::vst3Binary(source),to=fixtures::vst3Binary(target);
            std::filesystem::remove(to);std::error_code linkError;
            std::filesystem::create_hard_link(from,to,linkError);
            require(!linkError && std::filesystem::equivalent(from,to),"macOS scanner fixtures require a shared-volume code inode");
#endif
        }
        // Two real blocking DLL loads prove overlap and independent deadlines.
        const auto hang=std::filesystem::u8path(args[3].unquoted().toStdString());
        auto copyFault=[&](const auto& source,const auto& target)
        {
            fixtures::copyVst3Fixture(source,target);
#if JUCE_MAC
            // Fault constructors must be reached within the same validation
            // budget. Their unchanged code needs the same inode guarantee as
            // the healthy fixtures; metadata and resources stay independent.
            const auto from=fixtures::vst3Binary(source),to=fixtures::vst3Binary(target);
            std::filesystem::remove(to);std::error_code linkError;
            std::filesystem::create_hard_link(from,to,linkError);
            require(!linkError && std::filesystem::equivalent(from,to),"macOS fault fixtures require a shared-volume code inode");
#endif
        };
        copyFault(hang,root/"hang-a.vst3");copyFault(hang,root/"hang-b.vst3");
        copyFault(std::filesystem::u8path(args[2].unquoted().toStdString()),root/"crash.vst3");
        if(mode=="multicore_signature")
        {
            const auto source=std::filesystem::u8path(args[1].unquoted().toStdString());
            std::ofstream resource(root/"0"/source.filename()/"large-resource.bin",std::ios::binary);
            const std::string block(128*1024,'a');for(int i=0;i<512;++i)resource.write(block.data(),block.size());
            require(resource.good(),"Large signature fixture write failed");
        }
    }
    auto scanner=std::make_unique<Scanner>(directory/"registry",executable);
    scanner->setParallelism(workers);scanner->setTimeout(std::chrono::milliseconds(benchmark?(args.size()>9?args[9].getIntValue():8000):1200));
    if(mode=="multicore_serial")scanner->setSerialPlugins({"hang-a.vst3","hang-b.vst3"});
    // A separate, paced render consumer checks PCM while helpers/hash workers
    // run. No physical device or hardware xrun guarantee is implied.
    const auto wave=directory/"scan-audio.wav";fixtures::wave(wave,48000,1,std::vector<float>(1024,.125f));
    auto project=std::make_shared<opendaw::model::ProjectState>();project->nextId=3;
    opendaw::model::Track track;track.id=1;track.kind=opendaw::model::TrackKind::audio;track.name="Scan audio";
    opendaw::model::AudioClip clip;clip.id=2;clip.name="PCM";clip.sourcePath=utf8(wave);clip.sourceFrames=1024;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=*opendaw::model::audioDurationTicks(1024,48000,120);track.audioClips.push_back(clip);project->tracks.push_back(track);
    auto audio=std::make_unique<opendaw::engine::AudioEngine>();require(audio->prepare(48000) && audio->submitProject(project,1) && audio->waitForGraph(1),"Scan audio graph preparation failed");audio->setPlaying(true);
    std::atomic<std::uint64_t> renderBlocks{},badBlocks{},maxRenderUs{};
    std::jthread render([&](std::stop_token stop){
        std::array<float,128> left{},right{};
        while(!stop.stop_requested())
        {
            const auto start=std::chrono::steady_clock::now();audio->seek(0);audio->render(left.data(),right.data(),128);
            const auto us=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count());maxRenderUs.store(std::max(maxRenderUs.load(),us));
            if(!std::all_of(left.begin(),left.end(),[](float value){return std::abs(value-.125f)<1e-6f;}) || left!=right)++badBlocks;
            ++renderBlocks;std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
    pulse.last=std::chrono::steady_clock::now();pulse.gap=0;pulse.ticks=0;
    auto run=[&](bool force)
    {
        const auto start=std::chrono::steady_clock::now();
        require(scanner->start({utf8(root)},force).ok(),"Multicore request rejected");
        wait([&]{const auto before=std::chrono::steady_clock::now();(void)scanner->status();(void)scanner->entries();scanner->acknowledgeUi();require(std::chrono::steady_clock::now()-before<std::chrono::milliseconds(200),"Pool snapshot blocked GUI");return !scanner->running();},benchmark?420000:60000);
        require(opendaw::diagnostics::flush(),"Scanner test evidence did not drain");observe(true);
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
    };
    const auto cold=run(true);
    const auto first=scanner->entries();require(std::count_if(first.begin(),first.end(),[](const auto& entry){return entry.status=="OK";})>0,"Pool lost successful results");
    // Flush in-memory event evidence before other scans can evict it.
    const auto events=observedEvents;std::set<std::string> active;int peak=0,starts=0;bool serialOverlap=false;
    for(const auto& line:events)
    {
        const auto event=juce::JSON::parse(juce::String::fromUTF8(line.c_str()));const auto code=event["code"].toString();const auto id=event["operation_id"].toString().toStdString();
        if(code=="HELPER_STARTED"){active.insert(id);peak=std::max(peak,static_cast<int>(active.size()));++starts;}
        if(code=="HELPER_EXIT")active.erase(id);
        if(mode=="multicore_serial" && code=="HELPER_START_REQUESTED" && event["detail"].toString().startsWith("hang-"))serialOverlap|=!active.empty();
    }
    require(peak<=workers && peak>=1,"Worker process limit violated");
    if(!benchmark)
    {
        require(first.size()==9,"Concurrent registry merge lost a module");
        require(std::count_if(first.begin(),first.end(),[](const auto& e){return e.status=="OK";})==6,"Worker failure affected healthy candidates");
        require(std::count_if(first.begin(),first.end(),[](const auto& e){return e.status.find("Timeout")!=std::string::npos;})==2,"Worker timeouts were not isolated");
        require(starts==9 && !serialOverlap,"Helper launch/serial exclusion regression");
        if(mode!="multicore_serial")require(peak>=std::min(workers,2),"Helpers did not actually overlap");
    }
    const auto key=first.front().description.key;scanner->favourite(key,true);
    wait([&]{for(const auto& e:scanner->entries())if(e.description.key==key && e.favourite)return true;return false;});
    scanner.reset();scanner=std::make_unique<Scanner>(directory/"registry",executable);scanner->setParallelism(workers);
    wait([&]{return !scanner->entries().empty();});
    const auto warm=run(false);
    const auto warmEvents=observedEvents;int warmStarts=0,reused=0;
    for(const auto& line:warmEvents){const auto e=juce::JSON::parse(juce::String::fromUTF8(line.c_str()));warmStarts+=e["code"].toString()=="HELPER_STARTED";reused+=e["code"].toString()=="SIGNATURE_REUSED";}
    require(warmStarts==starts,"Warm persisted cache launched a helper");
    if(mode=="multicore_signature")
    {
        const auto source=std::filesystem::u8path(args[1].unquoted().toStdString());const auto resource=root/"0"/source.filename()/"large-resource.bin";
        auto change=[&](char value){const auto stamp=std::filesystem::last_write_time(resource);{std::fstream file(resource,std::ios::binary|std::ios::in|std::ios::out);file.put(value);require(file.good(),"Signature fixture update failed");}std::filesystem::last_write_time(resource,stamp);};
        auto launches=[&](){observe(true);int n=0;for(const auto& line:observedEvents)if(juce::JSON::parse(juce::String::fromUTF8(line.c_str()))["code"].toString()=="HELPER_STARTED")++n;return n;};
        const auto before=launches();change('b');run(false);require(launches()==before+1,"Preserved-mtime bundle update was missed or unchanged plugins revalidated");
        auto fault=[](const char* value){
#if JUCE_WINDOWS
            SetEnvironmentVariableA("OPENDAW_QA_LIFECYCLE_FAULT",value);
#else
            if(value)setenv("OPENDAW_QA_LIFECYCLE_FAULT",value,1);else unsetenv("OPENDAW_QA_LIFECYCLE_FAULT");
#endif
        };
        struct Reset {decltype(fault)& reset;~Reset(){reset(nullptr);}} reset{fault};
        change('c');fault("initialize");scanner->setTimeout(std::chrono::milliseconds(1200));
        require(scanner->start({utf8(root)},false).ok(),"Concurrent-change scan rejected");wait([&]{return scanner->activeProcessId()!=0;});change('d');wait([&]{return !scanner->running();});fault(nullptr);
        const auto changed=scanner->entries();require(std::any_of(changed.begin(),changed.end(),[](const auto& e){return e.status.find("Datei während Prüfung geändert")!=std::string::npos && !e.processValidated && e.fileSignature.empty();}),"Changed-during-validation bundle retained a trusted signature");
        run(false);require(launches()==before+3,"Changed bundle did not recover selectively");
    }
    if(mode=="multicore_cancel")
    {
        const auto extra=root/"a-new";std::filesystem::create_directories(extra);
        const auto source=std::filesystem::u8path(args[1].unquoted().toStdString());
        std::filesystem::copy(source,extra/source.filename(),std::filesystem::copy_options::recursive);
        scanner->setTimeout(std::chrono::seconds(120));
        require(scanner->start({utf8(root)},true).ok(),"Cancel request rejected");
        // Wait for durable healthy results while independent hung helpers run.
        // Preparing seven large Debug modules includes four rounds of full
        // content hashing. Use the same setup budget as run(true); the actual
        // cancellation below still has its independent five-second deadline.
        wait([&]{return scanner->entries().size()==10 && scanner->activeProcessId()!=0;},60000);
        std::vector<std::uint32_t> activePids;
        wait([&]{
            std::map<std::string,std::uint32_t> active;
            for(const auto& line:opendaw::diagnostics::recent())
            {
                const auto e=juce::JSON::parse(juce::String::fromUTF8(line.c_str()));const auto id=e["operation_id"].toString().toStdString();
                if(e["code"].toString()=="HELPER_STARTED")active[id]=static_cast<std::uint32_t>(e["detail"].toString().fromFirstOccurrenceOf("pid=",false,false).getLargeIntValue());
                if(e["code"].toString()=="HELPER_EXIT")active.erase(id);
            }
            activePids.clear();for(const auto& [id,pid]:active)activePids.push_back(pid);
            return activePids.size()==2;
        });
        scanner->cancel();wait([&]{return !scanner->running();},5000);
        require(scanner->entries().size()==10,"Cancellation discarded successful entries");
        const auto saved=juce::XmlDocument::parse(juce::File(juce::String::fromUTF8(utf8(directory/"registry"/"registry.xml").c_str())));
        require(saved!=nullptr,"Cancellation damaged registry XML");
        for(auto* child:saved->getChildIterator())if(child->hasTagName("MODULE"))require(child->getStringAttribute("status")!="interrupted","Cancellation left a crash marker");
        require(scanner->activeProcessId()==0,"Cancelled process still published active");
#if JUCE_WINDOWS
        for(const auto pid:activePids){const auto handle=OpenProcess(SYNCHRONIZE,FALSE,pid);if(handle){const auto dead=WaitForSingleObject(handle,0)==WAIT_OBJECT_0;CloseHandle(handle);require(dead,"A cancelled pool helper survived");}}
#elif JUCE_LINUX || JUCE_MAC
        for(const auto pid:activePids)require(::kill(static_cast<pid_t>(pid),0)!=0 && errno==ESRCH,"A cancelled pool helper survived");
#endif
        scanner.reset();scanner=std::make_unique<Scanner>(directory/"registry",executable);
        wait([&]{return scanner->entries().size()==10;});
        const auto reloaded=scanner->entries();require(std::count_if(reloaded.begin(),reloaded.end(),[](const auto& e){return e.status=="OK";})==7,"Cancellation lost a committed success on reload");
    }
    require(pulse.gap<500 && pulse.ticks>0,"GUI heartbeat stalled during pool work");
    render.request_stop();render.join();audio->suspend();
    require(renderBlocks>0 && badBlocks==0 && opendaw::diagnostics::realtimeViolations()==0,"Parallel scan changed PCM or entered realtime logging");
    std::ofstream report(directory/"multicore-result.json");
    report<<"{\"workers\":"<<workers<<",\"cold_ms\":"<<cold<<",\"warm_restart_ms\":"<<warm<<",\"peak_helpers\":"<<peak<<",\"helpers\":"<<starts<<",\"signature_reuse_events\":"<<reused<<",\"max_gui_gap_ms\":"<<pulse.gap<<",\"gui_ticks\":"<<pulse.ticks<<",\"render_blocks\":"<<renderBlocks<<",\"max_render_us\":"<<maxRenderUs<<",\"bad_pcm_blocks\":"<<badBlocks<<"}\n";
    std::cout<<"workers="<<workers<<" cold_ms="<<cold<<" warm_ms="<<warm<<" peak_helpers="<<peak<<" max_gui_gap_ms="<<pulse.gap<<'\n';
}
