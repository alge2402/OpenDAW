# Probe the selected SDK instead of requiring a newer Xcode or OS by version.
if(APPLE AND NOT IOS)
    include(CheckCXXSourceCompiles)
    set(opendaw_thread_probe "
        #include <thread>
        #include <stop_token>
        #include <semaphore>
        int main() {
            std::counting_semaphore<2> semaphore(2);
            std::jthread worker([](std::stop_token) {});
            std::stop_callback callback(worker.get_stop_token(), [] {});
            worker.request_stop(); worker.join();
        }")
    check_cxx_source_compiles("${opendaw_thread_probe}" OPENDAW_MACOS_CXX20_THREADS)
    if(NOT OPENDAW_MACOS_CXX20_THREADS)
        set(opendaw_saved_required_flags "${CMAKE_REQUIRED_FLAGS}")
        string(APPEND CMAKE_REQUIRED_FLAGS " -fexperimental-library")
        check_cxx_source_compiles("${opendaw_thread_probe}" OPENDAW_MACOS_EXPERIMENTAL_CXX20_THREADS)
        set(CMAKE_REQUIRED_FLAGS "${opendaw_saved_required_flags}")
        if(NOT OPENDAW_MACOS_EXPERIMENTAL_CXX20_THREADS)
            message(FATAL_ERROR "The selected macOS C++ library cannot compile/link C++20 jthread, stop_token and semaphore. See CMakeConfigureLog.yaml.")
        endif()
        add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fexperimental-library>")
        add_link_options("$<$<LINK_LANGUAGE:CXX>:-fexperimental-library>")
        message(STATUS "Selected macOS SDK needs -fexperimental-library for C++20 threads")
    endif()
endif()
