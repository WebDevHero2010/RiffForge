# sfizz (BSD-2-Clause) - the SFZ engine that plays the Virtual Drummer's downloadable kits.
# https://github.com/sfztools/sfizz
#
# Pass -DSFIZZ_DIR=/path/to/sfizz (a checkout with submodules) to build from a local copy;
# otherwise it is downloaded at configure time.

set(SFIZZ_DIR "" CACHE PATH "Optional path to a local sfizz checkout (with submodules)")

set(SFIZZ_JACK OFF CACHE BOOL "" FORCE)
set(SFIZZ_RENDER OFF CACHE BOOL "" FORCE)
set(SFIZZ_SHARED OFF CACHE BOOL "" FORCE)
set(SFIZZ_TESTS OFF CACHE BOOL "" FORCE)
set(SFIZZ_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(SFIZZ_DEMOS OFF CACHE BOOL "" FORCE)
set(SFIZZ_DEVTOOLS OFF CACHE BOOL "" FORCE)
set(SFIZZ_USE_SNDFILE OFF CACHE BOOL "" FORCE)
set(ENABLE_LTO OFF CACHE BOOL "" FORCE)

# A universal macOS build compiles for arm64 and x86_64 at once; sfizz would add x86-only
# flags (-msse2) for that. Its portable SIMD code (SIMDe) runs fine on both, so tell it arm64.
if(APPLE AND CMAKE_OSX_ARCHITECTURES MATCHES ";")
    set(PROJECT_SYSTEM_PROCESSOR "arm64" CACHE STRING "" FORCE)
endif()

# Exports ("freewheeling") are meant to wait until every sample a hit needs has been read
# from disk, but sfizz only waits for reads its loader thread has already picked up; one
# still in the queue could be missed and the hit cut short. Make the wait include the queue.
function(riffforge_patch_sfizz src)
    set(f ${src}/src/sfizz/FilePool.cpp)
    file(READ ${f} text)
    string(REPLACE "\r\n" "\n" text "${text}")    # Windows checkouts may have CRLF line endings
    if(text MATCHES "RiffForge: also wait")
        return()
    endif()
    set(old "void sfz::FilePool::waitForBackgroundLoading() noexcept
{
    std::lock_guard<std::mutex> guard { loadingJobsMutex };
")
    set(new "void sfz::FilePool::waitForBackgroundLoading() noexcept
{
    // RiffForge: also wait for files still queued for the dispatching thread.
    for (int tries = 0; tries < 20000 && !filesToLoad->was_empty(); ++tries)
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    std::lock_guard<std::mutex> guard { loadingJobsMutex };
")
    string(FIND "${text}" "${old}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "sfizz FilePool.cpp changed; update cmake/Sfizz.cmake")
    endif()
    string(REPLACE "${old}" "${new}" text "${text}")
    file(WRITE ${f} "${text}")
endfunction()

# Newer Apple clang turns one of atomic_queue's (sfizz's) old template spellings into an
# error. It's harmless; keep it a warning-free build inside sfizz only.
include(CheckCXXCompilerFlag)
check_cxx_compiler_flag(-Wmissing-template-arg-list-after-template-kw RIFFFORGE_HAS_TEMPLATE_KW_WARNING)
set(_riffforge_saved_cxx_flags "${CMAKE_CXX_FLAGS}")
if(RIFFFORGE_HAS_TEMPLATE_KW_WARNING)
    string(APPEND CMAKE_CXX_FLAGS " -Wno-missing-template-arg-list-after-template-kw")
endif()

if(SFIZZ_DIR)
    set(_riffforge_sfizz_src ${SFIZZ_DIR})
    riffforge_patch_sfizz(${SFIZZ_DIR})
    add_subdirectory(${SFIZZ_DIR} ${CMAKE_BINARY_DIR}/sfizz EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(sfizz
        GIT_REPOSITORY https://github.com/sfztools/sfizz.git
        GIT_TAG f5c6e29f23b8057867c08e88f5f6ac6738baa30b
        GIT_SUBMODULES_RECURSE ON)
    FetchContent_GetProperties(sfizz)
    if(NOT sfizz_POPULATED)
        FetchContent_Populate(sfizz)
        set(_riffforge_sfizz_src ${sfizz_SOURCE_DIR})
        riffforge_patch_sfizz(${sfizz_SOURCE_DIR})
        add_subdirectory(${sfizz_SOURCE_DIR} ${sfizz_BINARY_DIR} EXCLUDE_FROM_ALL)
    endif()
endif()

set(CMAKE_CXX_FLAGS "${_riffforge_saved_cxx_flags}")

# In a universal build sfizz was told "arm64" (above), so it doesn't give its AVX files -mavx;
# their x86_64 half still needs it (the AVX code only runs on CPUs that have it).
if(APPLE AND CMAKE_OSX_ARCHITECTURES MATCHES ";" AND _riffforge_sfizz_src)
    set_source_files_properties(
        ${_riffforge_sfizz_src}/src/sfizz/effects/impl/ResonantStringAVX.cpp
        ${_riffforge_sfizz_src}/src/sfizz/effects/impl/ResonantArrayAVX.cpp
        ${_riffforge_sfizz_src}/src/sfizz/simd/HelpersAVX.cpp
        DIRECTORY ${_riffforge_sfizz_src}/src
        PROPERTIES COMPILE_OPTIONS "-Xarch_x86_64;-mavx")
endif()
