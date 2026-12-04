#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/engine/AudioExport.h>
#include <opendaw/model/MidiPitch.h>
#include "SoundFontFixtures.h"
#include "WaveFixtures.h"
#include <juce_core/juce_core.h>
#include <algorithm>
#include <iomanip>
#include <fstream>
#include <iostream>
#include <thread>
using namespace opendaw;using namespace model;using namespace control;
namespace
{
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
ProjectState snapshot(CommandService& c){ProjectSaveSnapshot save;check(c.prepareProjectSave(save).ok(),"Capture project");return *save.project;}
void generate(const std::filesystem::path& root)
{
    check(!std::filesystem::exists(root/"cross.opendaw"),"Never overwrite an existing fixture");std::filesystem::create_directories(root);
    auto engine=std::make_unique<opendaw::engine::AudioEngine>();CommandService c(*engine);
    auto send=[&](const Command& command){const auto r=c.execute(command);if(!r.ok())throw std::runtime_error(errorMessage(r.error));return r.id;};
    std::vector<float> samples(96000);for(std::size_t i=0;i<samples.size();++i)samples[i]=.02f*float(std::sin(6.283185307179586*220*i/48000));fixtures::wave(root/"cross.wav",48000,1,samples);sfFixtures::write(root/"cross.sf2",sfFixtures::font(false,{}));
    const auto audio=send(AddTrack{TrackKind::audio,"Audio"});send(ImportWav{audio,root/"cross.wav",{1,1,0}});
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(c.snapshot().clipCount!=1&&std::chrono::steady_clock::now()<deadline){c.pollImports();std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(c.snapshot().clipCount==1,"Real asynchronous audio import committed");
    const auto midi=send(AddTrack{TrackKind::midi,"SoundFont"});const auto clip=send(AddMidiClip{midi,{1,1,0},3840});send(CreateNotes{clip,{{60,0,960,100,1},{69,1920,960,90,1}}});
    const auto group=send(AddTrack{TrackKind::submix,"Group"});send(MixerTransaction{{SetSubmixParent{audio,group},SetSubmixParent{midi,group},SetSubmixCollapsed{group,true},AddAutomationPoint{group,AutomationTarget::volume,0,.5},AddAutomationPoint{group,AutomationTarget::volume,3840,.25}}});
    auto project=snapshot(c);project.name="Cross-platform QA";const auto font=project.nextId++;project.soundFonts.push_back({font,"Generated QA",fixtures::utf8(root/"cross.sf2")});for(auto& track:project.tracks)if(track.id==midi)track.instrument={InstrumentKind::soundFont,font,0,0};
    check(writeProjectFile(root/"cross.opendaw",project,project.nextId).ok(),"Write Windows/Linux format-25 fixture");
    PluginSlot missing;missing.id=project.nextId++;missing.channel=group;missing.description={"cross:missing","Unavailable QA plugin","OpenDAW QA","C:/OpenDAW-QA-Missing/Unavailable.vst3","Fx",0,false,2,2};missing.classId="0123456789ABCDEF0123456789ABCDEF";missing.state={0,255,17,42};missing.stateCrc=pluginStateCrc(missing.state);project.plugins.push_back(missing);
    for(auto& track:project.tracks)if(track.id==group)track.effects.push_back({missing.id,missing.description.name,missing.description.key,false});
    check(writeProjectFile(root/"missing-plugin.opendaw",project,project.nextId).ok(),"Write opaque missing-plugin fixture");
}
void resolveFixtureAssets(ProjectState& p,const std::filesystem::path& root)
{
    // An explicit QA asset map; never rewrite the input project or guess paths
    // in user projects. Windows separators are deliberately present in input.
    for(auto& font:p.soundFonts){check(font.name=="Generated QA","Expected known fixture font");font.path=fixtures::utf8(root/"cross.sf2");}
    for(auto& track:p.tracks)for(auto& clip:track.audioClips)clip.sourcePath=fixtures::utf8(root/"cross.wav");
}
void verify(const std::filesystem::path& input,const std::filesystem::path& output,const std::filesystem::path& assets)
{
    std::filesystem::create_directories(output);ProjectState raw;check(readProjectFile(input,raw).ok(),"Read exact transferred project bytes");check(raw.tracks.size()==3&&raw.soundFonts.size()==1,"Track and SoundFont structure retained");
    check(writeProjectFile(output/"roundtrip.opendaw",raw,raw.nextId).ok(),"Write separate roundtrip copy");ProjectState restored;check(readProjectFile(output/"roundtrip.opendaw",restored).ok()&&restored==raw,"Exact logical project roundtrip including original paths");
    const auto group=std::find_if(raw.tracks.begin(),raw.tracks.end(),[](const auto& t){return t.kind==TrackKind::submix;});check(group!=raw.tracks.end()&&group->submixCollapsed&&group->automation[0].points.size()==2,"Submix collapse and automation retained");
    const auto midi=std::find_if(raw.tracks.begin(),raw.tracks.end(),[](const auto& t){return t.kind==TrackKind::midi;});check(midi!=raw.tracks.end()&&midi->clips.size()==1&&midi->clips[0].notes.size()==2&&midi->clips[0].notes[0].pitch==60&&midi->clips[0].notes[1].pitch==69,"Exact MIDI pitches retained");
    auto prepared=raw;resolveFixtureAssets(prepared,assets);engine::AudioExportOptions options;options.path=output/"cross.wav";const auto wav=engine::exportAudio(prepared,options,nullptr);check(wav.ok&&wav.frames==96000&&wav.peak>0,"Real transferred-project WAV render");options.path=output/"cross.flac";options.format=engine::AudioExportFormat::flac;const auto flac=engine::exportAudio(prepared,options,nullptr);check(flac.ok&&flac.frames==wav.frames&&flac.peak>0,"Real transferred-project FLAC render");
    ProjectState missing;check(readProjectFile(input.parent_path()/"missing-plugin.opendaw",missing).ok()&&missing.plugins.size()==1,"Missing Windows plugin metadata loads on both systems");const auto opaque=missing.plugins[0];resolveFixtureAssets(missing,assets);
    auto audio=std::make_unique<engine::AudioEngine>();CommandService c(*audio);check(c.installLoadedProject(input.parent_path()/"missing-plugin.opendaw",std::make_shared<ProjectState>(missing),c.snapshot().revision).ok(),"Install project with missing plugin as placeholder");check(audio->prepare(48000)&&audio->waitForGraph(c.snapshot().revision),"Missing plugin does not destroy audio graph");check(!audio->buildStatus()->warnings.empty()&&snapshot(c).plugins[0]==opaque,"Opaque state, class ID, routing and unavailable warning retained");
    std::ofstream report(output/"structure.json");report<<"{\"version\":\""<<OPENDAW_VERSION<<"\",\"projectFormat\":25,\"tracks\":3,\"midiNotes\":[60,69],\"middleC4\":\""<<midiNoteName(60,4)<<"\",\"middleC3\":\""<<midiNoteName(60,3)<<"\",\"submixGroups\":1,\"groupAutomationPoints\":2,\"logicalRoundtrip\":true,\"originalAssetPathsPreserved\":true,\"explicitQAAssetMap\":true,\"missingPluginStatePreserved\":true,\"frames\":"<<wav.frames<<",\"peak\":"<<std::setprecision(17)<<wav.peak<<"}\n";
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc>=3,"Mode and own fixture directory required");const std::string mode=argv[1];const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]));
        if(mode=="generate")generate(root);
        else if(mode=="verify"){check(argc==5,"verify input output assets");verify(root,std::filesystem::absolute(std::filesystem::u8path(argv[3])),std::filesystem::absolute(std::filesystem::u8path(argv[4])));}
        else if(mode=="self"){const auto own=root/juce::Uuid().toString().toStdString();generate(own);verify(own/"cross.opendaw",own/"render",own);}
        else throw std::runtime_error("Unknown mode");std::cout<<"PASS cross-platform project "<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){std::cerr<<"FAIL cross-platform project: "<<e.what()<<'\n';return 1;}
}
