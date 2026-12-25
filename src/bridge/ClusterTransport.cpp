#include "ClusterTransport.h"
#include "ClusterProcessing.h"
#include "ClusterSecurity.h"
#include "ClusterAudioJson.h"
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <tuple>
#include <utility>

namespace opendaw::bridge::cluster
{
namespace
{
using namespace control;
constexpr std::uint64_t audioStartBudgetUs = 8'000'000;
constexpr std::uint64_t audioStartProgressBudgetUs = 8'000'000;
bool uuid(const Json& v){return v.isString() && v.toString().length()==32 && v.toString().containsOnly("0123456789abcdef");}
bool numeric(const Json& v,double lo,double hi){return (v.isInt() || v.isInt64() || v.isDouble()) && std::isfinite(double(v)) && double(v)>=lo && double(v)<=hi;}
bool tick(const Json& v,model::Tick& out){std::uint64_t n{};if(!unsignedId(v,n) || n>std::uint64_t(model::maxTimelineTicks))return false;out=model::Tick(n);return true;}
bool smallInt(const Json& v,int lo,int hi){return v.isInt() && int(v)>=lo && int(v)<=hi;}
Json timelineJson(const SharedTimeline& t)
{
    model::ProjectState p;p.tempoBpm=t.tempo;p.timeSignature=t.meter;p.tempoMap=t.tempos;p.meterMap=t.meters;
    auto markers=array();for(const auto& m:t.markers)markers.append(object({{"id",id(m.id)},{"tick",id(std::uint64_t(m.tick))},{"name",juce::String::fromUTF8(m.name.c_str())},{"colour",id(m.colour)}}));
    return object({{"clock",clockPayload(p)},{"markers",markers},{"in",id(std::uint64_t(t.region.in))},{"out",id(std::uint64_t(t.region.out))},{"loop",t.region.loop},{"fps",t.fps}});
}
bool parseTimeline(const Json& v,SharedTimeline& t)
{
    model::ProjectState p;if(!applyClock(p,v["clock"]) || !v["markers"].isArray() || v["markers"].size()>int(model::maxSongMarkers) || !v["loop"].isBool() || !smallInt(v["fps"],24,30) || !model::validTimecodeRate(int(v["fps"])) || !tick(v["in"],t.region.in) || !tick(v["out"],t.region.out))return false;
    t.tempo=p.tempoBpm;t.meter=p.timeSignature;t.tempos=p.tempoMap;t.meters=p.meterMap;t.region.loop=bool(v["loop"]);t.fps=int(v["fps"]);
    if(!model::validSongRegion(t.region))return false;
    for(const auto& m:*v["markers"].getArray())
    {
        model::SongMarker marker;std::uint64_t colour{};
        if(!unsignedId(m["id"],marker.id) || !marker.id || marker.id==UINT64_MAX || !tick(m["tick"],marker.tick) || !m["name"].isString() || !model::validName(m["name"].toString().toStdString()) || !unsignedId(m["colour"],colour) || colour>UINT32_MAX)return false;
        marker.name=m["name"].toString().toStdString();marker.colour=std::uint32_t(colour);t.markers.push_back(marker);p.nextId=std::max(p.nextId,marker.id+1);
    }
    p.markers=t.markers;p.songRegion=t.region;p.timecodeFps=t.fps;return model::validProject(p);
}
bool transportCommand(const Command& c)
{
    return std::holds_alternative<Play>(c) || std::holds_alternative<Stop>(c) || std::holds_alternative<Record>(c) || std::holds_alternative<Seek>(c) || std::holds_alternative<NavigateMarker>(c)
        || std::holds_alternative<SetTempo>(c) || std::holds_alternative<SetTimeSignature>(c) || std::holds_alternative<SetTempoMap>(c) || std::holds_alternative<SetMeterMap>(c)
        || std::holds_alternative<AddMarker>(c) || std::holds_alternative<UpdateMarker>(c) || std::holds_alternative<DeleteMarker>(c) || std::holds_alternative<SetLoopRegion>(c) || std::holds_alternative<SetLoopEnabled>(c) || std::holds_alternative<SetTimecodeRate>(c);
}
bool ephemeral(const Json& c){const auto op=c["op"].toString();return op=="play" || op=="stop" || op=="record" || op=="seek" || op=="navigate";}
}
struct TransportSync::Impl
{
    CommandService& commands;juce::String node;bool worker;std::filesystem::path storage;Send send;RouteStatus routeStatus;ClockSource nowUs;
    std::vector<Peer> links;bool engaged{},bypass{},initialized{},conflict{},resync{};
    juce::String generation,client=juce::Uuid().toString(),master,lastError,recordOwner,recordRequest;
    std::uint64_t projectGeneration{},sequence{},audioSequence{},serial{},lastBroadcast{},lastPing{},pingSerial{},pingSent{},recordStart{},recordEnd{};
    bool pingOutstanding{},wasPrepared{};Result lastCommitResult;
    bool playing{},recording{},captureObserved{},autoStopAtOut{},stoppedAtOut{};double anchorTick{};std::uint64_t anchorUs{};
    int timeDisplay{}; // Session presentation: 0 SMPTE NDF, 1 seconds, 2 musical.
    struct Pending {Json message;std::uint64_t sent{};};std::deque<Pending> pending;
    struct AudioTrack
    {
        model::ObjectId track{};
        juce::String host, link, phase, problem;
        std::uint64_t connection{}, epoch{};
        bool ready{};
    };
    struct StartRequest
    {
        juce::String origin,binding;
        Json message;
        std::vector<AudioTrack> tracks;
        std::uint64_t started{},deadline{};
        bool extended{};
    };
    std::optional<StartRequest> start;
    std::vector<AudioTrack> failedAudioTracks;
    Json lastAudioStart;
    std::map<juce::String,std::uint64_t> processed,acknowledged;
    std::map<juce::String,juce::String> receipts;
    std::map<juce::String,double> peerLeadUs;
    std::map<juce::String,juce::String> bindings;
    std::map<model::ObjectId,model::ObjectId> markerIds;
    Json canonical;
    struct Clock {bool ready{};double offset{},rtt{},bestRtt{1e12},driftPpm{},firstOffset{};std::uint64_t firstAt{},samples{};} clock;
    double maxDeviationUs{},deviationUs{},maxRttUs{};std::uint64_t corrections{},rejected{},duplicates{};
    std::uint64_t scheduledSequence{},scheduledAt{},stopCaptureAt{};juce::String localRecordRequest;
    Impl(CommandService& c,juce::String n,bool w,std::filesystem::path p,Send s,RouteStatus route,ClockSource clockSource)
        :commands(c),node(std::move(n)),worker(w),storage(std::move(p)),send(std::move(s)),routeStatus(std::move(route)),
         nowUs(clockSource?std::move(clockSource):ClockSource{engine::AudioEngine::transportMicroseconds}),
         projectGeneration(c.projectGeneration())
    {
        if(commands.transportCommand)throw std::runtime_error("MasterSync transport owner already installed");
        commands.transportCommand=[this](const Command& command){return intercept(command);};
    }
    ~Impl()
    {
        commands.transportCommand={};
        auto& audio=commands.clusterAudioEngine();
        audio.cancelScheduledTransport();audio.setSynchronizedAutoStop({});
    }
    double latencyUs() const
    {
        const auto t=commands.engineTelemetry();const auto d=commands.deviceState();
        const auto frames=(d?std::max(0,d->outputLatencySamples):0)+std::max(0,commands.clusterAudioEngine().outputLatency());
        return t.sampleRate>0?frames*1000000.0/t.sampleRate:0;
    }
    double masterNow() const{return double(nowUs())+(worker?clock.offset:0);}
    model::ProjectState musical() const
    {
        auto p=model::ProjectState{};const auto t=commands.sharedTimeline();p.tempoBpm=t.tempo;p.timeSignature=t.meter;p.tempoMap=t.tempos;p.meterMap=t.meters;p.songRegion=t.region;return p;
    }
    double position(double at) const
    {
        if(!playing || at<=double(anchorUs))return anchorTick;
        const auto p=musical();auto seconds=model::tickToSeconds(p,anchorTick)+(at-double(anchorUs))/1000000.0;
        const auto r=model::effectiveSongRegion(p);
        if(r.loop && !recording && r.out>r.in)
        {
            const auto a=model::tickToSeconds(p,double(r.in)),b=model::tickToSeconds(p,double(r.out));
            if(seconds>=b)seconds=a+std::fmod(seconds-a,b-a);
        }
        return std::clamp(model::secondsToTick(p,seconds),0.0,double(model::maxTimelineTicks));
    }
    Result local(const Command& c)
    {
        struct Guard{bool& b;Guard(bool& x):b(x){b=true;}~Guard(){b=false;}} guard(bypass);
        return commands.execute(c);
    }
    Json encodeCommand(const Command& c)
    {
        if(std::holds_alternative<Play>(c))return object({{"op","play"}});
        if(std::holds_alternative<Stop>(c))return object({{"op","stop"}});
        if(std::holds_alternative<Record>(c))return object({{"op","record"}});
        if(const auto* a=std::get_if<Seek>(&c))return object({{"op","seek"},{"tick",id(std::uint64_t(a->tick))}});
        if(const auto* a=std::get_if<NavigateMarker>(&c))return object({{"op","navigate"},{"forward",a->forward}});
        if(const auto* a=std::get_if<SetTempo>(&c))return object({{"op","tempo"},{"bpm",a->bpm}});
        if(const auto* a=std::get_if<SetTimeSignature>(&c))return object({{"op","meter"},{"n",a->value.numerator},{"d",a->value.denominator}});
        if(const auto* a=std::get_if<SetLoopRegion>(&c))return object({{"op","region"},{"in",id(std::uint64_t(a->in))},{"out",id(std::uint64_t(a->out))}});
        if(const auto* a=std::get_if<SetLoopEnabled>(&c))return object({{"op","loop"},{"enabled",a->enabled}});
        if(const auto* a=std::get_if<SetTimecodeRate>(&c))return object({{"op","fps"},{"fps",a->fps}});
        auto marker=[&](model::ObjectId localId){if(!worker)return localId;for(const auto& [remote,id]:markerIds)if(id==localId)return remote;return model::ObjectId{};};
        if(const auto* a=std::get_if<AddMarker>(&c))return object({{"op","marker-add"},{"tick",id(std::uint64_t(a->tick))},{"name",juce::String::fromUTF8(a->name.c_str())},{"colour",id(a->colour)}});
        if(const auto* a=std::get_if<UpdateMarker>(&c))return object({{"op","marker-update"},{"id",id(marker(a->marker.id))},{"tick",id(std::uint64_t(a->marker.tick))},{"name",juce::String::fromUTF8(a->marker.name.c_str())},{"colour",id(a->marker.colour)}});
        if(const auto* a=std::get_if<DeleteMarker>(&c))return object({{"op","marker-delete"},{"id",id(marker(a->id))}});
        auto t=commands.sharedTimeline();
        if(const auto* a=std::get_if<SetTempoMap>(&c)){t.tempos=a->points;return object({{"op","tempos"},{"clock",timelineJson(t)["clock"]}});}
        if(const auto* a=std::get_if<SetMeterMap>(&c)){t.meters=a->points;return object({{"op","meters"},{"clock",timelineJson(t)["clock"]}});}
        return {};
    }
    std::optional<Result> intercept(const Command& c)
    {
        if(bypass)return {};
        if(!engaged)
        {
            if(!worker && !commands.engineTelemetry().playing &&
               (std::holds_alternative<Play>(c) || std::holds_alternative<Record>(c)) && !audioReady())
            {lastError="clusterAudioNotReady";return Result{Error::busy};}
            return {};
        }
        if(std::holds_alternative<Undo>(c) || std::holds_alternative<Redo>(c))
        {
            // Foreign commits install the same history barrier as C3.4. A local
            // undo may change clips, but must not resurrect an old timeline.
            if(commands.undoChangesSharedTimeline(std::holds_alternative<Redo>(c)))return Result{Error::staleRevision};
            return local(c);
        }
        // SMF import also changes the existing maps. Keep imported notes local,
        // but route the resulting clock through the same versioned authority.
        // Project replacement remains the existing explicit generation boundary.
        const auto* imported=std::get_if<ImportMidiFile>(&c);const auto* prepared=std::get_if<ImportPreparedMidi>(&c);
        const auto* options=imported?imported:prepared?&prepared->options:nullptr;
        if(options && options->importMaps && !options->replaceSong)
        {
            if(!initialized || recording || pending.size()>=64 || worker && (!clock.ready || master.isEmpty()))return Result{Error::busy};
            const auto before=commands.sharedTimeline();const auto result=local(c);if(!result.ok())return result;
            const auto desired=commands.sharedTimeline();
            if(desired.tempos==before.tempos && desired.meters==before.meters && desired.tempo==before.tempo && desired.meter==before.meter)return result;
            if(worker){const auto restored=commands.acceptSharedTimeline(before,false);if(!restored.ok()){lastError="importClockRestoreFailed";conflict=true;return restored;}}
            return submit(object({{"op","clock"},{"clock",timelineJson(desired)["clock"]}}));
        }
        if(!transportCommand(c))return {};
        const auto action=encodeCommand(c);if(!action.isObject())return Result{Error::invalidPosition};
        return submit(action);
    }
    Result submit(const Json& action)
    {
        if(!engaged || !initialized || worker && (!clock.ready || master.isEmpty()))return {Error::busy};
        if(pending.size()>=64)return {Error::busy};
        const auto online=!worker || std::any_of(links.begin(),links.end(),[&](const auto& p){return p.node==master && p.online;});
        if(!online && ephemeral(action))return {Error::busy};
        if(action["op"].toString()=="record")
        {
            if(!commands.midiRecordingStatus().ready && !commands.audioRecordingStatus().ready)return Result{Error::engineUnavailable};
            if(recording)return Result{Error::busy};
        }
        const auto op=action["op"].toString();
        if(!worker && start && (op=="play" || op=="record"))return {Error::busy};
        const auto request=juce::Uuid().toString();
        auto m=object({{"version",1},{"op","command"},{"generation",generation},{"client",client},{"serial",id(++serial)},{"request",request},{"base",id(sequence)},{"action",action}});
        if(action["op"].toString()=="record")localRecordRequest=request;
        conflict=false;lastError.clear();
        if(worker){pending.push_back({m,0});return Result{};}
        lastCommitResult={};commit(node,m);return lastCommitResult;
    }
    bool preserve(const Json& value,const char* reason)
    {
        try
        {
            detail::secureDirectory(storage);std::size_t count=0;for(const auto& f:std::filesystem::directory_iterator(storage))if(f.path().extension()==".json")++count;
            if(count>=32){lastError="conflictStorageFull";return false;}
            const auto file=storage/(juce::Uuid().toString().toStdString()+".json");
            std::ofstream out(file,std::ios::binary);out<<detail::encodeJson(object({{"reason",reason},{"generation",generation},{"value",value}}),17);out.close();
            if(!out){lastError="conflictStorage";return false;}return true;
        }
        catch(...){lastError="conflictStorage";return false;}
    }
    Json snapshot(const juce::String& request={},const juce::String& error={}) const
    {
        return object({{"version",1},{"op","state"},{"generation",generation},{"sequence",id(sequence)},{"audioSequence",id(audioSequence)},{"display",timeDisplay},{"request",request},{"error",error},{"playing",playing},{"recording",recording},{"recordOwner",recordOwner},{"recordRequest",recordRequest},{"recordStart",id(recordStart)},{"recordEnd",id(recordEnd)},{"tick",anchorTick},{"at",id(anchorUs)},{"timeline",canonical},{"autoStopAtOut",autoStopAtOut},{"stoppedAtOut",stoppedAtOut}});
    }
    void broadcast(const juce::String& request={},const juce::String& error={})
    {const auto state=snapshot(request,error);for(const auto& p:links)if(p.online)send(p.node,state);lastBroadcast=nowUs();}
    std::vector<AudioTrack> audioTracks() const
    {
        auto& audio=commands.clusterAudioEngine();
        const auto prepared=audio.telemetry().prepared;
        const auto build=commands.audioBuildStatus();
        std::vector<AudioTrack> tracks;
        for(const auto& track:commands.clusterProject()->tracks)
        {
            if(track.kind!=model::TrackKind::clusterHost || track.clusterPlayback.mode!=model::ClusterPlaybackMode::live)continue;
            const auto route=routeStatus?routeStatus(track.id):AudioRoute{};
            const auto pcm=audio.clusterStream().state(track.id);
            const bool ready=prepared && pcm==engine::ClusterAudioState::ready &&
                             route.problem.isEmpty() && route.phase!="workerOffline";
            juce::String phase=route.phase,problem=route.problem;
            if(ready){phase="pcmReady";problem.clear();}
            else if(!prepared)phase="masterAudioDevice";
            else if(pcm==engine::ClusterAudioState::inactive && phase!="workerOffline")
                phase=build->building?"masterGraphBuilding":"masterGraphPending";
            tracks.push_back({track.id,juce::String(track.cluster.nodeId),juce::String(track.clusterMaster.id),
                              phase,problem,route.connection,route.epoch,ready});
        }
        return tracks;
    }
    static bool allReady(const std::vector<AudioTrack>& tracks)
    {
        return std::all_of(tracks.begin(),tracks.end(),[](const auto& track){return track.ready;});
    }
    bool audioReady() const {return allReady(audioTracks());}
    static bool sameAudioRoutes(const std::vector<AudioTrack>& old,const std::vector<AudioTrack>& current)
    {
        return old.size()==current.size() && std::equal(old.begin(),old.end(),current.begin(),[](const auto& a,const auto& b)
        {
            // The callback can publish its first current epoch after Live is
            // selected. PCM readiness already checks that epoch in ClusterStream.
            // A new connection or link, unlike prefill, retires the Play request.
            return a.track==b.track && a.host==b.host && a.link==b.link
                && (!a.connection || a.connection==b.connection);
        });
    }
    Json audioStartDetails(const StartRequest& request,std::uint64_t now,const juce::String& outcome) const
    {
        auto rows=array();
        for(const auto& track:request.tracks)
            rows.append(object({{"track",id(track.track)},{"host",track.host},{"connection",id(track.connection)},
                                {"epoch",id(track.epoch)},{"phase",track.phase},{"problem",track.problem},{"pcmReady",track.ready}}));
        return object({{"role","master"},{"operation",request.message["request"]},{"action",request.message["action"]["op"]},
                       {"elapsedMs",double(now-request.started)/1000},{"budgetMs",double(request.deadline-request.started)/1000},
                       {"extended",request.extended},{"outcome",outcome},{"tracks",rows}});
    }
    void finishAudioStart(std::uint64_t now,const juce::String& error)
    {
        auto request=std::exchange(start,std::nullopt);
        commit(request->origin,request->message,error,true);
        const auto outcome=error.isNotEmpty()?error:lastCommitResult.ok()?juce::String("scheduled"):lastError;
        lastAudioStart=audioStartDetails(*request,now,outcome);
        diagnostics::record("cluster_transport","LIVE_AUDIO_START",{},encode(lastAudioStart).toStdString());
        if(error=="clusterAudioStartTimeout" || error=="clusterAudioStartFailed" || error=="clusterAudioWorkerDisconnected")
            failedAudioTracks=request->tracks;
    }
    bool schedule(bool cancel=true)
    {
        auto& audio=commands.clusterAudioEngine();if(cancel)audio.cancelScheduledTransport();
        if(!audio.telemetry().prepared)return true;
        if(!audio.canScheduleTransport()){lastError="audioQueueFull";return false;}
        const auto localAt=double(anchorUs)-(worker?clock.offset:0)-latencyUs();
        const auto current=nowUs();const auto at=std::uint64_t(std::max(double(current),localAt));
        auto target=anchorTick;
        if(playing && localAt<double(current))target=position(double(current)+(worker?clock.offset:0)+latencyUs());
        const auto reason=stoppedAtOut?engine::TransportStopReason::outMarker:engine::TransportStopReason::requested;
        if(!audio.scheduleTransport({0,audioSequence,at,target,playing,recording,reason})){lastError="audioQueueFull";return false;}
        scheduledSequence=audioSequence;scheduledAt=at;return true;
    }
    void commit(const juce::String& origin,const Json& m,const juce::String& startError={},bool prefilled=false)
    {
        std::uint64_t base{},commandSerial{};
        if(m["generation"].toString()!=generation || !uuid(m["client"]) || !uuid(m["request"]) || !unsignedId(m["base"],base) || !unsignedId(m["serial"],commandSerial) || !commandSerial || !m["action"].isObject())return;
        const auto key=origin+":"+m["client"].toString(),request=m["request"].toString();
        if(processed.contains(key) && commandSerial<=processed[key]){++duplicates;send(origin,snapshot(request,commandSerial==processed[key]?receipts[key]:juce::String("alreadyProcessed")));return;}
        if(!processed.contains(key) && processed.size()>=64){send(origin,snapshot(request,"clientLimit"));return;}
        const auto a=m["action"];const auto op=a["op"].toString();
        if(start && start->origin==origin && start->message["request"]==m["request"])return;
        if(!prefilled && startError.isEmpty() && base==sequence && !playing && (op=="play" || op=="record"))
        {
            if(start){lastCommitResult={Error::busy};send(origin,snapshot(request,"clusterAudioStartPending"));return;}
            auto tracks=audioTracks();
            if(!allReady(tracks))
            {
                const auto now=nowUs();
                failedAudioTracks.clear();
                start=StartRequest{origin,origin==node?juce::String{}:bindings[origin],m.clone(),std::move(tracks),now,now+audioStartBudgetUs};
                return;
            }
        }
        if(start && ephemeral(a))finishAudioStart(nowUs(),"clusterAudioStartCancelled");
        processed[key]=commandSerial;
        receipts[key].clear();
        const auto reject=[&](const juce::String& e){++rejected;conflict=origin==node;lastError=e;receipts[key]=e;lastCommitResult={Error::staleRevision};send(origin,snapshot(request,e));};
        if(startError.isNotEmpty()){reject(startError);return;}
        if(base!=sequence){reject("staleVersion");return;}
        if(sequence==UINT64_MAX){reject("versionLimit");return;}
        Result result;bool runtime=false;
        const auto current=masterNow();auto target=position(current);bool nextPlaying=playing,nextRecording=recording;
        model::Tick at{},out{};std::uint64_t marker{},colour{};
        if(recording && op!="stop" && op!="play"){reject("recordingBusy");return;}
        if(op=="play"){runtime=true;nextPlaying=true;}
        else if(op=="stop"){runtime=true;nextPlaying=false;nextRecording=false;}
        else if(op=="record"){runtime=true;nextPlaying=true;nextRecording=true;}
        else if(op=="seek" && tick(a["tick"],at)){runtime=true;target=double(at);}
        else if(op=="navigate" && a["forward"].isBool())
        {
            runtime=true;const auto list=commands.sharedTimeline().markers;
            if(bool(a["forward"]))for(const auto& m:list){if(double(m.tick)>target+1e-6){target=double(m.tick);break;}}
            else{const auto old=target;target=0;for(const auto& m:list){if(double(m.tick)>=old-1e-6)break;target=double(m.tick);}}
        }
        else if(op=="tempo" && numeric(a["bpm"],20,400))result=local(SetTempo{double(a["bpm"])});
        else if(op=="meter" && smallInt(a["n"],1,32) && smallInt(a["d"],1,32))result=local(SetTimeSignature{{int(a["n"]),int(a["d"])}});
        else if(op=="region" && tick(a["in"],at) && tick(a["out"],out))result=local(SetLoopRegion{at,out});
        else if(op=="loop" && a["enabled"].isBool())result=local(SetLoopEnabled{bool(a["enabled"])});
        else if(op=="fps" && smallInt(a["fps"],24,30))result=local(SetTimecodeRate{int(a["fps"])});
        else if(op=="display" && smallInt(a["format"],0,2))timeDisplay=int(a["format"]);
        else if(op=="marker-delete" && unsignedId(a["id"],marker))result=local(DeleteMarker{marker});
        else if((op=="marker-add" || op=="marker-update") && tick(a["tick"],at) && a["name"].isString() && unsignedId(a["colour"],colour) && colour<=UINT32_MAX)
        {
            if(op=="marker-add")result=local(AddMarker{at,a["name"].toString().toStdString(),std::uint32_t(colour)});
            else if(unsignedId(a["id"],marker))result=local(UpdateMarker{{marker,a["name"].toString().toStdString(),at,std::uint32_t(colour)}});
            else result={Error::invalidPosition};
        }
        else if(op=="tempos" || op=="meters")
        {
            model::ProjectState p;if(!applyClock(p,a["clock"]))result={Error::invalidTempoMap};
            else if(op=="tempos")result=local(SetTempoMap{p.tempoMap});else result=local(SetMeterMap{p.meterMap});
        }
        else if(op=="clock")
        {
            model::ProjectState p;if(!applyClock(p,a["clock"]))result={Error::invalidTempoMap};
            else{auto timeline=commands.sharedTimeline();timeline.tempo=p.tempoBpm;timeline.meter=p.timeSignature;timeline.tempos=p.tempoMap;timeline.meters=p.meterMap;result=commands.acceptSharedTimeline(timeline,origin!=node);}
        }
        else result={Error::invalidPosition};
        if(!result.ok()){reject(juce::String::fromUTF8(errorMessage(result.error)));return;}
        if(!runtime && origin!=node){const auto barrier=commands.acceptSharedTimeline(commands.sharedTimeline(),true);if(!barrier.ok()){reject("timelineBusy");return;}}
        canonical=timelineJson(commands.sharedTimeline());++sequence;lastCommitResult=result;
        const bool audioChanged=runtime || op=="tempo" || op=="meter" || op=="tempos" || op=="meters" || op=="clock" || op=="region" || op=="loop";
        if(!audioChanged){broadcast(request);lastError.clear();return;}
        audioSequence=sequence;
        // A common future boundary includes network lead and local output/PDC.
        auto lead=std::max(350000.0,latencyUs()+150000.0);for(const auto& [peer,value]:peerLeadUs)lead=std::max(lead,value);
        anchorUs=std::uint64_t(current+lead);
        if(runtime && (op=="seek" || op=="navigate" || !playing))anchorTick=target;
        else {const auto p=musical();anchorTick=std::clamp(model::secondsToTick(p,model::tickToSeconds(p,target)+(playing?lead/1000000.0:0)),0.0,double(model::maxTimelineTicks));}
        // Match AudioEngine's loop-entry rule for Play/Seek. Continuous time,
        // including a planned Stop, retains fractional overshoot at loop end.
        if((playing || nextPlaying) && !recording && !nextRecording)
        {
            const auto p=musical();const auto r=model::effectiveSongRegion(p);
            if(r.loop && r.out>r.in)
            {
                const bool jump=runtime && (op=="seek" || op=="navigate" || !playing);
                if(anchorTick<r.in || jump && anchorTick>=r.out)anchorTick=double(r.in);
                else if(anchorTick>=r.out)
                {const auto a=model::tickToSeconds(p,double(r.in)),b=model::tickToSeconds(p,double(r.out));anchorTick=model::secondsToTick(p,a+std::fmod(model::tickToSeconds(p,anchorTick)-a,b-a));}
            }
        }
        const bool wasRecording=recording;playing=nextPlaying;recording=nextRecording;
        stoppedAtOut=false;
        if(op=="record"){recordOwner=origin;recordRequest=request;recordStart=anchorUs;recordEnd=0;}
        if(op=="stop" && wasRecording){recordEnd=anchorUs;stopCaptureAt=anchorUs;}
        if(recordOwner==node && op=="record")startLocalRecord();
        schedule();broadcast(request);if(!conflict)lastError.clear();
    }
    void startLocalRecord()
    {
        if(commands.midiRecordingStatus().recording || commands.audioRecordingStatus().busy)return;
        const auto failure=[&](const char* reason)
        {
            lastError=reason;conflict=true;
            if(worker)send(master,object({{"version",1},{"op","record-failed"},{"generation",generation},{"recordRequest",recordRequest}}));
            else{recording=false;playing=false;recordEnd=anchorUs;}
        };
        if(recordRequest!=localRecordRequest || (!commands.midiRecordingStatus().ready && !commands.audioRecordingStatus().ready))
        {failure("localRecordNotAuthorized");return;}
        const auto localAt=double(recordStart)-(worker?clock.offset:0)-latencyUs();
        const auto result=commands.prepareSynchronizedRecord(model::Tick(std::llround(anchorTick)),std::uint64_t(std::max(0.0,localAt)));
        localRecordRequest.clear();
        captureObserved=result.ok();if(!result.ok())failure("localRecordPreparationFailed");
    }
    bool applySnapshot(const juce::String& peer,const Json& v)
    {
        SharedTimeline timeline;std::uint64_t seq{},at{},start{},end{},audioSeq{};
        if(!uuid(v["generation"]) || !unsignedId(v["sequence"],seq) || !unsignedId(v["at"],at) || !at || !numeric(v["tick"],0,model::maxTimelineTicks) || !v["playing"].isBool() || !v["recording"].isBool() || !v["error"].isString() || !v["request"].isString() || !unsignedId(v["recordStart"],start) || !unsignedId(v["recordEnd"],end) || !v["recordOwner"].isString() || !v["recordRequest"].isString() || !parseTimeline(v["timeline"],timeline))return false;
        if(!unsignedId(v["audioSequence"],audioSeq) || audioSeq>seq || !smallInt(v["display"],0,2))return false;
        if((v.hasProperty("autoStopAtOut") && !v["autoStopAtOut"].isBool())
            || (v.hasProperty("stoppedAtOut") && !v["stoppedAtOut"].isBool()))return false;
        const auto nextGen=v["generation"].toString();const bool fresh=!initialized || generation!=nextGen;
        if(!fresh && seq<sequence)return true;
        if(!fresh && seq==sequence)
        {
            // A duplicate ACK can resolve a lost response, never schedule twice.
            acknowledge(v);send(peer,object({{"version",1},{"op","ack"},{"generation",generation},{"sequence",id(sequence)}}));return true;
        }
        if(fresh && initialized && !pending.empty())
        {for(const auto& p:pending)if(!preserve(p.message,"masterGenerationChanged"))return false;pending.clear();conflict=true;}
        auto translated=timeline;auto nextIds=markerIds;auto next=commands.nextClusterObjectId();
        if(fresh)
        {
            nextIds.clear();const auto localTimeline=commands.sharedTimeline();
            if(localTimeline!=SharedTimeline{} && localTimeline!=timeline && !preserve(timelineJson(localTimeline),"initialTimelineJoin"))return false;
        }
        for(auto& marker:translated.markers)
        {
            const auto remote=marker.id;auto found=nextIds.find(remote);
            if(found==nextIds.end()){if(next==UINT64_MAX)return false;found=nextIds.emplace(remote,next++).first;}
            marker.id=found->second;
        }
        std::sort(translated.markers.begin(),translated.markers.end(),[](const auto& a,const auto& b){return std::tie(a.tick,a.id)<std::tie(b.tick,b.id);});
        if(commands.sharedTimeline()!=translated)
        {
            const auto accepted=commands.acceptSharedTimeline(translated,true);if(!accepted.ok()){lastError="timelineBusy";resync=true;return false;}
        }
        markerIds=std::move(nextIds);generation=nextGen;sequence=seq;audioSequence=audioSeq;timeDisplay=int(v["display"]);canonical=v["timeline"].clone();initialized=true;master=peer;
        playing=bool(v["playing"]);recording=bool(v["recording"]);recordOwner=v["recordOwner"].toString();recordRequest=v["recordRequest"].toString();recordStart=start;recordEnd=end;
        autoStopAtOut=bool(v["autoStopAtOut"]);stoppedAtOut=bool(v["stoppedAtOut"]);
        commands.clusterAudioEngine().setSynchronizedAutoStop(autoStopAtOut);
        anchorTick=double(v["tick"]);anchorUs=at;
        if(!recording && (commands.midiRecordingStatus().recording || commands.audioRecordingStatus().busy))stopCaptureAt=std::uint64_t(std::max(0.0,double(at)-clock.offset));
        if(recording && recordOwner==node && clock.ready)startLocalRecord();
        resync=!clock.ready;if(clock.ready && (fresh || scheduledSequence!=audioSequence))schedule();
        acknowledge(v);send(peer,object({{"version",1},{"op","ack"},{"generation",generation},{"sequence",id(sequence)},{"latencyUs",latencyUs()},{"rttUs",clock.rtt}}));return true;
    }
    void acknowledge(const Json& v)
    {
        if(pending.empty() || v["request"].toString()!=pending.front().message["request"].toString())return;
        const auto error=v["error"].toString();
        if(error.isNotEmpty() && error!="alreadyProcessed")
        {if(!preserve(pending.front().message,"commandRejected"))return;conflict=true;lastError=error;++rejected;}
        pending.pop_front();
        if(!pending.empty() && error.isEmpty())pending.front().message.getDynamicObject()->setProperty("base",id(sequence));
    }
    void receive(const juce::String& peer,const Json& v)
    {
        if(!engaged || !v["version"].isInt() || int(v["version"])!=1 || !std::any_of(links.begin(),links.end(),[&](const auto& p){return p.node==peer && p.online;}))return;
        const auto op=v["op"].toString();
        if(!worker)
        {
            if(op=="command")commit(peer,v);
            else if(op=="record-failed" && recording && recordOwner==peer && v["generation"].toString()==generation && v["recordRequest"].toString()==recordRequest && sequence<UINT64_MAX)
            {anchorTick=position(masterNow()+350000);anchorUs=nowUs()+350000;recording=false;playing=false;recordEnd=anchorUs;audioSequence=++sequence;lastError="recordPreparationFailed";schedule();broadcast();}
            else if(op=="ping")
            {
                std::uint64_t ping{},t0{};if(!unsignedId(v["ping"],ping) || !unsignedId(v["t0"],t0))return;
                const auto t1=nowUs();send(peer,object({{"version",1},{"op","pong"},{"ping",id(ping)},{"t0",id(t0)},{"t1",id(t1)},{"t2",id(nowUs())}}));
            }
            else if(op=="hello")send(peer,snapshot());
            else if(op=="ack" && v["generation"].toString()==generation)
            {std::uint64_t seq{};if(unsignedId(v["sequence"],seq) && seq<=sequence)acknowledged[peer]=seq;if(numeric(v["latencyUs"],0,2000000) && numeric(v["rttUs"],0,2000000))peerLeadUs[peer]=std::min(2000000.0,150000+double(v["latencyUs"])+2*double(v["rttUs"]));}
            return;
        }
        if(peer!=master)return;
        if(op=="state"){applySnapshot(peer,v);return;}
        if(op=="pong")
        {
            std::uint64_t ping{},t0{},t1{},t2{};const auto t3=nowUs();
            if(!unsignedId(v["ping"],ping) || ping!=pingSerial || !unsignedId(v["t0"],t0) || t0!=pingSent || !unsignedId(v["t1"],t1) || !unsignedId(v["t2"],t2) || t2<t1 || t3<t0)return;
            const auto rtt=double(t3-t0)-double(t2-t1);if(rtt<0 || rtt>2000000)return;
            const auto offset=((double(t1)-double(t0))+(double(t2)-double(t3)))/2;
            pingOutstanding=false;maxRttUs=std::max(maxRttUs,rtt);clock.rtt=rtt;
            if(rtt<=clock.bestRtt*1.5+1000 || !clock.ready)
            {
                const bool first=!clock.ready;clock.bestRtt=std::min(clock.bestRtt,rtt);clock.offset=offset;clock.ready=true;++clock.samples;
                if(!clock.firstAt){clock.firstAt=t3;clock.firstOffset=offset;}
                else if(t3-clock.firstAt>5000000)clock.driftPpm=(offset-clock.firstOffset)/double(t3-clock.firstAt)*1000000.0;
                if(first && initialized){schedule();resync=false;}
            }
        }
    }
    void peers(std::vector<Peer> peers)
    {
        if(peers.empty() && engaged)
        {
            for(const auto& p:pending)if(!preserve(p.message,"transportDetached"))return;
            pending.clear();start.reset();engaged=false;initialized=false;clock={};generation.clear();master.clear();
            commands.clusterAudioEngine().cancelScheduledTransport();
            commands.clusterAudioEngine().setSynchronizedAutoStop({});
        }
        links=std::move(peers);
        std::set<juce::String> unique;for(const auto& p:links)unique.insert(p.node);
        if(worker && unique.size()>1){lastError="multipleTransportMasters";conflict=true;master.clear();clock.ready=false;return;}
        if(!links.empty())engaged=true;
        if(!engaged)return;
        if(!worker && !initialized)
        {generation=juce::Uuid().toString();initialized=true;anchorUs=nowUs();anchorTick=commands.engineTelemetry().positionTicks;playing=commands.snapshot().playing;canonical=timelineJson(commands.sharedTimeline());autoStopAtOut=commands.autoStopAtOut();stoppedAtOut=false;}
        if(worker && unique.size()==1)master=*unique.begin();
        for(const auto& p:links)if(p.online && bindings[p.node]!=p.binding)
        {
            bindings[p.node]=p.binding;
            if(worker){clock={};pingOutstanding=false;resync=true;lastPing=0;send(p.node,object({{"version",1},{"op","hello"}}));}
            else{acknowledged.erase(p.node);send(p.node,snapshot());}
        }
    }
    void pump()
    {
        if(projectGeneration!=commands.projectGeneration())
        {
            commands.clusterAudioEngine().cancelScheduledTransport();pending.clear();start.reset();markerIds.clear();processed.clear();bindings.clear();acknowledged.clear();receipts.clear();peerLeadUs.clear();clock={};initialized=false;engaged=false;generation.clear();master.clear();localRecordRequest.clear();recordOwner.clear();recordRequest.clear();
            // A new sequence domain also needs a new audio/scheduling baseline.
            // Otherwise a prior Play leaves audioSequence > sequence (now zero),
            // so every worker correctly rejects the new stopped snapshot.
            sequence=audioSequence=scheduledSequence=scheduledAt=stopCaptureAt=0;
            recordStart=recordEnd=0;pingOutstanding=false;lastPing=0;resync=conflict=captureObserved=wasPrepared=false;lastError.clear();failedAudioTracks.clear();lastAudioStart=Json{};canonical=Json{};anchorTick=0;anchorUs=0;
            commands.clusterAudioEngine().setSynchronizedAutoStop({});
            recording=false;playing=false;stoppedAtOut=false;projectGeneration=commands.projectGeneration();return;
        }
        if(!engaged || !initialized && !worker)return;const auto now=nowUs();
        if(start)
        {
            const bool requesterOnline=start->origin==node || std::any_of(links.begin(),links.end(),[&](const auto& peer)
            {return peer.online && peer.node==start->origin && peer.binding==start->binding;});
            auto current=audioTracks();
            const auto unchanged=sameAudioRoutes(start->tracks,current);
            const bool disconnected=std::any_of(current.begin(),current.end(),[](const auto& t){return t.phase=="workerOffline";});
            start->tracks=std::move(current);
            std::uint64_t base{};
            if(!requesterOnline)finishAudioStart(now,"clusterAudioRequesterDisconnected");
            else if(disconnected)finishAudioStart(now,"clusterAudioWorkerDisconnected");
            else if(!unchanged || !unsignedId(start->message["base"],base) || base!=sequence)
                finishAudioStart(now,"clusterAudioStartCancelled");
            else if(allReady(start->tracks))finishAudioStart(now,{});
            else if(now>=start->deadline)
            {
                const bool failure=std::any_of(start->tracks.begin(),start->tracks.end(),[](const auto& t){return t.problem.isNotEmpty();});
                const bool progress=std::all_of(start->tracks.begin(),start->tracks.end(),[](const auto& t)
                {return t.ready || t.phase=="workerGraphBuilding" || t.phase=="workerGraphReady" || t.phase=="masterGraphBuilding";});
                if(!failure && progress && !start->extended && now-start->started<audioStartBudgetUs+audioStartProgressBudgetUs)
                {
                    start->extended=true;
                    start->deadline=start->started+audioStartBudgetUs+audioStartProgressBudgetUs;
                }
                else finishAudioStart(now,failure?"clusterAudioStartFailed":"clusterAudioStartTimeout");
            }
        }
        else if(!failedAudioTracks.empty() && audioReady())
        {
            if(lastError=="clusterAudioStartTimeout" || lastError=="clusterAudioStartFailed" || lastError=="clusterAudioWorkerDisconnected")
            {lastError.clear();conflict=false;}
            failedAudioTracks.clear();
        }
        const bool online=!worker || std::any_of(links.begin(),links.end(),[&](const auto& p){return p.node==master && p.online;});
        if(worker && online && ((!pingOutstanding && now-lastPing>250000) || pingOutstanding && now-pingSent>2000000))
        {pingSent=now;++pingSerial;pingOutstanding=send(master,object({{"version",1},{"op","ping"},{"ping",id(pingSerial)},{"t0",id(pingSent)}}));lastPing=now;}
        const auto prepared=commands.engineTelemetry().prepared;
        if(prepared && !wasPrepared && initialized && (!worker || clock.ready))schedule();wasPrepared=prepared;
        if(!worker && initialized && sequence<UINT64_MAX)
        {
            if(playing && !recording && !commands.engineTelemetry().playing
                && commands.lastStopReason()==engine::TransportStopReason::outMarker
                && commands.clusterAudioEngine().transportTiming().appliedSequence==audioSequence)
            {
                anchorTick=commands.engineTelemetry().positionTicks;anchorUs=now;
                playing=false;stoppedAtOut=true;audioSequence=++sequence;
                broadcast();
            }
            if(autoStopAtOut!=commands.autoStopAtOut() && sequence<UINT64_MAX)
            {
                autoStopAtOut=commands.autoStopAtOut();++sequence;broadcast();
            }
        }
        if(worker && clock.ready && recording && recordOwner==node && localRecordRequest==recordRequest && !localRecordRequest.isEmpty())startLocalRecord();
        if(recording && recordOwner==node && captureObserved && !commands.midiRecordingStatus().recording && !commands.audioRecordingStatus().busy)
        {
            captureObserved=false;lastError="localCaptureEnded";conflict=true;
            if(worker)send(master,object({{"version",1},{"op","record-failed"},{"generation",generation},{"recordRequest",recordRequest}}));
            else if(sequence<UINT64_MAX){anchorTick=position(masterNow()+350000);anchorUs=nowUs()+350000;recording=false;playing=false;recordEnd=anchorUs;audioSequence=++sequence;schedule();broadcast();}
        }
        if(worker && initialized && clock.ready && online && !pending.empty() && now-pending.front().sent>500000)
        {if(send(master,pending.front().message))pending.front().sent=now;}
        if(!worker && initialized && now-lastBroadcast>250000)broadcast();
        if(stopCaptureAt && now>=stopCaptureAt)
        {if(commands.midiRecordingStatus().recording || commands.audioRecordingStatus().busy)local(Stop{});stopCaptureAt=0;}
        if(worker && initialized && clock.ready && online && playing && now>scheduledAt+500000 && !recording)
        {
            const auto t=commands.engineTelemetry();const auto timing=commands.clusterAudioEngine().transportTiming();
            if(t.prepared && timing.positionMicroseconds && timing.appliedSequence==scheduledSequence)
            {
                const auto p=musical();const auto expected=position(double(timing.positionMicroseconds)+clock.offset+latencyUs());
                deviationUs=(model::tickToSeconds(p,timing.positionTicks)-model::tickToSeconds(p,expected))*1000000.0;
                maxDeviationUs=std::max(maxDeviationUs,std::abs(deviationUs));
                if(std::abs(deviationUs)>10000)
                {
                    // Controlled phase correction through the same RT mailbox.
                    const auto at=now+100000;auto& audio=commands.clusterAudioEngine();audio.cancelScheduledTransport();
                    audio.scheduleTransport({0,audioSequence,at,position(double(at)+clock.offset+latencyUs()),playing,recording});scheduledAt=at;++corrections;resync=true;
                }
                else resync=false;
            }
        }
    }
    Json status() const
    {
        const auto online=!worker || std::any_of(links.begin(),links.end(),[&](const auto& p){return p.node==master && p.online;});
        bool confirmed=true;if(!worker)for(const auto& p:links)if(!p.online || !acknowledged.contains(p.node) || acknowledged.at(p.node)!=sequence)confirmed=false;
        const bool offline=std::any_of(links.begin(),links.end(),[](const auto& p){return !p.online;});
        const auto state=start?"pending":!engaged?"inactive":!online || offline?"offline":conflict?"conflict":!initialized || worker && !clock.ready || resync?"resynchronizing":!pending.empty() || !confirmed || masterNow()<double(anchorUs)?"pending":"synchronized";
        const auto timing=commands.clusterAudioEngine().transportTiming();
        return object({{"version",1},{"state",state},{"generation",generation},{"sequence",id(sequence)},{"display",timeDisplay},{"playing",playing},{"recording",recording},{"recordOwner",recordOwner},{"recordStart",id(recordStart)},{"recordEnd",id(recordEnd)},{"positionTicks",initialized?position(masterNow()):commands.engineTelemetry().positionTicks},{"pending",int(pending.size())+int(bool(start))},{"waitingForWorkerAudio",bool(start)},{"audioStart",start?audioStartDetails(*start,nowUs(),"pending"):lastAudioStart},{"error",lastError},{"clockSamples",id(clock.samples)},{"clockOffsetUs",clock.offset},{"rttUs",clock.rtt},{"maxRttUs",maxRttUs},{"clockDriftPpm",clock.driftPpm},{"clockUncertaintyUs",clock.rtt/2},{"deviationUs",deviationUs},{"maxDeviationUs",maxDeviationUs},{"corrections",id(corrections)},{"rejected",id(rejected)},{"duplicates",id(duplicates)},{"outputLatencyUs",latencyUs()},{"lateActions",id(timing.lateActions)},{"maxLatenessUs",timing.maxLatenessUs},{"appliedSequence",id(timing.appliedSequence)}});
    }
};
TransportSync::TransportSync(CommandService& c,juce::String n,bool w,std::filesystem::path p,Send s,RouteStatus route,ClockSource clock):impl_(std::make_unique<Impl>(c,std::move(n),w,std::move(p),std::move(s),std::move(route),std::move(clock))){}
TransportSync::~TransportSync()=default;
void TransportSync::peers(std::vector<Peer> p){impl_->peers(std::move(p));}
void TransportSync::receive(const juce::String& p,const Json& v){impl_->receive(p,v);}
void TransportSync::pump(){impl_->pump();}
Json TransportSync::status() const{return impl_->status();}
control::Result TransportSync::setTimeDisplay(int format){if(format<0 || format>2)return {control::Error::invalidPosition};return impl_->submit(object({{"op","display"},{"format",format}}));}
}
