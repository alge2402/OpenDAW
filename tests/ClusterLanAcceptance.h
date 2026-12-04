#pragma once
#include <opendaw/control/ProjectFile.h>
#include <opendaw/model/Diagnostics.h>
#include "SoundFontFixtures.h"

// Explicit LAN acceptance only: reuse an existing local identity/configuration.
// No trust edits, fabricated peer status or default CTest network activation.
inline bool runClusterExistingAcceptance(const juce::StringArray& args)
{
    using namespace opendaw;using namespace bridge;using namespace control;using namespace model;
    const auto at=args.indexOf("--cluster-test");
    if(args.size()<at+4)throw std::runtime_error("lan_existing requires QA root and existing settings directory");
    const auto root=std::filesystem::absolute(std::filesystem::u8path(args[at+2].unquoted().toStdString()))/juce::Uuid().toString().toStdString();
    const auto settings=std::filesystem::absolute(std::filesystem::u8path(args[at+3].unquoted().toStdString()));
    if(!std::filesystem::is_regular_file(settings/"cluster-node-id")||!std::filesystem::is_regular_file(settings/"cluster-c1"/"configuration.json"))throw std::runtime_error("Existing local paired identity required");
    std::filesystem::create_directories(root);
    auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    auto write=[&](const char* name,const Json& data){juce::File file(juce::String::fromUTF8((root/name).string().c_str()));check(file.replaceWithText(encode(data)),"Write acceptance evidence");};
    auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio,root/"instruments",root/"samplers");
    Bridge bridge(commands,settings/"cluster-node-id");auto& service=bridge.clusterService();
    auto connected=[&]{const auto status=service.status();const auto nodes=status["nodes"];return bool(status["listening"])&&nodes.isArray()&&nodes.size()==1&&bool(nodes[0]["online"])&&nodes[0]["handshake"].toString()=="mutual_tls_and_registration_ok";};
    auto until=[&](auto condition,const char* reason,int seconds=30){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);while(std::chrono::steady_clock::now()<end){juce::MessageManager::getInstance()->runDispatchLoopUntil(10);if(condition())return;}write("failed-cluster.json",service.status());throw std::runtime_error(reason);};
    until(connected,"Existing real LAN worker authenticates",60);write("connected.json",service.status());write("public-controller-card.json",service.pairingCard());
    auto send=[&](const Command& command){const auto result=commands.execute(command);if(!result.ok())throw std::runtime_error(errorMessage(result.error));return result.id;};
    std::vector<float> pcm(48000*4);for(std::size_t i=0;i<pcm.size();++i)pcm[i]=.003f*float(std::sin(double(i)*6.283185307179586*220/48000));
    fixtures::wave(root/"source.wav",48000,1,pcm);sfFixtures::write(root/"source.sf2",sfFixtures::font(false,{}));
    const auto wave=send(AddTrack{TrackKind::audio,"C1 audio fixture"});send(ImportWav{wave,root/"source.wav",{1,1,0}});
    until([&]{commands.pollImports();return commands.snapshot().clipCount==1;},"Asynchronous WAV import commits before saving the QA fixture");
    const auto midi=send(AddTrack{TrackKind::midi,"C1 SoundFont MIDI fixture"});const auto clip=send(AddMidiClip{midi,{1,1,0},7680});send(CreateNotes{clip,{{60,0,7680,100,1}}});
    const auto group=send(AddTrack{TrackKind::submix,"C1 submix fixture"});send(MixerTransaction{{SetSubmixParent{wave,group},SetSubmixParent{midi,group}}});send(SetTrackMixerParameter{group,MixerParameter::volume,.5});
    ProjectSaveSnapshot save;check(commands.prepareProjectSave(save).ok(),"Capture QA-only project");auto project=*save.project;const auto font=project.nextId++;project.soundFonts.push_back({font,"Generated QA font",fixtures::utf8(root/"source.sf2")});
    for(auto& track:project.tracks)if(track.id==midi)track.instrument={InstrumentKind::soundFont,font,0,0};
    check(writeProjectFile(root/"acceptance.opendaw",project,project.nextId).ok(),"Write new QA project");send(LoadProject{root/"acceptance.opendaw"});send(SetLoopRegion{0,7680});send(SetLoopEnabled{true});
    devices::JuceAudioService device(*audio);commands.setDeviceController(&device);
    struct Detach{CommandService& commands;~Detach(){commands.setDeviceController(nullptr);}} detach{commands};
    check(device.request(engine::DeviceAction::start),"Start actual OS audio backend");until([&]{const auto s=device.state();return s&&(s->phase==engine::DevicePhase::running||s->phase==engine::DevicePhase::failed);},"Audio device settles");
    const auto state=device.state();check(state&&state->phase==engine::DevicePhase::running,"Actual audio output device must run");
    auto evidence=object({{"backend",juce::String(state->config.backend)},{"device",juce::String(state->config.outputDevice)},{"sampleRate",state->config.sampleRate},{"bufferSize",state->config.bufferSize},{"humanListening",false},{"sameProcessClusterAndAudio",true}});
    auto rows=array();const auto violations=diagnostics::realtimeViolations();
    auto startPhase=[&]{send(Stop{});const auto revision=commands.snapshot().revision;until([&]{return audio->telemetry().activeRevision==revision&&!audio->buildStatus()->building;},"Real device callback adopts the requested QA graph");send(Seek{0});send(Play{});};
    auto observe=[&](const char* phase,int milliseconds){const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);float maximum{};while(std::chrono::steady_clock::now()<end){juce::MessageManager::getInstance()->runDispatchLoopUntil(20);check(connected(),"LAN stays authenticated during actual device playback");const auto t=audio->telemetry();check(t.fault==engine::RenderFault::none,"No audio render fault");maximum=std::max(maximum,std::max(t.peakLeft,t.peakRight));rows.append(object({{"phase",phase},{"utcMs",id(std::uint64_t(juce::Time::getCurrentTime().toMilliseconds()))},{"masterPeak",double(std::max(t.peakLeft,t.peakRight))},{"activeRevision",id(t.activeRevision)},{"cluster",service.status()}}));}write("trace.json",rows);if(maximum<=0.00001f)throw std::runtime_error(std::string("Actual playback master PCM is zero: ")+phase);return maximum;};
    send(SetTrackMixerParameter{wave,MixerParameter::mute,1});startPhase();const auto sfPeak=observe("soundfont_midi",2200);
    std::array<engine::MidiRecord,2048> midiEvents{};const auto midiCount=audio->drainMidi(midiEvents);check(midiCount>0,"Real MIDI playback events observed");
    send(SetTrackMixerParameter{wave,MixerParameter::mute,0});send(SetTrackMixerParameter{midi,MixerParameter::mute,1});startPhase();const auto wavePeak=observe("audio_track",2200);
    send(SetTrackMixerParameter{midi,MixerParameter::mute,0});startPhase();const auto mixPeak=observe("submix_master",2200);
    float groupPeak{};for(std::size_t i=0;i<audio->mixerChannelCount();++i){engine::MixerChannelState channel;if(audio->mixerChannel(i,channel)&&channel.id==group)groupPeak=std::max(channel.meter.peak[0],channel.meter.peak[1]);}check(groupPeak>0,"Submix meter measures actual routed PCM");
    auto exports=array();for(const auto format:{engine::AudioExportFormat::wave,engine::AudioExportFormat::flac}){engine::AudioExportOptions options;options.format=format;options.path=root/(format==engine::AudioExportFormat::wave?"master.wav":"master.flac");check(commands.startAudioExport(options).ok(),"Start export worker alongside audio and LAN");until([&]{return !commands.audioExportStatus().running;},"Export completes",60);const auto result=commands.audioExportStatus().result;check(result.ok&&result.frames>0&&result.peak>0,"Actual export has nonzero PCM");check(connected(),"Cluster authenticated after concurrent export");exports.append(object({{"format",format==engine::AudioExportFormat::wave?"wav":"flac"},{"frames",id(result.frames)},{"peak",result.peak}}));}
    check(diagnostics::realtimeViolations()==violations,"No real-time forbidden-operation violations");send(Stop{});check(device.request(engine::DeviceAction::stop),"Stop QA audio device");until([&]{return device.state()->phase==engine::DevicePhase::closed;},"Audio device closes");
    auto* result=evidence.getDynamicObject();result->setProperty("soundFontPeak",double(sfPeak));result->setProperty("audioTrackPeak",double(wavePeak));result->setProperty("masterPeak",double(mixPeak));result->setProperty("submixPeak",double(groupPeak));result->setProperty("midiEvents",int(midiCount));result->setProperty("exports",exports);result->setProperty("passed",true);result->setProperty("realtimeViolations",id(diagnostics::realtimeViolations()-violations));
    write("audio.json",evidence);write("trace.json",rows);write("final-cluster.json",service.status());std::cout<<"PASS existing LAN + actual audio acceptance "<<root.string()<<'\n';return true;
}
