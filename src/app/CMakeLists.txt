include("${PROJECT_SOURCE_DIR}/cmake/AppIcons.cmake")
set(opendaw_platform_args)
if(APPLE AND NOT IOS)
    file(READ "${PROJECT_SOURCE_DIR}/cmake/OpenDAWIcon.plist" opendaw_icon_plist)
    list(APPEND opendaw_platform_args PLIST_TO_MERGE "${opendaw_icon_plist}")
    list(APPEND opendaw_platform_args MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "OpenDAW uses an audio input only when you select a device for recording or monitoring.")
endif()

juce_add_gui_app(OpenDAW
    COMPANY_NAME "OpenDAW"
    BUNDLE_ID "org.opendaw.desktop"
    PRODUCT_NAME "OpenDAW"
    VERSION "${PROJECT_VERSION}"
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE
    ${opendaw_platform_args}
)
opendaw_configure_app_icons(OpenDAW)
opendaw_track_juce_version(OpenDAW)
if(APPLE AND NOT IOS)
    target_sources(OpenDAW PRIVATE ${PROJECT_SOURCE_DIR}/tests/ClusterPairingSaveMac.cpp)
endif()
add_dependencies(OpenDAW OpenDAWClusterCompute)
add_custom_command(TARGET OpenDAW POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenDAWClusterCompute>" "$<TARGET_FILE_DIR:OpenDAW>/")

if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    juce_add_binary_data(opendaw_app_icon NAMESPACE OpenDAWIconData HEADER_NAME OpenDAWIcon.h
        SOURCES "${PROJECT_SOURCE_DIR}/assets/icons/Leuchtendes Musik- und Waveform-Icon.png")
    target_link_libraries(OpenDAW PRIVATE opendaw_app_icon)
endif()
target_sources(OpenDAW PRIVATE Main.cpp ${PROJECT_SOURCE_DIR}/tests/SamplerIntegrationTests.cpp ${PROJECT_SOURCE_DIR}/tests/InstrumentPresetIntegrationTests.cpp ${PROJECT_SOURCE_DIR}/tests/Vst3IntegrationTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/LocalizationTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/Languages40Tests.cpp
    ${PROJECT_SOURCE_DIR}/tests/Hotfix1UITests.cpp
    ${PROJECT_SOURCE_DIR}/tests/AutomationLayoutTests.cpp
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/DjGuiTests.cpp>
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/Phase5dGuiTests.cpp>
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/Phase5aGuiTests.cpp>
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/Sf2GuiTests.cpp>
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/DjVst3Tests.cpp>
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/StyleEditorUITests.cpp>
    ${PROJECT_SOURCE_DIR}/tests/ArrangerAudioUITests.cpp
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/ProjectRestoreTests.cpp>
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/AutomationCurveGuiTests.cpp>
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/PianoAutomationSyncTests.cpp>
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/McpAutomationGuiTests.cpp>
    $<$<PLATFORM_ID:Windows>:${PROJECT_SOURCE_DIR}/tests/ClipEditingGuiTests.cpp>
    ${PROJECT_SOURCE_DIR}/tests/SamplerWindowTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/MidiPitchIntegrationTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/MidiControllerIntegrationTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/MidiInputDiagnosticsIntegrationTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/GuiHangTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/EditorIntegrationTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/PluginProgressTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/CursorInputTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/ParameterRangeTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/PluginLoadStabilityTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/Fm8IntegrationTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/PluginCompatibilityTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/NativePluginProbe.cpp
    ${PROJECT_SOURCE_DIR}/tests/AccessibilityLifetimeTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/DeviceThreadTests.cpp ${PROJECT_SOURCE_DIR}/tests/ScannerStabilityTests.cpp)
target_include_directories(OpenDAW PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_sources(OpenDAW PRIVATE
    $<$<PLATFORM_ID:Linux>:${PROJECT_SOURCE_DIR}/tests/DjGuiTests.cpp>
    $<$<PLATFORM_ID:Linux>:${PROJECT_SOURCE_DIR}/tests/Phase5dGuiTests.cpp>
    $<$<PLATFORM_ID:Linux>:${PROJECT_SOURCE_DIR}/tests/Phase5aGuiTests.cpp>
    $<$<PLATFORM_ID:Linux>:${PROJECT_SOURCE_DIR}/tests/Sf2GuiTests.cpp>
    $<$<PLATFORM_ID:Linux>:${PROJECT_SOURCE_DIR}/tests/DjVst3Tests.cpp>
    $<$<PLATFORM_ID:Linux>:${PROJECT_SOURCE_DIR}/tests/StyleEditorUITests.cpp>)
target_sources(OpenDAW PRIVATE ${PROJECT_SOURCE_DIR}/tests/AnalyzerGuiTests.cpp)
target_sources(OpenDAW PRIVATE ${PROJECT_SOURCE_DIR}/tests/ClusterGuiTests.cpp)
target_sources(OpenDAW PRIVATE ${PROJECT_SOURCE_DIR}/tests/ClusterC38Lan.cpp)
if(WIN32)
 target_sources(OpenDAW PRIVATE ${PROJECT_SOURCE_DIR}/tests/TrackFxGuiTests.cpp)
endif()
target_compile_definitions(OpenDAW PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
# Keep debug assertions visible to the device regression tests without a debugger.
target_compile_definitions(OpenDAW PRIVATE $<$<CONFIG:Debug>:JUCE_LOG_ASSERTIONS=1>)
target_link_libraries(OpenDAW PRIVATE opendaw_ui opendaw_devices opendaw_plugins juce::juce_recommended_config_flags)
add_custom_target(OpenDAWScannerRuntime
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:OpenDAW>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenDAWPluginScanner>" "$<TARGET_FILE_DIR:OpenDAW>/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenDAWMCPServer>" "$<TARGET_FILE_DIR:OpenDAW>/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenDAWMP3Encoder>" "$<TARGET_FILE_DIR:OpenDAW>/"
    DEPENDS OpenDAWPluginScanner OpenDAWMCPServer OpenDAWMP3Encoder)
add_dependencies(OpenDAW OpenDAWScannerRuntime)
if(WIN32 OR APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_custom_target(OpenDAWLocalizationRuntime
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/assets/localization" "$<TARGET_FILE_DIR:OpenDAW>/localization")
    add_dependencies(OpenDAW OpenDAWLocalizationRuntime)
endif()
target_compile_definitions(OpenDAW PRIVATE
    OPENDAW_PROJECT_DIRECTORY="${PROJECT_SOURCE_DIR}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)
if(MSVC)
    target_compile_options(OpenDAW PRIVATE /utf-8)
endif()
opendaw_configure_linux_event_loop(OpenDAW)

target_sources(OpenDAW PRIVATE ${PROJECT_SOURCE_DIR}/tests/SignalVst3Tests.cpp)
