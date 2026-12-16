/* 验证标量类型的位宽和取值范围。 */
#include <cnn/scalar.h>

#include "unity.h"

/* 编译时检查位宽，防止平台相关的内置类型改变接口约定。 */
_Static_assert(sizeof(cnn_uchar_t) == 1, "cnn_uchar_t must be 8-bit");
_Static_assert(sizeof(cnn_ushort_t) == 2, "cnn_ushort_t must be 16-bit");
_Static_assert(sizeof(cnn_ulong_t) == 4, "cnn_ulong_t must be 32-bit");
_Static_assert(sizeof(cnn_short_t) == 2, "cnn_short_t must be 16-bit");
_Static_assert(sizeof(cnn_long_t) == 4, "cnn_long_t must be 32-bit");
_Static_assert(sizeof(cnn_int64_t) == 8, "cnn_int64_t must be 64-bit");
_Static_assert(sizeof(cnn_uint64_t) == 8, "cnn_uint64_t must be 64-bit");
_Static_assert(sizeof(cnn_float_t) == sizeof(float), "cnn_float_t must be float");
_Static_assert(sizeof(cnn_double_t) == sizeof(double), "cnn_double_t must be double");

/* Unity 在每个测试前后分别调用这两个函数，即使为空也需要定义。 */
void setUp(void) {}

void tearDown(void) {}

static void test_scalar_max_macros(void) {
    TEST_ASSERT_EQUAL_UINT8(UINT8_MAX, CNN_UCHAR_MAX);
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, CNN_USHORT_MAX);
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, CNN_ULONG_MAX);
    TEST_ASSERT_EQUAL_UINT64(UINT64_MAX, CNN_UINT64_MAX);
    TEST_ASSERT_EQUAL_INT16(INT16_MIN, CNN_SHORT_MIN);
    TEST_ASSERT_EQUAL_INT16(INT16_MAX, CNN_SHORT_MAX);
    TEST_ASSERT_EQUAL_INT32(INT32_MIN, CNN_LONG_MIN);
    TEST_ASSERT_EQUAL_INT32(INT32_MAX, CNN_LONG_MAX);
    TEST_ASSERT_EQUAL_INT64(INT64_MIN, CNN_INT64_MIN);
    TEST_ASSERT_EQUAL_INT64(INT64_MAX, CNN_INT64_MAX);
}

static void test_scalar_bool(void) {
    cnn_bool_t yes = true;
    cnn_bool_t no = false;
    TEST_ASSERT_TRUE(yes);
    TEST_ASSERT_FALSE(no);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_scalar_max_macros);
    RUN_TEST(test_scalar_bool);
    return UNITY_END();
}
