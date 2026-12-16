#ifndef CNN_EXPORT_H
#define CNN_EXPORT_H

/**
 * @file export.h
 * @brief 控制共享库的公共符号可见性。
 *
 * 构建共享库时，库与调用方都定义 CNN_SHARED，仅库自身定义 CNN_BUILDING_LIBRARY。
 * 静态链接时 CNN_API 展开为空。
 */

#if defined(_WIN32) && defined(CNN_SHARED)
#if defined(CNN_BUILDING_LIBRARY)
#define CNN_API __declspec(dllexport)
#else
#define CNN_API __declspec(dllimport)
#endif
#elif defined(CNN_SHARED) && (defined(__GNUC__) || defined(__clang__))
#define CNN_API __attribute__((visibility("default")))
#else
#define CNN_API
#endif

#endif /* CNN_EXPORT_H */
