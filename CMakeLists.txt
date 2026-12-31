cmake_minimum_required(VERSION 3.15)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_OSX_DEPLOYMENT_TARGET 10.15 CACHE STRING "Build for 10.15")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(BUILD_SHARED_LIBS)
    message(WARNING "Overriding BUILD_SHARED_LIBS=ON: Monique always links its libraries statically")
    set(BUILD_SHARED_LIBS OFF)
endif()

string(TIMESTAMP DAY_OF_YEAR "%j")
string(TIMESTAMP YEAR "%Y")
math(EXPR PART3 "(${YEAR}-2025)*366 + ${DAY_OF_YEAR}")

project(MoniqueMonosynth VERSION 2.0.0.${PART3} LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

message(STATUS "Monique CMake Build: Version=${PROJECT_VERSION} BuildType=${CMAKE_BUILD_TYPE}")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

if (CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang"
        AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 21)
    message(STATUS "Silencing #warning on AppleClang ${CMAKE_CXX_COMPILER_VERSION}")
    string(APPEND CMAKE_CXX_FLAGS " -Wno-#warnings")
    string(APPEND CMAKE_OBJCXX_FLAGS " -Wno-#warnings")
endif ()

# gcc can use mm0 as scratch without emms, leaving x87 broken for the next plugin
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    message(STATUS "Disabling MMX on x86-64 gcc")
    add_compile_options(-mno-mmx)
endif()

option(ENABLE_ASAN "Enable Address Sanitizer" OFF)
option(ENABLE_TSAN "Enable Thread Sanitizer" OFF)
option(COPY_PLUGIN_AFTER_BUILD "Copy plugin after build is complete" OFF)
option(MONIQUE_BUILD_TESTS "Build Monique test suite" OFF)

include(libs/sst/sst-plugininfra/cmake/git-version-functions.cmake)
version_from_versionfile_or_git()
message(STATUS "DISPLAY_VERSION=${GIT_IMPLIED_DISPLAY_VERSION}; COMMIT_HASH=${GIT_COMMIT_HASH}; BRANCH=${GIT_BRANCH}")

add_subdirectory(libs)
version_from_versionfile_or_git()

if(ENABLE_ASAN AND ENABLE_TSAN)
    message(FATAL_ERROR "Cannot enable both AddressSanitizer and ThreadSanitizer at the same time")
endif()

if(ENABLE_ASAN)
    message(STATUS "Building with AddressSanitizer enabled")

    if(MSVC)
        add_compile_options(/fsanitize=address)
        message(STATUS "Note: For MSVC, you may need to set _NO_DEBUG_HEAP=1 environment variable")
    else()
        add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address)
    endif()
endif()

if(ENABLE_TSAN)
    if(WIN32)
        message(WARNING "ThreadSanitizer is not supported on Windows. Disabling TSAN.")
        set(ENABLE_TSAN OFF)
    else()
        message(STATUS "Building with ThreadSanitizer enabled")
        add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
        add_link_options(-fsanitize=thread)

        if(CMAKE_BUILD_TYPE STREQUAL "Debug")
            message(STATUS "Setting optimization level for ThreadSanitizer")
            add_compile_options(-O1)
        endif()
    endif()
endif()

set(ENABLE_ASIO OFF)
set(SSTPI_ASIOSDK "${CMAKE_SOURCE_DIR}/libs/sst/sst-plugininfra/libs/asiosdk")

if(EXISTS "${CMAKE_SOURCE_DIR}/libs/sst/sst-plugininfra/libs/asiosdk")
    if(WIN32)
        message(STATUS "ASIO SDK located in sst-plugininfra. Enabling!")
        add_compile_definitions(JUCE_ASIO=1)
        set(ENABLE_ASIO ON)
    else()
        message(STATUS "ASIO is only available on Windows!")
        add_compile_definitions(JUCE_ASIO=0)
    endif()
else()
    message(STATUS "ASIO SDK not found! Disabling ASIO support.")
endif()

add_compile_definitions(JUCE_WEB_BROWSER=0)
add_compile_definitions(JUCE_USE_CURL=0)

list(APPEND MONIQUE_JUCE_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND MONIQUE_JUCE_FORMATS AU)
endif()

# hosts find saved sessions by the codes, ids and names here
juce_add_plugin(MoniqueMonosynth
    COMPANY_NAME "Surge Synth Team"
    COMPANY_WEBSITE "https://surge-synth-team.org"
    BUNDLE_ID "org.surge-synth-team.monique"
    PLUGIN_MANUFACTURER_CODE "VmbA"
    PLUGIN_CODE "moni"
    AU_EXPORT_PREFIX "moniAU"
    PLUGIN_NAME "Monique"
    DESCRIPTION "Monophonic Unique Synthesizer"
    FORMATS ${MONIQUE_JUCE_FORMATS}
    ICON_BIG "${CMAKE_SOURCE_DIR}/resources/icon/monique_512x512.png"
    PRODUCT_NAME "MoniqueMonosynth"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD ${COPY_PLUGIN_AFTER_BUILD}
    VST3_AUTO_MANIFEST FALSE
)

set(MONIQUE_SOURCES
    ${CMAKE_SOURCE_DIR}/src/core/monique_core_Datastructures.cpp
    ${CMAKE_SOURCE_DIR}/src/core/monique_core_Parameters.cpp
    ${CMAKE_SOURCE_DIR}/src/core/monique_core_ParamText.cpp
    ${CMAKE_SOURCE_DIR}/src/core/monique_core_Paths.cpp
    ${CMAKE_SOURCE_DIR}/src/core/monique_core_Processor.cpp
    ${CMAKE_SOURCE_DIR}/src/core/monique_core_Synth.cpp
    ${CMAKE_SOURCE_DIR}/src/core/mono_AudioDeviceManager.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_AmpPainter.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_Credits.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_DragPad.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_ENVPopup.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_GlobalSettings.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_Info.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_LookAndFeel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_MFOPopup.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_MIDIIO.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_MainWindow.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_MidiLearnPopup.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_ModulationSlider.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_Morph.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_OptionPopup.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_Overlay.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_Playback.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_Refresher.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/monique_ui_SegmentedMeter.cpp
)

target_sources(MoniqueMonosynth PRIVATE ${MONIQUE_SOURCES})

target_include_directories(MoniqueMonosynth PRIVATE
    src
    $<$<BOOL:${ENABLE_ASIO}>:${SSTPI_ASIOSDK}/common>
)

add_library(monique-deps INTERFACE)

target_link_libraries(monique-deps INTERFACE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    BinaryData

    mts-client

    version_information

    fmt
    simde
    sst-cpputils
    sst-basic-blocks
    sst-plugininfra::filesystem
    sst-plugininfra
)

target_link_libraries(MoniqueMonosynth PRIVATE monique-deps)

target_compile_definitions(MoniqueMonosynth PRIVATE
    JUCE_VST3_CAN_REPLACE_VST2=0
    IS_STANDALONE_WITH_OWN_AUDIO_MANAGER_AND_MIDI_HANDLING=0
    $<$<PLATFORM_ID:Linux>:JUCE_JACK=1>
)

# warnings the old code still trips, see issue 16
set(MONIQUE_LEGACY_WARNINGS
    -Wno-deprecated-declarations
    -Wno-deprecated-enum-float-conversion
    -Wno-delete-non-virtual-dtor
    -Wno-reorder
    -Wno-unused-but-set-variable
    -Wno-unused-variable
)

if(MSVC)
    target_compile_options(MoniqueMonosynth PRIVATE /W2)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(MoniqueMonosynth PRIVATE
        -Wall
        -Werror
        -Wno-language-extension-token
        -Wno-macro-redefined
        -Wno-unused-function
        -Wno-unused-lambda-capture -Wno-unused-private-field
        ${MONIQUE_LEGACY_WARNINGS}
    )
else()
    target_compile_options(MoniqueMonosynth PRIVATE
            -Wall -Werror -Wno-unused-function
            "$<$<COMPILE_LANGUAGE:CXX>:${MONIQUE_LEGACY_WARNINGS}>"
            $<$<COMPILE_LANGUAGE:C,OBJC>:-Wno-maybe-uninitialized> # for juce
    )
    if(${CMAKE_CXX_COMPILER_VERSION} LESS 13)
        target_compile_options(MoniqueMonosynth PRIVATE
               -Wno-use-after-free # gcc12.2 just gets this wrong
               -Wno-restrict # gcc12 false positive inside std::string at -O3
        )
    endif()
    if(${CMAKE_CXX_COMPILER_VERSION} GREATER 13)
        target_compile_options(MoniqueMonosynth PRIVATE
                -Wno-maybe-uninitialized # gcc14 complains about juce_Var semi-correctly
        )
    endif()
endif()

clap_juce_extensions_plugin(TARGET MoniqueMonosynth
    CLAP_ID "org.surge-synth-team.monique-monosynth"
    CLAP_FEATURES instrument synthesizer "mono synth" basses leads)

add_subdirectory(assets)

include(basic_installer)

if(MONIQUE_BUILD_TESTS)
    add_subdirectory(src/tests)
endif()

# a handy rule to install the assets on linux systems
if(UNIX AND NOT APPLE)
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/installer/Surge Synth Team"
            DESTINATION ${CMAKE_INSTALL_PREFIX}/share)
endif()
