#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include "SoundFontFixtures.h"
#include <iostream>
#include <algorithm>
#include <stdexcept>
#include <cmath>
using namespace opendaw;using namespace control;using namespace model;
void check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
void freeSoundFontSelection(const std::filesystem::path& dir,const std::filesystem::path& source)
{
    auto audio=std::make_unique<engine::AudioEngine>();
    CommandService api(*audio);
    auto edit=[&](SessionEdit e){return api.execute(SessionTransaction{{std::move(e)}});};
    const auto first=api.execute(AddTrack{TrackKind::midi,"First bank"}).id;
    const auto second=api.execute(AddTrack{TrackKind::midi,"Second bank"}).id;
    const auto sf2=edit(LoadSoundFont{dir/"generated.sf2","User SF2"}).id;
    const auto sf3=edit(LoadSoundFont{dir/"generated.sf3","User SF3"}).id;
    check(sf2 && sf3 && sf2!=sf3,"Independent freely chosen SF2/SF3 libraries");
    check(api.execute(SessionTransaction{{AssignInstrument{first,{InstrumentKind::soundFont,sf2,1,5}},AssignInstrument{second,{InstrumentKind::soundFont,sf3,0,0}}}}).ok(),"Two simultaneous instrument assignments");
    const auto group=api.execute(PatternTransaction{{CreateGroup{"User sounds"}}}).id;
    check(api.execute(PatternTransaction{{AddSoundSlot{group,first,"First sound",60,1}}}).ok(),"Sound-slot references assigned instrument track");
    for(const auto track:{first,second})
    {
        const auto clip=api.execute(AddMidiClip{track,{1,1,0},960,"Audible bank"}).id;
        check(clip && api.execute(CreateNotes{clip,{{60,0,960,100,1}}}).ok(),"Audible notes for both banks");
    }
    check(audio->prepare(48000),"Prepare multiple-bank offline engine");
    auto capture=[&]
    {
        check(audio->waitForGraph(api.snapshot().revision),"Prepare current multi-bank graph");
        check(api.execute(Seek{0}).ok() && api.execute(Play{}).ok(),"Restart for linear mixing comparison");
        std::array<float,2048> left{},right{};audio->render(left.data(),right.data(),static_cast<int>(left.size()));
        check(api.execute(Stop{}).ok(),"Stop offline render");float l{},r{};audio->render(&l,&r,1);
        return left;
    };
    const auto both=capture();
    check(api.execute(SetTrackMixerParameter{second,MixerParameter::mute,1}).ok(),"Mute second bank");const auto onlyFirst=capture();
    check(api.execute(SetTrackMixerParameter{second,MixerParameter::mute,0}).ok() && api.execute(SetTrackMixerParameter{first,MixerParameter::mute,1}).ok(),"Audition second bank alone");const auto onlySecond=capture();
    bool firstAudible=false,secondAudible=false;
    for(std::size_t i=0;i<both.size();++i)
    {
        firstAudible|=std::abs(onlyFirst[i])>0.001f;secondAudible|=std::abs(onlySecond[i])>0.001f;
        check(std::abs(both[i]-onlyFirst[i]-onlySecond[i])<1e-6f,"Actual SF2/SF3 output sums through shared mixer");
    }
    check(firstAudible && secondAudible,"Both freely selected banks produce real audio");
    const auto originalPath=api.soundFonts().items[0].path;
    const auto selected=api.tracks().items[0].instrument;
    const auto revision=api.snapshot().revision;
    check(edit(RelinkSoundFont{sf2,dir/"not-installed.sf2"}).error==Error::ioFailure && api.snapshot().revision==revision,"Missing replacement leaves model unchanged");
    check(edit(RelinkSoundFont{999,dir/"generated.sf3"}).error==Error::fontNotFound,"Relink validates stable font ID");
    check(api.execute(SessionTransaction{{RelinkSoundFont{sf2,dir/"generated.sf3"},AssignInstrument{999,selected}}}).error==Error::trackNotFound && api.soundFonts().items[0].path==originalPath,"Failed multi-edit rolls back file replacement");
    check(api.execute(SessionTransaction{{RelinkSoundFont{sf2,dir/"generated.sf3"}}},revision-1).error==Error::staleRevision,"Relink respects revision fence");
    check(edit(RelinkSoundFont{sf2,dir/"generated.sf3"}).id==sf2 && api.tracks().items[0].instrument==selected && api.soundSlots(group).items[0].trackId==first,"Replacement preserves font ID, preset and sound-slot routing");
    const auto replacedPath=api.soundFonts().items[0].path;check(replacedPath!=originalPath,"Replacement uses user-selected file");
    check(api.execute(Undo{}).ok() && api.soundFonts().items[0].path==originalPath,"Undo replacement");
    check(api.execute(Redo{}).ok() && api.soundFonts().items[0].path==replacedPath,"Redo replacement");
    check(audio->waitForGraph(api.snapshot().revision),"Ready catalog before atomic bank exchange");
    sfFixtures::write(dir/"other-user.sf2",sfFixtures::font(false,source,2));
    check(api.execute(SessionTransaction{{RelinkSoundFont{sf2,dir/"other-user.sf2"},SelectPreset{first,2,5}}}).ok(),"Atomic exchange selects preset from new file without stale-catalog rejection");
    check(audio->waitForGraph(api.snapshot().revision) && api.soundFontPresets(sf2,128).items[0].bank==2,"New library preset replaces old bank catalog");
    check(api.execute(Undo{}).ok() && api.tracks().items[0].instrument==selected && api.soundFonts().items[0].path==replacedPath,"Undo exchange restores path and preset together");
    check(api.execute(SaveProject{dir/"free-fonts.opendaw"}).ok(),"Save multiple banks and preset mappings");
    ProjectState saved;check(readProjectFile(dir/"free-fonts.opendaw",saved).ok() && saved.soundFonts.size()==2 && saved.tracks[0].instrument==selected && saved.groups[0].slots[0].trackId==first,"Roundtrip preserves both fonts and group sound assignment");
    saved.soundFonts[0].path=(dir/"missing-user-bank.sf3").string();
    check(writeProjectFile(dir/"free-fonts-missing.opendaw",saved,saved.nextId).ok() && api.execute(LoadProject{dir/"free-fonts-missing.opendaw"}).ok(),"Load missing bank with persistent preset reference");
    check(audio->waitForGraph(api.snapshot().revision) && !audio->buildStatus()->warnings.empty(),"Missing bank reports fallback warning");
    check(edit(RelinkSoundFont{sf2,dir/"generated.sf2"}).ok() && audio->waitForGraph(api.snapshot().revision),"Repair missing library without rebuilding assignments");
    check(audio->buildStatus()->fonts.size()==2 && audio->buildStatus()->fonts[0].error.empty() && api.tracks().items[0].instrument==selected,"Repaired catalog and original preset retained");
    check(edit(UnloadSoundFont{sf2,true}).ok() && api.soundFonts().items.size()==1 && api.tracks().items[1].instrument.soundFontId==sf3,"Removing one bank preserves the other");
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"Fixture paths");auto dir=std::filesystem::path(argv[1]);std::filesystem::create_directories(dir);const auto source=std::filesystem::path(argv[2]);
        sfFixtures::write(dir/"generated.sf2",sfFixtures::font(false,source));sfFixtures::write(dir/"generated.sf3",sfFixtures::font(true,source));
        freeSoundFontSelection(dir,source);
        for(auto extension:{"sf2","sf3"})
        {
            const auto loaded=instruments::loadSoundFont(dir/(std::string("generated.")+extension));if(!loaded.bank)std::cerr<<extension<<": "<<loaded.error<<'\n';check(loaded.bank && loaded.bank->presets.size()==130,"Real SF2/SF3 decode and preset enumeration");
            for(int i=0;i<128;++i)check(std::any_of(loaded.bank->presets.begin(),loaded.bank->presets.end(),[&](const auto& p){return p.bank==0 && p.program==i;}),"All GM programs selectable");
        }
        auto bad=sfFixtures::font(false,source);bad.resize(40);sfFixtures::write(dir/"bad.sf2",bad);check(!instruments::loadSoundFont(dir/"bad.sf2").bank,"Truncated font structured failure");
        bad=sfFixtures::font(false,source);bad[4]=0xff;sfFixtures::write(dir/"bad-size.sf2",bad);check(!instruments::loadSoundFont(dir/"bad-size.sf2").bank,"Corrupt RIFF length");
        engine::AudioEngine audio;CommandService api(audio);auto edit=[&](SessionEdit e){return api.execute(SessionTransaction{{std::move(e)}});};auto pattern=[&](PatternEdit e){return api.execute(PatternTransaction{{std::move(e)}});};
        const auto t=api.execute(AddTrack{TrackKind::midi,"Sound"}).id;const auto p=pattern(CreatePattern{"Loop",960}).id;const auto lane=pattern(AddPatternLane{p,t}).id;check(api.execute(CreateNotes{lane,{{60,0,480,100,1}}}).ok(),"Pattern notes");
        const auto font=edit(LoadSoundFont{dir/"generated.sf2","Generated QA"}).id;check(font!=0 && edit(AssignInstrument{t,{InstrumentKind::soundFont,font,0,0}}).ok(),"Assign SF preset");
        const auto beforeInvalid=api.snapshot().revision;
        check(edit(SelectPreset{t,0,128}).error==Error::invalidInstrument && edit(SelectPreset{t,-1,0}).error==Error::invalidInstrument,"Reject out-of-range bank/program");
        check(edit(AssignInstrument{t,{InstrumentKind::soundFont,999,0,0}}).error==Error::fontNotFound,"Reject unresolved font ID");
        check(edit(SetLaunchQuantization{static_cast<LaunchQuantization>(4)}).error==Error::invalidScene && api.snapshot().revision==beforeInvalid,"Invalid instrument/quantization edits preserve revision");
        check(edit(SelectPreset{t,1,5}).ok() && api.tracks().items[0].instrument.bank==1,"Select bank and program");
        check(edit(UnloadSoundFont{font}).error==Error::fontInUse,"Font unload protects referenced assignments");
        const auto scene=edit(CreateScene{"Verse"}).id;const auto slot=edit(AssignSceneSlot{scene,t,p}).id;check(slot && api.sceneSlots(scene).items[0].patternId==p,"Scene slot references pattern lane");
        SessionTransaction oversized;oversized.edits.assign(65,RenameScene{scene,"Too many"});const auto beforeBatch=api.snapshot().revision;
        check(api.execute(oversized).error==Error::batchTooLarge && api.snapshot().revision==beforeBatch && api.scenes().items[0].name=="Verse","Oversized transactions fail before mutation");
        check(api.execute(SessionTransaction{{RenameScene{scene,"Stale"}}},beforeBatch-1).error==Error::staleRevision && api.scenes().items[0].name=="Verse","Stale scene edit is rejected");
        const auto copy=edit(DuplicateScene{scene,"Chorus"}).id;check(copy!=scene && api.sceneSlots(copy).items[0].id!=slot,"Scene copies share pattern, own stable slot IDs");
        check(edit(RenameScene{copy,"Chorus 2"}).ok(),"Rename scene");const auto revision=api.snapshot().revision;
        check(api.execute(SessionTransaction{{RenameScene{scene,"Temporary"},AssignSceneSlot{scene,999,p}}}).error==Error::trackNotFound && api.snapshot().revision==revision && api.scenes().items[0].name=="Verse","Atomic multi-edit rollback");
        check(edit(SetLaunchQuantization{LaunchQuantization::beat}).ok(),"Set quantization");check(pattern(DeletePattern{p}).error==Error::patternInUse && pattern(RemovePatternLane{p,t}).error==Error::patternInUse,"Scenes protect referenced definitions");
        check(api.execute(SaveProject{dir/"session.opendaw"}).ok(),"Format 7 save");ProjectState saved;check(readProjectFile(dir/"session.opendaw",saved).ok() && saved.scenes.size()==2 && saved.soundFonts.size()==1 && saved.tracks[0].instrument.program==5,"Format 7 load");
        auto missing=saved;missing.soundFonts[0].path=(dir/"absent.sf2").string();check(writeProjectFile(dir/"missing.opendaw",missing,missing.nextId).ok(),"Missing references preserved");check(api.execute(LoadProject{dir/"missing.opendaw"}).ok(),"Missing font does not destroy project");check(audio.waitForGraph(api.snapshot().revision),"Compile fallback graph");check(!audio.buildStatus()->warnings.empty() && api.soundFonts().items.size()==1 && api.tracks().items[0].instrument.kind==InstrumentKind::soundFont,"Fallback warning with persistent assignment");
        check(edit(UnloadSoundFont{font,true}).ok() && api.soundFonts().items.empty() && api.tracks().items[0].instrument.kind==InstrumentKind::sine,"Explicit unload with fallback");check(api.execute(Undo{}).ok() && api.soundFonts().items.size()==1,"Undo instrument unload");
        check(edit(DeleteScene{copy}).ok() && api.scenes().items.size()==1,"Delete scene");check(api.execute(Undo{}).ok() && api.scenes().items.size()==2,"Undo scene delete");
        check(api.execute(Redo{}).ok() && api.scenes().items.size()==1,"Redo scene delete");check(api.execute(Undo{}).ok() && api.sceneSlots(copy).items.size()==1,"Undo restores copied scene and slot IDs");
        check(edit(ClearSceneSlot{slot}).ok() && api.sceneSlots(scene).items.empty(),"Clear slot");check(api.execute(Undo{}).ok(),"Undo clear slot");
        check(api.scenes(0,128,api.snapshot().revision-1).result.error==Error::staleRevision,"Revision-safe scene pages");check(api.execute(LaunchScene{scene}).error==Error::engineUnavailable,"Launch requires prepared engine");
        // Actual version 6 fixture: strip only new version-7 sections from a real saved project.
        ProjectState legacy;saved.tracks[0].instrument={};saved.soundFonts.clear();saved.scenes.clear();saved.launchQuantization=LaunchQuantization::bar;
        check(writeProjectFile(dir/"legacy7.opendaw",saved,saved.nextId).ok(),"Legacy source");std::ifstream input(dir/"legacy7.opendaw",std::ios::binary);std::string text((std::istreambuf_iterator<char>(input)),{});if(auto v=text.find("MIXER_LAYOUT ");v!=std::string::npos)text.erase(v,text.find("END_PROJECT",v)-v);text.replace(0,17,"OPENDAW_PROJECT 6");const auto line=text.find("INSTRUMENT 0 0 0 0\n");text.erase(line,19);const auto section=text.find("SOUNDFONTS 0\nSCENES 0\nLAUNCH_QUANT 3\n");text.erase(section,37);std::ofstream out(dir/"legacy6.opendaw",std::ios::binary);out<<text;out.close();check(readProjectFile(dir/"legacy6.opendaw",legacy).ok() && legacy.patterns.size()==1 && legacy.soundFonts.empty(),"Backward compatible format 6");
        std::cout<<"session model: passed\n";return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
