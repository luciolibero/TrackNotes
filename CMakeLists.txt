cmake_minimum_required(VERSION 3.22)

project(TrackNotes VERSION 1.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Optional configuration flags
set(AAX_SDK_PATH "" CACHE PATH "Optional custom path to Avid AAX SDK (defaults to JUCE 8 bundled AAX SDK on macOS/Windows)")
set(JUCE_DIR "" CACHE PATH "Optional path to a local JUCE checkout (skips FetchContent download)")
option(TRACKNOTES_BUILD_AAX "Build Pro Tools AAX plugin format on macOS and Windows" ON)
option(TRACKNOTES_COPY_PLUGIN_AFTER_BUILD "Install compiled plugins into system plugin folders after build" OFF)
option(TRACKNOTES_BUILD_TESTS "Build TrackNotes automated unit tests" ON)

# Fetch or use local JUCE
if(JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(STATUS "TrackNotes: Using local JUCE at ${JUCE_DIR}")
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

# Determine plugin formats for current platform
set(TRACKNOTES_FORMATS VST3 Standalone)

if(APPLE)
    list(APPEND TRACKNOTES_FORMATS AU)
endif()

if(TRACKNOTES_BUILD_AAX AND (APPLE OR WIN32))
    if(AAX_SDK_PATH)
        if(EXISTS "${AAX_SDK_PATH}")
            message(STATUS "TrackNotes: Enabling AAX target using custom SDK at ${AAX_SDK_PATH}")
            juce_set_aax_sdk_path("${AAX_SDK_PATH}")
        else()
            message(FATAL_ERROR "AAX_SDK_PATH was set to '${AAX_SDK_PATH}', but that directory does not exist.")
        endif()
    else()
        message(STATUS "TrackNotes: Enabling AAX target using JUCE 8 bundled AAX SDK")
    endif()
    list(APPEND TRACKNOTES_FORMATS AAX)
endif()

message(STATUS "TrackNotes: Building formats: ${TRACKNOTES_FORMATS}")

set(TRACKNOTES_SOURCES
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
    Source/Model/SessionPdfExporter.h
    Source/Model/SessionPdfExporter.cpp
    Source/Model/StudioTemplates.h
    Source/Model/StudioTemplates.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/UI/Theme.h
    Source/UI/Theme.cpp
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
            juce::juce_gui_basics
            juce::juce_graphics
            juce::juce_data_structures
            juce::juce_events
            juce::juce_core
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    add_test(NAME TrackNotesUnitTests COMMAND TrackNotesTests)
endif()
