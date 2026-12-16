set(CNN_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cnn/cnn.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cnn/forward.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cnn/train.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cnn/model.c
)

set(CNN_EXAMPLE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/session.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/mnist.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/image.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/digits.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/options.c
)
