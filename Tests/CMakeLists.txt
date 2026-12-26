juce_add_console_app(MixCoachTests PRODUCT_NAME "MixCoachTests")

target_sources(MixCoachTests PRIVATE
    Main.cpp
    CoachTests.cpp
    LoudnessTests.cpp
    PassThroughTests.cpp
    ProcessorTests.cpp
    ReferenceTests.cpp
    SpectrumStereoTests.cpp
    TimelineTests.cpp
    TruePeakTests.cpp
    ../Source/PluginProcessor.cpp
    ../Source/PluginEditor.cpp
    ../Source/ReferenceTrack.cpp
    ../Source/Views.cpp)

target_include_directories(MixCoachTests PRIVATE ../Source)

target_compile_definitions(MixCoachTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JucePlugin_Name="MixCoach")

target_link_libraries(MixCoachTests PRIVATE
    MixCoachDSP
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

# Registered separately so that ctest can run them side by side.
foreach(suite "Coach" "Loudness" "Pass-through" "Processor" "Reference" "Spectrum and stereo" "Timeline" "True peak")
    add_test(NAME "${suite}" COMMAND MixCoachTests "${suite}")
endforeach()
