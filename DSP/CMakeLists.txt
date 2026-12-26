# Measurement code only: no JUCE, so it can be tested and reused on its own.
add_library(MixCoachDSP STATIC LoudnessMeter.cpp TruePeakMeter.cpp SpectrumMeter.cpp Coach.cpp)
target_include_directories(MixCoachDSP PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(MixCoachDSP PUBLIC cxx_std_20)
target_compile_options(MixCoachDSP PRIVATE -Wall -Wextra -Wconversion -Wshadow)
set_target_properties(MixCoachDSP PROPERTIES POSITION_INDEPENDENT_CODE ON)
