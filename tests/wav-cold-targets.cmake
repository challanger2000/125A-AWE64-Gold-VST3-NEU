# Tests only; compile against the same pinned SDK, never relink the product.
add_executable(awe64_wav_cold_diagnostic tests/WindowsWavColdDiagnostic.cpp
  "${AWE64_VST3SDK}/public.sdk/source/common/memorystream.cpp")
target_include_directories(awe64_wav_cold_diagnostic PRIVATE "${AWE64_VST3SDK}")
target_link_libraries(awe64_wav_cold_diagnostic PRIVATE sdk sdk_hosting base user32 ole32 advapi32 gdi32 winmm)
target_compile_features(awe64_wav_cold_diagnostic PRIVATE cxx_std_20)
add_library(awe64_isa_synthetic_engine SHARED tests/IsaSyntheticEngine.cpp)
target_include_directories(awe64_isa_synthetic_engine PRIVATE integration)
target_compile_features(awe64_isa_synthetic_engine PRIVATE cxx_std_20)
set_target_properties(awe64_isa_synthetic_engine PROPERTIES OUTPUT_NAME Engine)
