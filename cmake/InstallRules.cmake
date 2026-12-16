# ---------------------------------------------------------------------------
# Cross-platform install rules.
#
# Included by:
#   * cmake/Packaging.cmake    (Linux/macOS and generated projects)
#   * cmake/PackagingMSI.cmake (Windows template MSI)
#
# The library/package layout is common to the template and generated projects.
# Wizard binaries and the template payload are template-only.
# ---------------------------------------------------------------------------

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CNN_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/Cnn")

install(TARGETS cnn_core
    EXPORT CnnTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY ${CNN_GENERATED_INCLUDE_DIR}/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CnnConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/CnnConfig.cmake"
    INSTALL_DESTINATION "${CNN_INSTALL_CMAKEDIR}"
)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/CnnConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMajorVersion
)

install(EXPORT CnnTargets
    NAMESPACE Cnn::
    DESTINATION ${CNN_INSTALL_CMAKEDIR}
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/CnnConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/CnnConfigVersion.cmake"
    DESTINATION ${CNN_INSTALL_CMAKEDIR}
)

install(FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
    DESTINATION ${CMAKE_INSTALL_DOCDIR}
)
    install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
        DESTINATION ${CMAKE_INSTALL_DOCDIR}
    )

if(TARGET cnn)
    # 通过相对路径定位同一安装前缀下的动态库，支持安装后整体移动。
    if(BUILD_SHARED_LIBS AND UNIX)
        file(RELATIVE_PATH cnn_lib_relative
            "${CMAKE_INSTALL_FULL_BINDIR}" "${CMAKE_INSTALL_FULL_LIBDIR}")
        if(APPLE)
            set_target_properties(cnn PROPERTIES INSTALL_RPATH "@loader_path/${cnn_lib_relative}")
        else()
            set_target_properties(cnn PROPERTIES INSTALL_RPATH "$ORIGIN/${cnn_lib_relative}")
        endif()
    endif()
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/models/mnist.bin"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/cnn/models"
    )
    if(CNN_PNG_TARGET STREQUAL "png_static")
        install(FILES "${cnn_png_SOURCE_DIR}/LICENSE"
            DESTINATION "${CMAKE_INSTALL_DOCDIR}" RENAME LICENSE-libpng
        )
    endif()
    if(CNN_JPEG_TARGET STREQUAL "cnn_jpeg")
        install(FILES "${CNN_JPEG_SOURCE_DIR}/LICENSE.md"
            DESTINATION "${CMAKE_INSTALL_DOCDIR}" RENAME LICENSE-libjpeg-turbo
        )
    endif()
    if(CNN_USE_BUNDLED_ZLIB)
        install(FILES "${cnn_zlib_SOURCE_DIR}/LICENSE"
            DESTINATION "${CMAKE_INSTALL_DOCDIR}" RENAME LICENSE-zlib
        )
    endif()
    install(TARGETS cnn
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()
