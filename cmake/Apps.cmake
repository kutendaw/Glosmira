# SPDX-FileCopyrightText: 2026 Glosmira contributors
# SPDX-License-Identifier: AGPL-3.0-only
juce_add_binary_data(vf_resources HEADER_NAME BinaryData.h NAMESPACE BinaryData
  SOURCES ${CMAKE_SOURCE_DIR}/resources/lang/en.json ${CMAKE_SOURCE_DIR}/resources/lang/ru.json ${CMAKE_SOURCE_DIR}/resources/factory_presets.json
  ${CMAKE_SOURCE_DIR}/resources/icon.png ${CMAKE_SOURCE_DIR}/resources/icon_small.png)
# The program only: shown in the audio settings, where the driver is chosen.
juce_add_binary_data(vf_app_resources HEADER_NAME AppData.h NAMESPACE AppData SOURCES ${CMAKE_SOURCE_DIR}/docs/images/asio_compatible.png)

set(VF_SHARED shared/Storage.cpp shared/Strings.cpp shared/Presets.cpp shared/Processor.cpp shared/Steps.cpp shared/Widgets.cpp shared/MainView.cpp)
set(VF_DEFS VF_VERSION="${PROJECT_VERSION}" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_STRICT_REFCOUNTEDPOINTER=1 _CRT_SECURE_NO_WARNINGS)
set(VF_LIBS vf_core vf_resources juce::juce_audio_utils juce::juce_gui_extra)
set(VF_FLAGS juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# ---- Plug-in ---------------------------------------------------------------------------------
juce_add_plugin(Glosmira
  PRODUCT_NAME "Glosmira" COMPANY_NAME "Glosmira" BUNDLE_ID "org.glosmira.plugin"
  COMPANY_COPYRIGHT "Copyright 2026 Glosmira contributors, AGPL-3.0-only"
  PLUGIN_MANUFACTURER_CODE Glsm PLUGIN_CODE Glmr FORMATS VST3
  VST3_CATEGORIES Fx "Pitch Shift" VST3_AUTO_MANIFEST TRUE COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(Glosmira PRIVATE ${VF_SHARED} plugin/PluginMain.cpp)
target_include_directories(Glosmira PRIVATE shared)
target_compile_definitions(Glosmira PUBLIC ${VF_DEFS})
target_link_libraries(Glosmira PRIVATE ${VF_LIBS} PUBLIC ${VF_FLAGS})

# ---- Glosmira -----------------------------------------------------------------------
juce_add_gui_app(GlosmiraApp PRODUCT_NAME "Glosmira" COMPANY_NAME "Glosmira" BUNDLE_ID "org.glosmira.app"
  COMPANY_COPYRIGHT "Copyright 2026 Glosmira contributors, AGPL-3.0-only"
  ICON_BIG ${CMAKE_SOURCE_DIR}/resources/icon.png ICON_SMALL ${CMAKE_SOURCE_DIR}/resources/icon_small.png)
target_sources(GlosmiraApp PRIVATE ${VF_SHARED} live/Denoiser.cpp live/LiveAudio.cpp live/LiveWindow.cpp live/Main.cpp)
target_include_directories(GlosmiraApp PRIVATE shared live)
target_compile_definitions(GlosmiraApp PRIVATE ${VF_DEFS} JUCE_ASIO=1 JUCE_WASAPI=1 JUCE_DIRECTSOUND=0
  JUCE_APPLICATION_NAME_STRING="Glosmira" JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")
target_link_libraries(GlosmiraApp PRIVATE rnnoise vf_app_resources ${VF_LIBS} ${VF_FLAGS})

# ---- application tests ----------------------------------------------------------------------
add_custom_target(plugin DEPENDS Glosmira_VST3)
add_custom_target(app DEPENDS GlosmiraApp)

if(GLOSMIRA_BUILD_TESTS)
  juce_add_console_app(vf_app_tests PRODUCT_NAME "vf_app_tests")
  target_sources(vf_app_tests PRIVATE ${VF_SHARED} live/Denoiser.cpp live/LiveAudio.cpp live/LiveWindow.cpp tests/AppTests.cpp tests/DualTests.cpp tests/StepTests.cpp tests/PreciseSleep.cpp)
  target_include_directories(vf_app_tests PRIVATE shared live)
  target_compile_definitions(vf_app_tests PRIVATE ${VF_DEFS} JUCE_ASIO=1 JUCE_WASAPI=1 JUCE_DIRECTSOUND=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1
    VF_VST3_PATH="${CMAKE_BINARY_DIR}/Glosmira_artefacts/$<CONFIG>/VST3/Glosmira.vst3" VF_SHOT_DIR="${CMAKE_BINARY_DIR}/screenshots")
  target_link_libraries(vf_app_tests PRIVATE rnnoise vf_app_resources ${VF_LIBS} catch2_custom_main juce::juce_recommended_config_flags)
  add_dependencies(vf_app_tests Glosmira_VST3)
  foreach(tag app denoise vst3 ui dual)
    add_test(NAME apps_${tag} COMMAND vf_app_tests "[${tag}]")
  endforeach()
endif()
