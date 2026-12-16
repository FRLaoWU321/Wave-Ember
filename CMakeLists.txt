cmake_minimum_required(VERSION 3.22)
if (DEFINED ENV{PLUGIN_DEV_BUILD_CMAKE_POLICY})
    include("$ENV{PLUGIN_DEV_BUILD_CMAKE_POLICY}")
endif()
project(WaveEmber VERSION 0.99.111 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
if(MSVC)
 add_compile_options(/utf-8)
endif()
set(default_juce_dir "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE")
if(NOT EXISTS "${default_juce_dir}/CMakeLists.txt" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../ModFX/libs/JUCE/CMakeLists.txt")
 set(default_juce_dir "${CMAKE_CURRENT_SOURCE_DIR}/../ModFX/libs/JUCE")
endif()
set(JUCE_DIR "${default_juce_dir}" CACHE PATH "JUCE source directory")
if(NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
 message(FATAL_ERROR "JUCE source not found. Clone JUCE 9.0.2 into external/JUCE or set -DJUCE_DIR=<path>.")
endif()
add_subdirectory("${JUCE_DIR}" JUCE)
juce_add_plugin(WaveEmber COMPANY_NAME "LaoWU Synth" BUNDLE_ID "com.laowusynth.waveember"
 PLUGIN_MANUFACTURER_CODE Lwsy PLUGIN_CODE WvEb PRODUCT_NAME "Wave Ember"
 FORMATS VST3 IS_SYNTH FALSE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE
 COPY_PLUGIN_AFTER_BUILD FALSE VST3_CATEGORIES Fx Modulation)
target_sources(WaveEmber PRIVATE Source/PluginProcessor.cpp Source/PluginProcessor.h Source/PluginEditor.cpp Source/PluginEditor.h Source/Evolution.h Source/VoiceFusion.h Source/CarrierShaper.h Source/SpectrumAnalyzer.h Source/OutputSoftClip.h Source/LowBandPreserver.h Source/LowBandPreserverLegacy.h Source/LowBandPreserverCandidate.h)
target_compile_definitions(WaveEmber PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_sources(WaveEmber PRIVATE Source/ControlEditing.cpp Source/ControlEditing.h)
target_link_libraries(WaveEmber PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_executable(EvolutionTests Tests/EvolutionTests.cpp Source/Evolution.h)
enable_testing()
add_test(NAME EvolutionTests COMMAND EvolutionTests)
add_executable(VoiceFusionTests Tests/VoiceFusionTests.cpp Source/VoiceFusion.h)
add_test(NAME VoiceFusionTests COMMAND VoiceFusionTests)



# Localized MSVC /showIncludes can prevent Ninja from tracking headers.
# Explicit dependencies keep allocations and class layouts consistent.
set_source_files_properties(Source/PluginProcessor.cpp Source/PluginEditor.cpp PROPERTIES
 OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginEditor.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginProcessor.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/Evolution.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/VoiceFusion.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/CurveTools.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/SpectralControls.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/CarrierShaper.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/SpectrumAnalyzer.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/OutputSoftClip.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserver.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserverLegacy.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserverCandidate.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/DirectDynamics.h")


juce_add_console_app(ProcessorTests PRODUCT_NAME "Wave Ember Processor Tests")
target_sources(ProcessorTests PRIVATE Tests/ProcessorTests.cpp)
target_link_libraries(ProcessorTests PRIVATE WaveEmber juce::juce_audio_utils)
target_compile_definitions(ProcessorTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
add_test(NAME ProcessorTests COMMAND ProcessorTests)
add_test(NAME ControlEditingTests COMMAND ProcessorTests --control-editing)
add_test(NAME EditorReviewTests COMMAND ProcessorTests --review-fixes)
add_test(NAME LowMixHandoffTests COMMAND ProcessorTests --mix-handoff-check)
add_test(NAME MonoDirectEquivalenceTests COMMAND ProcessorTests --mono-direct-equivalence)
add_test(NAME LowAwareFeatureTests COMMAND ProcessorTests --low-aware-feature)
add_test(NAME LowShiftLabelTests COMMAND ProcessorTests --low-shift-label)
add_test(NAME LowFocusShiftTests COMMAND ProcessorTests --focus-phase-sweep)
add_test(NAME LowSmallUiTests COMMAND ProcessorTests --ui-low-small "${CMAKE_BINARY_DIR}/ui-low-small.png")
add_test(NAME DefaultUiTests COMMAND ProcessorTests --ui-default "${CMAKE_BINARY_DIR}/ui-default.png")
add_test(NAME DefaultSmallUiTests COMMAND ProcessorTests --ui-default-small "${CMAKE_BINARY_DIR}/ui-default-small.png")
add_test(NAME NoiseSmallUiTests COMMAND ProcessorTests --ui-noise-small "${CMAKE_BINARY_DIR}/ui-noise-small.png")
add_test(NAME ChordMidiUiTests COMMAND ProcessorTests --ui-chord-map "${CMAKE_BINARY_DIR}/ui-chord-map.png")
add_test(NAME ChordFusionUiTests COMMAND ProcessorTests --ui-chord-fusion "${CMAKE_BINARY_DIR}/ui-chord-fusion.png")
add_test(NAME BandLayoutUiTests COMMAND ProcessorTests --ui-band-layout "${CMAKE_BINARY_DIR}/ui-band-layout.png")
add_test(NAME BandLayoutAutoUiTests COMMAND ProcessorTests --ui-band-layout-auto "${CMAKE_BINARY_DIR}/ui-band-layout-auto.png")

# Track headers explicitly for localized MSVC /showIncludes output.
set_source_files_properties(Tests/ProcessorTests.cpp PROPERTIES
 OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginProcessor.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/Evolution.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/VoiceFusion.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/SpectralControls.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/CarrierShaper.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/OutputSoftClip.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserver.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserverLegacy.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserverCandidate.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/DirectDynamics.h")
set_source_files_properties(Tests/EvolutionTests.cpp PROPERTIES
 OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/Evolution.h")
set_source_files_properties(Tests/VoiceFusionTests.cpp PROPERTIES
 OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/VoiceFusion.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/CarrierShaper.h")




add_executable(QualityTests Tests/QualityTests.cpp Source/VoiceFusion.h)
add_test(NAME QualityTests COMMAND QualityTests)
set_source_files_properties(Tests/QualityTests.cpp PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/VoiceFusion.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/CarrierShaper.h")




















juce_add_console_app(HostBehaviorTests PRODUCT_NAME "Wave Ember Host Behavior Tests")
target_sources(HostBehaviorTests PRIVATE Tests/HostBehaviorTests.cpp)
target_link_libraries(HostBehaviorTests PRIVATE WaveEmber juce::juce_audio_utils)
target_compile_definitions(HostBehaviorTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
add_test(NAME HostBehaviorTests COMMAND HostBehaviorTests)
add_executable(CurveToolsTests Tests/CurveToolsTests.cpp Source/CurveTools.h)
add_test(NAME CurveToolsTests COMMAND CurveToolsTests)
add_executable(SpectralControlsTests Tests/SpectralControlsTests.cpp Source/SpectralControls.h)
add_test(NAME SpectralControlsTests COMMAND SpectralControlsTests)
add_executable(CarrierShaperTests Tests/CarrierShaperTests.cpp Source/CarrierShaper.h)
add_test(NAME CarrierShaperTests COMMAND CarrierShaperTests)
add_executable(SpectrumAnalyzerTests Tests/SpectrumAnalyzerTests.cpp Source/SpectrumAnalyzer.h)
add_test(NAME SpectrumAnalyzerTests COMMAND SpectrumAnalyzerTests)
add_executable(OutputSoftClipTests Tests/OutputSoftClipTests.cpp Source/OutputSoftClip.h)
add_test(NAME OutputSoftClipTests COMMAND OutputSoftClipTests)
set_source_files_properties(Tests/OutputSoftClipTests.cpp PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/OutputSoftClip.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserver.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserverLegacy.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserverCandidate.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/DirectDynamics.h")
set_source_files_properties(Tests/SpectrumAnalyzerTests.cpp PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/SpectrumAnalyzer.h")
set_source_files_properties(Tests/CarrierShaperTests.cpp PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/CarrierShaper.h")
set_source_files_properties(Tests/SpectralControlsTests.cpp PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/SpectralControls.h")
set_source_files_properties(Tests/CurveToolsTests.cpp PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/CurveTools.h")
set_source_files_properties(Tests/HostBehaviorTests.cpp PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginProcessor.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/Evolution.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/VoiceFusion.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/SpectralControls.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/CarrierShaper.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/OutputSoftClip.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserver.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserverLegacy.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserverCandidate.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/DirectDynamics.h")

if(MSVC)
 target_link_options(ProcessorTests PRIVATE /STACK:8388608)
endif()

add_executable(LowBandPreserverTests Tests/LowBandPreserverTests.cpp Source/LowBandPreserver.h)
add_test(NAME LowBandPreserverTests COMMAND LowBandPreserverTests)
set_source_files_properties(Tests/LowBandPreserverTests.cpp PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserver.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserverLegacy.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/LowBandPreserverCandidate.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/DirectDynamics.h")
juce_add_console_app(VstBinaryTests PRODUCT_NAME "Wave Ember VST3 Binary Tests")
target_sources(VstBinaryTests PRIVATE Tests/VstBinaryTests.cpp)
target_compile_definitions(VstBinaryTests PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ASIO=0)
target_link_libraries(VstBinaryTests PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics)
add_dependencies(VstBinaryTests WaveEmber_VST3)
add_test(NAME VstBinaryTests COMMAND VstBinaryTests "${CMAKE_BINARY_DIR}/WaveEmber_artefacts/Release/VST3/Wave Ember.vst3")

# These headers contribute to object layout across the editor, processor and
# test binaries. Localized MSVC /showIncludes output can miss implicit edges.
set_property(SOURCE Source/ControlEditing.cpp Source/PluginEditor.cpp Source/PluginProcessor.cpp
 Tests/ProcessorTests.cpp Tests/HostBehaviorTests.cpp APPEND PROPERTY OBJECT_DEPENDS
 "${CMAKE_CURRENT_SOURCE_DIR}/Source/ControlEditing.h")
set_property(SOURCE Source/PluginEditor.cpp Source/PluginProcessor.cpp APPEND PROPERTY OBJECT_DEPENDS
 "${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginEditor.h;${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginProcessor.h")
