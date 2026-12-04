#include <opendaw/model/ProjectState.h>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace { void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); } }
int main()
{
    using namespace opendaw::model;
    try
    {
        check(ticksPerQuarter == 960 && ticksPerBar({4,4}) == 3840, "960 PPQ / 4-4 bar");
        check(ticksPerBeat({7,8}) == 480 && ticksPerBar({7,8}) == 3360, "Denominator beat");
        for (auto meter : { TimeSignature{4,4}, {3,4}, {7,8}, {32,32}, {1,1} })
            for (Tick tick : { Tick{0}, Tick{1}, Tick{960}, Tick{1234567}, maxTimelineTicks })
                check(toTicks(fromTicks(tick, meter), meter) == tick, "Time conversion round trip");
        check(toTicks({2,3,17}, {4,4}) == 5777, "BBT absolute tick conversion");
        for (auto position : {MusicalPosition{0,1,0}, {1,0,0}, {1,5,0}, {1,1,-1}, {1,1,960},
                              {std::numeric_limits<std::int64_t>::max(),1,0}})
            check(!toTicks(position, {4,4}), "Reject invalid / overflowing position");
        check(!validTimeSignature({0,4}) && !validTimeSignature({4,3}) && !validTimeSignature({33,4}), "Reject meter");
        check(!validClipRange({1,1,0}, 0, {4,4}) && !validClipRange({1,1,0}, -1, {4,4}), "Positive length");
        check(!validClipRange(fromTicks(maxTimelineTicks, {4,4}), 1, {4,4}), "Timeline end");
        check(validName("Piano \"A\" \\ Bus"), "Escapable name");
        check(validName("Gr\xc3\xbc\xc3\x9f\x65"), "UTF-8 name");
        check(!validName("") && !validName("   ") && !validName("a\nb") && !validName(std::string(129,'x')),
              "Invalid names");
        check(!validName("\xc0\xaf") && !validName("\xed\xa0\x80") && !validName("\xf4\x90\x80\x80"), "Invalid UTF-8");
        ProjectState project;
        check(validProject(project), "Empty song valid");
        project.nextId = 3;
        project.tracks.push_back({1, TrackKind::midi, "Piano", {{2,"Verse",{2,1,0},960}}});
        check(validProject(project) && clipCount(project) == 1, "Valid song");
        project.tracks[0].clips[0].id = 1;
        check(!validProject(project), "IDs unique across tracks and clips");
        project.tracks[0].clips[0].id = 2;
        project.tracks[0].kind = TrackKind::audio;
        check(!validProject(project), "No MIDI clips on audio tracks");
        std::cout << "Song model checks passed\n";
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
