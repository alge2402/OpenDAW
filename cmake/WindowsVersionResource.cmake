function(opendaw_windows_version_resource target name)
    if(NOT WIN32)
        return()
    endif()
    set(OPENDAW_WINDOWS_FILE_NAME "${name}")
    configure_file("${PROJECT_SOURCE_DIR}/cmake/WindowsVersion.rc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/${target}_version.rc" @ONLY)
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${target}_version.rc")
endfunction()
