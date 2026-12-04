# Guard queued callbacks through JUCE's public Linux FD API without modifying
# the pinned JUCE sources. GNU/Clang with libstdc++ use these Itanium ABI names.
function(opendaw_configure_linux_event_loop target)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_sources(${target} PRIVATE "${PROJECT_SOURCE_DIR}/src/plugins/LinuxFdCallbacks.cpp")
        target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/src/plugins/include")
        target_link_options(${target} PRIVATE
            "LINKER:--wrap=_ZN4juce14LinuxEventLoop18registerFdCallbackEiSt8functionIFviEEs"
            "LINKER:--wrap=_ZN4juce14LinuxEventLoop20unregisterFdCallbackEi")
    endif()
endfunction()
