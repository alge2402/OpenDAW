#include "ClusterMasterFixture.h"
#include <opendaw/engine/RenderGraph.h>
#include <cmath>
#if defined(_WIN32)
#include <windows.h>
#include <dbghelp.h>
#endif
using namespace opendaw::tests::c34;
namespace
{
struct Three
{
    Pair p;juce::String mac=juce::Uuid().toString();
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();
    CommandService commands{*audio};std::shared_ptr<MasterSyncWire> wire=std::make_shared<MasterSyncWire>(true);
    MasterSync sync;ObjectId host{},bus{};bool duplicate{};
    explicit Three(const std::filesystem::path& root,bool initialMap=false):p(root,true),sync(commands,mac,true,root/"mac-conflicts",wire,true)
    {
        if(initialMap)run(p.worker,SetTempoMap{{{0,750000},{960,250000}}});
        p.link();p.mw->connected(mac,wire->capabilities());wire->connected(p.masterId,p.mw->capabilities());
        p.secondary=[this]{sync.pump();p.transfer(p.mw,wire,mac,p.masterId,duplicate);p.transfer(wire,p.mw,p.masterId,mac,duplicate);};
        host=run(p.master,AddTrack{TrackKind::clusterHost,"macOS QA"});ClusterAssignment a;a.mode=ClusterExecution::worker;a.nodeId=mac.toStdString();run(p.master,ConfigureClusterTrack{host,a,{}});
        check(p.ms.offer(host).isEmpty(),"Offer second physical role");
        p.wait([&]{return sync.status()["offers"].size()==1;},"macOS offer arrives");
        check(sync.accept(sync.status()["offers"][0]["id"].toString()).isEmpty(),"Accept second role");bus=commands.tracks().items[0].id;
        settled();
    }
    Json status(MasterSync& s){return s.status()["transport"];}
    void settled(){p.wait([&]{return status(p.ms)["state"].toString()=="synchronized" && status(p.ws)["state"].toString()=="synchronized" && status(sync)["state"].toString()=="synchronized";},"Three confirmed transport states",10000);}
    void command(CommandService& c,const Command& cmd){check(c.execute(cmd).ok(),"Authorized local transport command");p.cycle();settled();}
    void equalTimeline(){check(p.master.sharedTimeline().tempo==p.worker.sharedTimeline().tempo && p.master.sharedTimeline().tempo==commands.sharedTimeline().tempo,"Identical tempo");check(p.master.sharedTimeline().meter==p.worker.sharedTimeline().meter && p.master.sharedTimeline().meter==commands.sharedTimeline().meter,"Identical meter");}
};
}
int main(int argc,char** argv)
{
    std::filesystem::path root;
    try
    {
        check(argc==3,"Case and isolated root required");const std::string mode=argv[1];root=std::filesystem::absolute(argv[2])/juce::Uuid().toString().toStdString();
        if(mode=="audio_schedule")
        {
            auto audio=std::make_unique<engine::AudioEngine>();model::ProjectState project;
            engine::AssetCache cache;check(audio->installOfflineGraph(engine::buildRenderGraph(project,1,cache).graph),"Prepared existing engine graph");check(audio->prepare(48000),"48 kHz engine");
            const auto at=engine::AudioEngine::transportMicroseconds()+2000;
            check(audio->scheduleTransport({0,7,at,960.125,true}),"Schedule fractional tick");
            std::array<float,512> l{},r{};audio->render(l.data(),r.data(),512);
            check(audio->transportTiming().appliedSequence==7 && audio->isPlaying(),"Audio starts at planned sample boundary");
            check(audio->telemetry().positionTicks>960.125 && audio->telemetry().positionTicks<990,"Fractional PPQ origin retained");
            check(audio->transportTiming().positionTicks==audio->telemetry().positionTicks && audio->transportTiming().positionMicroseconds>at,"Clock snapshot contains the matching callback position");
            check(audio->scheduleTransport({0,8,engine::AudioEngine::transportMicroseconds(),0,false}),"Queue stop");audio->cancelScheduledTransport();audio->render(l.data(),r.data(),32);
            check(audio->isPlaying() && audio->transportTiming().cancelledActions==1,"Cancelled generation never executes");
            for(unsigned n=0;n<64;++n)check(audio->scheduleTransport({0,n+20,at+1000000,0,false}),"Bounded event slot");
            check(!audio->scheduleTransport({0,99,at,0,false}),"Queue overflow rejected");
            std::cout<<"C3.5 audio_schedule PASS\n";return 0;
        }
        Three t(root,mode=="maps");auto& p=t.p;
        if(mode=="transport")
        {
            t.command(p.master,Play{});check(bool(t.status(p.ws)["playing"]) && bool(t.status(t.sync)["playing"]),"Master starts both workers");
            t.command(t.commands,Stop{});check(!bool(t.status(p.ms)["playing"]) && !bool(t.status(p.ws)["playing"]),"macOS stops all");
            t.command(p.worker,Play{});check(bool(t.status(p.ms)["playing"]) && bool(t.status(t.sync)["playing"]),"Linux starts all");
            t.command(t.commands,Seek{15360});check(double(t.status(p.ms)["positionTicks"])>=15360 && double(t.status(p.ms)["positionTicks"])<15560,"Seek is resolved by master and continues playing");
            t.command(p.master,Stop{});t.command(p.worker,Seek{0});check(double(t.status(t.sync)["positionTicks"])==0,"Start position reaches all");
        }
        else if(mode=="tempo_meter")
        {
            t.command(p.worker,SetTempo{137.5});t.equalTimeline();t.command(t.commands,SetTempo{82.2});t.equalTimeline();
            t.command(t.commands,SetTimeSignature{{7,8}});t.equalTimeline();
            for(auto* c:{&p.master,&p.worker,&t.commands})check(c->musicalTick({3,1,0})==model::Tick(6720),"Shared musical calculation in 7/8");
        }
        else if(mode=="maps")
        {
            bool preserved=false;for(const auto& file:std::filesystem::directory_iterator(root/"c35-conflicts"))if(file.path().extension()==".json")
            {std::ifstream input(file.path());const std::string bytes((std::istreambuf_iterator<char>(input)),{});const auto draft=juce::JSON::parse(juce::String::fromUTF8(bytes.c_str()));preserved|=draft["reason"].toString()=="initialTimelineJoin" && int(draft["value"]["clock"]["tempos"][0]["us"])==750000;}
            check(preserved,"Existing worker tempo map is retained before initial master timeline adoption, even without markers");
            const std::vector<ProjectState::TempoPoint> tempos{{0,500000},{3840,100000},{7680,4000000}};
            t.command(p.worker,SetTempoMap{tempos});t.command(t.commands,SetMeterMap{{{0,{4,4},24,8},{3840,{3,8},24,8}}});
            for(auto* c:{&p.master,&p.worker,&t.commands}){check(c->sharedTimeline().tempos==tempos,"Full legal SMF tempo range retained");check(c->sharedTimeline().meters.size()==2,"Meter map retained");}
            t.command(p.master,SetTimecodeRate{25});check(p.worker.timecode(9600)==t.commands.timecode(9600),"SMPTE follows full tempo map");
        }
        else if(mode=="import_maps")
        {
            auto sourceAudio=std::make_unique<engine::AudioEngine>();CommandService source(*sourceAudio);
            const auto track=run(source,AddTrack{TrackKind::midi,"Map import"});const auto clip=run(source,AddMidiClip{track,{},3840,"Import notes"});run(source,CreateNotes{clip,{{60,0,960,90,1}}});
            run(source,SetTempoMap{{{0,750000},{960,250000}}});run(source,SetMeterMap{{{0,{5,8},24,8}}});const auto file=root/"maps.mid";run(source,ExportMidiFile{file});
            const auto before=value(t.status(p.ms)["sequence"]);t.command(p.worker,ImportMidiFile{file});
            check(p.master.sharedTimeline().tempos==p.worker.sharedTimeline().tempos && t.commands.sharedTimeline().tempos==p.worker.sharedTimeline().tempos,"Imported tempo map uses master clock authority");
            check(p.master.sharedTimeline().meters==p.worker.sharedTimeline().meters && t.commands.sharedTimeline().meters==p.worker.sharedTimeline().meters,"Imported meter map reaches all roles");
            check(p.master.sharedTimeline().tempos[0].microseconds==750000 && p.master.sharedTimeline().meters[0].meter==TimeSignature{5,8},"Imported map values retained");
            check(value(t.status(p.ms)["sequence"])==before+1 && p.named(p.worker,"Map import")!=0 && !p.named(p.master,"Map import"),"One atomic shared clock commit retains unrelated local imported notes");
        }
        else if(mode=="markers")
        {
            // Differing local ID spaces must never overwrite a local track.
            const auto unrelated=run(p.worker,AddTrack{TrackKind::audio,"Unrelated local"});
            t.command(p.master,AddMarker{960,"Intro"});check(p.worker.markers().items.size()==1 && t.commands.markers().items.size()==1,"Marker list reaches both workers");
            auto marker=p.worker.markers().items[0];marker.name="Linux rename";marker.tick=1920;t.command(p.worker,UpdateMarker{marker});
            check(t.commands.markers().items[0].name=="Linux rename" && p.master.markers().items[0].tick==1920,"Stable marker identity with different local IDs");
            t.command(t.commands,DeleteMarker{t.commands.markers().items[0].id});check(p.master.markers().items.empty() && p.worker.markers().items.empty(),"Marker deletion reaches all");
            check(p.track(p.worker,unrelated).name=="Unrelated local","Local ID collision cannot overwrite unrelated track");
            const auto retired=run(p.worker,AddTrack{TrackKind::audio,"Retired local ID"});check(p.worker.execute(Undo{}).ok(),"Local track undo after foreign barrier");
            t.command(p.master,AddMarker{2880,"After local undo"});
            check(p.worker.markers().items[0].id>retired,"Remote marker allocation respects the local ID high-water mark across Undo");
        }
        else if(mode=="loop_region")
        {
            t.command(t.commands,SetLoopRegion{960,7680});t.command(p.worker,SetLoopEnabled{true});
            for(auto* c:{&p.master,&p.worker,&t.commands})check(c->loopRegion()==SongRegion{960,7680,true},"IN OUT and loop identical");
            t.command(p.master,AddMarker{2000,"A"});t.command(t.commands,AddMarker{4000,"B"});
            t.command(p.worker,Seek{0});t.command(t.commands,NavigateMarker{true});check(double(t.status(p.ms)["positionTicks"])==2000,"Navigation uses master marker positions");
            t.command(p.worker,NavigateMarker{true});check(double(t.status(t.sync)["positionTicks"])==4000,"Forward navigation");
            t.command(p.worker,NavigateMarker{false});check(double(t.status(p.ws)["positionTicks"])==2000,"Backward navigation");
            t.command(p.worker,Seek{0});t.command(p.master,Play{});check(double(t.status(p.ms)["positionTicks"])>=960 && double(t.status(p.ms)["positionTicks"])<2000,"Play below an active loop starts on the engine's loop boundary");
            t.command(t.commands,Seek{30000});check(double(t.status(p.ms)["positionTicks"])>=960 && double(t.status(p.ms)["positionTicks"])<2000,"Running seek beyond the loop uses the same boundary on every host");t.command(p.master,Stop{});
        }
        else if(mode=="timecode")
        {
            for(int fps:{24,30,25}){t.command(t.commands,SetTimecodeRate{fps});check(p.master.timecodeRate()==fps && p.worker.timecodeRate()==fps,"NDF rate bidirectional");}
            check(p.master.timecode(48000)==p.worker.timecode(48000) && p.master.timecode(48000)==t.commands.timecode(48000),"25 fps NDF displays agree");
        }
        else if(mode=="display")
        {
            for(int format:{1,2,0})
            {
                check(t.sync.setTimeDisplay(format).ok(),"macOS display proposal");t.settled();
                check(int(t.status(p.ms)["display"])==format && int(t.status(p.ws)["display"])==format,"All three confirmed display formats agree");
            }
            p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
            check(p.ws.setTimeDisplay(1).ok(),"Offline display edit queued");p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());t.settled();
            check(int(t.status(t.sync)["display"])==1,"Presentation converges after reconnect");
        }
        else if(mode=="simultaneous")
        {
            check(p.worker.execute(SetTempo{132}).ok() && t.commands.execute(SetTempo{178}).ok(),"Concurrent worker proposals");p.cycle(20);
            p.wait([&]{return int(t.status(p.ws)["pending"])==0 && int(t.status(t.sync)["pending"])==0;},"Concurrent requests resolve");
            const auto tempo=p.master.sharedTimeline().tempo;check((tempo==132 || tempo==178) && p.worker.sharedTimeline().tempo==tempo && t.commands.sharedTimeline().tempo==tempo,"One master order wins, all converge");
            check(t.status(p.ws)["state"].toString()=="conflict" || t.status(t.sync)["state"].toString()=="conflict","Losing stale command visibly conflicts");
        }
        else if(mode=="reconnect")
        {
            p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
            check(p.worker.execute(SetTempo{145}).ok(),"Offline timeline command retained without optimistic authority");check(!p.worker.execute(Play{}).ok(),"Offline play never queued for surprise replay");
            p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());t.settled();
            check(p.master.sharedTimeline().tempo==145 && t.commands.sharedTimeline().tempo==145,"Offline edit confirmed after reconnect");
        }
        else if(mode=="offline_conflict")
        {
            p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();check(p.worker.execute(SetTempo{145}).ok(),"Offline command queued");
            check(t.commands.execute(SetTempo{99}).ok(),"Other worker changes authority while Linux offline");p.cycle(20);
            p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
            p.wait([&]{return t.status(p.ws)["state"].toString()=="conflict";},"Stale offline edit protected by version check");
            check(p.master.sharedTimeline().tempo==99 && p.worker.sharedTimeline().tempo==99,"Confirmed foreign tempo preserved");
        }
        else if(mode=="duplicate")
        {
            t.duplicate=true;t.command(t.commands,AddMarker{960,"Only once"});check(p.master.markers().items.size()==1 && p.worker.markers().items.size()==1,"Duplicated network command has one effect");
            const auto seq=value(t.status(p.ms)["sequence"]);p.cycle(40);check(value(t.status(p.ms)["sequence"])==seq,"GUI/checkpoint refresh creates no echo commands");
        }
        else if(mode=="delayed")
        {
            check(p.worker.execute(Play{}).ok(),"Queue Linux play");p.ws.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(600));
            check(!bool(t.status(p.ws)["playing"]) && !bool(t.status(p.ms)["playing"]),"Delayed proposal cannot start an independent worker clock");
            t.settled();check(bool(t.status(p.ms)["playing"]) && bool(t.status(t.sync)["playing"]),"Master schedules start after delayed request arrives");
        }
        else if(mode=="drift")
        {
            check(p.ma->prepare(48000) && p.wa->prepare(48000) && t.audio->prepare(48000),"Prepare three clocks");
            const auto previous=p.secondary;std::array<float,512> l{},r{};
            p.secondary=[&]{previous();p.ma->render(l.data(),r.data(),256);p.wa->render(l.data(),r.data(),512);t.audio->render(l.data(),r.data(),256);std::this_thread::sleep_for(std::chrono::milliseconds(5));};
            t.command(p.master,Play{});t.command(p.master,AddMarker{0,"Metadata between audio actions"});
            p.wait([&]{return value(t.status(p.ws)["corrections"])>=2;},"Repeated clock drift corrections remain enabled after metadata sequence changes",6000);
            t.command(p.master,Stop{});check(!p.wa->isPlaying(),"Shared stop cancels an outstanding drift correction");p.secondary=previous;
        }
        else if(mode=="record_authorized" || mode=="record_stop_boundary")
        {
            std::array<model::ObjectId,3> tracks{};std::array<CommandService*,3> controls{&p.master,&p.worker,&t.commands};std::array<engine::AudioEngine*,3> engines{p.ma.get(),p.wa.get(),t.audio.get()};
            for(unsigned n=0;n<3;++n){tracks[n]=run(*controls[n],AddTrack{TrackKind::midi,"Local authorized input"});controls[n]->setMidiInputRoute(tracks[n],false);run(*controls[n],SetRecordArm{tracks[n],0});check(engines[n]->prepare(48000),"Prepare local software engine");}
            std::vector<Json> recordingTrace;
            const auto observe=[&](const char* phase)
            {
                const auto rec=p.worker.midiRecordingStatus();
                const auto audio=p.wa->telemetry();
                const auto timing=p.wa->transportTiming();
                recordingTrace.push_back(object({{"phase",phase},{"atUs",id(engine::AudioEngine::transportMicroseconds())},
                    {"thread",id(std::uint64_t(juce::Thread::getCurrentThreadId()))},
                    {"recording",rec.recording},{"notes",id(rec.notes)},{"clip",id(rec.clipId)},
                    {"interrupted",rec.interrupted},{"late",id(rec.lateEvents)},
                    {"audioPlaying",audio.playing},{"tick",audio.positionTicks},
                    {"audioApplied",id(timing.appliedSequence)},{"audioAtUs",id(timing.positionMicroseconds)},
                    {"sync",t.status(p.ws)}}));
            };
            const auto saveTrace=[&](bool failed)
            {
                auto rows=array();for(const auto& row:recordingTrace)rows.append(row);
                std::ofstream(root/"record-stop-events.json")<<encode(rows);
                if(!failed)return;
                std::ofstream(root/"record-stop-stack.txt")<<juce::SystemStats::getStackBacktrace();
#if defined(_WIN32)
                using WriteDump=BOOL(WINAPI*)(HANDLE,DWORD,HANDLE,MINIDUMP_TYPE,PMINIDUMP_EXCEPTION_INFORMATION,PMINIDUMP_USER_STREAM_INFORMATION,PMINIDUMP_CALLBACK_INFORMATION);
                const auto library=LoadLibraryW(L"dbghelp.dll");
                const auto dump=library?reinterpret_cast<WriteDump>(GetProcAddress(library,"MiniDumpWriteDump")):nullptr;
                if(dump)
                {
                    const auto file=CreateFileW((root/"record-stop-threads.dmp").c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
                    if(file!=INVALID_HANDLE_VALUE){dump(GetCurrentProcess(),GetCurrentProcessId(),file,MiniDumpWithThreadInfo,nullptr,nullptr,nullptr);CloseHandle(file);}
                }
                if(library)FreeLibrary(library);
#endif
            };
            const auto previous=p.secondary;std::array<float,256> l{},r{};
            p.secondary=[&]{previous();for(unsigned n=0;n<3;++n){engines[n]->render(l.data(),r.data(),256);controls[n]->pollMidiRecording();}observe("after-render-poll");
                if(mode=="record_stop_boundary")
                {
                    const auto end=value(t.status(p.ws)["recordEnd"]);
                    const auto now=engine::AudioEngine::transportMicroseconds();
                    if(end>now+6000 && end<now+18000)
                    {
                        observe("control-idle-before-stop-boundary");
                        std::this_thread::sleep_for(std::chrono::microseconds(end-now+1000));
                        observe("control-idle-after-stop-boundary");
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));};
            p.wait([&]{return p.master.midiRecordingStatus().ready && p.worker.midiRecordingStatus().ready && t.commands.midiRecordingStatus().ready;},"All three local inputs explicitly armed and ready");
            observe("before-record");t.command(p.worker,Record{});observe("record-confirmed");
            check(p.worker.midiRecordingStatus().recording && !p.master.midiRecordingStatus().recording && !t.commands.midiRecordingStatus().recording,"Only requesting authorized Linux role captures");
            check(p.wa->sendLiveMidi(tracks[1],0x90,60,100,0),"Local authorized note on");p.cycle(12);check(p.wa->sendLiveMidi(tracks[1],0x80,60,0,0),"Local authorized note off");p.cycle(4);
            observe("before-stop");
            t.command(t.commands,Stop{});observe("stop-confirmed");
            // Transport confirmation can precede the next local callback/poll.
            // Observe the recorder's completion before asserting its published clip.
            p.wait([&]{return !p.worker.midiRecordingStatus().recording &&
                p.wa->transportTiming().appliedSequence==value(t.status(p.ws)["sequence"]);},
                "Local recorder and audio consumer apply the confirmed Stop");
            observe("local-recorder-finished");
            const auto stopped=p.worker.midiRecordingStatus();
            saveTrace(stopped.recording || stopped.notes!=1 || !stopped.clipId);
            check(!stopped.recording && stopped.notes==1 && stopped.clipId,"Shared stop finalizes exactly one local take");
            const auto recorded=p.track(p.worker,tracks[1]);
            check(recorded.clips.size()==1 && recorded.clips[0].id==stopped.clipId &&
                  recorded.clips[0].notes.size()==1 && recorded.clips[0].notes[0].lengthTicks>0,
                  "Exactly one complete recorded clip contains the accepted note");
            ProjectSaveSnapshot snapshot;
            check(p.worker.prepareProjectSave(snapshot).ok(),"Completed recording can be saved");
            const auto file=root/"recorded-stop.opendaw";
            check(writeProjectFile(file,*snapshot.project,snapshot.nextId).ok(),"Recorded clip saved completely");
            ProjectState restored;
            check(readProjectFile(file,restored).ok() && restored==*snapshot.project,"Recorded ticks and note lengths survive Save/Open");
            check(!bool(t.status(p.ms)["recording"]) && !bool(t.status(t.sync)["recording"]),"Record end status reaches all");
            const auto recordEnd=value(t.status(p.ms)["recordEnd"]);check(recordEnd>value(t.status(p.ms)["recordStart"]),"Take has a confirmed recording end");
            t.command(p.master,Play{});t.command(p.master,Stop{});check(value(t.status(p.ms)["recordEnd"])==recordEnd && value(t.status(t.sync)["recordEnd"])==recordEnd,"Later playback and stops cannot rewrite the completed take end");
            p.wait([&]{return p.worker.midiRecordingStatus().ready;},"Local input becomes ready after take publication");t.command(p.worker,Record{});
            p.worker.setMidiInputRoute(0,false);
            p.wait([&]{return !bool(t.status(p.ms)["recording"]) && !bool(t.status(t.sync)["recording"]);},"Interrupted local capture reports its end to the master and other worker");
            t.command(p.worker,Stop{});
            p.secondary=previous;
        }
        else if(mode=="record_denied")
        {
            for(auto* c:{&p.master,&p.worker,&t.commands})check(!c->execute(Record{}).ok(),"Record requires local readiness and arming");
            check(!bool(t.status(p.ms)["recording"]) && !p.master.audioRecordingStatus().busy && !p.worker.audioRecordingStatus().busy,"No remote capture or input switching");
        }
        else if(mode=="undo")
        {
            run(p.worker,AddTrack{TrackKind::midi,"Local before foreign timeline"});t.command(t.commands,SetTempo{166});
            check(!p.worker.execute(Undo{}).ok(),"Foreign timeline commit installs existing snapshot undo barrier");
            check(p.worker.sharedTimeline().tempo==166,"Undo cannot resurrect foreign tempo");
            const auto track=run(p.worker,AddTrack{TrackKind::audio,"Local after barrier"});check(p.worker.execute(Undo{}).ok(),"New local edits remain undoable");
            check(!p.named(p.worker,"Local after barrier") && track,"Local undo preserves confirmed timeline");
        }
        else if(mode=="persist")
        {
            t.command(p.worker,AddMarker{1234,"Saved"});t.command(t.commands,SetLoopRegion{960,7680});t.command(p.worker,SetLoopEnabled{true});t.command(t.commands,SetTimecodeRate{25});
            for(auto* c:{&p.master,&p.worker,&t.commands}){const auto file=root/(c==&p.master?"master.opendaw":c==&p.worker?"linux.opendaw":"mac.opendaw");run(*c,SaveProject{file});ProjectState restored;check(readProjectFile(file,restored).ok() && restored.markers.size()==1 && restored.songRegion.loop && restored.timecodeFps==25,"Existing project format preserves shared timeline");}
        }
        else throw std::runtime_error("Unknown C3.5 case");
        std::ofstream out(root/"result.json");out<<juce::JSON::toString(object({{"passed",true},{"case",juce::String(mode)},{"master",t.status(p.ms)},{"linuxRole",t.status(p.ws)},{"macRole",t.status(t.sync)}}),true,17);
        std::cout<<"C3.5 "<<mode<<" PASS evidence="<<root<<'\n';return 0;
    }
    catch(const std::exception& e){std::cerr<<"C3.5 FAIL "<<e.what()<<" evidence="<<root<<'\n';return 1;}
}
