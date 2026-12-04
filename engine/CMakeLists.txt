# The Troika audio engine. Plain C++17, no JUCE, no plugin code.
# Later plugins can reuse this folder (oscillator core, band-limiting, decimator, pitch rules, voices).

add_library(troika_engine STATIC
    src/Engine.cpp
    src/Core.cpp
    src/Decimator.cpp
)

target_include_directories(troika_engine PUBLIC include)
target_compile_features(troika_engine PUBLIC cxx_std_17)

if(TROIKA_BUILD_TESTS)
    # (tests/reference: the frozen 0.1.0 engine, to prove 0.2.0 sounds the same with Low, Glide and Drift off)
    add_executable(troika_engine_test tests/engine_test.cpp tests/reference/Engine010.cpp)
    target_include_directories(troika_engine_test PRIVATE tests)
    target_link_libraries(troika_engine_test PRIVATE troika_engine)
    add_test(NAME engine COMMAND troika_engine_test)
endif()
