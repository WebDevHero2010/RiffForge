cmake_minimum_required(VERSION 3.22)
project(RiffForge VERSION 2.4.5 LANGUAGES C CXX)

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

# Time-stretching takes (Signalsmith Stretch and Signalsmith Linear, MIT, see ThirdParty/signalsmith-stretch): header-only,
# kept to one source file of RiffForge's own (Source/TimeStretch.cpp) so its headers stay out of the rest of the app
add_library(riffforge_stretch STATIC Source/TimeStretch.cpp)
set_target_properties(riffforge_stretch PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 17)
target_include_directories(riffforge_stretch SYSTEM PRIVATE ThirdParty ThirdParty/signalsmith-stretch)
if(MSVC)
    target_compile_options(riffforge_stretch PRIVATE /O2 /w)
    target_compile_definitions(riffforge_stretch PRIVATE _USE_MATH_DEFINES NOMINMAX)
else()
    target_compile_options(riffforge_stretch PRIVATE -O2 -w)
endif()

# REX2 / REX / ReCycle loops (VelociLoops, the Unlicense, see ThirdParty/velociloops)
add_library(riffforge_velociloops STATIC ThirdParty/velociloops/src/velociloops.cpp)
set_target_properties(riffforge_velociloops PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 17)
target_include_directories(riffforge_velociloops SYSTEM PUBLIC ThirdParty/velociloops/include)
if(MSVC)
    target_compile_options(riffforge_velociloops PRIVATE /O2 /w)
    target_compile_definitions(riffforge_velociloops PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(riffforge_velociloops PRIVATE -O2 -w)
endif()

# WavPack decoding (BSD 3-Clause, see ThirdParty/wavpack): takes RiffWorks saved as .wv inside its songs
file(GLOB _wavpack_sources ThirdParty/wavpack/src/*.c)
add_library(riffforge_wavpack STATIC ${_wavpack_sources})
set_target_properties(riffforge_wavpack PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
target_include_directories(riffforge_wavpack SYSTEM PUBLIC ThirdParty/wavpack/include)
target_compile_definitions(riffforge_wavpack PRIVATE ENABLE_LEGACY)
if(MSVC)
    target_compile_options(riffforge_wavpack PRIVATE /O2 /w)
    target_compile_definitions(riffforge_wavpack PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(riffforge_wavpack PRIVATE -O2 -w)
endif()

# Steinberg ASIO SDK for the lowest-latency drivers on Windows. Official release builds download it from
# Steinberg (see .github/workflows/build.yml) and use it under its GPLv3 option, which fits RiffForge's AGPL-3.0.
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

juce_add_binary_data(RiffForgeData SOURCES Resources/icon.png Resources/TONE3000/tone3000_logo.png Resources/TONE3000/t3k_mark.png Resources/cloudforge_mark.png)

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

target_sources(RiffForge PRIVATE
    Source/Main.cpp
    Source/Project.cpp
    Source/Drums.cpp
    Source/AmpRack.cpp
    Source/Pedals.cpp
    Source/Engine.cpp
    Source/MainComponent.cpp
    Source/Panels.cpp
    Source/Diagnostics.cpp
    Source/Comp.cpp
    Source/MidiLearn.cpp
    Source/LayerEdit.cpp
    Source/CloudShare.cpp
    Source/SecretStore.cpp
    Source/ShareCloudForge.cpp
    Source/RemixPicker.cpp
    Source/Feedback.cpp
    Source/SendFeedback.cpp
    Source/LayerEditor.cpp
    Source/TakeStretch.cpp
    Source/CompEditor.cpp
    Source/FootSwitch.cpp
    Source/Lanes.cpp
    Source/LayerDrawer.cpp
    Source/SongViews.cpp
    Source/StartScreen.cpp
    Source/RecentList.cpp
    Source/Recovery.cpp
    Source/History.cpp
    Source/ImportSummary.cpp
    Source/RiffImportDialogs.cpp
    Source/AmpForge.cpp
    Source/RigView.cpp
    Source/GroovePacks.cpp
    Source/SongMidi.cpp
    Source/DrumsFromAudio.cpp
    Source/AudioImport.cpp
    Source/FxStrip.cpp
    Source/FxEditor.cpp
    Source/LayerIcons.cpp
    Source/AutoParts.cpp
    Source/TapTempoWindow.cpp
    Source/Updater.cpp
    Source/UpdateWindow.cpp
    Source/Ambient.cpp
    Source/AmbientSky.cpp
    Source/PluginScanner.cpp
    Source/VstFormat.cpp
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
    Source/InstantDrummer.cpp
    Source/DrumRoom.cpp
    Source/RackEffects.cpp Source/AiDrummer.cpp Source/VirtualBassist.cpp Source/Bass.cpp Source/AiDrummerBox.cpp Source/BassPanel.cpp Source/RiffWorks.cpp Source/DrumTranscriber.cpp)

# A test build's label ("beta.1"): its version reads 2.4.4-beta.1, and it's offered the 2.4.4 release
set(RIFFFORGE_PRERELEASE "" CACHE STRING "Pre-release label, e.g. beta.1 (empty for a release)")
target_compile_definitions(RiffForge PRIVATE
    RIFFFORGE_PRERELEASE="${RIFFFORGE_PRERELEASE}"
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
    JUCE_USE_MP3AUDIOFORMAT=1   # reading MP3s (a RiffWorks song's export); writing uses shine
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1)

riffforge_add_codecs(RiffForge)

# Microphone permission: native request on macOS, no-op elsewhere.
if(APPLE)
    target_sources(RiffForge PRIVATE Source/MicAccess.mm)
    target_link_libraries(RiffForge PRIVATE "-framework AVFoundation" "-framework Security")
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
    if(NOT EXISTS "${RIFFFORGE_ASIO_SDK}/common/iasiodrv.h")
        message(FATAL_ERROR "RIFFFORGE_ASIO_SDK doesn't look like the ASIO SDK (no common/iasiodrv.h): ${RIFFFORGE_ASIO_SDK}")
    endif()
    # SDK 2.3.5 changed some types JUCE's ASIO code uses (see cmake/AsioCompat.cmake)
    include(cmake/AsioCompat.cmake)
    if(JUCE_DIR)
        file(READ "${JUCE_DIR}/modules/juce_audio_devices/native/juce_ASIO_windows.cpp" juce_asio_src)
        if(NOT juce_asio_src MATCHES "ASIOInt32")
            message(WARNING "RiffForge: with ASIO SDK 2.3.5 or later, JUCE's ASIO code needs a small type change. "
                            "It's made automatically when the build downloads JUCE; for your own checkout, see cmake/AsioCompat.cmake.")
        endif()
    else()
        riffforge_asio_compat("${juce_SOURCE_DIR}" "${RIFFFORGE_ASIO_SDK}")
    endif()
    target_compile_definitions(RiffForge PRIVATE JUCE_ASIO=1)
    target_include_directories(RiffForge PRIVATE "${RIFFFORGE_ASIO_SDK}/common")
    # The SDK's licence and the full GPLv3 text go next to RiffForge.exe, as GPLv3 asks.
    if(NOT EXISTS "${RIFFFORGE_ASIO_SDK}/LICENSE.txt")
        message(FATAL_ERROR "The ASIO SDK has no LICENSE.txt: ${RIFFFORGE_ASIO_SDK}")
    endif()
    add_custom_command(TARGET RiffForge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${RIFFFORGE_ASIO_SDK}/LICENSE.txt"
                "$<TARGET_FILE_DIR:RiffForge>/ASIO-SDK-LICENSE.txt"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/packaging/licenses/GPL-3.0.txt"
                "$<TARGET_FILE_DIR:RiffForge>/GPL-3.0.txt"
        COMMENT "Copying the ASIO SDK licence")
    message(STATUS "RiffForge: ASIO support enabled (${RIFFFORGE_ASIO_SDK})")
endif()

target_link_libraries(RiffForge
    PRIVATE riffforge_stretch
    PRIVATE
        RiffForgeData
        RiffForgeKits
        RiffForgeBass
        RiffForgeTones
        RiffForgePatterns
        riffforge_airwin
        riffforge_wavpack
        riffforge_velociloops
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

# --- VST2 plugins (Windows): RiffForge-vsthost.exe runs them, one process per plugin (see Source/VstBridge.h).
# Only that program knows the VST2 interface, through FST's free headers (GPLv3 or later, see ThirdParty/fst).
# Without it next to RiffForge.exe, RiffForge simply has no VST2 support.
option(RIFFFORGE_VST2 "Build RiffForge-vsthost.exe, which runs VST2 plugins (Windows only)" ON)
if(WIN32 AND RIFFFORGE_VST2)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(_vsthost_name "RiffForge-vsthost")
    else()
        set(_vsthost_name "RiffForge-vsthost32")
    endif()
    juce_add_gui_app(RiffForgeVstHost PRODUCT_NAME "${_vsthost_name}" COMPANY_NAME "RiffForge" VERSION ${PROJECT_VERSION}
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png")
    juce_generate_juce_header(RiffForgeVstHost)
    target_sources(RiffForgeVstHost PRIVATE Source/VstHostApp.cpp)
    target_include_directories(RiffForgeVstHost SYSTEM PRIVATE ThirdParty/fst)
    target_compile_definitions(RiffForgeVstHost PRIVATE DONT_SET_USING_JUCE_NAMESPACE=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:RiffForgeVstHost,JUCE_VERSION>"
        JUCE_PLUGINHOST_VST=1 JUCE_PLUGINHOST_VST3=0 JUCE_PLUGINHOST_LV2=0 JUCE_PLUGINHOST_LADSPA=0)
    target_link_libraries(RiffForgeVstHost PRIVATE juce::juce_audio_utils juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    # It belongs next to RiffForge.exe, with FST's licence
    add_dependencies(RiffForge RiffForgeVstHost)
    add_custom_command(TARGET RiffForge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:RiffForgeVstHost>" "$<TARGET_FILE_DIR:RiffForge>/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/packaging/licenses/GPL-3.0.txt" "$<TARGET_FILE_DIR:RiffForge>/GPL-3.0.txt"
        COMMENT "Copying the VST2 helper program")
endif()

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
    target_sources(RiffForgeTests PRIVATE Tests/Tests.cpp Source/Project.cpp Source/Drums.cpp Source/AmpRack.cpp Source/Pedals.cpp Source/Engine.cpp Source/Updater.cpp Source/Ambient.cpp Source/AmbientSky.cpp Source/PluginScanner.cpp Source/SampleKit.cpp Source/SfzKit.cpp Source/KitLibrary.cpp Source/NamAmp.cpp Source/ToneLibrary.cpp Source/Tone3000.cpp Source/Http.cpp Source/DrumPatterns.cpp Source/InstantDrummer.cpp Source/DrumRoom.cpp Source/RackEffects.cpp Source/AiDrummer.cpp Source/VirtualBassist.cpp Source/Bass.cpp Source/Diagnostics.cpp Source/Comp.cpp Source/MidiLearn.cpp Source/LayerEdit.cpp Source/CloudShare.cpp Source/SecretStore.cpp Source/Feedback.cpp Source/TakeStretch.cpp Source/FootSwitch.cpp Source/RiffWorks.cpp Source/DrumTranscriber.cpp Source/RecentList.cpp Source/CompEditor.cpp Source/History.cpp Source/Recovery.cpp Source/SongMidi.cpp Source/DrumsFromAudio.cpp Source/AudioImport.cpp Source/FxStrip.cpp Source/AutoParts.cpp Source/ImportSummary.cpp Source/GroovePacks.cpp)
    riffforge_add_codecs(RiffForgeTests)
    if(APPLE)
        target_link_libraries(RiffForgeTests PRIVATE "-framework Security")
    endif()
    target_sources(RiffForgeTests PRIVATE Source/LayerIcons.cpp)
    target_include_directories(RiffForgeTests PRIVATE Source)
    target_sources(RiffForgeTests PRIVATE Source/VstFormat.cpp)
    target_compile_definitions(RiffForgeTests PRIVATE JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_WINDOWS_MEDIA_FORMAT=1 JUCE_MODAL_LOOPS_PERMITTED=1 DONT_SET_USING_JUCE_NAMESPACE=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LV2=0
        JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
    target_link_libraries(RiffForgeTests PRIVATE riffforge_stretch RiffForgeKits RiffForgeBass RiffForgeTones RiffForgePatterns riffforge_airwin riffforge_wavpack riffforge_velociloops sfizz::sfizz riffforge_nam juce::juce_cryptography juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    # The tests are one long main(). With each of its locals in a place of its own it needs about 900 KB of stack
    # (clang at -O0: 900,248 bytes; at -O2 clang shares the places and needs 86 KB, other compilers share fewer),
    # and a Windows program gets 1 MB where macOS and Linux give 8 MB. With too little left over, the tests crash
    # wherever a call happens to go deepest. So the test program gets 8 MB on Windows too.
    if(MSVC)
        target_link_options(RiffForgeTests PRIVATE /STACK:8388608)
    elseif(WIN32)
        target_link_options(RiffForgeTests PRIVATE -Wl,--stack,8388608)
    endif()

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
    # ...and a tiny VST2 effect, for the helper program that runs those
    if(WIN32 AND RIFFFORGE_VST2)
        add_library(RFTestVst2 MODULE Tests/TestVst2Plugin.cpp)
        target_include_directories(RFTestVst2 SYSTEM PRIVATE ThirdParty/fst)
        set_target_properties(RFTestVst2 PROPERTIES PREFIX "" SUFFIX ".dll" OUTPUT_NAME "RF Test VST2")
        add_dependencies(RiffForgeTests RFTestVst2 RiffForgeVstHost)
        target_compile_definitions(RiffForgeTests PRIVATE RF_TEST_VST2="$<TARGET_FILE:RFTestVst2>" RF_VSTHOST="$<TARGET_FILE:RiffForgeVstHost>")
    endif()
    # the real app, to check it works as the plugin-scanner process
    target_compile_definitions(RiffForgeTests PRIVATE RF_APP_BINARY="$<TARGET_FILE:RiffForge>")
    target_compile_definitions(RiffForgeTests PRIVATE RF_TEST_DRUM_VST3="${CMAKE_BINARY_DIR}/RFTestDrum_artefacts/$<CONFIG>/VST3/RF Test Drum.vst3")
    target_compile_definitions(RiffForgeTests PRIVATE RF_NAM_EXAMPLES="${RIFFFORGE_NAM_EXAMPLES}")
endif()
