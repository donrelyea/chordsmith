cmake_minimum_required(VERSION 3.22)

project(Chordsmith VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(MSVC)
    # Windows headers define min/max macros unless NOMINMAX is set. /utf-8 keeps
    # the degree and half-diminished roman-numeral symbols intact, /bigobj covers
    # plugin files that include the JUCE GUI, and /Zc:__cplusplus reports C++17.
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
    add_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
        $<$<COMPILE_LANGUAGE:CXX>:/bigobj>
        $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)
endif()

add_library(chordsmith_engine STATIC
    Source/Theory/MusicTheory.cpp
    Source/Midi/MidiFileWriter.cpp
    Source/Synth/Engine.cpp)
target_include_directories(chordsmith_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source)
target_compile_features(chordsmith_engine PUBLIC cxx_std_17)
if(MSVC)
    target_compile_options(chordsmith_engine PRIVATE /W4)
else()
    target_compile_options(chordsmith_engine PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

enable_testing()
add_executable(ChordsmithTests
    Tests/TestMain.cpp
    Source/Ui/WindowPlacement.cpp)
target_link_libraries(ChordsmithTests PRIVATE chordsmith_engine)
add_test(NAME theory COMMAND ChordsmithTests)

add_executable(ChordsmithRender Source/RenderMain.cpp)
target_link_libraries(ChordsmithRender PRIVATE chordsmith_engine)

set(JUCE_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
set(JUCE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

if(CHORDSMITH_JUCE_PATH)
    add_subdirectory(${CHORDSMITH_JUCE_PATH} ${CMAKE_BINARY_DIR}/juce EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.6
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(CHORDSMITH_FORMATS VST3 AU Standalone)
else()
    set(CHORDSMITH_FORMATS VST3 Standalone)
endif()

set(CHORDSMITH_UI_SOURCES
    Source/Ui/WindowPlacement.cpp
    Source/Ui/WindowRecovery.cpp)

if(APPLE)
    list(APPEND CHORDSMITH_UI_SOURCES Source/Ui/WindowRecovery_mac.mm)
endif()

juce_add_plugin(Chordsmith
    COMPANY_NAME "Relyea"
    BUNDLE_ID com.relyea.chordsmith
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Rlya
    PLUGIN_CODE Chrd
    FORMATS ${CHORDSMITH_FORMATS}
    PRODUCT_NAME "Chordsmith"
    PLUGIN_NAME "Chordsmith"
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    NEEDS_WEB_BROWSER FALSE)

target_sources(Chordsmith PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    ${CHORDSMITH_UI_SOURCES})

target_compile_definitions(Chordsmith PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries(Chordsmith
    PRIVATE
        chordsmith_engine
        juce::juce_audio_utils
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)

add_executable(ChordsmithShot
    Source/ShotMain.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    ${CHORDSMITH_UI_SOURCES})
target_compile_definitions(ChordsmithShot PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)
target_link_libraries(ChordsmithShot PRIVATE
    chordsmith_engine
    juce::juce_audio_utils
    juce::juce_gui_extra
    juce::juce_recommended_config_flags)

if(APPLE)
    set_target_properties(Chordsmith ChordsmithShot PROPERTIES
        XCODE_ATTRIBUTE_CLANG_LINK_OBJC_RUNTIME YES)
endif()
