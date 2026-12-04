#pragma once
#include <cstdint>
#include <string>

namespace opendaw::control
{
enum class Error
{
    none, invalidTempo, batchTooLarge, resultBufferTooSmall, invalidName, invalidTimeSignature,
    invalidTrackKind, trackNotFound, clipNotFound, midiTrackRequired, invalidPosition, invalidLength,
    limitExceeded, idExhausted, nothingToUndo, nothingToRedo, invalidPage, staleRevision,
    ioFailure, invalidProject, unsupportedVersion, allocationFailure, internalFailure,
    invalidMixerParameter, invalidAutomationPoint, automationConflict, pointNotFound, effectNotFound,
    invalidNote, noteNotFound, duplicateNoteId, invalidQuantization,busy,audioTrackRequired,invalidAudioFile,engineUnavailable,
    invalidMidiEvent,midiEventNotFound,duplicateMidiEventId,invalidTempoMap,invalidMidiFile,unsupportedMidiFile,midiQuantizationFailure,
    patternNotFound,groupNotFound,slotNotFound,instanceNotFound,patternInUse,invalidPattern,duplicateStep,fontNotFound,fontInUse,invalidInstrument,sceneNotFound,invalidScene,launchRejected,
    invalidPlugin,pluginNotFound,unsupportedPluginBus,invalidPluginParameter,pluginUnavailable,pluginStateInvalid,
    invalidSoundFont,soundFontTooLarge,invalidPresetId,presetNotFound,operationCancelled,pluginIdentityMismatch,invalidSamplerPreset,
    clusterExportUnsynchronized,clusterExportRenderRequired,
    pluginProgramUnavailable,pluginPresetRejected,pluginPresetUnconfirmed,pluginPresetRollbackFailed,
    editorWindowNotAuthorized,editorWindowClosed,editorWindowHandleInvalid,editorTargetNotFocused,
    editorModalDialogBlocking,editorInputQueueFull,editorHostSessionMismatch
};
struct Result
{
    Error error { Error::none };
    std::uint64_t id {};
    std::string message {};
    [[nodiscard]] bool ok() const noexcept { return error == Error::none; }
};
[[nodiscard]] const char* errorMessage(Error) noexcept;
}
