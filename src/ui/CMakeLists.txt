# Sources are compiled once in the desktop target; no duplicate JUCE module builds.
add_library(opendaw_ui INTERFACE)
juce_add_binary_data(opendaw_translations NAMESPACE OpenDAWTranslations HEADER_NAME OpenDAWTranslations.h
    SOURCES "${PROJECT_SOURCE_DIR}/assets/localization/en-US.json" "${PROJECT_SOURCE_DIR}/assets/localization/de-DE.json")
target_link_libraries(opendaw_ui INTERFACE opendaw_translations)
juce_add_binary_data(opendaw_brand NAMESPACE OpenDAWBrand HEADER_NAME OpenDAWBrand.h
    SOURCES "${PROJECT_SOURCE_DIR}/assets/icons/OpenDAW_Linux_Icons/opendaw-512.png")
target_link_libraries(opendaw_ui INTERFACE opendaw_brand)
juce_add_binary_data(opendaw_fonts NAMESPACE OpenDAWFonts HEADER_NAME OpenDAWFonts.h SOURCES
    "${PROJECT_SOURCE_DIR}/assets/fonts/NotoSansArabic.ttf"
    "${PROJECT_SOURCE_DIR}/assets/fonts/NotoSansHebrew.ttf"
    "${PROJECT_SOURCE_DIR}/assets/fonts/NotoSansDevanagari.ttf"
    "${PROJECT_SOURCE_DIR}/assets/fonts/NotoSansKR.ttf"
    "${PROJECT_SOURCE_DIR}/assets/fonts/NotoSansThai.ttf")
target_link_libraries(opendaw_ui INTERFACE opendaw_fonts)
target_compile_definitions(opendaw_ui INTERFACE OPENDAW_VERSION="${PROJECT_VERSION}")
target_sources(opendaw_ui INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/AboutDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/FontSupport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ClusterSettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/HostResourceView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/RemotePluginControl.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/RemoteEditorView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DjDeckMeter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ArrangerPartControls.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SoundFontEditorCanvas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SoundFontEditorView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MainSoundFontEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DjView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DjPanels.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Localization.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/AnalyzerPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/AnalyzerNavigation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ExportMetadataUITests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SongMetadataPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/LoopExportUITests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/AudioExportPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/FollowPlayhead.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/AiSettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MidiSongInformation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MarkerList.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SongNavigation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SamplerPresetBar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SamplerEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SampleBrowser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SamplerZonesView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MidiControllerMappingsView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MidiSettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PluginBrowser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/InstrumentPresetPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PluginAutomationLane.cpp
    $<$<PLATFORM_ID:Windows>:${CMAKE_CURRENT_SOURCE_DIR}/StyleEditorView.cpp>
    $<$<PLATFORM_ID:Linux>:${CMAKE_CURRENT_SOURCE_DIR}/StyleEditorView.cpp>
    ${CMAKE_CURRENT_SOURCE_DIR}/KeyboardArrangerView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/KeyboardPerformanceView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MainComponent.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/RemoteHostView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MainClusterNavigation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/InstrumentBrowser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SessionView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SessionUITests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SoundFontUITests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/LifetimeUITests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PatternWorkspace.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PatternUITests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/AudioSettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DspSettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DspMonitor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/AudioUITests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/TransportBar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/WorkspacePanels.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ArrangerCluster.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ArrangerAudio.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ArrangerView.cpp ${CMAKE_CURRENT_SOURCE_DIR}/ArrangerClipEditing.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ArrangerAutomation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MixerUITests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/TrackAutomationView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ChannelEffectsView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MixerView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MasterTrackView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MainMenus.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/UserManual.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ManagedMcp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/McpServerSettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MainMcpServer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MidiControllerView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ControllerUITests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PianoRollView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PianoRollTests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PianoAutomationSyncTests.cpp
)
target_include_directories(opendaw_ui INTERFACE include)
target_link_libraries(opendaw_ui INTERFACE opendaw_bridge opendaw_control juce::juce_gui_basics juce::juce_audio_utils)
