# Keep the Windows Debug ABI and symbols while compiling the sample-rate
# render code with optimization. MSVC cannot combine /RTC with /O2.
function(opendaw_optimize_debug_dsp)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        return()
    endif()
    string(REGEX REPLACE "(^|[ \t])[-/]RTC[1csu]+([ \t]|$)" " "
        debug_flags "${CMAKE_CXX_FLAGS_DEBUG}")
    set(CMAKE_CXX_FLAGS_DEBUG "${debug_flags}" PARENT_SCOPE)
    set_property(SOURCE ${ARGN} APPEND PROPERTY COMPILE_OPTIONS
        "$<$<CONFIG:Debug>:/O2;/Ob2>")
endfunction()
