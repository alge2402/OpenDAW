#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/control/WorkspaceSettings.h>
#include <opendaw/model/PatternPlayback.h>
#include <iostream>
#include <fstream>
#include <iterator>
#include <algorithm>
#include <stdexcept>
using namespace opendaw;using namespace model;using namespace control;
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
int main(int argc,char** argv)
{
    try
    {
        const auto dir=std::filesystem::path(argc>1?argv[1]:"pattern-data");std::filesystem::create_directories(dir);
        engine::AudioEngine audio;CommandService api(audio);
        auto run=[&](PatternEdit e){return api.execute(PatternTransaction{{std::move(e)}});};
        const auto t=api.execute(AddTrack{TrackKind::midi,"Drum"}).id;const auto g=run(CreateGroup{"Group A"}).id;
        check(run(AddSoundSlot{g,t,"Kick",36,10}).ok(),"Create sound slot");
        const auto a=run(CreatePattern{"Beat",3840,g}).id;check(a && api.patternLanes(a).items.size()==1,"Group creates shared MIDI sequence per sound");
        const auto lane=api.patternLanes(a).items[0].sequenceId;
        check(run(SetPatternSteps{a,t,{{0,true,80,36,10},{4,true,120,36,10}}}).ok(),"Create steps");
        check(api.notes(lane).items.size()==2 && api.notes(lane).items[1].velocity==120,"Steps use real MIDI notes and velocity");
        const auto before=api.snapshot().revision;
        check(run(SetPatternSteps{a,t,{{2,true,100,36,10},{16,true,100,36,10}}}).error==Error::invalidNote && api.snapshot().revision==before && api.notes(lane).items.size()==2,"Invalid step batch atomic");
        check(run(SetPatternSteps{a,t,{{0,true,90,36,10},{0,false,90,36,10}}}).error==Error::duplicateStep,"Duplicate step rejects whole batch");
        PatternTransaction tx{{RenamePattern{a,"Temporary"},ConfigurePattern{a,100,240}}};check(api.execute(tx).error==Error::invalidLength && api.patterns().items[0].name=="Beat","Pattern transaction rollback across edits");
        auto huge=SetPatternSteps{a,t,{}};huge.steps.resize(maxMidiBatch+1);check(run(huge).error==Error::batchTooLarge,"Bounded step edits");
        PatternTransaction many;many.edits.resize(65,DeleteGroup{999});check(api.execute(many).error==Error::batchTooLarge,"Bounded pattern transaction");
        MidiEventData cc;cc.number=11;cc.value=100;cc.channel=10;
        MidiEventData sysex;sysex.kind=MidiEventKind::sysEx;sysex.channel=0;sysex.number=0xf0;sysex.tick=960;sysex.payload={0x7e,0x7f,9,1,0xf7};
        check(api.execute(CreateMidiEvents{lane,{cc,sysex}}).ok(),"Existing controller API edits pattern");
        const auto inst=run(PlacePattern{a,t,{1,1,0},8000}).id;
        const auto beforeExpansion=api.snapshot().revision;check(run(ResizePatternInstance{inst,maxTimelineTicks}).error==Error::limitExceeded && api.snapshot().revision==beforeExpansion,"Expansion budget rejected before commit");
        const auto linked=run(CopyPatternInstance{inst,t,{4,1,0},false}).id;
        const auto independent=run(CopyPatternInstance{inst,t,{7,1,0},true}).id;
        check(inst && linked && independent && api.patterns().items.size()==2,"Linked and independent instance creation");
        const auto independentPattern=api.patternInstances(t).items[2].patternId;
        check(independentPattern!=a && api.patternLanes(independentPattern).items[0].sequenceId!=lane,"Independent data and IDs");
        check(run(SetPatternSteps{a,t,{{0,true,33,36,10}}}).ok(),"Edit linked pattern");
        const auto independentSequence=api.patternLanes(independentPattern).items[0].sequenceId;
        check(api.notes(lane).items[0].velocity==33 && api.notes(independentSequence).items[0].velocity==80,"Linked changes shared, independent copy unchanged");
        check(run(DeletePattern{a}).error==Error::patternInUse,"Referenced deletion rejects");
        check(run(MakePatternIndependent{linked}).ok(),"Unlink one instance");check(api.execute(Undo{}).ok(),"Undo unlink");check(api.patternInstances(t).items[1].patternId==a,"Undo restores reference");
        check(api.execute(ResizeMidiClip{lane,7680}).ok() && api.patterns().items[0].lengthTicks==7680,"Piano clip extension resizes shared pattern");check(api.execute(Undo{}).ok(),"Undo Piano pattern resize");
        check(run(ConfigurePattern{a,7680,120}).ok(),"Pattern length and resolution");check(api.clip(lane).clip.lengthTicks==7680,"Shared sequence length");check(api.execute(Undo{}).ok(),"Undo configuration");
        check(run(EditSoundSlot{g,api.soundSlots(g).items[0].id,"Bass Drum",38,9}).ok(),"Rename/select sound configuration");
        check(run(DeleteSoundSlot{g,api.soundSlots(g).items[0].id}).error==Error::patternInUse,"Referenced sound deletion safe");
        check(api.execute(SaveProject{dir/"patterns.opendaw"}).ok(),"Save pattern project");
        ProjectState loaded;check(readProjectFile(dir/"patterns.opendaw",loaded).ok() && loaded.patterns.size()==2 && loaded.groups.size()==1,"Load pattern format");check(validProject(loaded),"Full model valid");
        auto expanded=expandPatterns(loaded);check(expanded.project && expanded.project->patterns.empty() && expanded.project->tracks[0].instances.empty(),"Worker expansion into existing scheduler");
        check(noteCount(*expanded.project)==15,"Partial loop omits late notes and repeats correctly");
        check(midiEventCount(*expanded.project)==15,"Controllers repeated, partial final cycle clips events");
        auto repeated=expandPatterns(loaded);check(*repeated.project==*expanded.project,"Deterministic playback IDs across graph refresh");
        const auto out=midi::writeSmf(dir/"patterns.mid",loaded,1,960);check(out.ok(),"SMF export includes arrangement instances");const auto midi=midi::readSmf(dir/"patterns.mid");check(midi.report.ok() && noteCount(midi.project)==15,"SMF exported actual pattern notes");
        auto allTypes=loaded;auto& controllerSequence=allTypes.patterns[0].lanes[0].sequence;
        for(const auto& data:std::vector<MidiEventData>{{MidiEventKind::pitchBend,17,16,0,16383},{MidiEventKind::programChange,19,15,0,127},{MidiEventKind::channelPressure,23,14,0,127},{MidiEventKind::polyPressure,29,13,127,127},{MidiEventKind::cc,31,12,127,127}})
        {MidiEvent e;static_cast<MidiEventData&>(e)=data;e.id=allTypes.nextId++;controllerSequence.events.push_back(std::move(e));}
        check(validProject(allTypes) && writeProjectFile(dir/"all-controllers.opendaw",allTypes,allTypes.nextId).ok(),"All controller kinds in pattern model and format");ProjectState typedLoaded;check(readProjectFile(dir/"all-controllers.opendaw",typedLoaded).ok() && typedLoaded==allTypes,"Pattern controller binary/model roundtrip");
        engine::AssetCache graphCache;auto typedGraph=engine::buildRenderGraph(typedLoaded,1,graphCache);check(typedGraph.graph!=nullptr,"Compile all pattern controller types");
        for(const auto kind:{MidiEventKind::cc,MidiEventKind::pitchBend,MidiEventKind::programChange,MidiEventKind::channelPressure,MidiEventKind::polyPressure,MidiEventKind::sysEx})check(std::any_of(typedGraph.graph->midi.begin(),typedGraph.graph->midi.end(),[&](const auto& e){return e.kind==kind;}),"All types reach existing MIDI scheduler");
        auto tooLong=loaded;tooLong.tracks[0].instances[0].lengthTicks=maxTimelineTicks;check(!expandPatterns(tooLong).project,"Expansion work bounded");
        auto invalid=loaded;invalid.patterns[0].lanes[0].trackId=999999;check(!validProject(invalid),"Dangling lane rejected");
        invalid=loaded;invalid.tracks[0].instances[0].patternId=999999;check(!validProject(invalid),"Dangling pattern rejected");
        check(run(DeleteGroup{g}).ok() && api.groups().items.empty() && api.patterns().items[0].groupId==0 && api.notes(lane).items.size()==2,"Delete group preserves MIDI and tracks");
        check(api.execute(Undo{}).ok() && api.groups().items.size()==1,"Undo group deletion");
        check(run(DeletePattern{a,true}).ok() && api.patternInstances(t).items.size()==1,"Explicit cascade only linked instances");check(api.execute(Undo{}).ok(),"Undo cascade");
        const auto rev=api.snapshot().revision;check(api.patterns(0,128,rev-1).result.error==Error::staleRevision,"Revision-checked queries");
        check(api.execute(DeleteTrack{t}).ok() && api.patternLanes(a).items.empty() && api.soundSlots(g).items.empty() && api.patternInstances(t).result.error==Error::trackNotFound,"Track deletion removes routing references atomically");check(api.execute(Undo{}).ok() && api.notes(lane).items.size()==2,"Undo track deletion restores patterns");
        // Explicit format-5 fixture: remove only new sections from a real empty format-6 file.
        ProjectState empty;check(writeProjectFile(dir/"empty6.opendaw",empty,1).ok(),"Write empty");std::ifstream in(dir/"empty6.opendaw",std::ios::binary);std::string text((std::istreambuf_iterator<char>(in)),{});if(auto v=text.find("MIXER_LAYOUT ");v!=std::string::npos)text.erase(v,text.find("END_PROJECT",v)-v);text.replace(text.find("OPENDAW_PROJECT "+std::to_string(projectBaseFormatVersion)),17,"OPENDAW_PROJECT 5");if(auto v=text.find("SOUNDFONTS 0\nSCENES 0\nLAUNCH_QUANT 3\n");v!=std::string::npos)text.erase(v,37);const auto section=text.find("GROUPS 0\nPATTERNS 0\n");check(section!=std::string::npos,"Format sections");text.erase(section,20);std::ofstream legacy(dir/"legacy5.opendaw",std::ios::binary);legacy<<text;legacy.close();ProjectState old;check(readProjectFile(dir/"legacy5.opendaw",old).ok() && old.patterns.empty(),"Legacy format 5");
        check(readWorkspacePreference(dir/"missing.workspace").workspace==Workspace::classic,"Default classic workspace");
        check(writeWorkspacePreference(dir/"user.workspace",Workspace::groups).ok() && readWorkspacePreference(dir/"user.workspace").workspace==Workspace::groups,"Workspace preference stored separately");
        check(writeWorkspacePreference(dir/"user.workspace",static_cast<Workspace>(999)).error==Error::invalidPattern && readWorkspacePreference(dir/"user.workspace").workspace==Workspace::groups,"Invalid preference preserves file");
        std::ofstream badPreference(dir/"invalid.workspace");badPreference<<"OPENDAW_WORKSPACE 9 3";badPreference.close();check(!readWorkspacePreference(dir/"invalid.workspace").result.ok(),"Invalid settings structured error");
        std::cout<<"patterns: passed\n";return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
