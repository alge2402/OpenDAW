#pragma once
#include <opendaw/model/ProjectState.h>
#include <string>

namespace opendaw::model
{
// These are presentation conventions, never changes to stored MIDI pitches.
inline bool validMiddleCOctave(int value) noexcept { return value == 3 || value == 4; }
inline std::string midiNoteName(int pitch, int middleCOctave = 4)
{
    if (pitch < 0 || pitch > 127 || !validMiddleCOctave(middleCOctave)) return "?";
    static constexpr const char* names[]{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    return std::string(names[pitch % 12]) + std::to_string(pitch / 12 + middleCOctave - 5);
}
inline constexpr int maxMidiTranspose = 48;
inline bool validMidiTranspose(int semitones) noexcept { return semitones >= -maxMidiTranspose && semitones <= maxMidiTranspose; }
inline int transposedMidiPitch(int pitch, int semitones) noexcept
{
    // Omit out-of-range notes, rather than wrapping or merging them at an edge.
    if (pitch < 0 || pitch > 127 || semitones < -96 || semitones > 96) return -1;
    const auto result = pitch + semitones;
    return result >= 0 && result <= 127 ? result : -1;
}
inline int effectiveMidiTranspose(const ProjectState& project, const Track& track) noexcept
{
    int result = track.midiTranspose;
    for (const auto& slot : project.plugins)
        if (slot.instrument && slot.channel == track.id) { result += slot.midiTranspose; break; }
    return result;
}
}
