# The pinned JUCE rcfile rule omits its Info.txt input dependency. Existing
# build trees can consequently retain an old Windows file/product version.
function(opendaw_track_juce_version target)
    if(WIN32)
        get_target_property(code_directory ${target} JUCE_GENERATED_SOURCES_DIRECTORY)
        get_target_property(info_file ${target} JUCE_INFO_FILE)
        if(NOT code_directory OR NOT info_file)
            message(FATAL_ERROR "JUCE version-resource inputs missing for ${target}")
        endif()
        add_custom_command(OUTPUT "${code_directory}/${target}_resources.rc"
            APPEND DEPENDS "${info_file}")
    endif()
endfunction()
