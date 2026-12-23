juce_add_console_app(MixCoachTests PRODUCT_NAME "MixCoachTests")

target_sources(MixCoachTests PRIVATE
    PassThroughTests.cpp
    ../Source/PluginProcessor.cpp
    ../Source/PluginEditor.cpp)

target_include_directories(MixCoachTests PRIVATE ../Source)

target_compile_definitions(MixCoachTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JucePlugin_Name="MixCoach")

target_link_libraries(MixCoachTests PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

add_test(NAME MixCoachTests COMMAND MixCoachTests)
