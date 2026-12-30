cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "macOS architectures to build")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(Barberwire VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Point JUCE_DIR at an existing JUCE 8 checkout, otherwise it is downloaded.
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(BW_FORMATS VST3)
if(APPLE)
    list(APPEND BW_FORMATS AU)
endif()
if(BW_STANDALONE)
    list(APPEND BW_FORMATS Standalone)
endif()

juce_add_plugin(Barberwire
    COMPANY_NAME "dgussmann"
    BUNDLE_ID com.dgussmann.barberwire
    PLUGIN_MANUFACTURER_CODE Dgsm
    PLUGIN_CODE Bwr1
    FORMATS ${BW_FORMATS}
    PRODUCT_NAME "Barberwire"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Filter Modulation
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Barberwire PRIVATE
    Source/Processor.cpp
    Source/Editor.cpp)

if(APPLE)
    target_sources(Barberwire PRIVATE Source/MacFocus.mm)
    target_link_libraries(Barberwire PRIVATE "-framework AppKit")
endif()

target_compile_definitions(Barberwire PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_MODAL_LOOPS_PERMITTED=1)

target_link_libraries(Barberwire
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

option(BW_BUILD_TESTS "Build the command-line self-test" OFF)
if(BW_BUILD_TESTS)
    add_executable(BarberwireTests Tests/SelfTest.cpp)
    target_compile_definitions(BarberwireTests PRIVATE $<TARGET_PROPERTY:Barberwire,COMPILE_DEFINITIONS>)
    target_include_directories(BarberwireTests PRIVATE $<TARGET_PROPERTY:Barberwire,INCLUDE_DIRECTORIES>)
    target_link_libraries(BarberwireTests PRIVATE Barberwire)
endif()
