# Pinned official security/LTS archive; no configure-time network dependency.
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
file(SHA256 "${PROJECT_SOURCE_DIR}/third_party/mbedtls/mbedtls-3.6.7.tar.bz2" cluster_tls_hash)
if(NOT cluster_tls_hash STREQUAL "a7e8bcbec0e6f761b4af24f25677626b35f762f68eef79c08677a363212d11f6")
    message(FATAL_ERROR "Mbed TLS release archive integrity check failed")
endif()
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
add_subdirectory("${PROJECT_SOURCE_DIR}/third_party/mbedtls/mbedtls-3.6.7" "${CMAKE_BINARY_DIR}/cluster-tls" EXCLUDE_FROM_ALL)
add_library(opendaw_cluster INTERFACE)
target_sources(opendaw_cluster INTERFACE
    ${PROJECT_SOURCE_DIR}/src/bridge/Cluster.cpp
    ${PROJECT_SOURCE_DIR}/src/bridge/ClusterLan.cpp
    ${PROJECT_SOURCE_DIR}/src/bridge/ClusterSecurity.cpp
    ${PROJECT_SOURCE_DIR}/src/bridge/ClusterNetwork.cpp)
target_sources(opendaw_cluster INTERFACE ${PROJECT_SOURCE_DIR}/src/bridge/ClusterAudioJson.cpp)
target_include_directories(opendaw_cluster INTERFACE ${PROJECT_SOURCE_DIR}/src/bridge/include)
target_link_libraries(opendaw_cluster INTERFACE mbedtls mbedx509 mbedcrypto)
if(APPLE)
    # An explicitly enabled background worker/listener must continue heartbeat
    # timers when its GUI is hidden. JUCE scopes the native App Nap activity.
    target_link_libraries(opendaw_cluster INTERFACE juce::juce_events)
endif()
if(WIN32)
    target_link_libraries(opendaw_cluster INTERFACE iphlpapi ws2_32 crypt32 advapi32)
endif()

add_executable(OpenDAWClusterWorker ${PROJECT_SOURCE_DIR}/src/bridge/ClusterWorker.cpp)
opendaw_windows_version_resource(OpenDAWClusterWorker "OpenDAW Cluster Worker")
set_target_properties(OpenDAWClusterWorker PROPERTIES OUTPUT_NAME "OpenDAW-Cluster-Worker")
target_link_libraries(OpenDAWClusterWorker PRIVATE opendaw_cluster opendaw_protocol)
target_compile_definitions(OpenDAWClusterWorker PRIVATE JUCE_STANDALONE_APPLICATION=1)
