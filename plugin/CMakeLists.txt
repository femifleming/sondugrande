cmake_minimum_required(VERSION 3.22)

# Sondugrande as a plug-in: VST3 and CLAP, on macOS, Windows and Linux.
#   cmake -S plugin -B build-plugin -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-plugin --config Release --target Sondugrande_VST3 Sondugrande_CLAP SondugrandeTest
# (git submodule update --init --recursive first: JUCE and clap-juce-extensions live in third_party/)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS")
project(SondugrandePlugin VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
if(NOT EXISTS "${ROOT}/third_party/JUCE/CMakeLists.txt")
    message(FATAL_ERROR "JUCE is missing: run  git submodule update --init --recursive  in the repository")
endif()
add_subdirectory("${ROOT}/third_party/JUCE" "${CMAKE_BINARY_DIR}/JUCE")
include("${ROOT}/cmake/ClapAmbisonic.cmake")   # CLAP, with the wrapper taught Ambisonic ports

juce_add_plugin(Sondugrande
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Sondugrande"
    COMPANY_WEBSITE "https://github.com/femifleming/sondugrande"
    BUNDLE_ID "com.sondugrande.plugin"
    PLUGIN_MANUFACTURER_CODE Sdgr
    PLUGIN_CODE Sdg1
    FORMATS VST3
    PRODUCT_NAME "Sondugrande"
    DESCRIPTION "Draw where the sound moves: SoundGrain's trajectories and grains in a 3D room, Ambisonics up to 7th order"
    ICON_BIG "${ROOT}/packaging/Sondugrande.png"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Spatial
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Sondugrande PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
set(SDG_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
             JUCE_MODAL_LOOPS_PERMITTED=0 _USE_MATH_DEFINES=1 NOMINMAX=1)
target_compile_definitions(Sondugrande PUBLIC ${SDG_DEFS} SONDUGRANDE_HAS_CLAP=1)
target_link_libraries(Sondugrande
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
if(MSVC)
    target_compile_options(Sondugrande PRIVATE /bigobj)
endif()

clap_juce_extensions_plugin(TARGET Sondugrande
    CLAP_ID "com.sondugrande.plugin"
    CLAP_FEATURES audio-effect ambisonic granular
    CLAP_MANUAL_URL "https://github.com/femifleming/sondugrande"
    CLAP_SUPPORT_URL "https://github.com/femifleming/sondugrande/issues")

# the offline checks: a source along a drawn path, the outputs, the decoder, the cost
juce_add_console_app(SondugrandeTest PRODUCT_NAME "SondugrandeTest")
target_sources(SondugrandeTest PRIVATE tests/PluginTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(SondugrandeTest PRIVATE ${SDG_DEFS} SONDUGRANDE_HAS_CLAP=0
    JucePlugin_Name="Sondugrande" JucePlugin_Build_Standalone=0 JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=0
    JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_VersionString="${PROJECT_VERSION}")
target_link_libraries(SondugrandeTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats juce::juce_recommended_config_flags)
if(MSVC)
    target_compile_options(SondugrandeTest PRIVATE /bigobj)
    target_link_options(SondugrandeTest PRIVATE /STACK:16777216)
endif()
