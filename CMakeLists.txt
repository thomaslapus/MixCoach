cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest supported macOS")

project(MixVisualizer VERSION 1.1.0 LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# To use a local JUCE checkout instead of downloading it, configure with
# -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.10
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

add_subdirectory(DSP)

juce_add_plugin(MixVisualizer
    PRODUCT_NAME "Mix Visualizer"
    COMPANY_NAME "Mid Productions"
    BUNDLE_ID com.midproductions.mixcoach
    PLUGIN_MANUFACTURER_CODE Midp
    PLUGIN_CODE Mxch
    FORMATS AU Standalone
    AU_MAIN_TYPE kAudioUnitType_Effect
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Mix Visualizer analyses the audio input you select."
    COPY_PLUGIN_AFTER_BUILD TRUE)

target_sources(MixVisualizer PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ReferenceTrack.cpp
    Source/Views.cpp
    Source/VisualControls.cpp
    Source/VisualSettings.cpp
    Source/VisualizerView.cpp)

target_compile_definitions(MixVisualizer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)

target_link_libraries(MixVisualizer
    PRIVATE
        MixVisualizerDSP
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

enable_testing()
add_subdirectory(Tests)
