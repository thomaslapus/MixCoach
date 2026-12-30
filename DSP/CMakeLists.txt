# Measurement code only: no JUCE, so it can be tested and reused on its own.
add_library(MixVisualizerDSP STATIC LoudnessMeter.cpp TruePeakMeter.cpp PowerSpectrum.cpp SpectrumMeter.cpp DetailedSpectrum.cpp Coach.cpp)
target_include_directories(MixVisualizerDSP PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(MixVisualizerDSP PUBLIC cxx_std_20)
target_compile_options(MixVisualizerDSP PRIVATE -Wall -Wextra -Wconversion -Wshadow)
set_target_properties(MixVisualizerDSP PROPERTIES POSITION_INDEPENDENT_CODE ON)
