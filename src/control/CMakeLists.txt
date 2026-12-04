add_library(opendaw_control STATIC AnalyzerService.cpp AutomationEditing.cpp ClipEditing.cpp StyleEditor.cpp ArrangerService.cpp KeyboardPerformance.cpp AudioExportService.cpp DefaultSoundFont.cpp AudioRecording.cpp MidiControllers.cpp MidiControllerProfiles.cpp ControlParameters.cpp MidiInputDiagnostics.cpp PresetFiles.cpp SamplerPresets.cpp SamplerPresetService.cpp InstrumentPresets.cpp InstrumentPresetService.cpp MidiRecording.cpp PluginCommands.cpp PluginService.cpp CommandService.cpp MixerCommands.cpp MixerService.cpp PatternCommands.cpp WorkspaceSettings.cpp SessionCommands.cpp MasterCommands.cpp MidiCommands.cpp MidiEventCommands.cpp MediaImporter.cpp ProjectFile.cpp UndoHistory.cpp)
target_include_directories(opendaw_control PUBLIC include)
target_sources(opendaw_control PRIVATE ClusterTracks.cpp)
target_sources(opendaw_control PRIVATE ArrangerParts.cpp DawViewPreferences.cpp SoundFontProjectFile.cpp SoundFontEditor.cpp)
target_link_libraries(opendaw_control PUBLIC opendaw_model opendaw_engine opendaw_midi opendaw_analyzer)

target_compile_definitions(opendaw_control PRIVATE OPENDAW_STYLE_DIRECTORY="${PROJECT_SOURCE_DIR}/assets/styles")
