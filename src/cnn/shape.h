#ifndef CNN_SHAPE_H
#define CNN_SHAPE_H

#include <cnn/cnn.h>

// 数组按最大容量预留，形状决定本次计算的有效范围。
// pool_side 是单个通道的池化边长，features 则覆盖所有通道。
typedef struct {
    int side;
    int pixels;
    int pool_side;
    int features;
    int classes;
} cnn_shape_t;

static inline const cnn_shape_t *cnn_shape(int side) {
    static const cnn_shape_t lines = {CNN_SIDE, CNN_PIXELS, CNN_POOL_SIDE, CNN_FEATURES,
                                      CNN_CLASSES};
    static const cnn_shape_t digits = {CNN_MNIST_SIDE, CNN_MNIST_PIXELS, CNN_MNIST_POOL_SIDE,
                                       CNN_MNIST_FEATURES, CNN_MNIST_CLASSES};

    if (side == CNN_SIDE)
        return &lines;
    return side == CNN_MNIST_SIDE ? &digits : NULL;
}

static inline const cnn_shape_t *cnn_model_shape(const cnn_model *model) {
    return model ? cnn_shape(model->side) : NULL;
}

#endif
