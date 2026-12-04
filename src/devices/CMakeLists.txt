add_library(opendaw_devices INTERFACE)
target_sources(opendaw_devices INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/JuceAudioService.cpp)
target_include_directories(opendaw_devices INTERFACE include)
target_link_libraries(opendaw_devices INTERFACE opendaw_engine juce::juce_audio_devices)

