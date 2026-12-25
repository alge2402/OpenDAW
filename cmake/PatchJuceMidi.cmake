# Reviewed adaptations for the pinned JUCE revision. Only project-local sources.
function(opendaw_patch_midi source)
    set(path "${source}/modules/juce_audio_processors_headless/format_types/juce_VST3PluginFormatImpl.h")
    file(READ "${path}" content)
    if(NOT content MATCHES "OPENDAW bounded MIDI output")
        string(REPLACE "class VST3PluginInstanceHeadless;" "extern \"C\" void opendawVst3HostEvent (int, int) noexcept;\nclass VST3PluginInstanceHeadless;" content "${content}")
        string(REPLACE "if (! processLock.isLocked()) { buffer.clear(); midiMessages.clear(); return; }" "if (! processLock.isLocked()) { opendawVst3HostEvent (2, 1); buffer.clear(); midiMessages.clear(); return; }" content "${content}")
        set(original "MidiEventList::toMidiBuffer (midiMessages, *midiOutputs);")
        string(FIND "${content}" "${original}" found)
        if(found LESS 0)
            message(FATAL_ERROR "Pinned JUCE MIDI output conversion changed")
        endif()
        string(REPLACE "${original}" "// OPENDAW bounded MIDI output: no downstream MIDI routing in 0.8.\n        if (const auto count = midiOutputs->getEventCount()) opendawVst3HostEvent (0, count);" content "${content}")
        file(WRITE "${path}" "${content}")
    endif()
    # OPENDAW diagnostic hooks run only during module loading, never rendering.
    file(READ "${path}" content)
    if(NOT content MATCHES "OPENDAW module diagnostics")
        set(original "        if (library.open (dllFile.getFullPathName()))\n        {")
        string(FIND "${content}" "${original}" found)
        if(found LESS 0)
            message(FATAL_ERROR "Pinned JUCE module loader changed")
        endif()
        string(REPLACE "class VST3PluginInstanceHeadless;" "// OPENDAW module diagnostics\nextern \"C\" void opendawVst3DiagnosticPhase (const char*) noexcept;\nclass VST3PluginInstanceHeadless;" content "${content}")
        string(REPLACE "${original}" "        opendawVst3DiagnosticPhase (\"DLL_LOAD_BEGIN\");\n${original}\n            opendawVst3DiagnosticPhase (\"DLL_LOADED\");" content "${content}")
        file(WRITE "${path}" "${content}")
    endif()
    set(common "${source}/modules/juce_audio_processors_headless/format_types/juce_VST3Common.h")
    file(READ "${common}" content)
    if(NOT content MATCHES "OPENDAW bounded event storage")
        string(REPLACE "class MidiEventList  : public Steinberg::Vst::IEventList" "#if JUCE_PLUGINHOST_VST3\nextern \"C\" void opendawVst3HostEvent (int, int) noexcept;\n#endif\nclass MidiEventList  : public Steinberg::Vst::IEventList" content "${content}")
        string(REPLACE "MidiEventList() = default;" "// OPENDAW bounded event storage, one render consumer as required by VST3.\n    MidiEventList() { events.ensureStorageAllocated (2048); }" content "${content}")
        string(REPLACE "        events.add (e);\n        return Steinberg::kResultTrue;" "        if (events.size() >= 2048) {\n#if JUCE_PLUGINHOST_VST3\n            opendawVst3HostEvent (1, 1);\n#endif\n            return Steinberg::kResultFalse;\n        }\n        events.add (e);\n        return Steinberg::kResultTrue;" content "${content}")
        string(REPLACE "Array<Steinberg::Vst::Event, CriticalSection> events;" "Array<Steinberg::Vst::Event, DummyCriticalSection> events;" content "${content}")
        string(REPLACE "        const auto msg = metadata.getMessage();" "        // OPENDAW: long SysEx borrows the already reserved MidiBuffer storage.\n        if (metadata.numBytes > 3 && metadata.data[0] == 0xf0) {\n            Steinberg::Vst::Event event {}; event.type = Steinberg::Vst::Event::kDataEvent;\n            event.busIndex = 0; event.sampleOffset = metadata.samplePosition;\n            event.data.bytes = metadata.data; event.data.size = (Steinberg::uint32) metadata.numBytes;\n            event.data.type = Steinberg::Vst::DataEvent::kMidiSysEx; result.addEvent (event); return;\n        }\n        const auto msg = metadata.getMessage();" content "${content}")
        string(REPLACE "        if (controlParamID != Steinberg::Vst::kNoParamId)\n            callback (controlParamID, (float) controlEvent->paramValue, msg.getTimeStamp());" "        if (controlParamID != Steinberg::Vst::kNoParamId)\n            callback (controlParamID, (float) controlEvent->paramValue, msg.getTimeStamp());\n#if JUCE_PLUGINHOST_VST3\n        else opendawVst3HostEvent (3, 1);\n#endif" content "${content}")
        file(WRITE "${common}" "${content}")
    endif()
    opendaw_patch_vst3_transport("${path}" "${common}")
endfunction()

function(opendaw_patch_vst3_transport implementation common)
    get_filename_component(format_dir "${common}" DIRECTORY)
    configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../src/plugins/include/opendaw/plugins/Vst3Block.h"
                   "${format_dir}/opendaw_Vst3Block.h" COPYONLY)
    file(READ "${common}" content)
    if(NOT content MATCHES "OPENDAW transport note tracking")
        string(REPLACE "#include <juce_audio_processors_headless/utilities/juce_FlagCache.h>"
                       "#include <juce_audio_processors_headless/utilities/juce_FlagCache.h>
#include \"opendaw_Vst3Block.h\"
#include <array>" content "${content}")
        set(tracking [==[
// OPENDAW transport note tracking. JUCE routes host MIDI to input event bus zero.
struct OpenDawVst3Notes
{
    using Event = Steinberg::Vst::Event;
    struct Note
    {
        std::uint64_t key{}, order{};
        Steinberg::int32 id{};
        Steinberg::int16 channel{}, pitch{};
    };

    void identify (Event& event, std::uint64_t key) noexcept
    {
        if (event.type == Event::kNoteOnEvent)
        {
            for (auto& note : held)
            {
                if (note.id != 0)
                    continue;

                // Positive signed IDs, independent of the 64-bit render note key.
                sequence = sequence == 0x7fffffff ? 1 : sequence + 1;
                event.noteOn.noteId = sequence;
                note = { key, ++order, sequence, event.noteOn.channel, event.noteOn.pitch };
                break;
            }
        }
        else if (event.type == Event::kNoteOffEvent)
        {
            Note* found = nullptr;
            for (auto& note : held)
            {
                if (note.id != 0 && note.channel == event.noteOff.channel && note.pitch == event.noteOff.pitch
                     && (key == 0 || note.key == key) && (found == nullptr || note.order < found->order))
                    found = &note;
            }

            if (found != nullptr)
            {
                event.noteOff.noteId = found->id;
                found->id = 0;
            }
        }
    }

    void release (Steinberg::Vst::IEventList& events, int channel, int sampleOffset) noexcept
    {
        for (auto& note : held)
        {
            if (note.id == 0 || (channel >= 0 && note.channel != channel))
                continue;

            Event off {};
            off.type = Event::kNoteOffEvent;
            off.sampleOffset = sampleOffset;
            off.noteOff.channel = note.channel;
            off.noteOff.pitch = note.pitch;
            off.noteOff.noteId = note.id;
            if (events.addEvent (off) == Steinberg::kResultTrue)
                note.id = 0;
        }
    }

    std::array<Note, 512> held {};
    std::uint64_t order{};
    Steinberg::int32 sequence{};
};

]==])
        string(REPLACE "class MidiEventList  : public Steinberg::Vst::IEventList"
                       "${tracking}class MidiEventList  : public Steinberg::Vst::IEventList" content "${content}")
        string(REPLACE "                                       Callback&& callback)
    {
        toEventList (result, midiBuffer, &mapping, callback);"
                       "                                       Callback&& callback, OpenDawVst3Notes& notes)
    {
        toEventList (result, midiBuffer, &mapping, callback, &notes);"
                       content "${content}")
        string(REPLACE "                                    Callback&& callback)
    {
        // OPENDAW: long SysEx"
                       "                                    Callback&& callback, OpenDawVst3Notes* notes, std::uint64_t noteKey)
    {
        // OPENDAW: long SysEx"
                       content "${content}")
        string(REPLACE "        if (sendMappedParameter (msg, midiMapping, std::forward<Callback> (callback)))"
                       "        if (notes != nullptr && msg.isController() && (msg.getControllerNumber() == 120 || msg.getControllerNumber() == 123))
            notes->release (result, msg.getChannel() - 1, metadata.samplePosition);

        if (sendMappedParameter (msg, midiMapping, std::forward<Callback> (callback)))"
                       content "${content}")
        string(REPLACE "        result.addEvent (*maybeEvent);"
                       "        if (notes != nullptr && result.getEventCount() < 2048)
            notes->identify (*maybeEvent, noteKey);

        result.addEvent (*maybeEvent);"
                       content "${content}")
        string(REPLACE "                             Callback&& callback)
    {
        enum { maxNumEvents"
                       "                             Callback&& callback, OpenDawVst3Notes* notes = nullptr)
    {
        enum { maxNumEvents"
                       content "${content}")
        string(REPLACE "            processMidiMessage (result, metadata, midiMapping, std::forward<Callback> (callback));"
                       "            const auto* block = notes != nullptr ? opendaw::plugins::currentVst3Block : nullptr;
            const auto index = static_cast<std::size_t> (numEvents - 1);
            const auto key = block != nullptr && index < block->noteKeys.size() ? block->noteKeys[index] : 0;
            processMidiMessage (result, metadata, midiMapping, std::forward<Callback> (callback), notes, key);"
                       content "${content}")
        string(REPLACE "        for (const auto metadata : midiBuffer)
        {
            if (++numEvents"
                       "        if (notes != nullptr && opendaw::plugins::currentVst3Block != nullptr && opendaw::plugins::currentVst3Block->stop)
        {
            notes->release (result, -1, 0);
            for (int channel = 1; channel <= 16; ++channel)
                for (const auto cc : { 64, 66, 69, 123, 120 })
                    sendMappedParameter (MidiMessage::controllerEvent (channel, cc, 0), midiMapping, callback);
        }

        for (const auto metadata : midiBuffer)
        {
            if (++numEvents"
                       content "${content}")
        if(NOT content MATCHES "callback, &notes" OR NOT content MATCHES "callback\\), notes, key" OR NOT content MATCHES "notes->release \\(result, -1")
            message(FATAL_ERROR "Pinned JUCE MIDI conversion changed")
        endif()
        file(WRITE "${common}" "${content}")
    endif()
    file(READ "${implementation}" content)
    if(NOT content MATCHES "OPENDAW transport DSP flush")
        string(REPLACE "    Vst::ProcessContext timingInfo;" "    OpenDawVst3Notes transportNotes;
    Vst::ProcessContext timingInfo;" content "${content}")
        string(REPLACE "                                                  midiMessageCallback);" "                                                  midiMessageCallback, transportNotes);" content "${content}")
        string(REPLACE "        processor->process (data);" [==[        processor->process (data);

        if (auto* block = opendaw::plugins::currentVst3Block; block != nullptr && block->stop)
        {
            // OPENDAW transport DSP flush: finish the stopped-context MIDI
            // block first, then clear the processing state without setActive
            // or reapplying a preset/component state.
            processor->setProcessing (false);
            processor->setProcessing (true);
            block->processed = true;
        }]==] content "${content}")
        if(NOT content MATCHES "OPENDAW transport DSP flush" OR NOT content MATCHES "midiMessageCallback, transportNotes")
            message(FATAL_ERROR "Pinned JUCE processor call changed")
        endif()
        file(WRITE "${implementation}" "${content}")
    endif()
endfunction()
