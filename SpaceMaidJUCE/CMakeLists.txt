cmake_minimum_required(VERSION 3.22)

# Catalina logically safe, always: macOS 10.15 deployment target and a
# universal Intel + Apple silicon binary, set before project() so no
# local build silently defaults to the build machine. CPU drawing only;
# SpaceMaid has no GPU requirement.
if (CMAKE_HOST_APPLE AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "macOS deployment target")
endif()
if (CMAKE_HOST_APPLE AND NOT DEFINED CMAKE_OSX_ARCHITECTURES)
  set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "macOS architectures")
endif()

project(SpaceMaid VERSION 1.0.1)

option(SPACEMAID_LITE "Build SpaceMaid Lite (Space, Hall Long, Spring only)" OFF)

# JUCE is pinned to 8.0.5, the version this project is built and verified against. A local checkout can be supplied with
# -DJUCE_PATH=/path/to/JUCE (or an installed JUCE with -DJUCE_DIR=...);
# otherwise the pinned release is fetched, so a fresh clone builds as-is.
if (DEFINED JUCE_DIR)
  list(APPEND CMAKE_PREFIX_PATH "${JUCE_DIR}")
  find_package(JUCE 8.0.5 CONFIG REQUIRED)
elseif(DEFINED JUCE_PATH)
  add_subdirectory("${JUCE_PATH}" JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.5
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

if (APPLE)
  set(SPACEMAID_FORMATS AU VST3 Standalone)
else()
  set(SPACEMAID_FORMATS VST3 Standalone)
endif()

juce_add_plugin(SpaceMaid
    COMPANY_NAME "TizWildin Entertainment"
    BUNDLE_ID com.tizwildinentertainment.spacemaid
    PRODUCT_NAME "SpaceMaid"
    VERSION 1.0.1
    PLUGIN_MANUFACTURER_CODE GaBr
    PLUGIN_CODE SpMd
    FORMATS ${SPACEMAID_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    DESCRIPTION "SpaceMaid reverb: FDN, plate and spring engines with card-state character"
    VST3_CATEGORIES Fx Reverb
    AU_MAIN_TYPE kAudioUnitType_Effect
    HARDENED_RUNTIME_ENABLED TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "SpaceMaid standalone uses audio input so you can hear the reverb live."
)

target_compile_features(SpaceMaid PRIVATE cxx_std_20)

target_sources(SpaceMaid PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/LockFree.h
    Source/ReverbDSP.h
)

target_compile_definitions(SpaceMaid PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_OPENGL=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

juce_add_binary_data(SpaceMaidV1Art SOURCES
    Assets/13_nekral_catalyst_500x700.png
    Assets/14_clean_chaos_500x700.png
    Assets/15_all_state_leylines_all_shape_500x700.png
    Assets/13_nekral_catalyst_live_24f.png
    Assets/14_clean_chaos_live_24f.png
    Assets/15_all_state_leylines_live_24f.png)

target_link_libraries(SpaceMaid PRIVATE
    SpaceMaidV1Art
    juce::juce_audio_utils
    juce::juce_dsp
)

if (SPACEMAID_LITE)
  target_compile_definitions(SpaceMaid PRIVATE SPACEMAID_LITE=1)
endif()

juce_generate_juce_header(SpaceMaid)
