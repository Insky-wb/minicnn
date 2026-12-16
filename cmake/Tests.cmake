# 测试注册辅助函数。
#
# 每个测试源文件生成一个独立可执行文件并注册到 CTest。
# 测试断言使用 Unity（vendored 到 tests/vendor/unity/，MIT）。

# Unity vendored 源码（编译一次，供所有测试 target 复用）。
set(CNN_UNITY_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor/unity/unity.c
)

function(cnn_add_test target)
    cmake_parse_arguments(CNN_TEST
        ""
        ""
        "SOURCES;LIBS"
        ${ARGN}
    )

    if(NOT CNN_TEST_SOURCES)
        message(FATAL_ERROR "cnn_add_test(${target}) requires SOURCES")
    endif()

    add_executable(${target}
        ${CNN_TEST_SOURCES}
        ${CNN_UNITY_SOURCES}
    )

    target_include_directories(${target}
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/include
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor/unity
    )

    if(CNN_TEST_LIBS)
        target_link_libraries(${target} PRIVATE ${CNN_TEST_LIBS})
    endif()

    cnn_target_defaults(${target})

    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )

    add_test(NAME ${target} COMMAND $<TARGET_FILE:${target}>)
    set_tests_properties(${target} PROPERTIES LABELS "unit")
    list(APPEND CNN_TEST_TARGETS ${target})
    set(CNN_TEST_TARGETS "${CNN_TEST_TARGETS}" PARENT_SCOPE)
endfunction()

set(CNN_TEST_TARGETS "")

# Architecture gate: every public function declaration in include/ must have a
# matching definition in src/. The Python interpreter is REQUIRED for testing:
# without it these gates would silently disappear from the CTest inventory and
# the suite would still report green with fewer tests.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    # Generic registration with absolute floors: valid for this template AND
    # for projects generated from it (whose scan surface is much smaller).
    add_test(NAME cnn_decl_def_check
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_decl_def.py
            ${CMAKE_CURRENT_SOURCE_DIR}
            --min-declarations 1
            --min-definitions 1)
    set_tests_properties(cnn_decl_def_check PROPERTIES LABELS "architecture")
else()
    message(FATAL_ERROR
        "Python3 interpreter not found, but CNN_BUILD_TESTING is ON and "
        "the architecture gates require it. Install Python 3, or reconfigure "
        "with -DCNN_BUILD_TESTING=OFF to build without the test suite.")
endif()

# Gate self-tests: assert the quality-gate scripts can actually fail. Pure
# stdlib unittest; requires the Python interpreter proven present above.
add_test(NAME cnn_gate_behaviors
    COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/scripts/tests/test_gate_behaviors.py)
set_tests_properties(cnn_gate_behaviors PROPERTIES LABELS "architecture")

cnn_add_test(cnn_network_tests
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cnn.c
    LIBS
        cnn_core
)

if(UNIX)
    target_link_libraries(cnn_network_tests PRIVATE m)
endif()

configure_file(models/mnist.bin fixtures/mnist.bin COPYONLY)
cnn_add_test(cnn_model_tests
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_model.c
    LIBS
        cnn_core
)

cnn_add_test(cnn_scalar_tests
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_scalar.c
)

cnn_add_test(cnn_digits_tests
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_digits.c
        ${CMAKE_CURRENT_SOURCE_DIR}/src/digits.c
    LIBS
        cnn_core
)
target_include_directories(cnn_digits_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

# Generic version gate: CMake project VERSION, generated header, CHANGELOG,
# and the CLI when the project has one. Generated projects inherit this.
set(CNN_VERSION_GATE_ARGS
    ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_version_consistency.py
    ${CMAKE_CURRENT_SOURCE_DIR}
    --build-dir ${CMAKE_BINARY_DIR}
)
if(TARGET cnn)
    list(APPEND CNN_VERSION_GATE_ARGS --exe $<TARGET_FILE:cnn>)
endif()
add_test(NAME cnn_version_consistency
    COMMAND ${Python3_EXECUTABLE} ${CNN_VERSION_GATE_ARGS}
)
set_tests_properties(cnn_version_consistency PROPERTIES LABELS "architecture")
if(TARGET cnn)
    set_tests_properties(cnn_version_consistency PROPERTIES DEPENDS cnn)
endif()

# Generic documentation gate: links, anchors, fences, and README index coverage.
# The generated README index and docs set are produced by the wizard together.
add_test(NAME cnn_docs_check
    COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_docs.py
        ${CMAKE_CURRENT_SOURCE_DIR}
        --mode all)
set_tests_properties(cnn_docs_check PROPERTIES LABELS "documentation")


# CPack config validation applies to generated projects with the installable
# feature and to the template's Linux/macOS packaging path. Windows template
# packaging uses WiX and does not produce CPackConfig.cmake.
if(CNN_INSTALL AND NOT (WIN32 AND CNN_TEMPLATE))
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME cnn_cpack_config
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-cpack-config.py
            ${CMAKE_CURRENT_BINARY_DIR}/CPackConfig.cmake
    )
endif()

add_custom_target(cnn_tests
    DEPENDS
        ${CNN_TEST_TARGETS}
)

if(TARGET cnn)
    add_test(NAME cnn_cli_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.py $<TARGET_FILE:cnn>)
    set_tests_properties(cnn_cli_tests PROPERTIES LABELS "integration")
endif()
