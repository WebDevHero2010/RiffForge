# Neural Amp Modeler (NAM) inference: NeuralAmpModelerCore (MIT, by Steven Atkinson), which plays
# .nam captures of both architectures (A1 and A2), with Eigen (MPL-2.0, header-only) and
# nlohmann/json (MIT, shipped inside NeuralAmpModelerCore).
#
#   -DNAM_DIR=<checkout>     use a local NeuralAmpModelerCore checkout
#   -DEIGEN_DIR=<dir>        use a local Eigen (the folder holding "Eigen/")
include(FetchContent)

set(NAM_DIR "" CACHE PATH "Local NeuralAmpModelerCore checkout (optional)")
set(EIGEN_DIR "" CACHE PATH "Local Eigen include folder (optional)")

if(NAM_DIR)
    set(_nam_src ${NAM_DIR})
else()
    FetchContent_Declare(nam_core
        GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
        GIT_TAG 0b3d3c97b0859a3a8c92a8628c4dd89a25eb5842   # v0.6.0
        GIT_SUBMODULES ""                                     # Eigen is fetched below
        GIT_SHALLOW FALSE)
    FetchContent_GetProperties(nam_core)
    if(NOT nam_core_POPULATED)
        FetchContent_Populate(nam_core)
    endif()
    set(_nam_src ${nam_core_SOURCE_DIR})
endif()

if(EIGEN_DIR)
    set(_eigen_inc ${EIGEN_DIR})
else()
    FetchContent_Declare(eigen_src
        GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
        GIT_TAG bc3b39870ecb690a623a3f49149a358b95c5781d      # the commit NeuralAmpModelerCore v0.6.0 pins
        GIT_SHALLOW FALSE)
    FetchContent_GetProperties(eigen_src)
    if(NOT eigen_src_POPULATED)
        FetchContent_Populate(eigen_src)
    endif()
    set(_eigen_inc ${eigen_src_SOURCE_DIR})
endif()

file(GLOB _nam_sources ${_nam_src}/NAM/*.cpp ${_nam_src}/NAM/wavenet/*.cpp)
# OBJECT, not STATIC: the architectures register themselves from static initialisers, which a
# static library would let the linker drop ("No config parser registered for architecture").
add_library(riffforge_nam OBJECT ${_nam_sources})
target_include_directories(riffforge_nam SYSTEM PUBLIC ${_nam_src} ${_nam_src}/NAM ${_nam_src}/Dependencies/nlohmann)
target_include_directories(riffforge_nam SYSTEM PUBLIC ${_eigen_inc})
target_compile_definitions(riffforge_nam PUBLIC NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)
target_compile_features(riffforge_nam PUBLIC cxx_std_20)
set_target_properties(riffforge_nam PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(WIN32)
    target_compile_definitions(riffforge_nam PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
if(MSVC)
    target_compile_options(riffforge_nam PRIVATE /O2 /bigobj /w)
else()
    target_compile_options(riffforge_nam PRIVATE -O3 -w)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9)
    target_link_libraries(riffforge_nam PUBLIC stdc++fs)
endif()
set(RIFFFORGE_NAM_EXAMPLES ${_nam_src}/example_models)
