cmake_minimum_required(VERSION 3.22)

project(AudioMixer VERSION 1.2.0 LANGUAGES C CXX)
string(TIMESTAMP AUDIO_MIXER_BUILD_ID "%Y%m%d-%H%M%S")
string(TIMESTAMP AUDIO_MIXER_BUILD_SEQ "%H%M%S")
set(AUDIO_MIXER_BUILD_VERSION
    "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${AUDIO_MIXER_BUILD_SEQ}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

add_subdirectory(external/JUCE)
include(cmake/Verovio.cmake)

juce_add_gui_app(AudioMixer
    PRODUCT_NAME "Audio Mixer"
    COMPANY_NAME "AudioMixer"
    BUNDLE_ID "com.audiomixer.app"
    VERSION "${PROJECT_VERSION}"
    BUILD_VERSION "${AUDIO_MIXER_BUILD_VERSION}"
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
    Source/WaveformComponent.cpp
    Source/ScoreDocument.cpp
    Source/ScoreRenderer.cpp
    Source/ScoreView.cpp)

target_compile_definitions(AudioMixer PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    AUDIO_MIXER_BUILD_ID="${AUDIO_MIXER_BUILD_ID}"
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:AudioMixer,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")

target_link_libraries(AudioMixer PRIVATE
    verovio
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

# ScoreRenderer includes Verovio headers, which need C++20.
set_source_files_properties(Source/ScoreRenderer.cpp PROPERTIES COMPILE_OPTIONS "-std=gnu++20")

add_custom_command(TARGET AudioMixer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/external/verovio/data"
            "$<TARGET_BUNDLE_CONTENT_DIR:AudioMixer>/Resources/verovio"
    COMMENT "Copying Verovio fonts into the app bundle")

add_executable(TimeStretcherSineTest
    Source/TimeStretcherSineTest.cpp
    Source/TimeStretcher.cpp)

target_compile_definitions(TimeStretcherSineTest PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)

target_link_libraries(TimeStretcherSineTest PRIVATE
    juce::juce_audio_basics
    juce::juce_dsp
    juce::juce_core
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
