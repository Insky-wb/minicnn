#include "forward.h"

#include <math.h>
#include <string.h>

// 固定递推式和取样顺序以复现给定种子的初始权重。取高 24 位，映射到 [-scale, scale)。
static double random_weight(uint32_t *state, double scale) {
    *state = *state * 1664525u + 1013904223u;
    return scale * ((double)(*state >> 8) / 8388608.0 - 1.0);
}

int cnn_classes(const cnn_model *model) {
    const cnn_shape_t *shape = cnn_model_shape(model);
    return shape ? shape->classes : 0;
}

static int initialize(cnn_model *model, uint32_t seed, int side) {
    if (!model)
        return 0;

    memset(model, 0, sizeof(*model));
    model->side = side;
    const cnn_shape_t *shape = cnn_shape(side);

    // 卷积后接 ReLU，采用 He 均匀初始化。单通道下，每个输出连接一个卷积窗口。
    const double conv_scale = sqrt(6.0 / (CNN_KERNEL * CNN_KERNEL));
    for (int f = 0; f < CNN_FILTERS; ++f) {
        for (int y = 0; y < CNN_KERNEL; ++y) {
            for (int x = 0; x < CNN_KERNEL; ++x)
                model->kernel[f][y][x] = random_weight(&seed, conv_scale);
        }
    }

    // 全连接层采用 Xavier 均匀初始化，按输入特征数与输出类别数共同确定范围。
    const double dense_scale = sqrt(6.0 / (shape->features + shape->classes));
    for (int c = 0; c < shape->classes; ++c) {
        for (int i = 0; i < shape->features; ++i)
            model->weight[c][i] = random_weight(&seed, dense_scale);
    }
    return 1;
}

int cnn_init(cnn_model *model, uint32_t seed) {
    return initialize(model, seed, CNN_SIDE);
}

int cnn_init_mnist(cnn_model *model, uint32_t seed) {
    return initialize(model, seed, CNN_MNIST_SIDE);
}

cnn_status_t cnn_predict_ex(const cnn_model *model, const double *pixels, size_t pixel_count,
                            double *probabilities, size_t capacity) {
    const cnn_shape_t *shape = cnn_model_shape(model);
    if (!shape || !pixels || !probabilities || pixel_count < (size_t)shape->pixels ||
        capacity < (size_t)shape->classes)
        return CNN_INVALID_ARGUMENT;

    cnn_forward_t pass;
    cnn_status_t status = cnn_forward(model, shape, pixels, &pass, NULL);
    if (status == CNN_OK)
        memcpy(probabilities, pass.probability, (size_t)shape->classes * sizeof(double));
    return status;
}

int cnn_predict(const cnn_model *model, const double *pixels, double *probabilities) {
    // 旧接口未提供容量，传入 SIZE_MAX 表示由调用方保证缓冲区足够大。
    return cnn_predict_ex(model, pixels, SIZE_MAX, probabilities, SIZE_MAX) == CNN_OK;
}
