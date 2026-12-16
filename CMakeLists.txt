cmake_minimum_required(VERSION 3.21...3.31)

project(Cnn
    VERSION 0.1.0
    DESCRIPTION "C11 convolutional neural network"
    LANGUAGES C
)
set(CNN_PROJECT_AUTHOR "Cnn contributors")
set(CNN_PROJECT_LICENSE "MIT")


set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(CNN_IS_TOP_LEVEL_DEFAULT ON)
else()
    set(CNN_IS_TOP_LEVEL_DEFAULT OFF)
endif()

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
        "Debug" "Release" "RelWithDebInfo" "MinSizeRel")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(CNN_ENABLE_ASAN "Enable AddressSanitizer where supported" OFF)
option(CNN_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer where supported" OFF)
option(CNN_ENABLE_COVERAGE "Enable coverage flags where supported" OFF)
option(CNN_BUILD_EXAMPLE "Build the CNN command-line executable" ${CNN_IS_TOP_LEVEL_DEFAULT})
option(CNN_BUILD_TESTING "Build CTest tests" ${CNN_IS_TOP_LEVEL_DEFAULT})
option(CNN_INSTALL "Generate install rules" ${CNN_IS_TOP_LEVEL_DEFAULT})
option(CNN_USE_BUNDLED_IMAGE_LIBS "Build libpng and libjpeg-turbo from bundled source" ${MSVC})
option(CNN_USE_BUNDLED_ZLIB "Build zlib from bundled source" ${MSVC})

set(CNN_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/include")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cnn_version.h.in"
    "${CNN_GENERATED_INCLUDE_DIR}/cnn/version.h"
    @ONLY
)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CompilerOptions.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Dependencies.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Sources.cmake")

add_library(cnn_core ${CNN_CORE_SOURCES})
add_library(Cnn::cnn_core ALIAS cnn_core)

target_compile_features(cnn_core PUBLIC c_std_11)
if(UNIX)
    target_link_libraries(cnn_core PRIVATE m)
    target_compile_definitions(cnn_core PRIVATE _POSIX_C_SOURCE=200809L)
endif()

target_compile_definitions(cnn_core
    PRIVATE
        CNN_BUILDING_LIBRARY
)
if(BUILD_SHARED_LIBS)
    target_compile_definitions(cnn_core PUBLIC CNN_SHARED)
    set_target_properties(cnn_core PROPERTIES C_VISIBILITY_PRESET hidden)
endif()
set_target_properties(cnn_core PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

target_include_directories(cnn_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CNN_GENERATED_INCLUDE_DIR}>
        $<INSTALL_INTERFACE:include>
)
cnn_target_defaults(cnn_core)

if(CNN_BUILD_EXAMPLE)
    # Windows version-info resource
    if(WIN32)
        set(CNN_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
        set(CNN_VERSION_MINOR ${PROJECT_VERSION_MINOR})
        set(CNN_VERSION_PATCH ${PROJECT_VERSION_PATCH})
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/res/cnn_example.rc.in"
            "${CMAKE_CURRENT_BINARY_DIR}/generated/cnn.rc"
            @ONLY
        )
    endif()
    add_executable(cnn ${CNN_EXAMPLE_SOURCES})
    if(WIN32)
        target_sources(cnn PRIVATE
            "${CMAKE_CURRENT_BINARY_DIR}/generated/cnn.rc"
        )
    endif()
    target_link_libraries(cnn PRIVATE cnn_core ZLIB::ZLIB ${CNN_PNG_TARGET} ${CNN_JPEG_TARGET})
    target_include_directories(cnn PRIVATE ${CNN_JPEG_INCLUDE_DIRS})
    if(CNN_JPEG_DEPENDENCY)
        add_dependencies(cnn ${CNN_JPEG_DEPENDENCY})
    endif()
    cnn_target_defaults(cnn)
    set_target_properties(cnn PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
endif()

if(CNN_BUILD_TESTING)
    enable_testing()
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Tests.cmake")
endif()

if(CNN_INSTALL)
        include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Packaging.cmake")
endif()
