cmake_minimum_required(VERSION 3.16)
project(SymphonyHost LANGUAGES CXX)

enable_testing()

add_library(symphony_core STATIC
    ../core/audio.cpp ../core/synthetic.cpp
    ../core/settings.cpp ../core/renderer.cpp ../core/visualizer.cpp
    ../core/spectrum.cpp ../core/radial.cpp ../core/kaleidoscope.cpp
    ../core/aurora.cpp ../core/morphing.cpp
)
target_compile_features(symphony_core PUBLIC cxx_std_17)
target_include_directories(symphony_core PUBLIC ../core)

foreach(test_name IN ITEMS audio swipe visualizer settings)
    add_executable(${test_name}_test ${test_name}_test.cpp)
    target_link_libraries(${test_name}_test PRIVATE symphony_core)
    if(MSVC)
        target_compile_options(${test_name}_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(${test_name}_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME ${test_name} COMMAND ${test_name}_test)
endforeach()

add_executable(render_preview ../tools/render_preview.cpp)
target_link_libraries(render_preview PRIVATE symphony_core)

option(SYMPHONY_LIVE "Build the SDL3 desktop microphone visualizer" OFF)
if(SYMPHONY_LIVE)
    find_package(SDL3 3.2 CONFIG REQUIRED)
    find_package(Threads REQUIRED)
    add_executable(symphony_live ../tools/symphony_live.cpp)
    target_link_libraries(symphony_live PRIVATE symphony_core SDL3::SDL3 Threads::Threads)
endif()
