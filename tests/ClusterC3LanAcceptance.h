#pragma once
#include <opendaw/bridge/Bridge.h>
#include <opendaw/bridge/ClusterAudio.h>
#include <opendaw/control/ProjectFile.h>
#include "WaveFixtures.h"
#include "SoundFontFixtures.h"
#include <fstream>
#include <iostream>
#include <thread>
#include <cmath>
using namespace opendaw;using namespace bridge;using namespace bridge::cluster;
namespace opendaw::c3acceptance
{
inline void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline void write(const std::filesystem::path& p,const Json& data){std::ofstream f(p);f<<encode(data);require(bool(f),"Write LAN evidence");}
template<class F>void until(F f,const char* why,int seconds=30){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);while(std::chrono::steady_clock::now()<end){if(f())return;std::this_thread::sleep_for(std::chrono::milliseconds(10));}throw std::runtime_error(why);}
}
namespace opendaw::c3acceptance
{
// Explicit local acceptance executable. It has no loopback-policy override and
// is not installed in production candidates. Plans contain only public trust
// and local paths. Identity keys remain in the selected machine-local profile.
inline int run(const std::filesystem::path& planPath,const std::function<void()>& pump)
{
    std::filesystem::path output;bool ownsOutput{};
    try
    {
        Json plan;require(decode(juce::File(juce::String(fixtures::utf8(planPath))).loadFileAsString(),plan),"Decode LAN plan");
        output=std::filesystem::u8path(plan["output"].toString().toStdString());require(output.is_absolute()&&!std::filesystem::exists(output),"New isolated output directory required");std::filesystem::create_directories(output);ownsOutput=true;
        const auto profile=std::filesystem::u8path(plan["profile"].toString().toStdString());require(profile.is_absolute()&&std::filesystem::exists(profile/"cluster-node-id"),"Existing local identity profile required");
        engine::AudioEngine audio;control::CommandService commands(audio,output/"instruments",output/"samplers");Bridge bridge(commands,profile/"cluster-node-id");
        auto settings=bridge.clusterHostSettings();const bool master=plan["role"].toString()=="master";require(master||plan["role"].toString()=="worker","Explicit master/worker role");settings.role=master?HostRole::master:HostRole::worker;
        require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Locally authorized acceptance role");auto& service=bridge.clusterService();
        until([&]{return bool(service.status()["initialized"])||service.status()["lastError"].toString().isNotEmpty();},"Identity initializes");require(service.status()["lastError"].toString().isEmpty(),"Node identity exclusively owned");
        write(output/"public-card.json",service.pairingCard());
        Configuration configuration;require(parseConfiguration(plan["configuration"],configuration),"Parse bounded existing C1 configuration");configuration.enabled=true;
        require(validateConfiguration(configuration,master?Role::controller:Role::worker,lanInterfaces()).isEmpty(),"Physical direct LAN and explicit allowlist");require(service.configure(configuration),"Configure selected existing service");
        auto trace=array();std::uint64_t firstHeartbeat{},lastHeartbeat{};bool authenticated{},submitted{};std::vector<juce::String> jobs;const auto start=std::chrono::steady_clock::now();
        const int duration=int(plan["durationSeconds"]);require(duration>=10&&duration<=600,"Bounded acceptance duration");
        for(;;)
        {
            const auto status=bridge.clusterStatus();const auto nodes=status["nodes"];bool online=false;
            if(nodes.isArray()&&nodes.size()){const auto peer=nodes[0];online=bool(peer["online"])&&peer["handshake"].toString()=="mutual_tls_and_registration_ok"&&peer["authenticatedNodeId"].toString()==configuration.peers[0].id;if(online){authenticated=true;std::uint64_t beat{};unsignedId(peer["lastHeartbeatUtcMs"],beat);if(!firstHeartbeat)firstHeartbeat=beat;lastHeartbeat=beat;}}
            trace.append(object({{"utcMs",id(std::uint64_t(juce::Time::getCurrentTime().toMilliseconds()))},{"network",status},{"offline",bridge.clusterJobsStatus()}}));write(output/"latest.json",trace[trace.size()-1]);
            if(master&&online&&!submitted)
            {
                const auto workers=bridge.clusterJobsStatus()["workers"];if(workers.isArray()&&workers.size()&&workers[0]["capabilities"]["engineRevision"].toString()==jobEngineRevision())
                {
                    const auto peer=configuration.peers[0].id;std::vector<float> samples(48000*2*2);for(std::size_t i=0;i<samples.size();++i)samples[i]=float(.1*std::sin(double(i/2)*6.283185307179586*997/48000));const auto input=output/"signal.wav";fixtures::wave(input,48000,2,samples);
                    for(int n=0;n<2;++n){JobRequest request;request.type="analysis";request.worker=peer;request.inputs={input};request.parameters=object({{"pitch",false}});jobs.push_back(bridge.clusterJobs().submit(std::move(request)));}
                    const auto font=output/"fixture.sf2";sfFixtures::write(font,sfFixtures::font(false,{}));model::ProjectState project;project.name="C3 isolated SoundFont LAN fixture";project.nextId=100;project.soundFonts.push_back({1,"Fixture",fixtures::utf8(font)});model::Track track;track.id=2;track.name="Piano";track.instrument.kind=model::InstrumentKind::soundFont;track.instrument.soundFontId=1;model::MidiClip clip;clip.id=3;clip.lengthTicks=1920;model::MidiNote note;note.id=4;note.pitch=60;note.startTick=0;note.lengthTicks=1600;note.velocity=90;clip.notes.push_back(note);track.clips.push_back(clip);project.tracks.push_back(track);const auto path=output/"fixture.opendaw";require(control::writeProjectFile(path,project,100).ok(),"Write isolated render project");
                    for(const auto* format:{"WAV","FLAC"}){auto options=object({{"format",format},{"encoding",juce::String(format)=="WAV"?"float32":"pcm24"},{"sampleRate",48000},{"channels",2},{"region",false},{"tailSeconds",0.0}});jobs.push_back(bridge.clusterJobs().submit(renderJobRequest(path,peer,options)));}
                    for(const auto& id:jobs)require(id.isNotEmpty(),"Remote C2 jobs accepted by integrated master");submitted=true;
                }
            }
            if(std::chrono::steady_clock::now()-start>=std::chrono::seconds(duration))break;
            const auto next=std::chrono::steady_clock::now()+std::chrono::seconds(1);while(std::chrono::steady_clock::now()<next){pump();std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        }
        write(output/"trace.json",trace);auto results=array();bool complete=true;for(const auto& id:jobs){const auto row=bridge.clusterJobs().get(id);results.append(row);complete=complete&&row["state"].toString()=="Completed"&&!bool(row["local"])&&row["workerId"].toString()==configuration.peers[0].id&&row["controllerId"].toString()==bridge.localNodeId();}write(output/"jobs.json",results);require(complete,"Real remote analysis/WAV/FLAC jobs must complete on the authenticated worker, without local fallback");
        require(authenticated&&lastHeartbeat>firstHeartbeat,"Real TLS registration and advancing heartbeat required");
        if(duration>=60)require(lastHeartbeat-firstHeartbeat>=45000,"At least 45 seconds of real advancing heartbeats required; initial TLS/jobs alone do not prove a sustained background connection");
        if(master)require(submitted&&jobs.size()==4,"All C2 job types submitted");
        int completedWorkerJobs{};const auto workerRows=bridge.clusterJobsStatus()["jobs"];if(!master&&workerRows.isArray())for(const auto& row:*workerRows.getArray())if(row["state"].toString()=="Completed")++completedWorkerJobs;
        write(output/"accepted.json",object({{"accepted",true},{"role",plan["role"]},{"nodeId",bridge.localNodeId()},{"firstHeartbeatUtcMs",id(firstHeartbeat)},{"lastHeartbeatUtcMs",id(lastHeartbeat)},{"engineRevision",jobEngineRevision()},{"remoteJobs",int(jobs.size())},{"completedWorkerJobs",completedWorkerJobs},{"integratedWorker",!master}}));bridge.shutdown();return 0;
    }
    catch(const std::exception& e){if(ownsOutput)write(output/"failure.json",object({{"accepted",false},{"error",juce::String(e.what())}}));std::cerr<<e.what()<<'\n';return 1;}
}

}
