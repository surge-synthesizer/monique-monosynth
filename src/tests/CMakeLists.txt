juce_add_console_app(monique-tests PRODUCT_NAME "monique-tests")

target_sources(monique-tests PRIVATE
    clicks.cpp
    editor.cpp
    main.cpp
    midi_learn.cpp
    paths.cpp
    plugin.cpp
    text.cpp
    timing.cpp
    visuals.cpp
    ${MONIQUE_SOURCES}
)

target_include_directories(monique-tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_compile_definitions(monique-tests PRIVATE
    $<TARGET_PROPERTY:MoniqueMonosynth,COMPILE_DEFINITIONS>
    JUCE_HEADLESS_PLUGIN_CLIENT=1
    MONIQUE_INSTALLER_ASSETS="${CMAKE_SOURCE_DIR}/assets/installer"
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=0
)

target_link_libraries(monique-tests PRIVATE
    catch2
    monique-deps
)

if(MSVC)
    target_compile_options(monique-tests PRIVATE /W2)
endif()
