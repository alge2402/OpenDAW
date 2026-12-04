#pragma once
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <fstream>
#include <algorithm>

namespace opendaw
{
// Explicit opt-in hardware check, excluded from the device-independent CTest suite.
class AudioProbe final : private juce::Timer
{
public:
    AudioProbe(control::CommandService& commands,std::function<void(bool)> done):commands_(commands),done_(std::move(done))
    {
        const auto track=commands_.execute(control::AddTrack{model::TrackKind::midi,"Device probe"}).id;
        const auto clip=commands_.execute(control::AddMidiClip{track,{1,1,0},15360}).id;
        (void)commands_.execute(control::CreateNotes{clip,{{69,0,9600,100,1}}});
        (void)commands_.execute(control::SetMasterParameter{model::MasterParameter::volume,0.1});
        (void)commands_.execute(control::StartAudioEngine{});
        startTimer(50);
    }
private:
    void finish(bool ok,const std::string& error)
    {
        const auto finalTelemetry=commands_.engineTelemetry();const auto finalDevice=commands_.deviceState();
        stopTimer();(void)commands_.execute(control::Stop{});
        auto dir=juce::File::getCurrentWorkingDirectory().getChildFile("out/qa/0.7.1");dir.createDirectory();
        const auto utf8=dir.getChildFile("device-probe.txt").getFullPathName().toStdString();
        std::ofstream report(std::filesystem::u8path(utf8));
        report<<"success="<<ok<<"\nbackend="<<config_.backend<<"\ndevice="<<config_.outputDevice<<"\nsample_rate="<<config_.sampleRate
              <<"\nbuffer="<<config_.bufferSize<<"\npeak="<<peak_<<"\nticks="<<ticks_
              <<"\nreconfigured="<<reconfigured_<<"\ninvalid_device_error_handled="<<errorHandled_<<"\nrecovered="<<recovered_
              <<"\nstage="<<stage_<<"\nfinal_prepared="<<finalTelemetry.prepared<<"\nfinal_playing="<<finalTelemetry.playing
              <<"\nfinal_ticks="<<finalTelemetry.positionTicks<<"\nfinal_sample_rate="<<finalTelemetry.sampleRate
              <<"\nfinal_render_fault="<<static_cast<int>(finalTelemetry.fault)<<"\nfinal_active_revision="<<finalTelemetry.activeRevision
              <<"\nfinal_device_phase="<<(finalDevice?static_cast<int>(finalDevice->phase):-1)
              <<"\nfinal_request_id="<<(finalDevice?finalDevice->requestId:0)<<"\nack_request_id="<<ack_
              <<"\nelapsed_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started_).count()
              <<"\nerror="<<error<<'\n';
        done_(ok);
    }
    void timerCallback() override
    {
        const auto device=commands_.deviceState();const auto telemetry=commands_.engineTelemetry();
        peak_=std::max(peak_,telemetry.peakLeft);ticks_=std::max(ticks_,telemetry.positionTicks);
        // Includes several synchronous driver opens/scans on the message thread.
        if(std::chrono::steady_clock::now()-started_>std::chrono::seconds(30)){finish(false,"Device probe timeout");return;}
        if(device && device->phase==engine::DevicePhase::failed && stage_!=5 && !(stage_==6 && device->requestId==ack_)){finish(false,device->error);return;}
        if(stage_==0 && device && device->phase==engine::DevicePhase::running)
        {
            config_=device->config;const auto graph=commands_.audioBuildStatus();
            if(graph->revision==commands_.snapshot().revision && !graph->building && graph->error.empty())
            {(void)commands_.execute(control::Play{});stage_=1;}
        }
        if(stage_==1 && ticks_>=1920 && peak_>0)
        {
            auto config=config_;
            for(const auto& description:device->devices)if(description.backend==config.backend && description.name==config.outputDevice)
            {
                if(std::find(description.sampleRates.begin(),description.sampleRates.end(),44100)!=description.sampleRates.end())config.sampleRate=44100;
                if(!description.bufferSizes.empty())config.bufferSize=description.bufferSizes.front();
            }
            ack_=device->requestId;(void)commands_.execute(control::ConfigureAudioDevice{config});stage_=2;
        }
        if(stage_==2 && device && device->requestId>ack_ && device->phase==engine::DevicePhase::running && telemetry.prepared)
        {
            config_=device->config;reconfigured_=true;(void)commands_.execute(control::Seek{0});(void)commands_.execute(control::Play{});
            resumed_=std::chrono::steady_clock::now();stage_=3;
        }
        if(stage_==3 && std::chrono::steady_clock::now()-resumed_>std::chrono::milliseconds(600) && telemetry.positionTicks>=960 && telemetry.peakLeft>0)
        {(void)commands_.execute(control::StopAudioEngine{});stage_=4;}
        if(stage_==4 && device && device->phase==engine::DevicePhase::closed && !telemetry.prepared && !telemetry.playing)
        {ack_=device->requestId;(void)commands_.execute(control::ConfigureAudioDevice{{"OpenDAW-nonexistent-backend","Missing",48000,256,0}});stage_=5;}
        if(stage_==5 && device && device->requestId>ack_ && device->phase==engine::DevicePhase::failed)
        {errorHandled_=!device->error.empty();ack_=device->requestId;(void)commands_.execute(control::StartAudioEngine{});stage_=6;}
        if(stage_==6 && device && device->requestId>ack_ && device->phase==engine::DevicePhase::running)
        {recovered_=true;(void)commands_.execute(control::StopAudioEngine{});stage_=7;}
        if(stage_==7 && device && device->phase==engine::DevicePhase::closed && !telemetry.prepared && !telemetry.playing)finish(reconfigured_ && errorHandled_ && recovered_,{});
    }
    control::CommandService& commands_;
    std::function<void(bool)> done_;
    std::chrono::steady_clock::time_point started_=std::chrono::steady_clock::now();
    engine::DeviceConfig config_;
    float peak_{};double ticks_{};int stage_{};
    std::uint64_t ack_{};
    bool reconfigured_{},errorHandled_{},recovered_{};
    std::chrono::steady_clock::time_point resumed_{};
};
}
