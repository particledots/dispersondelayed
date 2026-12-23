# The Disperson Delayed audio engine. Plain C++17, no JUCE, no plugin code.
# Later plugins can reuse this folder (the clocked delay, the one-bit chip and its breakdowns, the slow-light movement).

add_library(dispersondelayed_engine STATIC
    src/Engine.cpp
    src/Resampling.cpp
)

target_include_directories(dispersondelayed_engine PUBLIC include)
target_compile_features(dispersondelayed_engine PUBLIC cxx_std_17)

if(DISPERSONDELAYED_BUILD_TESTS)
    add_executable(dispersondelayed_engine_test tests/engine_test.cpp)
    target_link_libraries(dispersondelayed_engine_test PRIVATE dispersondelayed_engine)
    add_test(NAME engine COMMAND dispersondelayed_engine_test)
endif()
