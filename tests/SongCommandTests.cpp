#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
std::string read(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(file), {} };
}
void write(const std::filesystem::path& path, const std::string& text)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    check(static_cast<bool>(file), "Write test fixture");
}
}
int main(int argc, char** argv)
{
    using namespace opendaw::control;
    using namespace opendaw::model;
    try
    {
        check(argc == 2, "Test data path required");
        const auto directory = std::filesystem::absolute(argv[1]);
        std::filesystem::create_directories(directory);
        const auto path = directory / std::filesystem::u8path("song-\xc3\xbc.opendaw");
        opendaw::engine::AudioEngine engine;
        CommandService service(engine);
        check(service.execute(Undo{}).error == Error::nothingToUndo, "Initially no Undo");
        const auto audio = service.execute(AddTrack{TrackKind::audio,"Vocals"}).id;
        const auto midi = service.execute(AddTrack{TrackKind::midi,"Piano"}).id;
        const auto other = service.execute(AddTrack{TrackKind::midi,"Strings"}).id;
        check(audio && midi > audio && other > midi, "Stable allocated track IDs");
        check(service.tracks().items[0].kind == TrackKind::audio, "Audio type");
        check(service.execute(RenameTrack{midi,"Keys \"A\" \\ Gr\xc3\xbc\xc3\x9f\x65"}).ok(), "Rename Unicode / escaped");
        const auto revision = service.snapshot().revision;
        check(service.execute(RenameTrack{midi,""}).error == Error::invalidName, "Invalid name");
        check(service.execute(DeleteTrack{999}).error == Error::trackNotFound, "Unknown track");
        check(service.execute(AddTrack{static_cast<TrackKind>(99),"Invalid"}).error == Error::invalidTrackKind, "Unknown kind");
        check(service.snapshot().revision == revision, "Rejected edits do not enter history");
        check(service.execute(AddMidiClip{audio,{1,1,0},960}).error == Error::midiTrackRequired, "MIDI track required");
        check(service.execute(AddMidiClip{midi,{0,1,0},960}).error == Error::invalidPosition, "Reject position");
        check(service.execute(AddMidiClip{midi,{1,1,0},0}).error == Error::invalidLength, "Reject duration");
        const auto clip = service.execute(AddMidiClip{midi,{2,3,17},1920,"Verse"}).id;
        check(clip > other && service.clips(midi).items[0].position == MusicalPosition{2,3,17}, "Clip BBT");
        const auto beforeInvalidMove = service.snapshot().revision;
        check(service.execute(MoveMidiClip{clip,audio,{3,1,0}}).error == Error::midiTrackRequired
              && service.execute(ResizeMidiClip{clip,std::numeric_limits<Tick>::max()}).error == Error::invalidLength
              && service.execute(CopyMidiClip{999,midi,{1,1,0}}).error == Error::clipNotFound,
              "Invalid move / resize / copy structured errors");
        check(service.clips(midi).items[0].position == MusicalPosition{2,3,17}
              && service.snapshot().revision == beforeInvalidMove, "Invalid clip edits are atomic");
        check(service.execute(MoveMidiClip{clip,other,{4,1,0}}).ok(), "Cross-track move");
        check(service.clips(midi).items.empty() && service.clips(other).items[0].id == clip, "Move retains ID");
        check(service.execute(Undo{}).ok() && service.clips(midi).items[0].id == clip, "Undo cross-track move");
        check(service.execute(Redo{}).ok() && service.clips(other).items[0].id == clip, "Redo cross-track move");
        const auto copy = service.execute(CopyMidiClip{clip,midi,{5,1,0}}).id;
        check(copy != clip && copy != 0 && service.snapshot().clipCount == 2, "Copy new ID");
        check(service.execute(ResizeMidiClip{copy,7777}).ok() && service.clips(midi).items[0].lengthTicks == 7777, "Resize ticks");
        check(service.execute(Undo{}).ok() && service.clips(midi).items[0].lengthTicks == 1920, "Undo resize");
        check(service.execute(Redo{}).ok(), "Redo resize");
        check(service.execute(SetTempo{137.125}).ok(), "Precise tempo");
        check(service.execute(SetTimeSignature{{7,8}}).ok(), "Set meter");
        check(toTicks(service.clips(other).items[0].position,{7,8}) == toTicks({4,1,0},{4,4}), "Meter preserves absolute ticks");
        check(service.execute(Undo{}).ok() && service.snapshot().project.timeSignature == TimeSignature{4,4}, "Undo meter");
        check(service.execute(Redo{}).ok(), "Redo meter");
        check(service.execute(SetTimeSignature{{4,3}}).error == Error::invalidTimeSignature, "Reject meter");
        check(service.execute(DeleteTrack{midi}).ok() && service.snapshot().clipCount == 1, "Delete track and clips");
        check(service.execute(Undo{}).ok() && service.clips(midi).items[0].id == copy, "Undo subtree deletion");
        check(service.execute(DeleteMidiClip{copy}).ok(), "Delete clip");
        check(service.execute(Undo{}).ok() && service.clips(midi).items[0].id == copy, "Undo clip deletion");

        check(service.execute(SaveProject{path}).ok() && !service.snapshot().dirty, "Save sets clean marker");
        const auto content = read(path);
        check(content.starts_with("OPENDAW_PROJECT " + std::to_string(projectBaseFormatVersion) + "\nPPQ 960"), "Zero-transpose project retains compatible base format / PPQ");
        check(service.execute(SetTempo{99}).ok() && service.snapshot().dirty, "Edit dirty");
        check(service.execute(Undo{}).ok() && !service.snapshot().dirty, "Undo back to saved is clean");
        check(service.execute(Redo{}).ok() && service.snapshot().dirty, "Redo dirty");
        check(service.execute(SaveProject{path}).ok(), "Replace existing project");
        check(service.execute(Play{}).ok(), "Play before load");
        check(service.execute(LoadProject{path}).ok() && !engine.isPlaying(), "Load stops transport");
        check(service.snapshot().project.tempoBpm == 99 && !service.snapshot().dirty && !service.snapshot().canUndo,
              "Load settings / clears history");
        check(service.clips(midi).items[0].id == copy && service.clips(midi).items[0].lengthTicks == 7777,
              "Round trip stable clip IDs / duration");
        check(service.tracks().items[1].name == "Keys \"A\" \\ Gr\xc3\xbc\xc3\x9f\x65", "Round trip UTF-8 / escaping");
        check(service.execute(SaveProject{directory / "missing" / "song.opendaw"}).error == Error::ioFailure, "Bad save path");
        check(service.execute(SaveProject{directory}).error == Error::ioFailure, "Cannot replace directory");

        const auto badPath = directory / "invalid.opendaw";
        auto badLoad = [&](std::string text, Error expected)
        {
            write(badPath,text);
            const auto before = service.snapshot();
            check(service.execute(LoadProject{badPath}).error == expected, "Structured invalid-load error");
            check(service.snapshot().revision == before.revision && service.snapshot().trackCount == before.trackCount
                  && service.snapshot().filePath == before.filePath && service.snapshot().dirty == before.dirty,
                  "Failed load leaves current song untouched");
        };
        badLoad("OPENDAW_PROJECT 999\n", Error::unsupportedVersion);
        for (const auto* number : { "+137.125", "137,125", "137.125x", "0x1.125p7", "1e999", "1e-999", "nan", "inf" })
        {
            auto numeric = content;
            const auto start = numeric.find("TEMPO ");
            numeric.replace(start, numeric.find('\n', start) - start, std::string("TEMPO ") + number);
            badLoad(std::move(numeric), Error::invalidProject);
        }
        // Exercise persistence rounding and underflow independently of the
        // standard library's floating-point from_chars availability.
        const auto numericPath = directory / "numeric-roundtrip.opendaw";
        ProjectState numeric;
        check(readProjectFile(path, numeric).ok(), "Read numeric round-trip fixture");
        for (const auto value : { 0.0, std::numeric_limits<double>::denorm_min(),
                                  std::numeric_limits<double>::min(), 0.12345678901234567,
                                  1.9999999999999998 })
        {
            numeric.master.volume = value;
            check(writeProjectFile(numericPath, numeric, numeric.nextId).ok(), "Write precise numeric project");
            ProjectState restored;
            check(readProjectFile(numericPath, restored).ok() && restored.master.volume == value,
                  "Project floating-point values round trip exactly, including subnormals");
        }
        badLoad(content.substr(0,content.size()/2), Error::invalidProject);
        badLoad(content + "EXTRA", Error::invalidProject);
        auto broken = content;
        broken.replace(broken.find("NEXT_ID "), broken.find('\n',broken.find("NEXT_ID ")) - broken.find("NEXT_ID "), "NEXT_ID 1");
        badLoad(broken,Error::invalidProject);
        broken = content;
        broken.replace(broken.find("TRACKS 3"), 8, "TRACKS 999999");
        badLoad(broken,Error::limitExceeded);
        broken = content;
        broken.replace(broken.find("TRACK 1 0"), 9, "TRACK 2 0");
        badLoad(broken,Error::invalidProject);
        broken = content;
        broken.replace(broken.find("NAME \"Untitled\""), 15, "NAME \"" + std::string(129,'a') + "\"");
        badLoad(broken,Error::invalidProject);
        badLoad(std::string(static_cast<std::size_t>(maxProjectFileBytes) + 1, 'x'), Error::limitExceeded);
        check(service.execute(LoadProject{directory / "not-found"}).error == Error::ioFailure, "Missing file");

        auto page = service.tracks(0,2);
        check(page.result.ok() && page.items.size() == 2 && page.nextOffset == 2, "Track pagination");
        check(service.tracks(2,2,page.revision).items.size() == 1, "Track next page");
        check(service.tracks(0,129).result.error == Error::invalidPage
              && service.tracks(std::numeric_limits<std::size_t>::max(),1).result.error == Error::invalidPage, "Bounded page / overflow");
        check(service.execute(SetTempo{100},page.revision).ok(), "Expected revision accepted");
        check(service.tracks(0,2,page.revision).result.error == Error::staleRevision, "Stale page rejected");
        check(service.execute(SetTempo{101},page.revision).error == Error::staleRevision, "Stale edit rejected");
        const auto discarded = service.execute(AddTrack{TrackKind::midi,"Discarded"}).id;
        check(service.execute(Undo{}).ok(), "Undo added track");
        const auto replacement = service.execute(AddTrack{TrackKind::midi,"Replacement"}).id;
        check(replacement > discarded && service.execute(Redo{}).error == Error::nothingToRedo, "No ID reuse / redo branch cleared");
        for (int i=0; i<129; ++i) check(service.execute(AddMidiClip{replacement,{1,1,0},960}).ok(), "Create clips for pages");
        auto clips = service.clips(replacement,0,128);
        check(clips.items.size() == 128 && clips.nextOffset == 128
              && service.clips(replacement,128,128,clips.revision).items.size() == 1, "Clip pagination");
        const auto noOpRevision = service.snapshot().revision;
        check(service.execute(SetTempo{100}).ok() && service.snapshot().revision == noOpRevision, "No-op not in history");
        for (int i=0; i<80; ++i) check(service.execute(SetTempo{120.0 + i}).ok(), "History edits");
        int undos = 0;
        while (service.execute(Undo{}).ok()) ++undos;
        check(undos == 64, "History bounded to 64 edits");

        opendaw::engine::AudioEngine limitEngine;
        CommandService limits(limitEngine);
        for (std::size_t i=0; i<maxTracks; ++i) check(limits.execute(AddTrack{TrackKind::audio,"Track"}).ok(), "Track capacity");
        check(limits.execute(AddTrack{TrackKind::audio,"Overflow"}).error == Error::limitExceeded, "Track limit enforced");
        ProjectState dense;
        dense.nextId = maxClips + 2;
        dense.tracks.push_back({1,TrackKind::midi,"Dense",{}});
        for (std::size_t i=0; i<maxClips; ++i)
            dense.tracks[0].clips.push_back({i+2,std::string(100,'x'),{1,1,0},960});
        const auto densePath = directory / "dense.opendaw";
        check(writeProjectFile(densePath,dense,dense.nextId).ok(), "Write capacity fixture");
        check(limits.execute(LoadProject{densePath}).ok(), "Load full clip capacity");
        check(limits.execute(AddMidiClip{1,{1,1,0},960}).error == Error::limitExceeded
              && limits.execute(CopyMidiClip{2,1,{2,1,0}}).error == Error::limitExceeded, "Clip limit enforced");
        UndoHistory memoryHistory(std::make_shared<ProjectState>(dense));
        for (int i=0; i<80; ++i)
        {
            auto next = std::make_shared<ProjectState>(dense);
            next->tempoBpm = 120+i;
            memoryHistory.commit(std::move(next));
        }
        std::size_t memoryUndos = 0;
        while (memoryHistory.undo()) ++memoryUndos;
        check(memoryUndos > 0 && memoryUndos < UndoHistory::maxEdits
              && (memoryUndos+1)*estimatedBytes(*memoryHistory.current()) <= UndoHistory::maxBytes, "History memory bound");

        opendaw::engine::AudioEngine watermarkEngine;
        CommandService watermark(watermarkEngine);
        const auto removedId = watermark.execute(AddTrack{TrackKind::midi,"Removed"}).id;
        check(watermark.execute(Undo{}).ok() && !watermark.snapshot().dirty, "Undo initial state clean");
        const auto watermarkPath = directory / "watermark.opendaw";
        check(watermark.execute(SaveProject{watermarkPath}).ok() && watermark.execute(LoadProject{watermarkPath}).ok(), "Save/load watermark");
        check(watermark.execute(AddTrack{TrackKind::midi,"New"}).id > removedId, "Saved ID watermark survives Undo and reload");
        check(writeProjectFile(watermarkPath,dense,std::numeric_limits<ObjectId>::max()).ok()
              && watermark.execute(LoadProject{watermarkPath}).ok(), "Load maximum ID watermark");
        check(watermark.execute(AddTrack{TrackKind::midi,"No wrap"}).error == Error::idExhausted, "No ID wraparound");
        for (const auto& entry : std::filesystem::directory_iterator(directory))
            check(entry.path().filename().string().find(".saving-") == std::string::npos, "Staging cleaned up");
        std::cout << "Song command, history and project-file checks passed\n";
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
