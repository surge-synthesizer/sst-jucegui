cmake_minimum_required(VERSION 3.10)
project(sst-jucegui VERSION 0.5 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(SST_JUCEGUI_BUILD_EXAMPLES "Add targets for building and running sst-filters examples" FALSE)
option(SST_JUCEGUI_SKIP_AUDIO "Skip JUCE audio definitions" TRUE)
option(SST_JUCEGUI_BUILD_TESTS "Build the juce-free unit tests" FALSE)

set(SST_JUCEGUI_TUNING_LIBRARY AUTO CACHE STRING "Tuning screens: AUTO, ON, OFF")
string(TOUPPER "${SST_JUCEGUI_TUNING_LIBRARY}" SST_JUCEGUI_TUNING_LIBRARY_UPPER)
if (NOT SST_JUCEGUI_TUNING_LIBRARY_UPPER MATCHES "^(AUTO|ON|OFF)$")
    message(FATAL_ERROR
            "SST_JUCEGUI_TUNING_LIBRARY must be AUTO, ON, or OFF; got '${SST_JUCEGUI_TUNING_LIBRARY}'.")
endif ()

if (${SST_JUCEGUI_BUILD_EXAMPLES})
    if (${PROJECT_IS_TOP_LEVEL})
        if (CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
            message(STATUS "Including reduced MSVC warning flags")
            add_compile_options(
                    /wd4244   # convert float from double
                    /wd4305   # truncate from double to float
                    /wd4018   # signed unsigned compare
                    /wd4996   # don't warn on stricmp vs _stricmp and other posix names
                    /wd4267   # converting size_t <-> int
                    /wd4005   # macro redefinition for nominmax
                    /utf-8
            )
        endif ()
    endif()

    message(STATUS "Including SST JUCEGUI Examples")

    if (NOT TARGET juce::juce_gui_basics)
        if (NOT DEFINED SST_JUCEGUI_JUCE_VERSION)
            set(SST_JUCEGUI_JUCE_VERSION 8.0.4)
        endif()
        message(STATUS "Downloading JUCE ${SST_JUCEGUI_JUCE_VERSION}")
        set(FETCHCONTENT_QUIET FALSE)
        include(cmake/CPM.cmake)
        CPMAddPackage("gh:juce-framework/JUCE#${SST_JUCEGUI_JUCE_VERSION}")

        add_library(JUCE INTERFACE)
    endif ()

    if (NOT SST_JUCEGUI_TUNING_LIBRARY_UPPER STREQUAL "OFF" AND NOT TARGET tuning-library)
        message(STATUS "Downloading tuning-library")
        include(cmake/CPM.cmake)
        CPMAddPackage("gh:surge-synthesizer/tuning-library#main")
    endif ()
endif ()

if (SST_JUCEGUI_TUNING_LIBRARY_UPPER STREQUAL "OFF")
    set(SST_JUCEGUI_TUNING_ON FALSE)
elseif (TARGET tuning-library)
    set(SST_JUCEGUI_TUNING_ON TRUE)
elseif (SST_JUCEGUI_TUNING_LIBRARY_UPPER STREQUAL "ON")
    message(FATAL_ERROR
            "SST_JUCEGUI_TUNING_LIBRARY=ON but there is no tuning-library target. "
            "Add tuning-library to your build before sst-jucegui.")
else ()
    set(SST_JUCEGUI_TUNING_ON FALSE)
endif ()

if (${SST_JUCEGUI_BUILD_EXAMPLES})
    add_subdirectory(examples)
endif ()

if (${SST_JUCEGUI_BUILD_TESTS})
    enable_testing()
    add_subdirectory(tests)
    # the tests need no juce, so a tests-only build stops here
    if (NOT TARGET juce::juce_gui_basics)
        return()
    endif ()
endif ()

if (NOT TARGET juce::juce_gui_basics)
    message(WARNING "juce::juce_gui_basics not found. If you are building top level")
    message(WARNING "rebuild with -DSST_JUCEGUI_BUILD_EXAMPLES=TRUE")
    message(FATAL_ERROR "halting compilation")
endif ()

include(cmake/CmakeRC.cmake)

cmrc_add_resource_library(sst-jucegui-resources NAMESPACE sst::jucegui::resources
        res/glyphs/add-mod.svg
        res/glyphs/arrow-ltor.svg
        res/glyphs/close.svg
        res/glyphs/curve.svg
        res/glyphs/down.svg
        res/glyphs/edit.svg
        res/glyphs/ellipsis-h.svg
        res/glyphs/exclusive-group.svg
        res/glyphs/ellipsis-v.svg
        res/glyphs/favorite.svg
        res/glyphs/forward-backward.svg
        res/glyphs/folder.svg
        res/glyphs/file-music.svg
        res/glyphs/freeze.svg
        res/glyphs/left-right.svg
        res/glyphs/left.svg
        res/glyphs/link.svg
        res/glyphs/lock.svg
        res/glyphs/memory.svg
        res/glyphs/metronome.svg
        res/glyphs/midi.svg
        res/glyphs/minus.svg
        res/glyphs/mul-mod.svg
        res/glyphs/note-priority.svg
        res/glyphs/pan.svg
        res/glyphs/pin.svg
        res/glyphs/plus-minus.svg
        res/glyphs/plus.svg
        res/glyphs/polyphony.svg
        res/glyphs/portamento.svg
        res/glyphs/power.svg
        res/glyphs/reverse.svg
        res/glyphs/right.svg
        res/glyphs/routing-post-fader.svg
        res/glyphs/routing-pre-fader.svg
        res/glyphs/routing-pre-fx.svg
        res/glyphs/save.svg
        res/glyphs/search.svg
        res/glyphs/settings.svg
        res/glyphs/shortcircuit-logo.svg
        res/glyphs/show-info.svg
        res/glyphs/speaker.svg
        res/glyphs/step-count.svg
        res/glyphs/surge-logo.svg
        res/glyphs/trash.svg
        res/glyphs/tuning.svg
        res/glyphs/unpin.svg
        res/glyphs/up-down.svg
        res/glyphs/up.svg
        res/glyphs/volume.svg
)
set_target_properties(sst-jucegui-resources PROPERTIES UNITY_BUILD FALSE)

if (TARGET clap_juce_shim_requirements)
    message(STATUS "Adopting juce binary requirement from clap juce shim")
    add_library(sst-jucegui-juce-requirements INTERFACE)
    target_link_libraries(sst-jucegui-juce-requirements INTERFACE clap_juce_shim_requirements)
else()
    if (${CMAKE_UNITY_BUILD})
        add_library(sst-jucegui-juce-requirements STATIC)
        target_link_libraries(sst-jucegui-juce-requirements PRIVATE juce::juce_gui_basics juce::juce_gui_extra)

        target_compile_definitions(sst-jucegui-juce-requirements
                INTERFACE
                $<TARGET_PROPERTY:sst-jucegui-juce-requirements,COMPILE_DEFINITIONS>)

        target_include_directories(sst-jucegui-juce-requirements
                INTERFACE
                $<TARGET_PROPERTY:sst-jucegui-juce-requirements,INCLUDE_DIRECTORIES>)


        target_include_directories(sst-jucegui-juce-requirements PUBLIC ${incl})
        target_compile_definitions(sst-jucegui-juce-requirements PUBLIC
                ${defn}
                JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1

                JUCE_USE_CURL=0
                JUCE_WEB_BROWSER=0
        )

        set_target_properties(sst-jucegui-juce-requirements PROPERTIES UNITY_BUILD FALSE)
    else()
        add_library(sst-jucegui-juce-requirements INTERFACE)
        target_link_libraries(sst-jucegui-juce-requirements INTERFACE juce::juce_gui_basics juce::juce_gui_extra)

        target_compile_definitions(sst-jucegui-juce-requirements INTERFACE
            JUCE_USE_CURL=0
            JUCE_WEB_BROWSER=0
        )

        if(NOT ${SST_JUCEGUI_SKIP_AUDIO})
            target_compile_definitions(sst-jucegui-juce-requirements INTERFACE
                JUCE_JACK=0
                JUCE_ALSA=0
                JUCE_WASAPI=0
                JUCE_DIRECTSOUND=0
            )
        else()
            message(STATUS "SST_JUCEGUI_SKIP_AUDIO is set to TRUE. Audio flags are skipped.")
        endif()

    endif()
endif()

add_library(${PROJECT_NAME} STATIC
        src/sst/jucegui/components/ComponentBase.cpp
        src/sst/jucegui/components/CompactPlot.cpp
        src/sst/jucegui/components/ContinuousParamEditor.cpp
        src/sst/jucegui/components/DiscreteParamEditor.cpp
        src/sst/jucegui/components/DiscreteParamMenuBuilder.cpp
        src/sst/jucegui/components/DraggableTextEditableValue.cpp
        src/sst/jucegui/components/DraggableTextEditableDiscreteValue.cpp
        src/sst/jucegui/components/GlyphButton.cpp
        src/sst/jucegui/components/GlyphPainter.cpp
        src/sst/jucegui/components/HSlider.cpp
        src/sst/jucegui/components/HSliderFilled.cpp
        src/sst/jucegui/components/JogUpDownButton.cpp
        src/sst/jucegui/components/Knob.cpp
        src/sst/jucegui/components/ListView.cpp
        src/sst/jucegui/components/MenuButton.cpp
        src/sst/jucegui/components/MultiSwitch.cpp
        src/sst/jucegui/components/NameJogLabel.cpp
        src/sst/jucegui/components/NamedPanel.cpp
        src/sst/jucegui/components/NamedPanelDivider.cpp
        src/sst/jucegui/components/SevenSegmentControl.cpp
        src/sst/jucegui/components/TabularizedTreeViewer.cpp
        src/sst/jucegui/components/TextEditor.cpp
        src/sst/jucegui/components/TextPushButton.cpp
        src/sst/jucegui/components/ToggleButton.cpp
        src/sst/jucegui/components/ToggleButtonRadioGroup.cpp
        src/sst/jucegui/components/ToolTip.cpp
        src/sst/jucegui/components/VSlider.cpp

        src/sst/jucegui/screens/KeyBindingEditor.cpp

        src/sst/jucegui/component-adapters/ComponentTags.cpp

        src/sst/jucegui/layouts/JsonLayoutEngine.cpp

        src/sst/jucegui/data/TreeTable.cpp

        src/sst/jucegui/markdown/MarkdownComponent.cpp
        src/sst/jucegui/markdown/md4c/md4c.c

        src/sst/jucegui/style/StyleAndSettingsConsumer.cpp
        src/sst/jucegui/style/StyleSheet.cpp
        )

# md4c is vendored C; keep it out of any C++ unity blob.
set_source_files_properties(src/sst/jucegui/markdown/md4c/md4c.c
        PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)

target_include_directories(${PROJECT_NAME} PUBLIC include)
target_link_libraries(${PROJECT_NAME} PUBLIC
        sst-jucegui-juce-requirements
        sst-jucegui-resources)

if (SST_JUCEGUI_TUNING_ON)
    message(STATUS "sst-jucegui: tuning screens ENABLED")
    target_sources(${PROJECT_NAME} PRIVATE
            src/sst/jucegui/data/TuningHolder.cpp
            src/sst/jucegui/screens/tuning/TuningSidebar.cpp
            src/sst/jucegui/screens/tuning/TuningEditor.cpp
            src/sst/jucegui/screens/tuning/SCLKBMEditor.cpp
            src/sst/jucegui/screens/tuning/RadialEditor.cpp
            src/sst/jucegui/screens/tuning/IntervalScreens.cpp)
    target_link_libraries(${PROJECT_NAME} PUBLIC tuning-library)
    target_compile_definitions(${PROJECT_NAME} PUBLIC SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE=1)
else ()
    if (SST_JUCEGUI_TUNING_LIBRARY_UPPER STREQUAL "OFF")
        message(STATUS "sst-jucegui: tuning screens disabled (SST_JUCEGUI_TUNING_LIBRARY=OFF)")
    else ()
        message(STATUS "sst-jucegui: tuning screens disabled (no tuning-library target)")
    endif ()
endif ()


set_property(TARGET ${PROJECT_NAME} PROPERTY C_VISIBILITY_PRESET hidden)
set_property(TARGET ${PROJECT_NAME} PROPERTY VISIBILITY_INLINES_HIDDEN ON)

if (APPLE)
    target_compile_definitions(${PROJECT_NAME} PRIVATE JUCEGUI_MAC=1)
elseif (WIN32)
    target_compile_definitions(${PROJECT_NAME} PRIVATE JUCEGUI_WIN=1)
else()
    target_compile_definitions(${PROJECT_NAME} PRIVATE JUCEGUI_LIN=1)
endif()
