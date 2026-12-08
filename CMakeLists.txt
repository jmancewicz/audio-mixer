cmake_minimum_required(VERSION 3.22)

project(AudioMixer VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

add_subdirectory(external/JUCE)

juce_add_gui_app(AudioMixer
    PRODUCT_NAME "Audio Mixer"
    COMPANY_NAME "AudioMixer"
    BUNDLE_ID "com.audiomixer.app"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/AudioMixerIcon.png"
    MICROPHONE_PERMISSION_ENABLED FALSE)

target_sources(AudioMixer PRIVATE
    Source/Main.cpp
    Source/MainComponent.cpp
    Source/MixerEngine.cpp
    Source/TimeStretcher.cpp
    Source/DirectoryLoader.cpp
    Source/MixerConfig.cpp
    Source/AppSettings.cpp
    Source/TrackRowComponent.cpp
    Source/WaveformComponent.cpp)

target_compile_definitions(AudioMixer PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:AudioMixer,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:AudioMixer,JUCE_VERSION>")

target_link_libraries(AudioMixer PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_dsp
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
