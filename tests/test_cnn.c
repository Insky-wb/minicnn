#include <cnn/cnn.h>
#include <float.h>
#include <math.h>
#include <string.h>
#include <unity.h>

void setUp(void) {}
void tearDown(void) {}

static void invalid_input(void) {
    cnn_model model;
    double image[CNN_PIXELS] = {0}, p[CNN_CLASSES], loss;
    TEST_ASSERT_FALSE(cnn_init(NULL, 0));
    TEST_ASSERT_TRUE(cnn_init(&model, 0));
    cnn_model before = model;
    TEST_ASSERT_FALSE(cnn_predict(NULL, image, p));
    TEST_ASSERT_FALSE(cnn_predict(&model, NULL, p));
    TEST_ASSERT_FALSE(cnn_predict(&model, image, NULL));
    TEST_ASSERT_FALSE(cnn_train(&model, image, 2, 0.1, &loss));
    TEST_ASSERT_FALSE(cnn_train(&model, image, 0, 0, &loss));
    TEST_ASSERT_FALSE(cnn_train(&model, image, 0, NAN, &loss));
    TEST_ASSERT_FALSE(cnn_train(&model, image, 0, 0.1, NULL));
    image[63] = NAN;
    TEST_ASSERT_FALSE(cnn_train(&model, image, 0, 0.1, &loss));
    image[63] = 1.1;
    TEST_ASSERT_FALSE(cnn_predict(&model, image, p));
    TEST_ASSERT_EQUAL_MEMORY(&before, &model, sizeof model);
}

static void stable_softmax(void) {
    cnn_model model;
    double image[CNN_PIXELS] = {0}, p[CNN_CLASSES], loss;
    cnn_init(&model, 1);
    model.output_bias[0] = 1000;
    model.output_bias[1] = -1000;
    TEST_ASSERT_TRUE(cnn_predict(&model, image, p));
    TEST_ASSERT_TRUE(p[0] == 1 && p[1] == 0);
    TEST_ASSERT_TRUE(cnn_train(&model, image, 1, 0.1, &loss));
    TEST_ASSERT_TRUE(loss == 2000);
}

static void check_gradient(cnn_model *model, const double *image, double *param, double updated) {
    const double h = 1e-6;
    double original = *param, plus[2], minus[2];
    *param = original + h;
    TEST_ASSERT_TRUE(cnn_predict(model, image, plus));
    *param = original - h;
    TEST_ASSERT_TRUE(cnn_predict(model, image, minus));
    *param = original;
    // 标签为 1，损失为 -log(p[1])。负号使中心差分中两个对数项的顺序反转。
    double numerical = (log(minus[1]) - log(plus[1])) / (2 * h);
    TEST_ASSERT_TRUE(fabs(numerical - (original - updated) / 0.01) < 1e-7);
}

static void gradients(void) {
    cnn_model m;
    cnn_init(&m, 42);
    double image[CNN_PIXELS], loss;
    for (int i = 0; i < CNN_PIXELS; ++i)
        image[i] = (i * i % 67) / 67.0;
    cnn_model updated = m;
    TEST_ASSERT_TRUE(cnn_train(&updated, image, 1, 0.01, &loss));
    double change = 0;
    for (int f = 0; f < CNN_FILTERS; ++f) {
        check_gradient(&m, image, &m.bias[f], updated.bias[f]);
        for (int y = 0; y < CNN_KERNEL; ++y)
            for (int x = 0; x < CNN_KERNEL; ++x) {
                check_gradient(&m, image, &m.kernel[f][y][x], updated.kernel[f][y][x]);
                change += fabs(m.kernel[f][y][x] - updated.kernel[f][y][x]);
            }
    }
    TEST_ASSERT_TRUE(change > 0);
    for (int c = 0; c < CNN_CLASSES; ++c) {
        check_gradient(&m, image, &m.output_bias[c], updated.output_bias[c]);
        for (int i = 0; i < CNN_FEATURES; ++i)
            check_gradient(&m, image, &m.weight[c][i], updated.weight[c][i]);
    }
}

static void learns_lines(void) {
    cnn_model m;
    cnn_init(&m, 42);
    double images[2][CNN_PIXELS] = {{0}}, loss, p[2];
    for (int i = 0; i < CNN_SIDE; ++i) {
        images[0][3 * CNN_SIDE + i] = 1;
        images[1][i * CNN_SIDE + 3] = 1;
    }
    for (int i = 0; i < 100; ++i)
        TEST_ASSERT_TRUE(cnn_train(&m, images[i % 2], i % 2, 0.03, &loss));
    for (int c = 0; c < 2; ++c) {
        TEST_ASSERT_TRUE(cnn_predict(&m, images[c], p));
        TEST_ASSERT_TRUE(p[c] > 0.95 && fabs(p[0] + p[1] - 1) < 1e-12);
    }
}

static void batch_gradient(void) {
    // 零图像的初始输出均匀，两个不同标签的偏置梯度可直接计算。
    cnn_model m;
    double x[2 * CNN_MNIST_PIXELS] = {0}, p[CNN_MNIST_CLASSES], loss;
    int labels[] = {2, 9};
    TEST_ASSERT_FALSE(cnn_init_mnist(NULL, 42));
    TEST_ASSERT_TRUE(cnn_init_mnist(&m, 42));
    TEST_ASSERT_EQUAL_INT(10, cnn_classes(&m));
    TEST_ASSERT_TRUE(cnn_train_batch(&m, x, labels, 2, 0.1, &loss));
    TEST_ASSERT_TRUE(fabs(loss - log(10.0)) < 1e-12);
    TEST_ASSERT_TRUE(fabs(m.output_bias[2] - 0.04) < 1e-12);
    TEST_ASSERT_TRUE(fabs(m.output_bias[9] - 0.04) < 1e-12);
    TEST_ASSERT_TRUE(fabs(m.output_bias[0] + 0.01) < 1e-12);
    TEST_ASSERT_TRUE(cnn_predict(&m, x, p));
    TEST_ASSERT_TRUE(p[9] > p[0]);
    cnn_model before = m;
    labels[1] = 10;
    TEST_ASSERT_FALSE(cnn_train_batch(&m, x, labels, 2, 0.1, &loss));
    TEST_ASSERT_FALSE(cnn_train_batch(&m, x, labels, 0, 0.1, &loss));
    TEST_ASSERT_FALSE(cnn_train_batch(&m, x, NULL, 2, 0.1, &loss));
    TEST_ASSERT_FALSE(cnn_load(&m, NULL));
    TEST_ASSERT_FALSE(cnn_save(NULL, "invalid.bin"));
    TEST_ASSERT_EQUAL_MEMORY(&before, &m, sizeof m);
}

static void checked_buffers(void) {
    cnn_model model;
    cnn_init(&model, 1);
    double image[CNN_PIXELS] = {0}, p[2] = {-1, -2}, loss = -3;
    int label = 0;
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT,
                          cnn_predict_ex(&model, image, CNN_PIXELS - 1, p, 2));
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT, cnn_predict_ex(&model, image, CNN_PIXELS, p, 1));
    TEST_ASSERT_TRUE(p[0] == -1 && p[1] == -2);
    TEST_ASSERT_EQUAL_INT(CNN_OK, cnn_predict_ex(&model, image, CNN_PIXELS, p, 2));
    TEST_ASSERT_TRUE(p[0] == 0.5 && p[1] == 0.5);
    cnn_batch_t batch = {image, CNN_PIXELS - 1, &label, 1};
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT,
                          cnn_train_batch_ex(&model, &batch, 0.1, &loss, NULL));
    TEST_ASSERT_FALSE(cnn_train_batch(&model, image, &label, SIZE_MAX, 0.1, &loss));
    TEST_ASSERT_TRUE(loss == -3);
    model.side = 9;
    TEST_ASSERT_EQUAL_INT(0, cnn_classes(&model));
    TEST_ASSERT_FALSE(cnn_predict(&model, image, p));
}

static void numerical_rollback(void) {
    cnn_model model;
    cnn_init(&model, 42);
    double images[2 * CNN_PIXELS] = {0}, loss = -1;
    int labels[] = {1, 1};
    cnn_batch_t batch = {images, sizeof images / sizeof images[0], labels, 2};
    model.output_bias[0] = DBL_MAX;
    model.output_bias[1] = -DBL_MAX;
    cnn_model before = model;
    TEST_ASSERT_EQUAL_INT(CNN_NUMERIC_ERROR, cnn_train_batch_ex(&model, &batch, 1, &loss, NULL));
    TEST_ASSERT_TRUE(loss == -1);
    TEST_ASSERT_EQUAL_MEMORY(&before, &model, sizeof model);

    // 前向传播仍然有限，但两个样本的全连接权重梯度累加后溢出。
    cnn_init(&model, 42);
    memset(model.weight, 0, sizeof model.weight);
    model.bias[0] = DBL_MAX;
    model.output_bias[0] = 1000;
    before = model;
    TEST_ASSERT_EQUAL_INT(CNN_NUMERIC_ERROR, cnn_train_batch_ex(&model, &batch, 1, &loss, NULL));
    TEST_ASSERT_TRUE(loss == -1);
    TEST_ASSERT_EQUAL_MEMORY(&before, &model, sizeof model);

    double p[2] = {-1, -1};
    model.weight[1][0] = 2;
    TEST_ASSERT_EQUAL_INT(CNN_NUMERIC_ERROR, cnn_predict_ex(&model, images, CNN_PIXELS, p, 2));
    TEST_ASSERT_TRUE(p[0] == -1 && p[1] == -1);

    // 负溢出可能被 ReLU 截成零，必须在池化比较之前报告。
    cnn_init(&model, 42);
    model.bias[0] = -DBL_MAX;
    model.kernel[0][0][0] = -DBL_MAX;
    images[0] = 1;
    TEST_ASSERT_EQUAL_INT(CNN_NUMERIC_ERROR, cnn_predict_ex(&model, images, CNN_PIXELS, p, 2));
    TEST_ASSERT_TRUE(p[0] == -1 && p[1] == -1);
}

// 对比单独训练两个副本后的参数均值，防止误用批内逐样本更新。
static void batch_average(void) {
    cnn_model model, first, second;
    cnn_init(&model, 7);
    first = second = model;
    int labels[] = {0, 1};
    double images[2 * CNN_PIXELS], loss, a, b;
    for (int i = 0; i < 2 * CNN_PIXELS; ++i)
        images[i] = (i * 31 % 131) / 131.0;
    TEST_ASSERT_TRUE(cnn_train(&first, images, 0, 0.1, &a));
    TEST_ASSERT_TRUE(cnn_train(&second, images + CNN_PIXELS, 1, 0.1, &b));
    TEST_ASSERT_TRUE(cnn_train_batch(&model, images, labels, 2, 0.1, &loss));
    TEST_ASSERT_TRUE(fabs(loss - (a + b) / 2) < 1e-12);
    for (int f = 0; f < CNN_FILTERS; ++f)
        for (int y = 0; y < CNN_KERNEL; ++y)
            for (int x = 0; x < CNN_KERNEL; ++x) {
                double mean = (first.kernel[f][y][x] + second.kernel[f][y][x]) / 2;
                TEST_ASSERT_TRUE(fabs(model.kernel[f][y][x] - mean) <= 1e-13 * (1 + fabs(mean)));
            }
    for (int c = 0; c < CNN_CLASSES; ++c)
        for (int i = 0; i < CNN_FEATURES; ++i) {
            double mean = (first.weight[c][i] + second.weight[c][i]) / 2;
            TEST_ASSERT_TRUE(fabs(model.weight[c][i] - mean) <= 1e-13 * (1 + fabs(mean)));
        }
}

static void workspace_reuse(void) {
    cnn_workspace_t *workspace = cnn_workspace_create();
    TEST_ASSERT_NOT_NULL(workspace);
    cnn_model model, reference;
    double images[2 * CNN_MNIST_PIXELS] = {0};
    images[CNN_MNIST_PIXELS - 1] = 1;
    images[CNN_PIXELS - 1] = 1;
    int labels[2] = {0, 1};
    cnn_batch_t batch = {images, sizeof images / sizeof images[0], labels, 2};
    // 十分类切换到二分类再切回，并在每次成功更新前中断一批，检查旧梯度有无残留。
    for (int i = 0; i < 3; ++i) {
        if (i == 1)
            cnn_init(&model, 5);
        else
            cnn_init_mnist(&model, 5);
        reference = model;
        double loss = -1, expected;
        labels[1] = -1;
        TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT,
                              cnn_train_batch_ex(&model, &batch, 0.01, &loss, workspace));
        TEST_ASSERT_TRUE(loss == -1);
        TEST_ASSERT_EQUAL_MEMORY(&reference, &model, sizeof model);
        labels[1] = 1;
        TEST_ASSERT_TRUE(cnn_train_batch(&reference, images, labels, 2, 0.01, &expected));
        TEST_ASSERT_EQUAL_INT(CNN_OK, cnn_train_batch_ex(&model, &batch, 0.01, &loss, workspace));
        TEST_ASSERT_TRUE(expected == loss);
        TEST_ASSERT_EQUAL_MEMORY(&reference, &model, sizeof model);
    }
    cnn_workspace_destroy(workspace);
    cnn_workspace_destroy(NULL);
}

static void pooling_tie_and_relu(void) {
    cnn_model model = {.side = CNN_SIDE};
    double image[CNN_PIXELS] = {0}, loss;
    // 零卷积核让四个窗口得分相同，只有左上窗口包含亮点。
    // 第一通道验证并列时的选择，第二通道验证 ReLU 在零点阻断梯度。
    model.bias[0] = 1;
    model.weight[0][0] = 1;
    model.weight[0][CNN_FEATURES / CNN_FILTERS] = 1;
    image[0] = 1;
    TEST_ASSERT_TRUE(cnn_train(&model, image, 1, 0.1, &loss));
    TEST_ASSERT_TRUE(fabs(model.kernel[0][0][0] + 0.1 / (1 + exp(-1.0))) < 1e-12);
    TEST_ASSERT_TRUE(model.kernel[1][0][0] == 0 && model.bias[1] == 0);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(invalid_input);
    RUN_TEST(stable_softmax);
    RUN_TEST(gradients);
    RUN_TEST(learns_lines);
    RUN_TEST(batch_gradient);
    RUN_TEST(checked_buffers);
    RUN_TEST(numerical_rollback);
    RUN_TEST(batch_average);
    RUN_TEST(workspace_reuse);
    RUN_TEST(pooling_tie_and_relu);
    return UNITY_END();
}
