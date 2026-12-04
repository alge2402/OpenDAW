foreach(kind Gain Sine)
    if(kind STREQUAL Sine)
        set(is_synth TRUE)
        set(code OdSi)
        set(mode 1)
        set(category Instrument)
    else()
        set(is_synth FALSE)
        set(code OdGa)
        set(mode 0)
        set(category Fx)
    endif()
    juce_add_plugin(OpenDAWQA${kind} COMPANY_NAME "OpenDAW QA" BUNDLE_ID "org.opendaw.qa.${kind}" PLUGIN_MANUFACTURER_CODE OpDa PLUGIN_CODE ${code}
        PRODUCT_NAME "OpenDAW QA ${kind}" FORMATS VST3 IS_SYNTH ${is_synth} NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE COPY_PLUGIN_AFTER_BUILD FALSE VST3_CATEGORIES ${category})
    target_sources(OpenDAWQA${kind} PRIVATE TestPlugin.cpp)
    target_link_libraries(OpenDAWQA${kind} PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
    target_compile_definitions(OpenDAWQA${kind} PRIVATE QA_SYNTH=${mode} JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    if(MSVC)
        target_compile_options(OpenDAWQA${kind} PRIVATE /utf-8)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_BUILD_TYPE STREQUAL "Debug")
        # Match Windows' separate PDB layout: compiler debug data is not a
        # plugin runtime asset. Keep every runtime byte in scanner signatures,
        # and preserve all Debug code/assertions and the original QA budgets.
        find_program(opendaw_objcopy NAMES objcopy REQUIRED)
        set(qa_symbols "${CMAKE_CURRENT_BINARY_DIR}/symbols/${CMAKE_BUILD_TYPE}/OpenDAWQA${kind}.debug")
        add_custom_command(TARGET OpenDAWQA${kind}_VST3 POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/symbols/${CMAKE_BUILD_TYPE}"
            COMMAND "${opendaw_objcopy}" --only-keep-debug "$<TARGET_FILE:OpenDAWQA${kind}_VST3>" "${qa_symbols}"
            COMMAND "${opendaw_objcopy}" --strip-debug "$<TARGET_FILE:OpenDAWQA${kind}_VST3>"
            COMMAND "${opendaw_objcopy}" "--add-gnu-debuglink=${qa_symbols}" "$<TARGET_FILE:OpenDAWQA${kind}_VST3>"
            BYPRODUCTS "${qa_symbols}" VERBATIM)
    endif()
endforeach()
foreach(kind Crash Hang Modal Busy)
    add_library(OpenDAWQA${kind} MODULE FaultModule.cpp)
    set_target_properties(OpenDAWQA${kind} PROPERTIES PREFIX "" SUFFIX ".vst3")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(fault_bundle "${CMAKE_CURRENT_BINARY_DIR}/OpenDAWQA${kind}.vst3")
        set_target_properties(OpenDAWQA${kind} PROPERTIES
            SUFFIX ".so"
            LIBRARY_OUTPUT_DIRECTORY "${fault_bundle}/Contents/${CMAKE_SYSTEM_PROCESSOR}-linux"
            OPENDAW_TEST_PLUGIN_PATH "${fault_bundle}")
    elseif(APPLE)
        set_target_properties(OpenDAWQA${kind} PROPERTIES
            BUNDLE TRUE BUNDLE_EXTENSION "vst3" SUFFIX ""
            OPENDAW_TEST_PLUGIN_PATH "$<TARGET_BUNDLE_DIR:OpenDAWQA${kind}>")
    else()
        set_property(TARGET OpenDAWQA${kind} PROPERTY OPENDAW_TEST_PLUGIN_PATH "$<TARGET_FILE:OpenDAWQA${kind}>")
    endif()
    if(kind STREQUAL Busy)
        target_compile_definitions(OpenDAWQA${kind} PRIVATE QA_BUSY=1)
    endif()
    if(kind STREQUAL Crash)
        target_compile_definitions(OpenDAWQA${kind} PRIVATE QA_CRASH=1)
    endif()
    if(kind STREQUAL Modal)
        target_compile_definitions(OpenDAWQA${kind} PRIVATE QA_MODAL=1)
        if(WIN32)
            target_link_libraries(OpenDAWQA${kind} PRIVATE user32)
        endif()
    endif()
endforeach()
