cmake_minimum_required(VERSION 3.22)
include(plugin.cmake)
project(${PLUGIN_NAME} VERSION ${PLUGIN_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

option(PLUGIN_BUILD_TESTS "Build engine tests, the UI snapshot tool and the library analyser" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")

include(FetchContent)
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---- DSP engine + sample library: plain C++ (+ juce_dsp / juce_audio_formats), testable offline ----
file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS Source/dsp/*.cpp)
add_library(plugin_engine STATIC ${ENGINE_SOURCES})
target_include_directories(plugin_engine PUBLIC Source)
target_link_libraries(plugin_engine
    PUBLIC juce::juce_dsp juce::juce_audio_formats juce::juce_events
    PRIVATE juce::juce_recommended_config_flags)
target_compile_definitions(plugin_engine PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1 JUCE_USE_MP3AUDIOFORMAT=1)
set_target_properties(plugin_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---- plug-in ----
juce_add_plugin(${PLUGIN_NAME}
    COMPANY_NAME "${PLUGIN_COMPANY}"
    COMPANY_WEBSITE "https://github.com/sackbasket/Aae3"
    BUNDLE_ID ${PLUGIN_BUNDLE_ID}
    PLUGIN_MANUFACTURER_CODE ${PLUGIN_MFR_CODE}
    PLUGIN_CODE ${PLUGIN_CODE}
    FORMATS VST3
    PRODUCT_NAME "${PLUGIN_NAME}"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES ${PLUGIN_CATEGORY})

# thin Barlow / Barlow Condensed / DM Mono (SIL Open Font Licence, see Resources/Fonts/OFL-*.txt)
file(GLOB FONT_FILES CONFIGURE_DEPENDS Resources/Fonts/*.ttf)
juce_add_binary_data(${PLUGIN_NAME}Fonts SOURCES ${FONT_FILES})
set_target_properties(${PLUGIN_NAME}Fonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

file(GLOB PLUGIN_SOURCES CONFIGURE_DEPENDS Source/*.cpp Source/ui/*.cpp)
target_sources(${PLUGIN_NAME} PRIVATE ${PLUGIN_SOURCES})
target_compile_definitions(${PLUGIN_NAME} PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
    PLUGIN_DISPLAY_NAME="${PLUGIN_DISPLAY}" PLUGIN_TAGLINE="${PLUGIN_TAGLINE}")
target_link_libraries(${PLUGIN_NAME}
    PRIVATE plugin_engine ${PLUGIN_NAME}Fonts juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Factory library (samples + map + beat presets) goes inside the bundle: Aae3.vst3/Contents/Resources/
add_custom_command(TARGET ${PLUGIN_NAME}_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${PLUGIN_NAME}_VST3>/../Resources"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/Resources" "$<TARGET_FILE_DIR:${PLUGIN_NAME}_VST3>/../Resources"
    VERBATIM)

if(PLUGIN_BUILD_TESTS)
    juce_add_console_app(EngineTests PRODUCT_NAME "EngineTests")
    target_sources(EngineTests PRIVATE Tests/EngineTests.cpp)
    target_compile_definitions(EngineTests PRIVATE AAE3_RESOURCES="${CMAKE_SOURCE_DIR}/Resources")
    target_link_libraries(EngineTests PRIVATE plugin_engine PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(LibraryTool PRODUCT_NAME "LibraryTool")
    target_sources(LibraryTool PRIVATE Tests/LibraryTool.cpp)
    target_link_libraries(LibraryTool PRIVATE plugin_engine PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(Snapshot PRODUCT_NAME "Snapshot")
    target_sources(Snapshot PRIVATE Tests/Snapshot.cpp)
    target_compile_definitions(Snapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 AAE3_RESOURCES="${CMAKE_SOURCE_DIR}/Resources")
    target_link_libraries(Snapshot PRIVATE ${PLUGIN_NAME} juce::juce_audio_utils)
endif()
