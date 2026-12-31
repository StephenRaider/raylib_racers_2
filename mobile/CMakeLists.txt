# Raylib Racers GO: the Android practice game (desktop build for testing too).
#   desktop:  cmake -S mobile -B build-mobile && cmake --build build-mobile -j
#   android:  see mobile/android (Gradle runs this file through the NDK)
cmake_minimum_required(VERSION 3.16)
project(rr_mobile LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
get_filename_component(RR_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

# The simulation: the same track and car code as the desktop game, no graphics.
add_library(rr_core STATIC
  ${RR_ROOT}/src/core/track.cpp
  ${RR_ROOT}/src/core/car.cpp
  ${RR_ROOT}/src/core/spec.cpp)
target_include_directories(rr_core PUBLIC ${RR_ROOT}/include ${RR_ROOT}/src/core)

include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
if(ANDROID)
  set(PLATFORM Android CACHE STRING "" FORCE)
  set(CUSTOMIZE_BUILD ON CACHE BOOL "" FORCE)
endif()
find_package(raylib 5.5 QUIET)
if(NOT raylib_FOUND)
  FetchContent_Declare(raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(raylib)
endif()

set(RR_MOBILE_SRC
  src/main.cpp src/env.cpp src/gfx.cpp src/world.cpp src/cars.cpp
  src/platform.cpp src/assist.cpp src/drive.cpp src/menu.cpp src/settings.cpp src/ui.cpp)

if(ANDROID)
  add_library(rr_mobile SHARED ${RR_MOBILE_SRC})
  set_target_properties(rr_mobile PROPERTIES OUTPUT_NAME main)
  target_compile_definitions(rr_mobile PRIVATE RR_ANDROID=1)
  target_include_directories(rr_mobile PRIVATE ${ANDROID_NDK}/sources/android/native_app_glue)
  target_link_libraries(rr_mobile PRIVATE rr_core raylib log android EGL GLESv2 OpenSLES)
  set_target_properties(rr_mobile PROPERTIES LINK_FLAGS "-u ANativeActivity_onCreate")
else()
  add_executable(rr_mobile ${RR_MOBILE_SRC})
  target_link_libraries(rr_mobile PRIVATE rr_core raylib)
  target_compile_definitions(rr_mobile PRIVATE RR_ROOT_DIR="${RR_ROOT}")
  set_target_properties(rr_mobile PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
target_include_directories(rr_mobile PRIVATE src)
target_compile_options(rr_mobile PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
