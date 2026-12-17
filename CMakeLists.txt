cmake_minimum_required(VERSION 3.22)

project(KolayPlugins VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows'ta ek kurulum (VC++ Redistributable) gerekmesin diye calisma kutuphanesi plugin'in icine gomulur
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.8
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

add_subdirectory(autotune)
add_subdirectory(vocalvibe)
add_subdirectory(vocalmix)
add_subdirectory(karakter)
