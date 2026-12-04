#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace opendaw;using namespace control;using namespace model;
void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(int argc,char** argv)
{
    try
    {
        check(argc==2,"Fixture directory");const std::filesystem::path dir=argv[1];std::filesystem::create_directories(dir);
        auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio);
        auto edit=[&](MixerEdit e){return api.execute(MixerTransaction{{std::move(e)}});};
        const auto track=api.execute(AddTrack{TrackKind::midi,"Automated keys"}).id;
        const auto clip=api.execute(AddMidiClip{track,{1,1,0},20000}).id;check(api.execute(CreateNotes{clip,{{69,0,20000,100,1}}}).ok(),"Sounding fixture");
        const auto p0=edit(AddAutomationPoint{track,AutomationTarget::volume,0,.25}).id;
        const auto p1=edit(AddAutomationPoint{track,AutomationTarget::volume,10000,.75}).id;
        check(p0 && p1 && edit(SetAutomationLane{track,AutomationTarget::volume,true,true}).ok(),"Track volume curve with stable IDs");
        check(edit(AddAutomationPoint{track,AutomationTarget::pan,0,-.8}).ok() && edit(AddAutomationPoint{track,AutomationTarget::pan,10000,.8}).ok(),"Independent pan lane");
        const auto mute=edit(AddAutomationPoint{track,AutomationTarget::mute,5000,1}).id;
        check(mute && edit(AddAutomationPoint{track,AutomationTarget::mute,6000,0}).ok(),"Discrete mute lane");
        auto curve=AutomationCurve{true,api.automationPoints(track,AutomationTarget::volume).items};
        check(std::abs(automationValue(curve,AutomationTarget::volume,5000,1)-.5)<1e-12,"Continuous linear interpolation");
        curve.points=api.automationPoints(track,AutomationTarget::mute).items;check(automationValue(curve,AutomationTarget::mute,4999,0)==0 && automationValue(curve,AutomationTarget::mute,5000,0)==1 && automationValue(curve,AutomationTarget::mute,5999,0)==1,"Mute uses step interpolation and base before first point");
        const auto revision=api.snapshot().revision;
        check(api.execute(MixerTransaction{{SetAutomationMode{track,AutomationMode::off},AddAutomationPoint{track,AutomationTarget::mute,7000,.5}}}).error==Error::invalidAutomationPoint && api.snapshot().revision==revision && api.channelAutomation(track).info.mode==AutomationMode::read,"Atomic rollback for invalid later edit");
        check(edit(AddAutomationPoint{track,AutomationTarget::volume,0,1}).error==Error::automationConflict,"Duplicate ticks rejected");
        check(edit(EditAutomationPoint{track,AutomationTarget::volume,p1,12000,.8}).ok(),"Move/value edit");
        const auto copy=edit(CopyAutomationPoint{track,AutomationTarget::volume,p1,15000}).id;check(copy && copy!=p1,"Copy allocates a new point ID");
        check(edit(DeleteAutomationPoint{track,AutomationTarget::volume,copy}).ok() && api.execute(Undo{}).ok() && api.execute(Redo{}).ok(),"Point delete undo/redo");
        const auto fx=edit(AddChannelEffect{track,"Insert 1","future:eq"}).id;check(fx && edit(AddChannelEffect{track,"Insert 2","future:compressor"}).ok(),"Track insert metadata");
        check(edit(EditChannelEffect{track,fx,"Renamed","future:eq",true}).ok() && edit(MoveChannelEffect{track,fx,1}).ok() && api.channelEffects(track).items[1].bypassed,"Insert edit, bypass and reorder");
        check(edit(SetChannelColour{track,0xffcb8164}).ok() && edit(SetMixerLayout{{true,false,420}}).ok(),"Colour and layout commands");
        check(edit(SetAutomationMode{track,AutomationMode::write}).ok() && audio->prepare(48000) && audio->waitForGraph(api.snapshot().revision),"Prepare Write graph");
        std::array<float,1024> left{},right{};check(api.execute(Seek{1000}).ok() && api.execute(Play{}).ok(),"Start write transport");audio->render(left.data(),right.data(),1);
        const auto beforeWrite=api.snapshot().revision;const auto original=api.automationPoints(track,AutomationTarget::volume).items;
        const auto token=api.execute(BeginAutomationWrite{track,AutomationTarget::volume,.3}).id;check(token!=0,"Begin bounded write gesture");
        audio->render(left.data(),right.data(),960);api.pollAutomationWrites();
        check(api.execute(UpdateAutomationWrite{token,.6}).ok(),"Update preview");audio->render(left.data(),right.data(),960);api.pollAutomationWrites();
        check(api.execute(ExportMidiFile{dir/"while-writing.mid"}).ok() && api.automationWriteStatus().phase==AutomationWritePhase::recording,"Read-only export leaves open gesture intact");
        check(std::any_of(api.midiFileReport().warnings.begin(),api.midiFileReport().warnings.end(),[](const auto& s){return s.find("Spurautomation")!=std::string::npos;}),"SMF explicitly reports non-MIDI automation metadata");
        check(api.execute(UpdateAutomationWrite{token,.9}).ok(),"Later preview");audio->render(left.data(),right.data(),960);api.pollAutomationWrites();
        check(api.snapshot().revision==beforeWrite,"RT previews create no Undo entries");
        check(api.execute(EndAutomationWrite{token}).ok(),"End gesture");audio->render(left.data(),right.data(),1);check(api.pollAutomationWrites() && api.automationWriteStatus().phase==AutomationWritePhase::committed,"Confirmed RT points commit outside callback");
        check(api.snapshot().revision==beforeWrite+1 && api.tracks().items[0].mixer.volume==1,"One write gesture is one Undo edit; base value remains independent");
        const auto recorded=api.automationPoints(track,AutomationTarget::volume).items;check(recorded.size()>=5 && recorded.size()<20 && recorded.front().id==p0 && recorded.back().id==p1,"Write bounded to touched range; outside IDs survive");
        check(std::any_of(recorded.begin(),recorded.end(),[](const auto& a){return a.tick==1000 && a.value==.3;}),"Confirmed musical start position at 960 PPQ");
        check(api.execute(Undo{}).ok() && api.automationPoints(track,AutomationTarget::volume).items==original && api.execute(Redo{}).ok(),"Undo/redo complete automation take");
        check(audio->waitForGraph(api.snapshot().revision),"Adopt recorded graph");audio->render(left.data(),right.data(),64);
        const auto abandoned=api.execute(BeginAutomationWrite{track,AutomationTarget::pan,.5}).id;check(abandoned!=0,"Begin second gesture");audio->render(left.data(),right.data(),64);api.pollAutomationWrites();
        const auto oldPan=api.automationPoints(track,AutomationTarget::pan).items;check(api.execute(Seek{100}).ok(),"Seek aborts uncommitted gesture");audio->render(left.data(),right.data(),64);api.pollAutomationWrites();check(api.automationPoints(track,AutomationTarget::pan).items==oldPan,"Seek retains prior curve");
        check(api.execute(Stop{}).ok(),"Stop");audio->render(left.data(),right.data(),64);
        check(edit(SetAutomationMode{0,AutomationMode::write}).ok() && audio->waitForGraph(api.snapshot().revision),"Master Write mode");audio->render(left.data(),right.data(),1);(void)api.execute(Play{});audio->render(left.data(),right.data(),1);
        const auto masterBefore=api.masterPoints(MasterParameter::volume).items;
        const auto masterToken=api.execute(BeginAutomationWrite{0,AutomationTarget::volume,.65}).id;check(masterToken!=0,"Master write gesture accepted");audio->render(left.data(),right.data(),960);api.pollAutomationWrites();
        check(api.execute(UpdateAutomationWrite{masterToken,.75}).ok(),"Master preview update");audio->render(left.data(),right.data(),960);api.pollAutomationWrites();(void)api.execute(EndAutomationWrite{masterToken});audio->render(left.data(),right.data(),1);
        check(api.pollAutomationWrites() && api.masterPoints(MasterParameter::volume).items!=masterBefore && api.snapshot().master.volume==1,"Master take uses same curve without changing base gain");
        (void)api.execute(Stop{});audio->render(left.data(),right.data(),64);
        check(edit(SetAutomationMode{0,AutomationMode::off}).ok() && edit(AddAutomationPoint{0,AutomationTarget::pan,10,.2}).ok(),"Master shares generic automation API");
        check(api.masterPoints(MasterParameter::pan).items[0].value==.2,"Existing master API sees same state");
        check(api.execute(SaveProject{dir/"mixer8.opendaw"}).ok(),"Save format 8");ProjectState saved;check(readProjectFile(dir/"mixer8.opendaw",saved).ok() && saved.tracks[0].automation[0].points==recorded && saved.master.automationMode==AutomationMode::off && saved.tracks[0].effects.size()==2 && saved.mixerLayout.height==420,"Format 8 roundtrip");
        std::ifstream in(dir/"mixer8.opendaw",std::ios::binary);std::string text((std::istreambuf_iterator<char>(in)),{});text.replace(0,17,"OPENDAW_PROJECT 7");const auto start=text.find("MIXER_LAYOUT ");text.erase(start,text.find("END_PROJECT",start)-start);std::ofstream out(dir/"legacy7.opendaw",std::ios::binary);out<<text;out.close();ProjectState legacy;check(readProjectFile(dir/"legacy7.opendaw",legacy).ok() && legacy.tracks[0].automation[0].points.empty() && legacy.master.automationMode==AutomationMode::read,"Format 7 migration defaults without losing old master data");
        check(api.automationPoints(track,AutomationTarget::pan,0,129).result.error==Error::invalidPage && api.channelAutomation(track,0).result.error==Error::staleRevision,"Bounded revision-safe queries");
        check(edit(SetAutomationLane{track,AutomationTarget::pan,false,true}).ok() && audio->waitForGraph(api.snapshot().revision),"Explicitly disabled lane");audio->render(left.data(),right.data(),1);(void)api.execute(Play{});audio->render(left.data(),right.data(),1);
        check(api.execute(BeginAutomationWrite{track,AutomationTarget::pan,.5}).error==Error::invalidAutomationPoint && !api.channelAutomation(track).info.enabled[1],"Write never silently enables a disabled curve");
        check(edit(SetAutomationLane{track,AutomationTarget::pan,true,true}).ok() && audio->waitForGraph(api.snapshot().revision),"Re-enable deliberately");audio->render(left.data(),right.data(),1);
        const auto queueRevision=api.snapshot().revision;const auto queuedToken=api.execute(BeginAutomationWrite{track,AutomationTarget::pan,.5}).id;check(queuedToken!=0,"Queue capacity test gesture");
        bool full=false;for(int n=0;n<200;++n){const auto r=api.execute(UpdateAutomationWrite{queuedToken,.5});if(r.error==Error::busy){full=true;break;}check(r.ok(),"Valid bounded preview");}
        check(full && api.execute(CancelAutomationWrite{}).ok(),"Queue saturation is explicit and cancellation never waits");audio->render(left.data(),right.data(),64);api.pollAutomationWrites();check(api.snapshot().revision==queueRevision,"Cancelled saturated gesture does not mutate song");(void)api.execute(Stop{});audio->render(left.data(),right.data(),1);
        std::cout<<"mixer automation: passed\n";return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
