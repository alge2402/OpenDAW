#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/Result.h>
namespace opendaw::ui::l10n
{
inline Text errorText(control::Error error)
{
    switch(error)
    {
        case control::Error::none:return tr("error.none");
        case control::Error::invalidTempo:return tr("error.invalidTempo");
        case control::Error::batchTooLarge:return tr("error.batchTooLarge");
        case control::Error::resultBufferTooSmall:return tr("error.resultBufferTooSmall");
        case control::Error::invalidName:return tr("error.invalidName");
        case control::Error::invalidTimeSignature:return tr("error.invalidTimeSignature");
        case control::Error::invalidTrackKind:return tr("error.invalidTrackKind");
        case control::Error::trackNotFound:return tr("error.trackNotFound");
        case control::Error::clipNotFound:return tr("error.clipNotFound");
        case control::Error::midiTrackRequired:return tr("error.midiTrackRequired");
        case control::Error::invalidPosition:return tr("error.invalidPosition");
        case control::Error::invalidLength:return tr("error.invalidLength");
        case control::Error::limitExceeded:return tr("error.limitExceeded");
        case control::Error::idExhausted:return tr("error.idExhausted");
        case control::Error::nothingToUndo:return tr("error.nothingToUndo");
        case control::Error::nothingToRedo:return tr("error.nothingToRedo");
        case control::Error::invalidPage:return tr("error.invalidPage");
        case control::Error::staleRevision:return tr("error.staleRevision");
        case control::Error::ioFailure:return tr("error.ioFailure");
        case control::Error::invalidProject:return tr("error.invalidProject");
        case control::Error::unsupportedVersion:return tr("error.unsupportedVersion");
        case control::Error::allocationFailure:return tr("error.allocationFailure");
        case control::Error::internalFailure:return tr("error.internalFailure");
        case control::Error::invalidMixerParameter:return tr("error.invalidMixerParameter");
        case control::Error::invalidAutomationPoint:return tr("error.invalidAutomationPoint");
        case control::Error::automationConflict:return tr("error.automationConflict");
        case control::Error::pointNotFound:return tr("error.pointNotFound");
        case control::Error::effectNotFound:return tr("error.effectNotFound");
        case control::Error::invalidNote:return tr("error.invalidNote");
        case control::Error::noteNotFound:return tr("error.noteNotFound");
        case control::Error::duplicateNoteId:return tr("error.duplicateNoteId");
        case control::Error::invalidQuantization:return tr("error.invalidQuantization");
        case control::Error::busy:return tr("error.busy");
        case control::Error::audioTrackRequired:return tr("error.audioTrackRequired");
        case control::Error::invalidAudioFile:return tr("error.invalidAudioFile");
        case control::Error::engineUnavailable:return tr("error.engineUnavailable");
        case control::Error::invalidMidiEvent:return tr("error.invalidMidiEvent");
        case control::Error::midiEventNotFound:return tr("error.midiEventNotFound");
        case control::Error::duplicateMidiEventId:return tr("error.duplicateMidiEventId");
        case control::Error::invalidTempoMap:return tr("error.invalidTempoMap");
        case control::Error::invalidMidiFile:return tr("error.invalidMidiFile");
        case control::Error::unsupportedMidiFile:return tr("error.unsupportedMidiFile");
        case control::Error::midiQuantizationFailure:return tr("error.midiQuantizationFailure");
        case control::Error::patternNotFound:return tr("error.patternNotFound");
        case control::Error::groupNotFound:return tr("error.groupNotFound");
        case control::Error::slotNotFound:return tr("error.slotNotFound");
        case control::Error::instanceNotFound:return tr("error.instanceNotFound");
        case control::Error::patternInUse:return tr("error.patternInUse");
        case control::Error::invalidPattern:return tr("error.invalidPattern");
        case control::Error::duplicateStep:return tr("error.duplicateStep");
        case control::Error::fontNotFound:return tr("error.fontNotFound");
        case control::Error::fontInUse:return tr("error.fontInUse");
        case control::Error::invalidInstrument:return tr("error.invalidInstrument");
        case control::Error::sceneNotFound:return tr("error.sceneNotFound");
        case control::Error::invalidScene:return tr("error.invalidScene");
        case control::Error::launchRejected:return tr("error.launchRejected");
        case control::Error::invalidPlugin:return tr("error.invalidPlugin");
        case control::Error::pluginNotFound:return tr("error.pluginNotFound");
        case control::Error::unsupportedPluginBus:return tr("error.unsupportedPluginBus");
        case control::Error::invalidPluginParameter:return tr("error.invalidPluginParameter");
        case control::Error::pluginUnavailable:return tr("error.pluginUnavailable");
        case control::Error::pluginStateInvalid:return tr("error.pluginStateInvalid");
        case control::Error::invalidSoundFont:return tr("error.invalidSoundFont");
        case control::Error::soundFontTooLarge:return tr("error.soundFontTooLarge");
        case control::Error::invalidPresetId:return tr("error.invalidPresetId");
        case control::Error::presetNotFound:return tr("error.presetNotFound");
        case control::Error::operationCancelled:return tr("error.operationCancelled");
        case control::Error::pluginIdentityMismatch:return tr("error.pluginIdentityMismatch");
        case control::Error::invalidSamplerPreset:return tr("error.invalidSamplerPreset");
        case control::Error::clusterExportUnsynchronized:
        case control::Error::clusterExportRenderRequired:return Text(control::errorMessage(error));
    }
    return tr("error.unknown");
}
inline juce::String errorText(const control::Result& result)
{
    return result.message.empty()?juce::String(errorText(result.error)):juce::String::fromUTF8(result.message.c_str());
}
}
