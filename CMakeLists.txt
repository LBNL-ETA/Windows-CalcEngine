cmake_minimum_required(VERSION 3.14)

project(Windows-CalcEngine VERSION 1.0.78 LANGUAGES CXX)

# The presets choose Debug/Release at build time, which only multi-configuration
# generators (Visual Studio, Xcode, Ninja Multi-Config) can do. A
# single-configuration generator (Makefiles, plain Ninja) fixes the build type at
# configure time, and with none given it would build unoptimized. Default to
# Release there, so the presets work with nothing but CMake and a compiler.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    get_property(_is_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    if(NOT _is_multi_config)
        # The presets list the configurations (Release first) for the
        # multi-configuration generators; it means nothing here. Reading it
        # first keeps CMake from warning that the variable was not used.
        set(_ignored_configuration_types "${CMAKE_CONFIGURATION_TYPES}")
        unset(CMAKE_CONFIGURATION_TYPES CACHE)
    endif()
    if(NOT _is_multi_config AND NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
        message(STATUS "Single-configuration generator: building Release. "
                       "For Debug, configure with -DCMAKE_BUILD_TYPE=Debug.")
    endif()
endif()

set(target_name ${PROJECT_NAME})

set(CMAKE_CXX_STANDARD 20)

# Add a new option to force single project compilation
option(FORCE_SINGLE_PROJECT "Force compilation as a single project, regardless of parent" ON)
option(USE_PARALLEL_ALGORITHMS "Use parallel algorithms for STL operations" ON)

# Local development mode. The `local` preset sets LBNL_LOCAL_SIBLINGS=ON (a cache
# variable, so it cascades into FetchContent sub-builds). When it is on, prefer a
# sibling working copy (../<Name>) of each of THIS project's direct dependencies,
# so the whole dependency graph can be built from local disk during development.
# A dependency whose sibling is not checked out falls back to its declared remote,
# independently. Propagation: a sibling dependency that also honors this flag wires
# up its own siblings in turn. When the flag is off (e.g. the `default` preset),
# nothing here runs and every dependency comes from its remote.
if(LBNL_LOCAL_SIBLINGS)
    foreach(_sibling "googletest=GOOGLETEST")
        string(REPLACE "=" ";" _sibling "${_sibling}")
        list(GET _sibling 0 _sibling_dir)
        list(GET _sibling 1 _sibling_var)
        if(NOT FETCHCONTENT_SOURCE_DIR_${_sibling_var}
           AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../${_sibling_dir}/CMakeLists.txt")
            set(FETCHCONTENT_SOURCE_DIR_${_sibling_var}
                "${CMAKE_CURRENT_SOURCE_DIR}/../${_sibling_dir}")
            message(STATUS "[local] ${_sibling_dir} -> ${FETCHCONTENT_SOURCE_DIR_${_sibling_var}}")
        endif()
    endforeach()
endif()

if (USE_PARALLEL_ALGORITHMS)
    add_compile_definitions(USE_PARALLEL_ALGORITHMS)
endif ()

include(cmake/WCEProjectMacros.cmake)
include(cmake/WCEInternalUtils.cmake)
include(cmake/WCECompilerFlags.cmake)

# google test will not be created by this project if this is not main project. Main project is expected to handle google test.
get_directory_property(hasParent PARENT_DIRECTORY)

if (hasParent OR FORCE_SINGLE_PROJECT)
    set(BUILD_WCE_TESTING OFF)
    set(DOWNLOAD_GTEST OFF)

    if (FORCE_SINGLE_PROJECT AND NOT hasParent) # Tests are available for single project that does not have parent
        set(BUILD_WCE_TESTING ON)
        set(DOWNLOAD_GTEST ON)
    endif ()
    #if( BUILD_TESTING STREQUAL ON ) # EnergyPlus testing is ON
    #  set( BUILD_WCE_TESTING ON )
    #endif()
    set(SINGLE_PROJECT ON)

    # If external project requested part of Windows-CalcEngine, then do not compile it as single project but as those parts
    if (BUILD_WCE_COMMON OR BUILD_WCE_GASES OR BUILD_WCE_THERMAL OR BUILD_WCE_OPTICAL)
        #set( SINGLE_PROJECT OFF )
    else ()
        # Nothing has been set from outside project. Compile complete project in that case.
        set(BUILD_WCE_COMMON ON)
        set(BUILD_WCE_GASES ON)
        set(BUILD_WCE_VIEWER ON)
        set(BUILD_WCE_THERMAL ON)
        set(BUILD_WCE_OPTICAL ON)
    endif ()
else ()
    option(BUILD_WCE_TESTING "Build testing targets" ON)
    option(SINGLE_PROJECT "Build windows library as single project" OFF)
    option(BUILD_WCE_COMMON "Build Common Library" ON)
    option(BUILD_WCE_GASES "Build Gas Calculations Library" ON)
    option(BUILD_WCE_VIEWER "Build Viewer Calculation Library" ON)
    option(BUILD_WCE_THERMAL "Build Thermal Calculations Library" ON)
    option(BUILD_WCE_OPTICAL "Build Optical Calculations Library" ON)

    set(DOWNLOAD_GTEST ON)
endif ()

if (${BUILD_WCE_GASES})
    set(BUILD_WCE_COMMON ON)
endif ()

if (${BUILD_WCE_THERMAL})
    set(BUILD_WCE_COMMON ON)
    set(BUILD_WCE_GASES ON)
    set(BUILD_WCE_VIEWER ON)
endif ()

if (${BUILD_WCE_OPTICAL})
    set(BUILD_WCE_COMMON ON)
    set(BUILD_WCE_VIEWER ON)
endif ()

if (DOWNLOAD_GTEST STREQUAL ON)
    # Prevent GoogleTest from overriding our compiler/linker options
    # when building with Visual Studio
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

    include(FetchContent)

    if(NOT TARGET gtest)
        FetchContent_Declare(
            googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG v1.17.0
        )
        FetchContent_MakeAvailable(googletest)
    endif()
endif ()


# foreach( _variableName ${SOURCES})
#   message( STATUS "${_variableName}" )
# endforeach()

# CREATE_TEST_TARGETS_WCE registers each test executable with CTest. That only
# reaches `ctest` (and the test / workflow presets) when testing is enabled, and
# it has to be enabled here, before the test targets are created.
if (BUILD_WCE_TESTING AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
endif ()

if (NOT ${SINGLE_PROJECT})
    if (${BUILD_WCE_TESTING})
        include_directories(src/helper)

        # Define the macro only for test builds
        set(TEST_DATA_DIR_SINGLE_LAYER_OPTICS
                "${CMAKE_CURRENT_SOURCE_DIR}/src/SingleLayerOptics/tst")
        file(TO_CMAKE_PATH "${TEST_DATA_DIR_SINGLE_LAYER_OPTICS}"
                TEST_DATA_DIR_SINGLE_LAYER_OPTICS)

        # CMake 3.5-friendly (directory-scope) define for everything in src/
        add_definitions(-DTEST_DATA_DIR_SINGLE_LAYER_OPTICS=\"${TEST_DATA_DIR_SINGLE_LAYER_OPTICS}\")
    endif ()
    add_subdirectory(src)
else ()
    if (${BUILD_WCE_COMMON})
        file(GLOB SOURCES_CPP "src/Common/src/*.cpp")
        file(GLOB SOURCES_HPP "src/Common/src/*.hpp")
        LIST(APPEND SOURCES ${SOURCES_HPP} ${SOURCES_CPP})
    endif ()

    if (${BUILD_WCE_GASES})
        file(GLOB SOURCES_CPP "src/Gases/src/*.cpp")
        file(GLOB SOURCES_HPP "src/Gases/src/*.hpp")
        LIST(APPEND SOURCES ${SOURCES_HPP} ${SOURCES_CPP})
    endif ()

    if (${BUILD_WCE_VIEWER})
        file(GLOB SOURCES_CPP "src/Viewer/src/*.cpp")
        file(GLOB SOURCES_HPP "src/Viewer/src/*.hpp")
        LIST(APPEND SOURCES ${SOURCES_HPP} ${SOURCES_CPP})
    endif ()

    if (${BUILD_WCE_THERMAL})
        file(GLOB SOURCES_CPP "src/Tarcog/src/*.cpp")
        file(GLOB SOURCES_HPP "src/Tarcog/src/*.hpp")
        LIST(APPEND SOURCES ${SOURCES_HPP} ${SOURCES_CPP})
    endif ()

    if (${BUILD_WCE_OPTICAL})
        file(GLOB SOURCES_CPP "src/SpectralAveraging/src/*.cpp")
        file(GLOB SOURCES_HPP "src/SpectralAveraging/src/*.hpp")
        LIST(APPEND SOURCES ${SOURCES_HPP} ${SOURCES_CPP})

        file(GLOB SOURCES_CPP "src/SingleLayerOptics/src/*.cpp")
        file(GLOB SOURCES_HPP "src/SingleLayerOptics/src/*.hpp")
        LIST(APPEND SOURCES ${SOURCES_HPP} ${SOURCES_CPP})

        file(GLOB SOURCES_CPP "src/MultiLayerOptics/src/*.cpp")
        file(GLOB SOURCES_HPP "src/MultiLayerOptics/src/*.hpp")
        LIST(APPEND SOURCES ${SOURCES_HPP} ${SOURCES_CPP})
    endif ()

    add_library(${target_name} STATIC ${SOURCES}
            src/Common/src/Callbacks.hpp)

    if (${BUILD_WCE_COMMON})
        target_include_directories(${target_name} PUBLIC "src/Common/include" "src/Common/src")
    endif ()

    if (${BUILD_WCE_GASES})
        target_include_directories(${target_name} PUBLIC "src/Gases/include")
    endif ()

    if (${BUILD_WCE_VIEWER})
        target_include_directories(${target_name} PUBLIC "src/Viewer/include")
    endif ()

    if (${BUILD_WCE_THERMAL})
        target_include_directories(${target_name} PUBLIC "src/Tarcog/include")
    endif ()

    if (${BUILD_WCE_OPTICAL})
        target_include_directories(${target_name} PUBLIC "src/SpectralAveraging/include")
        target_include_directories(${target_name} PUBLIC "src/SingleLayerOptics/include")
        target_include_directories(${target_name} PUBLIC "src/MultiLayerOptics/include")
    endif ()

    if (BUILD_WCE_TESTING)
        include_directories(src/helper)
        # Collect helper files
        file(GLOB helper_test_src RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
                "src/helper/*.hpp"
                "src/helper/*.cpp"
                "src/helper/optical/*.hpp"
                "src/helper/optical/*.cpp"
                "src/helper/thermal/*.hpp"
                "src/helper/thermal/*.cpp"
        )
        list(APPEND test_src ${helper_test_src})

        if (${BUILD_WCE_COMMON})
            include_directories(src/Common/include)
            file(GLOB all_test_src RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "src/Common/tst/units/*.cpp")
            LIST(APPEND test_src ${all_test_src})
        endif ()

        if (${BUILD_WCE_VIEWER})
            include_directories(src/Viewer/include)
            file(GLOB all_test_src RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "src/Viewer/tst/units/*.cpp")
            LIST(REMOVE_ITEM all_test_src "src/Viewer/tst/units/main.cpp")
            LIST(APPEND test_src ${all_test_src})
        endif ()

        if (${BUILD_WCE_GASES})
            include_directories(src/Gases/include)
            file(GLOB all_test_src RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "src/Gases/tst/units/*.cpp")
            LIST(REMOVE_ITEM all_test_src "src/Gases/tst/units/main.cpp")
            LIST(APPEND test_src ${all_test_src})
        endif ()

        if (${BUILD_WCE_THERMAL})
            include_directories(src/Tarcog/include)
            file(GLOB_RECURSE all_test_src RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "src/Tarcog/tst/units/*.cpp")
            LIST(REMOVE_ITEM all_test_src "src/Tarcog/tst/units/main.cpp")
            LIST(APPEND test_src ${all_test_src})
        endif ()

        if (${BUILD_WCE_OPTICAL})
            include_directories(src/SpectralAveraging/include)
            file(GLOB all_test_src RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "src/SpectralAveraging/tst/units/*.cpp")
            LIST(REMOVE_ITEM all_test_src "src/SpectralAveraging/tst/units/main.cpp")
            LIST(APPEND test_src ${all_test_src})

            include_directories(src/SingleLayerOptics/include)
            file(GLOB all_test_src RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "src/SingleLayerOptics/tst/units/*.cpp")
            LIST(REMOVE_ITEM all_test_src "src/SingleLayerOptics/tst/units/main.cpp")
            LIST(APPEND test_src ${all_test_src})

            include_directories(src/MultiLayerOptics/include)
            file(GLOB all_test_src RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "src/MultiLayerOptics/tst/units/*.cpp")
            LIST(REMOVE_ITEM all_test_src "src/MultiLayerOptics/tst/units/main.cpp")
            LIST(APPEND test_src ${all_test_src})
        endif ()

        CREATE_TEST_TARGETS_WCE(${target_name} "${test_src}" "")

        # Define the macro ONLY for test builds; target-scoped for the tests exe
        set(TEST_DATA_DIR_SINGLE_LAYER_OPTICS
                "${CMAKE_CURRENT_SOURCE_DIR}/src/SingleLayerOptics/tst")
        file(TO_CMAKE_PATH "${TEST_DATA_DIR_SINGLE_LAYER_OPTICS}"
                TEST_DATA_DIR_SINGLE_LAYER_OPTICS)
        target_compile_definitions(${target_name}_tests PRIVATE
                TEST_DATA_DIR_SINGLE_LAYER_OPTICS="${TEST_DATA_DIR_SINGLE_LAYER_OPTICS}")
    endif ()

endif ()

config_compiler_and_linker_wce()