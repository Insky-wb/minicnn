# 图片和压缩数据只在命令行工具中使用，核心库不依赖它们。
if(CNN_BUILD_EXAMPLE)
    if(CNN_USE_BUNDLED_ZLIB)
        include(FetchContent)
        if(POLICY CMP0135)
            cmake_policy(SET CMP0135 NEW)
        endif()
        set(zlib_url "https://codeload.github.com/madler/zlib/tar.gz/refs/tags/v1.4")
        if(EXISTS "${PROJECT_SOURCE_DIR}/build/zlib.tar.gz")
            set(zlib_url "${PROJECT_SOURCE_DIR}/build/zlib.tar.gz")
        endif()
        FetchContent_Declare(cnn_zlib URL "${zlib_url}"
            URL_HASH SHA256=4331355048e286908260fdbeaa0b8cf75ceaf2907c75855a093a6487c7032aaa
            SOURCE_SUBDIR skip_auto_build)
        FetchContent_MakeAvailable(cnn_zlib)
        set(ZLIB_BUILD_SHARED OFF)
        set(ZLIB_BUILD_STATIC ON)
        set(ZLIB_BUILD_TESTING OFF)
        set(ZLIB_INSTALL OFF)
        add_subdirectory("${cnn_zlib_SOURCE_DIR}" "${cnn_zlib_BINARY_DIR}" EXCLUDE_FROM_ALL)
        if(NOT TARGET ZLIB::ZLIB)
            add_library(ZLIB::ZLIB ALIAS zlibstatic)
        endif()
        set(ZLIB_FOUND TRUE)
        set(ZLIB_INCLUDE_DIR "${cnn_zlib_SOURCE_DIR}")
        set(ZLIB_INCLUDE_DIRS "${cnn_zlib_SOURCE_DIR}" "${cnn_zlib_BINARY_DIR}")
        set(ZLIB_LIBRARIES zlibstatic)
        set(ZLIB_LIBRARY zlibstatic)
        set(CNN_ZLIB_TARGET zlibstatic)
    else()
        find_package(ZLIB REQUIRED)
        set(CNN_ZLIB_TARGET ZLIB::ZLIB)
    endif()
    if(CNN_USE_BUNDLED_IMAGE_LIBS)
        set(CMAKE_DISABLE_FIND_PACKAGE_PNG TRUE)
        set(CMAKE_DISABLE_FIND_PACKAGE_JPEG TRUE)
    endif()
    find_package(PNG 1.6 QUIET)
    find_package(JPEG QUIET)
    if(PNG_FOUND)
        set(CNN_PNG_TARGET PNG::PNG)
    else()
        # 优先复用离线源码包。固定哈希并隔离上游的安装规则。
        include(FetchContent)
        if(POLICY CMP0135)
            cmake_policy(SET CMP0135 NEW)
        endif()
        set(png_url "https://codeload.github.com/pnggroup/libpng/tar.gz/refs/tags/v1.6.57")
        if(EXISTS "${PROJECT_SOURCE_DIR}/build/libpng.tar.gz")
            set(png_url "${PROJECT_SOURCE_DIR}/build/libpng.tar.gz")
        endif()
        FetchContent_Declare(cnn_png URL "${png_url}"
            URL_HASH SHA256=4cbb7b0746edc1683c9581b373365e955133b7f1243f171b7d1535b4415dfedb
            SOURCE_SUBDIR skip_auto_build)
        FetchContent_MakeAvailable(cnn_png)
        set(PNG_SHARED OFF)
        set(PNG_STATIC ON)
        set(PNG_TESTS OFF)
        set(PNG_TOOLS OFF)
        set(SKIP_INSTALL_ALL ON)
        add_subdirectory("${cnn_png_SOURCE_DIR}" "${cnn_png_BINARY_DIR}" EXCLUDE_FROM_ALL)
        set(CNN_PNG_TARGET png_static)
    endif()

    if(JPEG_FOUND)
        set(CNN_JPEG_TARGET JPEG::JPEG)
        set(CNN_JPEG_INCLUDE_DIRS ${JPEG_INCLUDE_DIRS})
        set(CNN_JPEG_DEPENDENCY "")
    else()
        # libjpeg-turbo 不允许被 add_subdirectory 集成，改为单独配置和构建，
        # 安装到构建树内的固定前缀后以导入库的方式链接。优先复用离线源码包。
        include(ExternalProject)
        set(jpeg_url "https://codeload.github.com/libjpeg-turbo/libjpeg-turbo/tar.gz/refs/tags/3.1.2")
        if(EXISTS "${PROJECT_SOURCE_DIR}/build/libjpeg-turbo.tar.gz")
            set(jpeg_url "${PROJECT_SOURCE_DIR}/build/libjpeg-turbo.tar.gz")
        endif()
        set(CNN_JPEG_PREFIX "${CMAKE_BINARY_DIR}/_deps/cnn_jpeg-install")
        set(CNN_JPEG_SOURCE_DIR "${CMAKE_BINARY_DIR}/_deps/cnn_jpeg-source")
        set(CNN_JPEG_BINARY_DIR "${CMAKE_BINARY_DIR}/_deps/cnn_jpeg-build")
        if(MSVC)
            set(CNN_JPEG_LIBRARY
                "${CNN_JPEG_PREFIX}/lib/jpeg-static${CMAKE_STATIC_LIBRARY_SUFFIX}")
        else()
            set(CNN_JPEG_LIBRARY
                "${CNN_JPEG_PREFIX}/lib/${CMAKE_STATIC_LIBRARY_PREFIX}jpeg${CMAKE_STATIC_LIBRARY_SUFFIX}")
        endif()
        # 导入目标要求包含目录在配置阶段存在，实际头文件由外部项目安装。
        file(MAKE_DIRECTORY "${CNN_JPEG_PREFIX}/include")
        set(jpeg_args
            -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
            -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
            -DCMAKE_INSTALL_PREFIX=${CNN_JPEG_PREFIX}
            -DCMAKE_INSTALL_LIBDIR=lib
            -DCMAKE_POSITION_INDEPENDENT_CODE=ON
            -DENABLE_SHARED=OFF
            -DENABLE_STATIC=ON
            -DWITH_TURBOJPEG=OFF
            -DWITH_TOOLS=OFF
            -DWITH_TESTS=OFF
            -DWITH_SIMD=OFF
            -DWITH_JAVA=OFF
        )
        if(CMAKE_TOOLCHAIN_FILE)
            list(APPEND jpeg_args "-DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}")
        endif()
        if(CMAKE_MAKE_PROGRAM)
            list(APPEND jpeg_args "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}")
        endif()
        ExternalProject_Add(cnn_jpeg_external
            URL "${jpeg_url}"
            URL_HASH SHA256=560f6338b547544c4f9721b18d8b87685d433ec78b3c644c70d77adad22c55e6
            PREFIX "${CMAKE_BINARY_DIR}/_deps/cnn_jpeg"
            SOURCE_DIR "${CNN_JPEG_SOURCE_DIR}"
            BINARY_DIR "${CNN_JPEG_BINARY_DIR}"
            INSTALL_DIR "${CNN_JPEG_PREFIX}"
            CMAKE_ARGS ${jpeg_args}
            BUILD_BYPRODUCTS "${CNN_JPEG_LIBRARY}"
            INSTALL_COMMAND
                ${CMAKE_COMMAND} --install <BINARY_DIR> --prefix ${CNN_JPEG_PREFIX}
                --config $<CONFIG>
        )
        add_library(cnn_jpeg STATIC IMPORTED GLOBAL)
        set_target_properties(cnn_jpeg PROPERTIES
            IMPORTED_LOCATION "${CNN_JPEG_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${CNN_JPEG_PREFIX}/include"
        )
        set(CNN_JPEG_TARGET cnn_jpeg)
        set(CNN_JPEG_INCLUDE_DIRS)
        set(CNN_JPEG_DEPENDENCY cnn_jpeg_external)
    endif()
endif()
