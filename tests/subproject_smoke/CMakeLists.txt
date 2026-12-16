cmake_minimum_required(VERSION 3.21...3.31)

project(CnnSubprojectSmoke LANGUAGES C)

if(NOT DEFINED CNN_SOURCE_DIR)
    message(FATAL_ERROR "CNN_SOURCE_DIR must point at the template source tree")
endif()

add_subdirectory("${CNN_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/cnn-standard")

if(NOT TARGET Cnn::cnn_core)
    message(FATAL_ERROR "Expected Cnn::cnn_core alias target")
endif()

foreach(option_name IN ITEMS
        CNN_BUILD_EXAMPLE
        CNN_BUILD_TESTING
        CNN_INSTALL)
    if(${option_name})
        message(FATAL_ERROR "${option_name} should default to OFF for subproject builds")
    endif()
endforeach()

foreach(target_name IN ITEMS
        cnn
        cnn_network_tests
        cnn_tests)
    if(TARGET ${target_name})
        message(FATAL_ERROR "${target_name} should not be created by default for subproject builds")
    endif()
endforeach()

add_executable(subproject_smoke main.c)
target_link_libraries(subproject_smoke PRIVATE Cnn::cnn_core)

enable_testing()
add_test(NAME subproject_smoke COMMAND subproject_smoke)
