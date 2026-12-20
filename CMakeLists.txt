cmake_minimum_required(VERSION 3.22)
project(OhRightVox VERSION 0.9.10)

# JUCE se descarga solo al compilar; no hace falta Projucer.
include(FetchContent)
FetchContent_Declare(
  JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.6
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(OhRightVox
    COMPANY_NAME "OhRightVox"
    BUNDLE_ID "audio.ohrightvox.plugin"
    PLUGIN_MANUFACTURER_CODE Orvx
    PLUGIN_CODE Orv1
    FORMATS VST3
    PRODUCT_NAME "OhRightVox"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD TRUE
)

juce_add_binary_data(OrvAssets NAMESPACE OrvAssets HEADER_NAME OrvAssets.h SOURCES Assets/bar.png)
set_target_properties(OrvAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

juce_generate_juce_header(OhRightVox)

target_sources(OhRightVox PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)
if(APPLE)
  target_sources(OhRightVox PRIVATE Source/OrvMac.mm)
endif()
target_compile_features(OhRightVox PRIVATE cxx_std_17)
target_compile_definitions(OhRightVox PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(OhRightVox PRIVATE
    OrvAssets
    juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags
)

if(ORV_TESTS)
  add_executable(orv_render tests/render.cpp)
  target_compile_definitions(orv_render PRIVATE $<TARGET_PROPERTY:OhRightVox,COMPILE_DEFINITIONS>)
  target_include_directories(orv_render PRIVATE $<TARGET_PROPERTY:OhRightVox,INCLUDE_DIRECTORIES>)
  target_compile_features(orv_render PRIVATE cxx_std_17)
  target_link_libraries(orv_render PRIVATE OhRightVox)
  add_executable(orv_snap tests/snap.cpp)
  target_compile_definitions(orv_snap PRIVATE $<TARGET_PROPERTY:OhRightVox,COMPILE_DEFINITIONS>)
  target_include_directories(orv_snap PRIVATE $<TARGET_PROPERTY:OhRightVox,INCLUDE_DIRECTORIES>)
  target_compile_features(orv_snap PRIVATE cxx_std_17)
  target_link_libraries(orv_snap PRIVATE OhRightVox)
  add_executable(orv_stress tests/stress.cpp)
  target_compile_definitions(orv_stress PRIVATE $<TARGET_PROPERTY:OhRightVox,COMPILE_DEFINITIONS>)
  target_include_directories(orv_stress PRIVATE $<TARGET_PROPERTY:OhRightVox,INCLUDE_DIRECTORIES>)
  target_compile_features(orv_stress PRIVATE cxx_std_17)
  target_link_libraries(orv_stress PRIVATE OhRightVox)
endif()
if(ORV_TESTS)
  add_executable(orv_vid tests/vidframes.cpp)
  target_compile_definitions(orv_vid PRIVATE $<TARGET_PROPERTY:OhRightVox,COMPILE_DEFINITIONS>)
  target_include_directories(orv_vid PRIVATE $<TARGET_PROPERTY:OhRightVox,INCLUDE_DIRECTORIES>)
  target_compile_features(orv_vid PRIVATE cxx_std_17)
  target_link_libraries(orv_vid PRIVATE OhRightVox)
endif()
if(ORV_TESTS)
  add_executable(orv_measure tests/measure.cpp)
  target_compile_definitions(orv_measure PRIVATE $<TARGET_PROPERTY:OhRightVox,COMPILE_DEFINITIONS>)
  target_include_directories(orv_measure PRIVATE $<TARGET_PROPERTY:OhRightVox,INCLUDE_DIRECTORIES>)
  target_compile_features(orv_measure PRIVATE cxx_std_17)
  target_link_libraries(orv_measure PRIVATE OhRightVox)
endif()
