cmake_minimum_required(VERSION 3.16)
project(calc24 VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ----------------------------------------------------------------------------
# Core library (pure standard C++17, zero GUI dependencies)
# ----------------------------------------------------------------------------
add_library(calc24_core STATIC
    src/calc24_core.cpp
    src/calc24_core.h
)
target_include_directories(calc24_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
if(MSVC)
    target_compile_options(calc24_core PRIVATE /W4 /utf-8 /EHsc)
else()
    target_compile_options(calc24_core PRIVATE -Wall -Wextra)
endif()

# ----------------------------------------------------------------------------
# Unit tests (CTest)
# ----------------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
    add_executable(test_core tests/test_core.cpp)
    target_link_libraries(test_core PRIVATE calc24_core)
    if(MSVC)
        target_compile_options(test_core PRIVATE /W4 /utf-8 /EHsc)
    endif()
    add_test(NAME calc24_unit_tests COMMAND test_core)
endif()

# ----------------------------------------------------------------------------
# EasyX Windows GUI executable
# ----------------------------------------------------------------------------
if(WIN32)
    set(EASYX_ROOT "" CACHE PATH "Optional root directory of EasyX (containing include/ and lib/)")

    set(_easyx_hints "")
    if(EASYX_ROOT)
        list(APPEND _easyx_hints "${EASYX_ROOT}")
    endif()
    if(DEFINED ENV{VCToolsInstallDir})
        get_filename_component(_vc_root "$ENV{VCToolsInstallDir}/../../.." ABSOLUTE)
        list(APPEND _easyx_hints "${_vc_root}/Auxiliary/VS")
    endif()
    if(MSVC)
        # Derive VS installation's VC/Auxiliary/VS from .../VC/Tools/MSVC/<ver>/bin/Hostx64/x64/cl.exe
        get_filename_component(_cl_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
        get_filename_component(_vc_dir "${_cl_dir}/../../../../../.." ABSOLUTE)
        list(APPEND _easyx_hints "${_vc_dir}/Auxiliary/VS")
    endif()

    find_path(EASYX_INCLUDE_DIR
        NAMES easyx.h
        HINTS ${_easyx_hints}
        PATH_SUFFIXES include
    )

    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(_easyx_arch "x64")
    else()
        set(_easyx_arch "x86")
    endif()

    find_library(EASYX_LIBRARY
        NAMES EasyXw
        HINTS ${_easyx_hints}
        PATH_SUFFIXES "lib/${_easyx_arch}" "lib"
    )

    if(EASYX_INCLUDE_DIR AND EASYX_LIBRARY)
        message(STATUS "Found EasyX include: ${EASYX_INCLUDE_DIR}")
        message(STATUS "Found EasyX library: ${EASYX_LIBRARY}")

        add_executable(calc24 WIN32 src/main.cpp)
        target_link_libraries(calc24 PRIVATE
            calc24_core
            "${EASYX_LIBRARY}"
            user32
            gdi32
            shell32
        )
        target_include_directories(calc24 PRIVATE "${EASYX_INCLUDE_DIR}")
        target_compile_definitions(calc24 PRIVATE UNICODE _UNICODE)
        if(MSVC)
            target_compile_options(calc24 PRIVATE /W4 /utf-8 /EHsc)
        endif()
    else()
        message(WARNING "EasyX (easyx.h / EasyXw.lib) not found; skipping GUI target 'calc24'. Pass -DEASYX_ROOT=... if installed in a custom path.")
    endif()
endif()
