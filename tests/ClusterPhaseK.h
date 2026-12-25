#pragma once

#include <opendaw/control/CommandService.h>
#include <opendaw/plugins/Vst3Host.h>
#include "SoundFontFixtures.h"
#include "WaveFixtures.h"
#include <array>
#include <cmath>

namespace phaseK
{
using namespace opendaw;
using namespace opendaw::bridge;
using namespace opendaw::control;

inline void check(bool valid,const char* message)
{
    if(!valid)throw std::runtime_error(message);
}

inline model::ObjectId command(CommandService& service,const Command& request)
{
    const auto result=service.execute(request);
    if(!result.ok())throw std::runtime_error(errorMessage(result.error));
    return result.id;
}

inline Json controls(CommandService& service)
{
    const auto& d=service.dspTelemetry(true);
    const auto transport=service.engineTelemetry();
    return object({{"requested",int(d.pool.status.requestedMode)},{"active",int(d.pool.status.appliedMode)},
        {"workers",int(d.pool.status.effectiveWorkers)},{"parallel",int(d.pool.peakParallelism)},
        {"tasks",id(d.tasks)},{"overlaps",id(d.parallelStarts)},{"deadline",id(d.workerMisses)},
        {"discarded",id(d.discardedFrames)},{"muted",id(d.mutedFrames)},{"callback_p95_us",id(d.p95Us)},
        {"callback_p99_us",id(d.p99Us)},{"callback_budget_us",d.budgetUs},{"callback_misses",id(d.callbackMisses)},
        {"samples",int(d.sampleCount)},{"callback_lost",id(d.missingSamples)},
        {"xruns",d.driverDropouts?Json(id(*d.driverDropouts)):Json()},
        {"tick",transport.positionTicks},{"playing",transport.playing},{"render_fault",int(transport.fault)}});
}

inline Json seed(CommandService& service,const std::filesystem::path& output,const Json& request,bool master)
{
    const int count=int(request["tracks"]);
    const int bars=request.hasProperty("bars")?int(request["bars"]):64;
    const bool score=bool(request["score"]);
    check(count>0 && count<=128 && bars>=4 && bars<=36000,"Phase K QA project bounds");
    const auto end=model::Tick(bars)*3840;
    const auto song=service.clusterProject();
    model::ObjectId parent{};
    if(!master)for(const auto& track:song->tracks)
        if(track.clusterMaster.worker && !track.clusterMaster.id.empty()){parent=track.id;break;}
    check(master || parent!=0,"Explicitly accepted worker bus required");
    constexpr std::array drums{"Kick","Drums","Sub Bass","Analog Bass","SuperSaw L","SuperSaw R","Wavetable Lead","FM Lead","Riser"};
    constexpr std::array textures{"Native Sampler","SoundFont Pulse","Dexed Lead","Atmosphere","SoundFont Pad","Texture","Effects Return"};
    constexpr std::array lanes{"Drum Bus","Bass Bus","Synth Bus","Atmosphere Bus","FX Bus"};
    if(master)
    {
        command(service,SetTempo{132});
        if(score)
        {
            model::SongMetadata tags;
            tags.title="OpenDAW - Windows Linux Multicore Cluster Test";
            tags.genre="EDM / Trance";
            tags.comment="Original Phase K QA arrangement in F# minor. 132 BPM, 4/4.";
            command(service,SetSongMetadata{std::move(tags)});
        }
        command(service,SetLoopRegion{0,end});
        command(service,SetLoopEnabled{bool(request["loop"])});
        command(service,AddMarker{0,"IN"});
        command(service,AddMarker{end,"OUT"});
        command(service,SetAutoStopAtOut{!bool(request["loop"])});
    }
    const auto wantFonts=std::min(count,score?5:12);
    const auto fontPath=output/"phase-k-qa.sf2";
    if(!std::filesystem::exists(fontPath))sfFixtures::write(fontPath,sfFixtures::font(false,{}));
    const auto font=command(service,SessionTransaction{{LoadSoundFont{fontPath,"Phase K QA SF2"}}});
    const auto sample=output/"phase-k-qa-impulse.wav";
    if(!std::filesystem::exists(sample))
    {
        std::vector<float> signal(48000);
        for(std::size_t n=0;n<signal.size();++n)
        {
            const auto time=double(n)/48000.0;
            signal[n]=static_cast<float>(.20*std::exp(-13*time)*std::sin(6.28318530718*(54*time+1.4*(1-std::exp(-24*time)))));
        }
        signal[0]=.42f;
        fixtures::wave(sample,48000,1,signal);
    }
    std::array<model::ObjectId,lanes.size()> buses{};
    if(score)for(std::size_t index=0;index<buses.size();++index)
        buses[index]=command(service,AddTrack{model::TrackKind::submix,lanes[index],parent});
    auto ids=array();
    for(int index=0;index<count;++index)
    {
        const auto lane=(index<2?0:index<4?1:index<7?2:index<8?3:4);
        std::string label="DSP "+std::to_string(index+1);
        if(score)
        {
            if(request["host"].toString()=="windows" && static_cast<std::size_t>(index)<drums.size())label=drums[index];
            if(request["host"].toString()=="linux" && static_cast<std::size_t>(index)<textures.size())label=textures[index];
        }
        const bool audioTrack=index>=wantFonts && !score && bars<=64;
        const auto track=command(service,AddTrack{audioTrack?model::TrackKind::audio:model::TrackKind::midi,
                                                 label,score?buses[lane]:parent});
        ids.append(id(track));
        command(service,SetTrackMixerParameter{track,model::MixerParameter::volume,std::min(.12,1.3/count)});
        if(audioTrack)
        {
            model::AudioClip clip;
            clip.name="Phase K impulse";
            clip.sourcePath=fixtures::utf8(sample);
            clip.sourceFrames=48000;
            clip.sourceSampleRate=48000;
            clip.sourceChannels=1;
            clip.lengthTicks=*model::audioDurationTicks(*service.clusterProject(),{},48000,48000);
            command(service,AttachAudioClip{track,std::move(clip)});
            continue;
        }
        const auto clip=command(service,AddMidiClip{track,{},end,"Phase K musical sequence"});
        if(index<wantFonts)
            command(service,SessionTransaction{{AssignInstrument{track,{model::InstrumentKind::soundFont,font,0,0}}}});
        else if(score && (index<2 || request["host"].toString()=="linux"))
        {
            model::InstrumentState source;
            source.kind=model::InstrumentKind::sampler;
            source.sampler.path=fixtures::utf8(sample);
            source.sampler.frames=48000;
            source.sampler.loopEnd=48000;
            source.sampler.sampleRate=48000;
            source.sampler.channels=1;
            source.sampler.gain=.4;
            source.sampler.loadSerial=1;
            command(service,SessionTransaction{{AssignInstrument{track,source}}});
        }
        std::vector<model::NoteData> notes;
        if(!score)
        {
            const auto pitch=48+index%12;
            // Keep the worker's own instrument graph active even across lengthy linear runs.
            for(model::Tick t=0;t<end;t+=38400)
                notes.push_back({pitch,t,std::min<model::Tick>(end-t,38000),76,1});
        }
        else
        {
            constexpr std::array progression{42,38,45,40};
            constexpr std::array melody{66,69,73,71,69,64,61,64};
            for(int bar=0;bar<bars;++bar)
            {
                const auto t=model::Tick(bar)*3840;
                const auto root=progression[static_cast<std::size_t>(bar/4)%progression.size()];
                if(index<2)
                {
                    for(int beat=0;beat<4;++beat)notes.push_back({48+index*6,t+beat*960+(index==1?480:0),165,90-index*8,1});
                }
                else if(index<4)
                {
                    for(int step=0;step<4;++step)notes.push_back({root+(index==3?12:0),t+step*960+480,365,82,1});
                }
                else if(index<7)
                {
                    for(int step=0;step<8;++step)
                        notes.push_back({melody[static_cast<std::size_t>(step+index+bar/4)%melody.size()]+(index==6?12:0),
                                         t+step*480,step%2?142:225,67+step%3*8,1});
                }
                else
                    notes.push_back({root+24+(bar%4==3?7:0),t,2860,64,1});
            }
        }
        command(service,CreateNotes{clip,std::move(notes)});
    }
    return object({{"signal_tracks",count},{"track_ids",ids},{"ticks",id(end)},{"bpm",132}});
}
}
