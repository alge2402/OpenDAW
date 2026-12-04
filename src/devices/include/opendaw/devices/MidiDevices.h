#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#if JUCE_LINUX
#include <unistd.h>
#endif

namespace opendaw::devices
{
// Control/message threads only. ALSA-less environments such as WSLg still
// support synthetic MIDI; do not initialise JUCE's sequencer enumeration when
// no accessible kernel sequencer exists. Recheck on every explicit rescan.
inline bool midiBackendAvailable() noexcept
{
#if JUCE_LINUX
    return ::access("/dev/snd/seq", R_OK | W_OK) == 0;
#else
    return true;
#endif
}
inline juce::Array<juce::MidiDeviceInfo> availableMidiInputs()
{
    return midiBackendAvailable() ? juce::MidiInput::getAvailableDevices()
                                  : juce::Array<juce::MidiDeviceInfo>{};
}
inline juce::Array<juce::MidiDeviceInfo> availableMidiOutputs()
{
    return midiBackendAvailable() ? juce::MidiOutput::getAvailableDevices()
                                  : juce::Array<juce::MidiDeviceInfo>{};
}
}
