cmake_minimum_required(VERSION 3.22)

# Set Apple platform settings before project() initializes compiler/cache defaults.
# FORCE also repairs build directories configured with an empty or newer target.
if(CMAKE_HOST_APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version" FORCE)
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal macOS binary" FORCE)
    endif()
endif()

project(FaseGrooveDrums VERSION 0.31.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(FGD_BUILD_PLUGIN "Build the JUCE plug-in (needs JUCE)" ON)
option(FGD_BUILD_TESTS  "Build the engine unit tests" ON)

#==============================================================================
# Drum engine (pure C++, no JUCE)
add_library(fgd_engine STATIC
    Source/engine/Drums.cpp
    Source/engine/Generators.cpp
    Source/engine/GrooveEngine.cpp)
target_include_directories(fgd_engine PUBLIC Source/engine)
set_target_properties(fgd_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(FGD_BUILD_TESTS)
    enable_testing()
    add_executable(fgd_engine_tests tests/EngineTests.cpp)
    target_include_directories(fgd_engine_tests PRIVATE ThirdParty/fasegroove-common)
    target_link_libraries(fgd_engine_tests PRIVATE fgd_engine)
    add_test(NAME engine COMMAND fgd_engine_tests)
endif()

#==============================================================================
# Plug-in
if(FGD_BUILD_PLUGIN)
    # Use a local JUCE checkout with -DJUCE_DIR=/path/to/JUCE, otherwise download it.
    set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout")

    if(JUCE_DIR)
        add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 8.0.18-security
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()

    set(FGD_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND FGD_FORMATS AU)
    endif()

    juce_add_plugin(FaseGrooveDrums
        PLIST_TO_MERGE "<plist><dict><key>LSMinimumSystemVersion</key><string>${CMAKE_OSX_DEPLOYMENT_TARGET}</string></dict></plist>"
        PRODUCT_NAME "Fase Groove Drums"
        COMPANY_NAME "FS Pitch"
        BUNDLE_ID "com.fspitch.fasegroovedrums"
        PLUGIN_MANUFACTURER_CODE FsPt
        PLUGIN_CODE Fgd1
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon_512.png"
        FORMATS ${FGD_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Instrument Drum Generator
        AU_MAIN_TYPE kAudioUnitType_MusicDevice)

    juce_add_binary_data(FaseGrooveDrumsData SOURCES
        Resources/fgd_icon.svg
        Resources/fs_pitch_logo.png
        Resources/Inter-Regular.otf
        Resources/Inter-SemiBold.otf)

    target_sources(FaseGrooveDrums PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Product.cpp
        # The family's shared module, vendored by fasegroove/scripts/sync.sh (do not edit here).
        ThirdParty/fasegroove-common/Branding.cpp
        ThirdParty/fasegroove-common/Localisation.cpp
        ThirdParty/fasegroove-common/Updater.cpp
        ThirdParty/fasegroove-common/EditorWidgets.cpp
        ThirdParty/fasegroove-common/UpdateOverlay.cpp)
    target_include_directories(FaseGrooveDrums PUBLIC ThirdParty/fasegroove-common)

    target_compile_definitions(FaseGrooveDrums PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_MP3AUDIOFORMAT=1   # MP3 samples and loops on Linux too (macOS and Windows decode them through the system)
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(FaseGrooveDrums
        PUBLIC
            FaseGrooveDrumsData
        PRIVATE
            fgd_engine
            juce::juce_audio_utils
            juce::juce_cryptography   # the updater checks downloads (SHA-256)
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    # Plug-in level tests (state, grid, MIDI export, transport); run by ctest in CI.
    if(FGD_BUILD_TESTS)
        juce_add_console_app(fgd_plugin_tests PRODUCT_NAME "Fase Groove Drums Tests")
        target_sources(fgd_plugin_tests PRIVATE tests/PluginTests.cpp)
        target_link_libraries(fgd_plugin_tests PRIVATE FaseGrooveDrums juce::juce_audio_utils juce::juce_cryptography)
        add_test(NAME plugin COMMAND fgd_plugin_tests)
    endif()
endif()
