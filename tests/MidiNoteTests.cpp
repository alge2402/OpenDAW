#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <unordered_set>

namespace
{
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void write(const std::filesystem::path& path,const std::string& text){std::ofstream file(path,std::ios::binary|std::ios::trunc);file<<text;check(static_cast<bool>(file),"Write fixture");}
std::string read(const std::filesystem::path& path){std::ifstream file(path,std::ios::binary);return {std::istreambuf_iterator<char>(file),{}};}
}
int main(int argc,char** argv)
{
    using namespace opendaw::model;using namespace opendaw::control;
    try
    {
        check(argc==2,"Test data directory required");const auto dir=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(dir);
        check(validNote({0,0,1,1,1},3840) && validNote({127,3839,1,127,16},3840),"MIDI endpoints");
        for(auto note:{NoteData{-1,0,1,100,1},{128,0,1,100,1},{60,-1,1,100,1},{60,0,0,100,1},{60,0,1,0,1},
                       {60,0,1,128,1},{60,0,1,100,0},{60,0,1,100,17},{60,3839,2,100,1},{60,0,std::numeric_limits<Tick>::max(),100,1}})
            check(!validNote(note,3840),"Invalid note fields / overflow");
        check(quantizedStart(119,120,3840,240)==0 && quantizedStart(120,120,3840,240)==240,"Quantize nearest; ties forward");
        check(quantizedStart(3700,140,3840,240)==3600,"Quantize last fitting grid without truncation");
        check(!quantizedStart(0,120,3840,0) && !quantizedStart(-1,120,3840,240),"Invalid quantization input");
        for(Tick start=0;start<10000;start+=137)
        {
            const auto q=quantizedStart(start,373,12000,240);
            check(q && *q%240==0 && *q>=0 && *q+373<=12000,"Quantization invariant");
        }
        opendaw::engine::AudioEngine engine;CommandService api(engine);
        const auto track=api.execute(AddTrack{TrackKind::midi,"Piano"}).id;
        const auto clip=api.execute(AddMidiClip{track,{2,1,0},15360,"Four bars"}).id;
        const auto first=api.execute(CreateNotes{clip,{{60,100,960,100,1},{64,4000,1920,80,2},{67,9000,480,127,16}}});
        check(first.ok() && first.id>clip && api.snapshot().noteCount==3 && api.clip(clip).clip.noteCount==3,"Create notes / summary");
        auto notes=api.notes(clip).items;check(notes.size()==3 && notes[0].id==first.id && notes[2].id==first.id+2,"Contiguous IDs in request order");
        const auto before=api.snapshot().revision;
        auto badCreate=CreateNotes{clip,{{72,0,240,100,1},{128,200,240,100,1}}};
        check(api.execute(badCreate).error==Error::invalidNote && api.snapshot().revision==before && api.notes(clip).items==notes,"Create is atomic");
        auto edits=notes;edits[0].pitch=61;edits[1].velocity=0;
        check(api.execute(UpdateNotes{clip,edits}).error==Error::invalidNote && api.notes(clip).items==notes,"Update is atomic");
        check(api.execute(DeleteNotes{clip,{notes[0].id,999999}}).error==Error::noteNotFound && api.notes(clip).items==notes,"Delete is atomic");
        check(api.execute(UpdateNotes{clip,{notes[0],notes[0]}}).error==Error::duplicateNoteId
              && api.execute(DeleteNotes{clip,{notes[0].id,notes[0].id}}).error==Error::duplicateNoteId,"Duplicate batch IDs rejected");
        check(api.execute(TransformNotes{clip,{notes[0].id,notes[2].id},0,61}).error==Error::invalidNote && api.notes(clip).items==notes,"Transposition overflow is atomic");
        check(api.execute(TransformNotes{clip,{notes[0].id},std::numeric_limits<Tick>::min(),0}).error==Error::invalidNote
              && api.execute(TransformNotes{clip,{notes[0].id},0,std::numeric_limits<int>::max()}).error==Error::invalidNote,"Transform integer bounds");
        const auto secondClip=api.execute(AddMidiClip{track,{8,1,0},15360,"Other"}).id;
        check(api.execute(DeleteNotes{secondClip,{notes[0].id}}).error==Error::noteNotFound,"IDs scoped to addressed clip");
        auto allIds=std::vector<ObjectId>{notes[0].id,notes[1].id,notes[2].id};
        check(api.execute(TransformNotes{clip,allIds,120,-12}).ok(),"Move and transpose batch");
        check(api.notes(clip).items[0].pitch==48 && api.notes(clip).items[0].startTick==220,"Transform values");
        check(api.execute(Undo{}).ok() && api.notes(clip).items==notes,"One Undo restores complete transform");
        check(api.execute(Redo{}).ok() && api.notes(clip).items[0].id==notes[0].id,"Redo retains IDs");
        const auto priorQuantize=api.notes(clip).items;
        check(api.execute(QuantizeNotes{clip,allIds,240}).ok(),"Quantize batch");
        for(const auto& note:api.notes(clip).items)check(note.startTick%240==0,"Quantized starts");
        check(api.execute(Undo{}).ok() && api.notes(clip).items==priorQuantize,"Undo quantization");
        check(api.execute(QuantizeNotes{clip,allIds,0}).error==Error::invalidQuantization,"Reject zero grid");
        auto changed=api.notes(clip).items;changed[0].velocity=37;changed[0].channel=16;changed[0].lengthTicks=1200;
        check(api.execute(UpdateNotes{clip,changed}).ok() && api.notes(clip).items[0].velocity==37,"Velocity/channel/length editing");
        check(api.execute(ResizeMidiClip{clip,960}).error==Error::invalidLength,"Clip resize cannot silently cut notes");
        const auto copy=api.execute(CopyMidiClip{clip,track,{16,1,0}});
        check(copy.ok() && api.notes(copy.id).items.size()==3,"Copy clip includes notes");
        std::unordered_set<ObjectId> ids;
        for(const auto& note:api.notes(clip).items)ids.insert(note.id);
        for(const auto& note:api.notes(copy.id).items)check(!ids.contains(note.id),"Copied clip note IDs are fresh");
        const auto path=dir/"notes-v3.opendaw";check(api.execute(SaveProject{path}).ok(),"Save notes");
        ProjectState saved;check(readProjectFile(path,saved).ok() && validProject(saved) && noteCount(saved)==6,"Format 3 note roundtrip");
        check(api.execute(DeleteNotes{clip,allIds}).ok() && api.notes(clip).items.empty(),"Delete batch");
        check(api.execute(Undo{}).ok() && api.notes(clip).items==changed,"Undo delete restores exact data");
        check(api.execute(LoadProject{path}).ok() && api.notes(clip).items==changed,"Load all note fields");
        auto file=read(path);check(file.starts_with("OPENDAW_PROJECT "+std::to_string(projectBaseFormatVersion)),"Current format version");
        auto malformed=file;const auto at=malformed.find("NOTE ");malformed.replace(at,malformed.find('\n',at)-at,"NOTE 1 60 0 240 100 1");
        const auto bad=dir/"bad-notes.opendaw";write(bad,malformed);const auto revision=api.snapshot().revision;
        check(!api.execute(LoadProject{bad}).ok() && api.snapshot().revision==revision,"Duplicate global note ID rejected on load");
        const std::string common="PPQ 960\nNAME \"Legacy\"\nTEMPO 120\nMETER 4 4\nNEXT_ID 3\n";
        const std::string master="MASTER 1 0 1\nEFFECTS 0\nAUTOMATION 2\nCURVE 0 1 0\nEND_CURVE\nCURVE 1 1 0\nEND_CURVE\nEND_MASTER\n";
        for(int version:{1,2})
        {
            const auto legacy=dir/("legacy-"+std::to_string(version)+".opendaw");
            write(legacy,"OPENDAW_PROJECT "+std::to_string(version)+"\n"+common+(version==2 ? master : "")
                +"TRACKS 1\nTRACK 1 1 \"Piano\" 1\n"+(version==2 ? "MIXER 1 0 0 0\n" : "")+"CLIP 2 \"Old\" 1 1 0 3840\nEND_TRACK\nEND_PROJECT\n");
            check(api.execute(LoadProject{legacy}).ok() && api.clip(2).clip.noteCount==0 && api.notes(2).items.empty(),"Legacy formats produce empty notes");
        }
        const auto emptyRevision=api.snapshot().revision;
        check(api.execute(CreateNotes{2,{}}).ok() && api.execute(UpdateNotes{2,{}}).ok() && api.execute(DeleteNotes{2,{}}).ok()
              && api.snapshot().revision==emptyRevision,"Empty note batches are no-ops");
        const auto oversized=CreateNotes{2,std::vector<NoteData>(CommandService::maxNoteBatchSize+1,{60,0,1,100,1})};
        check(api.execute(oversized).error==Error::batchTooLarge && api.notes(2).items.empty(),"Batch limit before mutation");
        const auto full=CreateNotes{2,std::vector<NoteData>(maxNotesPerClip,{60,0,1,100,1})};
        check(api.execute(full).ok() && api.clip(2).clip.noteCount==maxNotesPerClip,"Maximum atomic note batch");
        check(api.execute(CreateNotes{2,{{60,1,1,100,1}}}).error==Error::limitExceeded,"Clip note limit");
        const auto page=api.notes(2,0,128);check(page.items.size()==128 && page.nextOffset==128,"Paged notes");
        check(api.notes(2,0,129).result.error==Error::invalidPage && api.clip(2).clip.noteCount==4096,"Metadata never embeds notes");
        check(api.execute(Undo{}).ok() && api.notes(2).items.empty(),"One Undo restores full-batch create");
        check(api.notes(2,0,128,page.revision).result.error==Error::staleRevision,"Stale note reads rejected");
        check(api.execute(Redo{}).ok(),"Redo full batch");
        ProjectState dense;dense.tracks.push_back({1,TrackKind::midi,"Capacity",{}});dense.nextId=2;
        for(std::size_t c=0;c<maxSongNotes/maxNotesPerClip;++c)
        {
            MidiClip denseClip{dense.nextId++,"Dense",{1,1,0},3840};
            for(std::size_t n=0;n<maxNotesPerClip;++n)denseClip.notes.push_back({{60,0,1,100,1},dense.nextId++});
            dense.tracks[0].clips.push_back(std::move(denseClip));
        }
        check(validProject(dense) && noteCount(dense)==maxSongNotes,"Whole-song note capacity");
        const auto capacityPath=dir/"capacity.opendaw";
        check(writeProjectFile(capacityPath,dense,dense.nextId).ok() && api.execute(LoadProject{capacityPath}).ok(),"Load capacity fixture");
        const auto empty=api.execute(AddMidiClip{1,{1,1,0},3840}).id;const auto atCapacity=api.snapshot().revision;
        check(api.execute(CreateNotes{empty,{{60,0,1,100,1}}}).error==Error::limitExceeded
              && api.execute(CopyMidiClip{dense.tracks[0].clips[0].id,1,{1,1,0}}).error==Error::limitExceeded
              && api.snapshot().revision==atCapacity && api.snapshot().noteCount==maxSongNotes,"Whole-song limit is atomic");
        std::cout<<"MIDI note, atomic batch, quantization and compatibility checks passed\n";return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
