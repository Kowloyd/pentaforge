cmake_minimum_required(VERSION 3.22)
project(Pentaforge VERSION 0.10.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(PENTAFORGE_BUILD_TESTS "Build the unit, performance and VST3 host tests" ON)
option(PENTAFORGE_INSTALL_PLUGIN "Copy the plugin into the user's plugin folder after building" OFF)
set(PENTAFORGE_JUCE_DIR "" CACHE PATH "Local JUCE checkout (empty: download the pinned release)")

# --- JUCE, pinned so release builds are reproducible -------------------------
if(PENTAFORGE_JUCE_DIR)
    add_subdirectory("${PENTAFORGE_JUCE_DIR}" JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(PENTAFORGE_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PENTAFORGE_FORMATS AU)
endif()

# --- Factory presets, built into the plugin ------------------------------------
juce_add_binary_data(PentaforgeData SOURCES Resources/FactoryPresets.txt)
set_target_properties(PentaforgeData PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

# --- Shared sources, compiled into both the plugin and the tests -------------
add_library(PentaforgeShared INTERFACE)
target_sources(PentaforgeShared INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Core/ParameterManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Core/Voice.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Core/VoiceManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Core/SynthEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/EngineFactory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/CyclicEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/OscillatorColour.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/FmMatrix/FmMatrixEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/FmMatrix/FmPatch.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/Granular/GranularEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/Resonator/ModalModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/Resonator/ResonatorEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/Wavetable/FactoryTables.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/Wavetable/WavetableBank.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/Wavetable/WavetableEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/Wavetable/WavetableStore.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/SampleManager/FactorySamples.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Presets/FactoryPresets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Presets/PresetManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Randomize/Randomizer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/PresetsPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/RandomPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/SampleManager/SampleLibrary.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/SampleManager/SampleStore.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/WavetableEditor/Formula.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/WavetableEditor/WavetableTools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/VirtualAnalog/BandlimitedTables.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engines/VirtualAnalog/VirtualAnalogEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Modulation/ModMatrix.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Plugin/PluginProcessor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Plugin/PluginEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/PentaLookAndFeel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Controls.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Displays.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/KeyboardView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Filters/Filter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Effects/FxInfo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Effects/FxChain.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Effects/ReverbFx.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Effects/DelayFx.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Effects/SweepFx.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Effects/DriveFx.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Effects/ShiftFx.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Effects/SpectralFx.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Effects/ToolFx.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/FxPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Sequencer/SeqPattern.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Sequencer/LayerSequencer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/StepEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/SequencerPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/Envelopes/ModShapes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/NumberField.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/MatrixControls.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/ShapeEditors.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/TableChoice.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/SampleButton.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/MainPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/OscillatorPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/ModulationPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/LayersPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/WavetablePage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/GranularPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/FmPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/FilterPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/MatrixPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/ResonatorPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/GUI/Pages/SystemPage.cpp)
target_include_directories(PentaforgeShared INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
target_link_libraries(PentaforgeShared INTERFACE PentaforgeData)
target_compile_definitions(PentaforgeShared INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    PENTAFORGE_VERSION="${PROJECT_VERSION}")

# Linux: optional system libraries are switched off when their headers are absent.
if(UNIX AND NOT APPLE)
    include(CheckIncludeFile)
    foreach(pair "alsa/asoundlib.h=JUCE_ALSA" "X11/extensions/Xrandr.h=JUCE_USE_XRANDR"
                 "X11/extensions/Xinerama.h=JUCE_USE_XINERAMA" "X11/Xcursor/Xcursor.h=JUCE_USE_XCURSOR"
                 "X11/extensions/XInput2.h=JUCE_USE_XINPUT")
        string(REPLACE "=" ";" pair "${pair}")
        list(GET pair 0 header)
        list(GET pair 1 macro)
        find_path(${macro}_DIR ${header})
        if(NOT ${macro}_DIR)
            message(WARNING "${header} not found: building with ${macro}=0")
            target_compile_definitions(PentaforgeShared INTERFACE ${macro}=0)
            if(macro STREQUAL "JUCE_ALSA")
                message(WARNING "Without ALSA there is no live audio device, so the Standalone app is skipped")
                list(REMOVE_ITEM PENTAFORGE_FORMATS Standalone)
            endif()
        endif()
    endforeach()
endif()

juce_add_plugin(Pentaforge
    PRODUCT_NAME "Pentaforge"
    COMPANY_NAME "Pentaforge"
    BUNDLE_ID "com.pentaforge.synth"
    PLUGIN_MANUFACTURER_CODE Pntf
    PLUGIN_CODE Pfg1
    FORMATS ${PENTAFORGE_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD ${PENTAFORGE_INSTALL_PLUGIN})

target_link_libraries(Pentaforge
    PRIVATE PentaforgeShared juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(PENTAFORGE_BUILD_TESTS)
    enable_testing()

    juce_add_console_app(PentaforgeTests PRODUCT_NAME "PentaforgeTests")
    target_sources(PentaforgeTests PRIVATE Tests/TestMain.cpp Tests/AllocationGuard.cpp)
    target_compile_definitions(PentaforgeTests PRIVATE PENTAFORGE_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/Tests/Data")
    target_compile_definitions(PentaforgeTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(PentaforgeTests PRIVATE PentaforgeShared juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_test(NAME PentaforgeTests COMMAND PentaforgeTests)

    # Loads the finished .vst3 through JUCE's plugin host, as a DAW would.
    juce_add_console_app(PentaforgeHostTest PRODUCT_NAME "PentaforgeHostTest")
    target_sources(PentaforgeHostTest PRIVATE Tests/HostTest.cpp)
    target_compile_definitions(PentaforgeHostTest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(PentaforgeHostTest PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
    target_compile_definitions(PentaforgeHostTest PRIVATE $<TARGET_PROPERTY:PentaforgeShared,INTERFACE_COMPILE_DEFINITIONS>)
    add_dependencies(PentaforgeHostTest Pentaforge_VST3)
    add_test(NAME PentaforgeHostTest COMMAND PentaforgeHostTest "$<TARGET_GENEX_EVAL:Pentaforge_VST3,$<TARGET_PROPERTY:Pentaforge_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")
endif()
