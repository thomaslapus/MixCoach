juce_add_console_app(MixVisualizerTests PRODUCT_NAME "MixVisualizerTests")

target_sources(MixVisualizerTests PRIVATE
    Main.cpp
    CoachTests.cpp
    LoudnessTests.cpp
    PassThroughTests.cpp
    ProcessorTests.cpp
    ReferenceTests.cpp
    SpectrumStereoTests.cpp
    TimelineTests.cpp
    TruePeakTests.cpp
    VisualizerTests.cpp
    ../Source/PluginProcessor.cpp
    ../Source/PluginEditor.cpp
    ../Source/ReferenceTrack.cpp
    ../Source/Views.cpp
    ../Source/VisualControls.cpp
    ../Source/VisualSettings.cpp
    ../Source/VisualizerView.cpp)

target_include_directories(MixVisualizerTests PRIVATE ../Source)

target_compile_definitions(MixVisualizerTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JucePlugin_Name="Mix Visualizer")

target_link_libraries(MixVisualizerTests PRIVATE
    MixVisualizerDSP
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

# Registered separately so that ctest can run them side by side.
foreach(suite "Coach" "Loudness" "Pass-through" "Processor" "Reference" "Spectrum and stereo" "Timeline" "True peak" "Visualizer")
    add_test(NAME "${suite}" COMMAND MixVisualizerTests "${suite}")
endforeach()
