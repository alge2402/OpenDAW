#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
void check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
void fixture(const std::filesystem::path& path,const std::string& text){std::ofstream f(path,std::ios::binary|std::ios::trunc);f<<text;check(static_cast<bool>(f),"Write fixture");}
std::string contents(const std::filesystem::path& path){std::ifstream f(path,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
}
int main(int argc,char** argv)
{
    using namespace opendaw::control;
    using namespace opendaw::model;
    try
    {
        check(argc==2,"Test directory required");const auto dir=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(dir);
        opendaw::engine::AudioEngine engine;CommandService api(engine);
        auto master=api.snapshot().master;
        check(master.volume==1 && master.pan==0 && master.arrangerVisible && master.effectCount==0,"Default singleton master");
        check(api.execute(DeleteTrack{0}).error==Error::trackNotFound && api.snapshot().master.volume==1,"Master is not a removable track");
        const auto track=api.execute(AddTrack{TrackKind::audio,"Audio"}).id;
        check(track!=0 && api.tracks().items[0].mixer==MixerState{},"Default mixer");
        for(const auto [parameter,value]:{std::pair{MixerParameter::volume,0.25}, {MixerParameter::pan,-0.5},{MixerParameter::mute,1.0},{MixerParameter::solo,1.0}})
            check(api.execute(SetTrackMixerParameter{track,parameter,value}).ok(),"Edit mixer parameter");
        check(api.tracks().items[0].mixer==MixerState{0.25,-0.5,true,true},"Mixer state");
        check(api.execute(Undo{}).ok() && !api.tracks().items[0].mixer.solo,"Undo mixer");
        check(api.execute(Redo{}).ok() && api.tracks().items[0].mixer.solo,"Redo mixer");
        check(api.execute(SetMasterParameter{MasterParameter::volume,1.5}).ok()
              && api.execute(SetMasterParameter{MasterParameter::pan,0.5}).ok(),"Master parameters");
        check(api.execute(Undo{}).ok() && api.snapshot().master.pan==0
              && api.execute(Redo{}).ok() && api.snapshot().master.pan==0.5,"Master parameter undo/redo");
        check(api.execute(SetMasterTrackVisible{false}).ok() && !api.snapshot().master.arrangerVisible,"Master visibility");
        check(api.execute(Undo{}).ok() && api.snapshot().master.arrangerVisible,"Undo visibility");
        const auto rev=api.snapshot().revision;
        for(const auto invalid:{-0.1,2.1,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})
            check(api.execute(SetMasterParameter{MasterParameter::volume,invalid}).error==Error::invalidMixerParameter,"Reject master gain");
        check(api.execute(SetMasterParameter{static_cast<MasterParameter>(99),0}).error==Error::invalidMixerParameter,"Reject master parameter");
        check(api.execute(SetTrackMixerParameter{track,MixerParameter::pan,1.01}).error==Error::invalidMixerParameter
              && api.execute(SetTrackMixerParameter{track,MixerParameter::mute,0.5}).error==Error::invalidMixerParameter
              && api.execute(SetTrackMixerParameter{999,MixerParameter::volume,1}).error==Error::trackNotFound,"Reject mixer values / IDs");
        check(api.snapshot().revision==rev,"Invalid edits preserve revision/history");

        auto point=api.execute(AddMasterAutomationPoint{MasterParameter::volume,960,0.5});
        check(point.ok() && point.id>track,"Automation ID");
        const auto earlier=api.execute(AddMasterAutomationPoint{MasterParameter::volume,0,1.0}).id;
        check(api.masterPoints(MasterParameter::volume).items[0].id==earlier,"Points sorted by tick");
        check(api.execute(EditMasterAutomationPoint{MasterParameter::volume,point.id,1920,0.75}).ok(),"Edit automation time and value");
        check(api.execute(Undo{}).ok() && api.masterPoints(MasterParameter::volume).items[1].tick==960,"Undo point edit");
        check(api.execute(Redo{}).ok() && api.masterPoints(MasterParameter::volume).items[1].id==point.id,"Redo retains point ID");
        const auto beforeInvalid=api.snapshot().revision;
        check(api.execute(AddMasterAutomationPoint{MasterParameter::volume,0,0.5}).error==Error::automationConflict
              && api.execute(EditMasterAutomationPoint{MasterParameter::volume,point.id,0,0.5}).error==Error::automationConflict,"Duplicate ticks rejected");
        check(api.execute(AddMasterAutomationPoint{MasterParameter::pan,-1,0}).error==Error::invalidAutomationPoint
              && api.execute(AddMasterAutomationPoint{MasterParameter::pan,0,1.1}).error==Error::invalidAutomationPoint
              && api.execute(DeleteMasterAutomationPoint{MasterParameter::pan,999}).error==Error::pointNotFound,"Invalid automation");
        check(api.snapshot().revision==beforeInvalid,"Rejected point edits atomic");
        check(api.execute(DeleteMasterAutomationPoint{MasterParameter::volume,point.id}).ok()
              && api.execute(Undo{}).ok() && api.masterPoints(MasterParameter::volume).items[1].id==point.id,"Delete/restore point");
        check(api.execute(SetMasterAutomationEnabled{MasterParameter::volume,false}).ok(),"Disable curve");
        check(api.execute(AddMasterAutomationPoint{MasterParameter::pan,0,-1}).ok()
              && api.execute(AddMasterAutomationPoint{MasterParameter::pan,maxTimelineTicks,1}).ok(),"Pan range and timeline endpoints");
        const auto fx1=api.execute(AddMasterEffect{"EQ slot","future:eq"}).id;
        const auto fx2=api.execute(AddMasterEffect{"Dynamics slot","future:dynamics"}).id;
        check(fx1>point.id && fx2>fx1,"Effect metadata IDs");
        check(api.execute(EditMasterEffect{fx1,"EQ renamed","future:eq-v2",true}).ok(),"Edit slot metadata");
        check(api.execute(MoveMasterEffect{fx1,1}).ok() && api.masterEffects().items[1].id==fx1,"Effect order");
        check(api.execute(DeleteMasterEffect{fx2}).ok() && api.execute(Undo{}).ok()
              && api.masterEffects().items[0].id==fx2,"Undo slot deletion/order");
        const auto beforeBadSlot=api.snapshot().revision;
        check(api.execute(EditMasterEffect{fx1,"","bad",false}).error==Error::invalidName
              && api.execute(MoveMasterEffect{fx1,999}).error==Error::invalidPage
              && api.execute(DeleteMasterEffect{999}).error==Error::effectNotFound,"Bad metadata edits");
        check(api.snapshot().revision==beforeBadSlot,"Bad slots preserve history");

        const auto path=dir/"master-v2.opendaw";
        check(api.execute(SetMasterTrackVisible{false}).ok(),"Persist hidden master lane");
        check(api.execute(SaveProject{path}).ok(),"Save format 2");
        ProjectState saved;
        check(readProjectFile(path,saved).ok() && validProject(saved),"Validate complete format 2");
        check(saved.master.volume==1.5 && saved.master.pan==0.5 && !saved.master.arrangerVisible && saved.master.effects[1].bypassed
              && saved.master.effects[1].identifier=="future:eq-v2" && saved.master.effects[1].name=="EQ renamed"
              && !saved.master.automation[0].enabled && saved.master.automation[0].points.size()==2
              && saved.tracks[0].mixer==MixerState{0.25,-0.5,true,true},"All master/mixer fields persisted");
        check(api.execute(DeleteTrack{track}).ok() && api.snapshot().master.effectCount==2,"Master survives all track deletion");
        check(api.execute(LoadProject{path}).ok() && api.snapshot().master.effectCount==2 && !api.snapshot().dirty,"Load master song");
        const auto copyPath=dir/"master-roundtrip.opendaw";check(api.execute(SaveProject{copyPath}).ok(),"Save loaded project");
        ProjectState roundtrip;check(readProjectFile(copyPath,roundtrip).ok() && roundtrip==saved,"Exact state roundtrip");

        const std::string legacy="OPENDAW_PROJECT 1\nPPQ 960\nNAME \"Legacy\"\nTEMPO 97.5\nMETER 7 8\nNEXT_ID 4\nTRACKS 2\nTRACK 1 0 \"Audio\" 0\nEND_TRACK\nTRACK 2 1 \"MIDI\" 1\nCLIP 3 \"Old clip\" 2 1 0 1920\nEND_TRACK\nEND_PROJECT\n";
        const auto legacyPath=dir/"legacy-v1.opendaw";fixture(legacyPath,legacy);
        check(api.execute(LoadProject{legacyPath}).ok() && api.snapshot().trackCount==2 && api.snapshot().clipCount==1,"Load format 1");
        check(api.snapshot().master.volume==1 && api.snapshot().master.pan==0 && api.snapshot().master.effectCount==0
              && api.snapshot().master.arrangerVisible && api.tracks().items[0].mixer==MixerState{},"Format 1 defaults");
        check(api.clips(2).items[0].id==3 && api.snapshot().project.timeSignature==TimeSignature{7,8},"Legacy IDs/settings preserved");
        check(api.execute(SaveProject{copyPath}).ok() && contents(copyPath).starts_with("OPENDAW_PROJECT "+std::to_string(projectBaseFormatVersion)),"Migrate on save");
        const auto bad=dir/"bad-master.opendaw";
        auto reject=[&](std::string text)
        {
            fixture(bad,text);const auto revision=api.snapshot().revision;
            check(!api.execute(LoadProject{bad}).ok() && api.snapshot().revision==revision && api.snapshot().project.name=="Legacy","Invalid master file rejected atomically");
        };
        auto text=contents(path);auto malformed=text;malformed.replace(malformed.find("MASTER 1.5"),10,"MASTER nan");reject(malformed);
        malformed=text;malformed.replace(malformed.find("CURVE 1"),7,"CURVE 0");reject(malformed);
        malformed=text;malformed.replace(malformed.find("POINT "),malformed.find('\n',malformed.find("POINT "))-malformed.find("POINT "),"POINT 1 0 0.5");reject(malformed);
        malformed=text;malformed.replace(malformed.find("EFFECTS 2"),9,"EFFECTS 999999");reject(malformed);

        for(std::size_t i=0;i<maxAutomationPointsPerCurve;++i)
            check(api.execute(AddMasterAutomationPoint{MasterParameter::volume,static_cast<Tick>(i),0.5}).ok(),"Point capacity");
        check(api.execute(AddMasterAutomationPoint{MasterParameter::volume,2000,1}).error==Error::limitExceeded,"Point limit");
        const auto page=api.masterPoints(MasterParameter::volume,0,128);
        check(page.items.size()==128 && page.nextOffset==128 && api.masterPoints(MasterParameter::volume,128,128,page.revision).items.size()==128,"Point pagination");
        check(api.masterPoints(MasterParameter::volume,0,129).result.error==Error::invalidPage,"Point page limit");
        check(api.execute(SetMasterParameter{MasterParameter::pan,0.1}).ok()
              && api.masterPoints(MasterParameter::volume,0,128,page.revision).result.error==Error::staleRevision,"Point page revision");
        for(std::size_t i=0;i<maxMasterEffects;++i)check(api.execute(AddMasterEffect{"Slot","future:slot"}).ok(),"Slot capacity");
        check(api.execute(AddMasterEffect{"Extra","future:extra"}).error==Error::limitExceeded,"Slot limit");
        std::cout<<"Master, mixer, automation and format compatibility checks passed\n";return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
