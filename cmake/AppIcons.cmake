# Keep pre-existing platform assets unchanged. ICON_BIG/ICON_SMALL are deliberately
# unset: JUCE must not generate a second ICO/ICNS alongside these resources.
function(opendaw_configure_app_icons target)
    set(icon_root "${PROJECT_SOURCE_DIR}/assets/icons")
    if(WIN32)
        set(OPENDAW_WINDOWS_ICON "${icon_root}/OpenDAW.ico")
        configure_file("${PROJECT_SOURCE_DIR}/cmake/OpenDAWIcon.rc.in"
            "${CMAKE_CURRENT_BINARY_DIR}/OpenDAWIcon.rc" @ONLY)
        target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/OpenDAWIcon.rc")
        set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/OpenDAWIcon.rc"
            APPEND PROPERTY OBJECT_DEPENDS "${OPENDAW_WINDOWS_ICON}")
    elseif(APPLE AND NOT IOS)
        set(icon_file "${icon_root}/OpenDAW_macOS.icns")
        target_sources(${target} PRIVATE "${icon_file}")
        set_source_files_properties("${icon_file}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        set_target_properties(${target} PROPERTIES MACOSX_BUNDLE_ICON_FILE "OpenDAW_macOS.icns")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        include(GNUInstallDirs)
        install(TARGETS ${target} OpenDAWPluginScanner
            RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Runtime)
        install(FILES "${PROJECT_SOURCE_DIR}/cmake/opendaw.desktop"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/applications" COMPONENT Runtime)
        foreach(size 16 24 32 48 64 128 256 512 1024)
            install(FILES "${icon_root}/OpenDAW_Linux_Icons/opendaw-${size}.png"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps"
                RENAME opendaw.png COMPONENT Runtime)
        endforeach()
    endif()
endfunction()
