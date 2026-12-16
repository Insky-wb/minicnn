#ifndef CNN_SCALAR_H
#define CNN_SCALAR_H

/**
 * @file scalar.h
 * @brief 跨平台标量类型别名。
 *
 * 在 Windows 的 LLP64 模型中，unsigned long 占 32 位，在 Linux 的 LP64 模型中占 64 位。
 * cnn_ulong_t 统一采用 32 位。别名不提供额外的类型检查，需强调位宽时可直接使用 uint32_t 等类型。
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 8 位无符号整数，范围为 0 到 255。 */
typedef uint8_t cnn_uchar_t;

/** @brief 16 位无符号整数，范围为 0 到 65535。 */
typedef uint16_t cnn_ushort_t;

/** @brief 32 位无符号整数，对应 Windows 的 unsigned long。 */
typedef uint32_t cnn_ulong_t;

/** @brief 16 位有符号整数。 */
typedef int16_t cnn_short_t;

/** @brief 32 位有符号整数，对应 Windows 的 long。 */
typedef int32_t cnn_long_t;

/** @brief 64 位有符号整数。 */
typedef int64_t cnn_int64_t;

/** @brief 64 位无符号整数。 */
typedef uint64_t cnn_uint64_t;

/** @brief 单精度浮点数。 */
typedef float cnn_float_t;

/** @brief 双精度浮点数。 */
typedef double cnn_double_t;

/** @brief 布尔值，取 true 或 false。 */
typedef bool cnn_bool_t;

/** @brief cnn_uchar_t 的最大值。 */
#define CNN_UCHAR_MAX UINT8_MAX
/** @brief cnn_ushort_t 的最大值。 */
#define CNN_USHORT_MAX UINT16_MAX
/** @brief cnn_ulong_t 的最大值，可能与 ULONG_MAX 不同。 */
#define CNN_ULONG_MAX UINT32_MAX
/** @brief cnn_uint64_t 的最大值。 */
#define CNN_UINT64_MAX UINT64_MAX
/** @brief cnn_short_t 的最小值。 */
#define CNN_SHORT_MIN INT16_MIN
/** @brief cnn_short_t 的最大值。 */
#define CNN_SHORT_MAX INT16_MAX
/** @brief cnn_long_t 的最小值。 */
#define CNN_LONG_MIN INT32_MIN
/** @brief cnn_long_t 的最大值。 */
#define CNN_LONG_MAX INT32_MAX
/** @brief cnn_int64_t 的最小值。 */
#define CNN_INT64_MIN INT64_MIN
/** @brief cnn_int64_t 的最大值。 */
#define CNN_INT64_MAX INT64_MAX

#ifdef __cplusplus
}
#endif

#endif /* CNN_SCALAR_H */
