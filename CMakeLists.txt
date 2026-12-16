cmake_minimum_required(VERSION 3.22)
project(RiffForge VERSION 2.3.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    # sfizz builds with the static C runtime; use it everywhere so the app links cleanly.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()


# --- JUCE --------------------------------------------------------------------
# Uses a local JUCE checkout if you pass -DJUCE_DIR=/path/to/JUCE, otherwise downloads it.
set(JUCE_DIR "" CACHE PATH "Optional path to a local JUCE checkout")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

include(cmake/Codecs.cmake)
include(cmake/Sfizz.cmake)
include(cmake/NAM.cmake)

# Airwindows effects for the Amp Rack (MIT, see ThirdParty/airwindows)
file(GLOB _airwin_sources ThirdParty/airwindows/airwin_consolidated_base.cpp ThirdParty/airwindows/effects/*.cpp)
add_library(riffforge_airwin OBJECT ${_airwin_sources})
set_target_properties(riffforge_airwin PROPERTIES CXX_STANDARD 20 POSITION_INDEPENDENT_CODE ON)
target_include_directories(riffforge_airwin SYSTEM PUBLIC ThirdParty/airwindows)
if(MSVC)
    target_compile_options(riffforge_airwin PRIVATE /O2 /w /bigobj)
    target_compile_definitions(riffforge_airwin PRIVATE _USE_MATH_DEFINES NOMINMAX)
else()
    target_compile_options(riffforge_airwin PRIVATE -O2 -w)
endif()

# Optional: Steinberg ASIO SDK for lowest-latency drivers on Windows.
set(RIFFFORGE_ASIO_SDK "" CACHE PATH "Path to the Steinberg ASIO SDK folder (Windows only, optional)")

juce_add_gui_app(RiffForge
    PRODUCT_NAME "RiffForge"
    COMPANY_NAME "RiffForge"
    BUNDLE_ID "com.riffforge.app"
    VERSION ${PROJECT_VERSION}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "RiffForge records your guitar from your audio interface."
    DOCUMENT_EXTENSIONS riffforge
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    PLUGINHOST_AU TRUE
    # riffforge:// links bring TONE3000 sign-ins back to the app
    PLIST_TO_MERGE "<plist><dict><key>CFBundleURLTypes</key><array><dict><key>CFBundleURLName</key><string>com.riffforge.app.link</string><key>CFBundleURLSchemes</key><array><string>riffforge</string></array></dict></array></dict></plist>")

juce_generate_juce_header(RiffForge)

juce_add_binary_data(RiffForgeData SOURCES Resources/icon.png Resources/TONE3000/tone3000_logo.png Resources/TONE3000/t3k_mark.png)

# Virtual Drummer kits (AVL Drumkits by Glen MacArthur, CC BY-SA 3.0 - see Resources/Kits/AVL-Drumkits)
file(GLOB RIFFFORGE_KIT_FILES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Kits/AVL-Drumkits/*.sfz"
     "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Kits/AVL-Drumkits/Samples/*.flac")
juce_add_binary_data(RiffForgeKits HEADER_NAME KitData.h NAMESPACE KitData SOURCES ${RIFFFORGE_KIT_FILES})
# Virtual Bassist's built-in bass (Growlybass Lite, from Karoryfer Samples' Growlybass, CC0 - see Resources/Basses)
file(GLOB RIFFFORGE_BASS_FILES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Basses/Growlybass-Lite/*.sfz"
     "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Basses/Growlybass-Lite/samples/*.flac")
juce_add_binary_data(RiffForgeBass HEADER_NAME BassData.h NAMESPACE BassData SOURCES ${RIFFFORGE_BASS_FILES})
juce_add_binary_data(RiffForgeTones HEADER_NAME ToneData.h NAMESPACE ToneData SOURCES Resources/Tones/NAM_Example_A2.nam)
# Virtual Drummer patterns: RiffForge's own, and grooves from the Groove MIDI Dataset (CC BY 4.0, see Resources/Patterns)
juce_add_binary_data(RiffForgePatterns HEADER_NAME PatternData.h NAMESPACE PatternData SOURCES Resources/Patterns/riffforge.json Resources/Patterns/groove.json)
# Interface translations (Resources/Translations/<code>.txt; _template.txt lists every text to translate)
file(GLOB RIFFFORGE_TRANSLATION_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Translations/*.txt")
juce_add_binary_data(RiffForgeTranslations HEADER_NAME TranslationData.h NAMESPACE TranslationData SOURCES ${RIFFFORGE_TRANSLATION_FILES})

target_sources(RiffForge PRIVATE
    Source/Main.cpp
    Source/Translate.cpp
    Source/Project.cpp
    Source/Drums.cpp
    Source/AmpRack.cpp
    Source/Engine.cpp
    Source/MainComponent.cpp
    Source/Panels.cpp
    Source/Diagnostics.cpp
    Source/Comp.cpp
    Source/CompEditor.cpp
    Source/FootSwitch.cpp
    Source/Lanes.cpp
    Source/SongViews.cpp
    Source/StartScreen.cpp
    Source/TapTempoWindow.cpp
    Source/Updater.cpp
    Source/UpdateWindow.cpp
    Source/Ambient.cpp
    Source/AmbientSky.cpp
    Source/PluginScanner.cpp
    Source/SampleKit.cpp
    Source/SfzKit.cpp
    Source/KitLibrary.cpp
    Source/KitManager.cpp
    Source/NamAmp.cpp
    Source/ToneLibrary.cpp
    Source/Tone3000.cpp
    Source/Http.cpp
    Source/AppLinks.cpp
    Source/ToneBrowser.cpp
    Source/DrumPatterns.cpp
    Source/DrumRoom.cpp
    Source/RackEffects.cpp Source/AiDrummer.cpp Source/VirtualBassist.cpp Source/Bass.cpp Source/AiDrummerBox.cpp Source/BassPanel.cpp Source/RiffWorks.cpp Source/DrumTranscriber.cpp)

target_compile_definitions(RiffForge PRIVATE
    DONT_SET_USING_JUCE_NAMESPACE=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:RiffForge,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:RiffForge,JUCE_VERSION>"
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=1
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1)

riffforge_add_codecs(RiffForge)

# Microphone permission: native request on macOS, no-op elsewhere.
if(APPLE)
    target_sources(RiffForge PRIVATE Source/MicAccess.mm)
    target_link_libraries(RiffForge PRIVATE "-framework AVFoundation")
    # Sign the whole .app (JUCE only ad-hoc signs the executable). macOS ties the microphone
    # permission to the bundle's signature; an unsigned bundle makes it ask again and again.
    add_custom_command(TARGET RiffForge POST_BUILD
        COMMAND codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:RiffForge>"
        COMMAND codesign --verify --deep --strict "$<TARGET_BUNDLE_DIR:RiffForge>"
        COMMENT "Ad-hoc signing RiffForge.app")
else()
    target_sources(RiffForge PRIVATE Source/MicAccess.cpp)
endif()

if(WIN32 AND RIFFFORGE_ASIO_SDK)
    target_compile_definitions(RiffForge PRIVATE JUCE_ASIO=1)
    target_include_directories(RiffForge PRIVATE "${RIFFFORGE_ASIO_SDK}/common")
    message(STATUS "RiffForge: ASIO support enabled")
endif()

target_link_libraries(RiffForge
    PRIVATE
        RiffForgeData
        RiffForgeKits
        RiffForgeBass
        RiffForgeTones
        RiffForgePatterns
        RiffForgeTranslations
        riffforge_airwin
        sfizz::sfizz
        riffforge_nam
        juce::juce_cryptography
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# --- Tools/MakePatterns: rebuilds Resources/Patterns/groove.json from the Groove MIDI Dataset (not built by default)
juce_add_console_app(MakePatterns PRODUCT_NAME "MakePatterns")
set_target_properties(MakePatterns PROPERTIES EXCLUDE_FROM_ALL TRUE)
juce_generate_juce_header(MakePatterns)
target_sources(MakePatterns PRIVATE Tools/MakePatterns.cpp Source/DrumPatterns.cpp)
target_include_directories(MakePatterns PRIVATE Source)
target_compile_definitions(MakePatterns PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 DONT_SET_USING_JUCE_NAMESPACE=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(MakePatterns PRIVATE RiffForgePatterns sfizz::sfizz riffforge_nam juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)

# --- Headless engine tests (optional) -------------------------------------------
option(RIFFFORGE_TESTS "Build the headless engine test program" OFF)
if(RIFFFORGE_TESTS)
    juce_add_console_app(RiffForgeTests PRODUCT_NAME "RiffForgeTests")
    juce_generate_juce_header(RiffForgeTests)
    target_sources(RiffForgeTests PRIVATE Tests/Tests.cpp Source/Project.cpp Source/Drums.cpp Source/AmpRack.cpp Source/Engine.cpp Source/Updater.cpp Source/Ambient.cpp Source/AmbientSky.cpp Source/PluginScanner.cpp Source/SampleKit.cpp Source/SfzKit.cpp Source/KitLibrary.cpp Source/NamAmp.cpp Source/ToneLibrary.cpp Source/Tone3000.cpp Source/Http.cpp Source/DrumPatterns.cpp Source/DrumRoom.cpp Source/RackEffects.cpp Source/AiDrummer.cpp Source/VirtualBassist.cpp Source/Bass.cpp Source/Diagnostics.cpp Source/Comp.cpp Source/FootSwitch.cpp Source/RiffWorks.cpp Source/DrumTranscriber.cpp Source/Translate.cpp)
    riffforge_add_codecs(RiffForgeTests)
    target_include_directories(RiffForgeTests PRIVATE Source)
    target_compile_definitions(RiffForgeTests PRIVATE JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_WINDOWS_MEDIA_FORMAT=1 JUCE_MODAL_LOOPS_PERMITTED=1 DONT_SET_USING_JUCE_NAMESPACE=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LV2=0
        JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
    target_link_libraries(RiffForgeTests PRIVATE RiffForgeKits RiffForgeBass RiffForgeTones RiffForgePatterns RiffForgeTranslations riffforge_airwin sfizz::sfizz riffforge_nam juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    # A tiny real VST3 so the tests can prove plugin hosting end to end
    juce_add_plugin(RFTestGain FORMATS VST3 PRODUCT_NAME "RF Test Gain" COMPANY_NAME "RiffForge"
        PLUGIN_MANUFACTURER_CODE Rfrg PLUGIN_CODE Rftg IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE COPY_PLUGIN_AFTER_BUILD FALSE)
    juce_generate_juce_header(RFTestGain)
    target_sources(RFTestGain PRIVATE Tests/TestGainPlugin.cpp)
    target_compile_definitions(RFTestGain PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(RFTestGain PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
    add_dependencies(RiffForgeTests RFTestGain_VST3)
    target_compile_definitions(RiffForgeTests PRIVATE RF_TEST_VST3="${CMAKE_BINARY_DIR}/RFTestGain_artefacts/$<CONFIG>/VST3/RF Test Gain.vst3")

    # ...and a tiny drum instrument, for the Virtual Drummer playing a drum plugin
    juce_add_plugin(RFTestDrum FORMATS VST3 PRODUCT_NAME "RF Test Drum" COMPANY_NAME "RiffForge"
        PLUGIN_MANUFACTURER_CODE Rfrg PLUGIN_CODE Rftd IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE COPY_PLUGIN_AFTER_BUILD FALSE)
    juce_generate_juce_header(RFTestDrum)
    target_sources(RFTestDrum PRIVATE Tests/TestDrumPlugin.cpp)
    target_compile_definitions(RFTestDrum PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(RFTestDrum PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
    add_dependencies(RiffForgeTests RFTestDrum_VST3)
    # the real app, to check it works as the plugin-scanner process
    target_compile_definitions(RiffForgeTests PRIVATE RF_APP_BINARY="$<TARGET_FILE:RiffForge>")
    target_compile_definitions(RiffForgeTests PRIVATE RF_TEST_DRUM_VST3="${CMAKE_BINARY_DIR}/RFTestDrum_artefacts/$<CONFIG>/VST3/RF Test Drum.vst3")
    target_compile_definitions(RiffForgeTests PRIVATE RF_NAM_EXAMPLES="${RIFFFORGE_NAM_EXAMPLES}")
    target_compile_definitions(RiffForgeTests PRIVATE RF_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
endif()
