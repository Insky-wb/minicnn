#ifndef CNN_FORWARD_H
#define CNN_FORWARD_H

#include "shape.h"

// 单张图的前向结果。全连接得分与最终概率共用同一块存储。
typedef struct {
    double feature[CNN_MNIST_FEATURES];
    double probability[CNN_MNIST_CLASSES];
} cnn_forward_t;

// 当 feature[i] 为正时，origin[i] 是对应卷积窗口左上角在原图中的下标。
// 激活为零时不回传梯度，反向传播也不读取该位置。
typedef struct {
    uint16_t origin[CNN_MNIST_FEATURES];
    int label;
    double loss;
} cnn_trace_t;

// 推理时将 trace 置为 NULL。训练时调用方先校验并填写 label，成功后可读取 loss。
cnn_status_t cnn_forward(const cnn_model *model, const cnn_shape_t *shape, const double *pixels,
                         cnn_forward_t *pass, cnn_trace_t *trace);

#endif
