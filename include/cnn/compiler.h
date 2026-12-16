#ifndef CNN_COMPILER_H
#define CNN_COMPILER_H

/**
 * @file compiler.h
 * @brief 统一编译器、目标平台和函数属性的检测方式。
 *
 * 编译器与平台标志始终定义为 0 或 1，条件编译时用 `#if` 判断其值。
 */

// 优先识别兼容模式，避免将同时定义多个标志的编译器误判为 GCC。
#define CNN_COMPILER_MSVC 0
#define CNN_COMPILER_APPLECLANG 0
#define CNN_COMPILER_CLANG 0
#define CNN_COMPILER_GCC 0

#if defined(_MSC_VER)
#undef CNN_COMPILER_MSVC
#define CNN_COMPILER_MSVC 1
#elif defined(__clang__) && defined(__APPLE__)
#undef CNN_COMPILER_APPLECLANG
#define CNN_COMPILER_APPLECLANG 1
#elif defined(__clang__)
#undef CNN_COMPILER_CLANG
#define CNN_COMPILER_CLANG 1
#elif defined(__GNUC__)
#undef CNN_COMPILER_GCC
#define CNN_COMPILER_GCC 1
#else
#warning "Unknown compiler. Portable macros may not be available."
#endif

// 交叉编译时，这些标志描述目标平台。
#define CNN_PLATFORM_WINDOWS 0
#define CNN_PLATFORM_MACOS 0
#define CNN_PLATFORM_LINUX 0

#if defined(_WIN32)
#undef CNN_PLATFORM_WINDOWS
#define CNN_PLATFORM_WINDOWS 1
#elif defined(__APPLE__)
#undef CNN_PLATFORM_MACOS
#define CNN_PLATFORM_MACOS 1
#elif defined(__linux__)
#undef CNN_PLATFORM_LINUX
#define CNN_PLATFORM_LINUX 1
#endif

#if CNN_COMPILER_MSVC
#define CNN_NORETURN __declspec(noreturn)
#define CNN_DEPRECATED(msg) __declspec(deprecated(msg))
#else
#define CNN_NORETURN __attribute__((__noreturn__))
#define CNN_DEPRECATED(msg) __attribute__((__deprecated__(msg)))
#endif

#endif /* CNN_COMPILER_H */
