# Audio encoders bundled with RiffForge (downloaded at configure time):
#   MP3  - shine        (LGPL-2.0)  https://github.com/toots/shine
#   Opus - libopus      (BSD)       https://github.com/xiph/opus
#        - libopusenc   (BSD)       https://github.com/xiph/libopusenc
# AAC/M4A uses the encoder built into macOS (AudioToolbox) and Windows (Media Foundation).
include(FetchContent)

set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)

FetchContent_Declare(opus
    GIT_REPOSITORY https://github.com/xiph/opus.git
    GIT_TAG v1.5.2
    GIT_SHALLOW ON)
# libopusenc and shine have no CMake build of their own; SOURCE_SUBDIR keeps FetchContent from
# looking for one, and the static libraries are defined below.
FetchContent_Declare(libopusenc
    GIT_REPOSITORY https://github.com/xiph/libopusenc.git
    GIT_TAG v0.2.1
    GIT_SHALLOW ON
    SOURCE_SUBDIR no-cmake)
FetchContent_Declare(shine
    GIT_REPOSITORY https://github.com/toots/shine.git
    GIT_TAG 3.1.1
    GIT_SHALLOW ON
    SOURCE_SUBDIR no-cmake)
FetchContent_MakeAvailable(opus libopusenc shine)

# --- shine (MP3)
add_library(rf_shine STATIC
    ${shine_SOURCE_DIR}/src/lib/bitstream.c
    ${shine_SOURCE_DIR}/src/lib/huffman.c
    ${shine_SOURCE_DIR}/src/lib/l3bitstream.c
    ${shine_SOURCE_DIR}/src/lib/l3loop.c
    ${shine_SOURCE_DIR}/src/lib/l3mdct.c
    ${shine_SOURCE_DIR}/src/lib/l3subband.c
    ${shine_SOURCE_DIR}/src/lib/layer3.c
    ${shine_SOURCE_DIR}/src/lib/reservoir.c
    ${shine_SOURCE_DIR}/src/lib/tables.c)
target_include_directories(rf_shine PUBLIC ${shine_SOURCE_DIR}/src/lib)
set_target_properties(rf_shine PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(rf_shine PRIVATE /w "/FI${CMAKE_CURRENT_LIST_DIR}/shine_msvc_compat.h")
else()
    target_compile_options(rf_shine PRIVATE -w)
endif()

# --- libopusenc (Ogg Opus writer)
add_library(rf_opusenc STATIC
    ${libopusenc_SOURCE_DIR}/src/ogg_packer.c
    ${libopusenc_SOURCE_DIR}/src/opus_header.c
    ${libopusenc_SOURCE_DIR}/src/opusenc.c
    ${libopusenc_SOURCE_DIR}/src/picture.c
    ${libopusenc_SOURCE_DIR}/src/resample.c
    ${libopusenc_SOURCE_DIR}/src/unicode_support.c)
target_include_directories(rf_opusenc PUBLIC ${libopusenc_SOURCE_DIR}/include PRIVATE ${libopusenc_SOURCE_DIR}/src)
target_compile_definitions(rf_opusenc PRIVATE
    OUTSIDE_SPEEX RANDOM_PREFIX=libopusenc FLOATING_POINT OPE_BUILD
    PACKAGE_NAME="libopusenc" PACKAGE_VERSION="0.2.1" HAVE_STDINT_H)
target_link_libraries(rf_opusenc PUBLIC opus)
set_target_properties(rf_opusenc PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(rf_opusenc PRIVATE /w)
else()
    target_compile_options(rf_opusenc PRIVATE -w)
endif()

# Adds the encoder sources + libraries to a target (app or tests).
function(riffforge_add_codecs target)
    target_sources(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source/Encoders.cpp)
    target_link_libraries(${target} PRIVATE rf_shine rf_opusenc)
    if(APPLE)
        target_sources(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source/AacEncoder_mac.mm)
        target_link_libraries(${target} PRIVATE "-framework AudioToolbox" "-framework CoreFoundation")
    elseif(WIN32)
        target_sources(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source/AacEncoder_win.cpp)
        target_link_libraries(${target} PRIVATE mfplat mfreadwrite mfuuid ole32)
    endif()
endfunction()
