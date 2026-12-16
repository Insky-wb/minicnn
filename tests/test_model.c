#include <cnn/cnn.h>
#include <math.h>
#include <stdio.h>
#include <unity.h>

// CTest 在构建目录下运行。独占创建测试文件，避免覆盖意外同名文件。
static const char output[] = "cnn-model-test.bin";

void setUp(void) {}
void tearDown(void) {}

static void saved_model_survives_failure(void) {
    cnn_model model, loaded;
    cnn_init(&model, 42);
    TEST_ASSERT_TRUE(cnn_save(&model, output));
    model.output_bias[1] = NAN;
    TEST_ASSERT_EQUAL_INT(CNN_NUMERIC_ERROR, cnn_save_ex(&model, output));
    TEST_ASSERT_TRUE(cnn_load(&loaded, output));
    cnn_init(&model, 42);
    TEST_ASSERT_EQUAL_MEMORY(&model, &loaded, sizeof model);
}

static void failed_load_is_transactional(void) {
    cnn_model model;
    cnn_init(&model, 1);
    cnn_model before = model;
    FILE *empty = fopen(output, "wb");
    TEST_ASSERT_NOT_NULL(empty);
    int result = fclose(empty);
    TEST_ASSERT_EQUAL_INT(0, result);
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_FORMAT, cnn_load_ex(&model, output));
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT, cnn_load_ex(&model, ""));
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT, cnn_save_ex(&model, NULL));
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT, cnn_load_ex(NULL, output));
    TEST_ASSERT_EQUAL_INT(CNN_IO_ERROR, cnn_save_ex(&model, "."));
    TEST_ASSERT_EQUAL_MEMORY(&before, &model, sizeof model);
}

static void pretrained_roundtrip(void) {
    cnn_model model, loaded;
    TEST_ASSERT_EQUAL_INT(CNN_OK, cnn_load_ex(&model, "fixtures/mnist.bin"));
    TEST_ASSERT_EQUAL_INT(CNN_MNIST_CLASSES, cnn_classes(&model));
    double image[CNN_MNIST_PIXELS] = {0};
    double before[CNN_MNIST_CLASSES], after[CNN_MNIST_CLASSES];
    TEST_ASSERT_TRUE(cnn_predict(&model, image, before));
    TEST_ASSERT_EQUAL_INT(CNN_OK, cnn_save_ex(&model, output));
    TEST_ASSERT_TRUE(cnn_load(&loaded, output));
    TEST_ASSERT_TRUE(cnn_predict(&loaded, image, after));
    TEST_ASSERT_EQUAL_MEMORY(&model, &loaded, sizeof model);
    TEST_ASSERT_EQUAL_MEMORY(before, after, sizeof before);
    FILE *file = fopen(output, "rb");
    TEST_ASSERT_NOT_NULL(file);
    long length = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    int result = fclose(file);
    TEST_ASSERT_EQUAL_INT(0, result);
    TEST_ASSERT_EQUAL_INT(54490, length);
}

int main(void) {
    FILE *file = fopen(output, "wbx");
    if (!file || fclose(file) != 0)
        return 1;
    UNITY_BEGIN();
    RUN_TEST(failed_load_is_transactional);
    RUN_TEST(saved_model_survives_failure);
    RUN_TEST(pretrained_roundtrip);
    int failures = UNITY_END();
    return remove(output) == 0 ? failures : 1;
}
