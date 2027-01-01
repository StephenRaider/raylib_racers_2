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

# The simulation: the same track and car code as the desktop game, no graphics; practice.cpp in place of the race.
add_library(rr_core STATIC
  ${RR_ROOT}/src/core/track.cpp
  ${RR_ROOT}/src/core/car.cpp
  ${RR_ROOT}/src/core/practice.cpp
  ${RR_ROOT}/src/core/spec.cpp)
target_include_directories(rr_core PUBLIC ${RR_ROOT}/include ${RR_ROOT}/src/core)

# OpenGL ES 3, on the desktop too: what is tested there is what the phone runs.
set(OPENGL_VERSION "ES 3.0" CACHE STRING "" FORCE)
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

if(CUSTOMIZE_BUILD)
  target_compile_definitions(raylib PRIVATE SUPPORT_FILEFORMAT_JPG=1)  # the road's textures; off in this kind of build
endif()
if(raylib_SOURCE_DIR)
  # Some 15 small batches a frame (each full-screen pass is one). Writing each over the last one's buffer, which the graphics chip
  # is still to read, makes the driver copy or wait; with these every batch of three frames has its own.
  target_compile_definitions(raylib PRIVATE RL_DEFAULT_BATCH_BUFFER_ELEMENTS=1024)
  file(READ "${raylib_SOURCE_DIR}/src/config.h" RL_CONFIG)  # (it has the last word on the number of buffers)
  if(NOT RL_CONFIG MATCHES "BATCH_BUFFERS +48")
    string(REGEX REPLACE "(define RL_DEFAULT_BATCH_BUFFERS +)1 " "\\148 " RL_CONFIG "${RL_CONFIG}")
    if(NOT RL_CONFIG MATCHES "BATCH_BUFFERS +48")
      message(FATAL_ERROR "raylib's config.h changed: look at mobile/CMakeLists.txt again")
    endif()
    file(WRITE "${raylib_SOURCE_DIR}/src/config.h" "${RL_CONFIG}")
  endif()
  set(RL_GL "${raylib_SOURCE_DIR}/src/rlgl.h")
  include(patch_rlgl.cmake)
  set(RL_AUDIO "${raylib_SOURCE_DIR}/src/raudio.c")
  include(patch_raudio.cmake)
endif()
if(ANDROID)
  set(RL_ANDROID "${raylib_SOURCE_DIR}/src/platforms/rcore_android.c")
  include(patch_raylib.cmake)
endif()

set(RR_MOBILE_SRC
  src/main.cpp src/view.cpp src/platform.cpp src/assist.cpp src/benchmark.cpp src/check_hidden.cpp src/conditions.cpp src/drive.cpp src/endurance.cpp src/feel.cpp src/hud.cpp src/lab.cpp src/loading.cpp src/menu.cpp src/pacer.cpp src/settings.cpp src/shapes.cpp src/sim.cpp src/tyre_sound.cpp src/tyres.cpp src/ui.cpp)
# RR2's renderer and sound, as the desktop has them (RR_ES3: their few differences on phones)
set(A ${RR_ROOT}/apps)
list(APPEND RR_MOBILE_SRC
  ${A}/trackview/gfx.cpp ${A}/trackview/track_scene.cpp ${A}/trackview/hidden.cpp ${A}/trackview/track_features.cpp ${A}/trackview/venue.cpp
  ${A}/trackview/venue_a.cpp ${A}/trackview/venue_b.cpp ${A}/trackview/buildings.cpp ${A}/trackview/atmosphere.cpp
  ${A}/viewer2/renderer2.cpp ${A}/viewer2/car_render.cpp ${A}/viewer2/decals.cpp ${A}/viewer2/presets.cpp
  ${A}/viewer/effects.cpp ${A}/viewer/liveries.cpp
  ${A}/viewer/engine_sound.cpp ${A}/viewer/surface_sound.cpp ${A}/viewer/race_audio.cpp)

option(RR_PROFILE "A build for measuring: a LAB button on the track" OFF)
if(RR_PROFILE)
  add_compile_definitions(RR_PROFILE=1)
endif()
if(ANDROID)
  add_library(rr_mobile SHARED ${RR_MOBILE_SRC})
  set_target_properties(rr_mobile PROPERTIES OUTPUT_NAME main)
  target_compile_definitions(rr_mobile PRIVATE RR_ANDROID=1)
  target_include_directories(rr_mobile PRIVATE ${ANDROID_NDK}/sources/android/native_app_glue)
  target_link_libraries(rr_mobile PRIVATE rr_core raylib log android EGL GLESv3 OpenSLES dl)
  set_target_properties(rr_mobile PROPERTIES LINK_FLAGS "-u ANativeActivity_onCreate")
else()
  add_executable(rr_mobile ${RR_MOBILE_SRC})
  target_link_libraries(rr_mobile PRIVATE rr_core raylib)
  target_compile_definitions(rr_mobile PRIVATE RR_ROOT_DIR="${RR_ROOT}")
  set_target_properties(rr_mobile PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  add_executable(governor_test EXCLUDE_FROM_ALL tests/governor_test.cpp)
  add_executable(handling_test EXCLUDE_FROM_ALL tests/handling_test.cpp src/sim.cpp src/assist.cpp src/conditions.cpp src/feel.cpp src/tyres.cpp src/tyre_sound.cpp src/settings.cpp src/platform.cpp)
  target_include_directories(handling_test PRIVATE src $<TARGET_PROPERTY:raylib,INTERFACE_INCLUDE_DIRECTORIES>)
  target_link_libraries(handling_test PRIVATE rr_core)
  target_compile_definitions(handling_test PRIVATE RR_ROOT_DIR="${RR_ROOT}")
endif()
target_include_directories(rr_mobile PRIVATE src ${A}/trackview ${A}/viewer2 ${A}/viewer)
target_compile_definitions(rr_mobile PRIVATE RR_ES3=1)
# The version stands in one place, for Android and for what the game says about itself.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/android/app/build.gradle)
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/android/app/build.gradle RR_VERSION_LINE REGEX "versionName \"")
string(REGEX REPLACE ".*\"(.*)\".*" "\\1" RR_VERSION "${RR_VERSION_LINE}")
target_compile_definitions(rr_mobile PRIVATE RR_VERSION="${RR_VERSION}")
target_compile_options(rr_mobile PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
