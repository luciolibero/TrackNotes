cmake_minimum_required(VERSION 3.22)

project(TrackNotes VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Optional configuration flags
set(AAX_SDK_PATH "" CACHE PATH "Optional custom path to Avid AAX SDK (defaults to JUCE 8 bundled AAX SDK on macOS/Windows)")
option(TRACKNOTES_BUILD_AAX "Build AAX format for Pro Tools on macOS/Windows when AAX SDK is available" ON)
option(TRACKNOTES_BUILD_TESTS "Build automated unit tests" ON)
option(TRACKNOTES_COPY_PLUGIN_AFTER_BUILD "Copy built plugin bundles to system plugin folders" OFF)

# Resolve JUCE: use local JUCE_DIR if supplied, otherwise fetch JUCE 8 automatically.
set(JUCE_DIR "" CACHE PATH "Path to an existing local JUCE checkout")
if(JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.17-security
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# Configure plugin formats per OS
set(TRACKNOTES_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND TRACKNOTES_FORMATS AU)
endif()

# Enable AAX on macOS & Windows (Avid does not ship a Linux AAX SDK).
if(TRACKNOTES_BUILD_AAX AND (APPLE OR WIN32))
    set(_TRACKNOTES_AAX_SDK "${AAX_SDK_PATH}")
    if(NOT _TRACKNOTES_AAX_SDK AND DEFINED juce_SOURCE_DIR)
        set(_BUNDLED_AAX_SDK "${juce_SOURCE_DIR}/modules/juce_audio_plugin_client/AAX/SDK")
        if(EXISTS "${_BUNDLED_AAX_SDK}/Interfaces/AAX.h")
            set(_TRACKNOTES_AAX_SDK "${_BUNDLED_AAX_SDK}")
        endif()
    endif()

    if(_TRACKNOTES_AAX_SDK AND EXISTS "${_TRACKNOTES_AAX_SDK}/Interfaces/AAX.h")
        message(STATUS "TrackNotes: Enabling AAX format using SDK at ${_TRACKNOTES_AAX_SDK}")
        juce_set_aax_sdk_path("${_TRACKNOTES_AAX_SDK}")
        list(APPEND TRACKNOTES_FORMATS AAX)
    else()
        message(STATUS "TrackNotes: AAX SDK not found; skipping AAX format (pass -DAAX_SDK_PATH=... to enable)")
    endif()
endif()

message(STATUS "TrackNotes: Building formats: ${TRACKNOTES_FORMATS}")

set(TRACKNOTES_SOURCES
    Source/Model/AudioMemo.h
    Source/Model/AudioMemoCodec.h
    Source/Model/AudioMemoCodec.cpp
    Source/Model/ImageCompressor.h
    Source/Model/ImageCompressor.cpp
    Source/Model/InstanceRegistry.h
    Source/Model/InstanceRegistry.cpp
    Source/Model/Localization.h
    Source/Model/Localization.cpp
    Source/Model/NoteImage.h
    Source/Model/PhotoAnnotation.h
    Source/Model/PhotoAnnotation.cpp
    Source/Model/NoteDocument.h
    Source/Model/NoteDocument.cpp
    Source/Model/QrCodeGenerator.h
    Source/Model/QrCodeGenerator.cpp
    Source/Model/SessionPdfExporter.h
    Source/Model/SessionPdfExporter.cpp
    Source/Model/StudioTemplates.h
    Source/Model/StudioTemplates.cpp
    Source/Model/WifiUploadServer.h
    Source/Model/WifiUploadServer.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/UI/Theme.h
    Source/UI/Theme.cpp
    Source/UI/AudioMemoPanel.h
    Source/UI/AudioMemoPanel.cpp
    Source/UI/ChecklistPanel.h
    Source/UI/ChecklistPanel.cpp
    Source/UI/HelpOverlay.h
    Source/UI/HelpOverlay.cpp
    Source/UI/SessionOverviewComponent.h
    Source/UI/SessionOverviewComponent.cpp
    Source/UI/SettingsBar.h
    Source/UI/SettingsBar.cpp
    Source/UI/TagBarComponent.h
    Source/UI/TagBarComponent.cpp
    Source/UI/WifiQrOverlay.h
    Source/UI/WifiQrOverlay.cpp
    Source/UI/ImageLightbox.h
    Source/UI/ImageLightbox.cpp
    Source/UI/ImageGalleryComponent.h
    Source/UI/ImageGalleryComponent.cpp
)

juce_add_plugin(TrackNotes
    COMPANY_NAME "CQLab"
    COMPANY_COPYRIGHT "Copyright (c) CQLab"
    BUNDLE_ID "com.lucioardito.tracknotes"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${TRACKNOTES_COPY_PLUGIN_AFTER_BUILD}
    PLUGIN_MANUFACTURER_CODE LuAr
    PLUGIN_CODE TNot
    FORMATS ${TRACKNOTES_FORMATS}
    PRODUCT_NAME "TrackNotes"
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect
    AAX_CATEGORY AAX_ePlugInCategory_None
    AAX_IDENTIFIER "com.lucioardito.tracknotes"
)

target_sources(TrackNotes PRIVATE ${TRACKNOTES_SOURCES})

target_include_directories(TrackNotes PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")

target_compile_definitions(TrackNotes
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(TrackNotes
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(TRACKNOTES_BUILD_TESTS)
    enable_testing()

    juce_add_console_app(TrackNotesTests
        PRODUCT_NAME "TrackNotesTests"
    )

    target_sources(TrackNotesTests PRIVATE
        ${TRACKNOTES_SOURCES}
        Tests/TrackNotesTests.cpp
    )

    target_include_directories(TrackNotesTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")

    target_compile_definitions(TrackNotesTests
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JucePlugin_Name="TrackNotes"
    )

    target_link_libraries(TrackNotesTests
        PRIVATE
            juce::juce_audio_processors
            juce::juce_audio_formats
            juce::juce_gui_basics
            juce::juce_graphics
            juce::juce_data_structures
            juce::juce_events
            juce::juce_core
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    add_test(NAME TrackNotesUnitTests COMMAND TrackNotesTests)
endif()
