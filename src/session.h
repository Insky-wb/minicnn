#ifndef CNN_SESSION_H
#define CNN_SESSION_H

#include "data.h"

// 会话仅拥有训练工作区和批次缓冲，借用已初始化的模型和只读数据集。
typedef struct {
    cnn_model *model;
    const dataset *data;
    cnn_workspace_t *workspace;
    double *images;
    int *labels;
    size_t stride; // 批内相邻两张图的起点间隔，以 double 元素计。
    int batch;
    uint32_t seed; // 合成噪声的随机状态，跨轮次延续，与权重初始化种子相互独立。
} training_t;

typedef struct {
    double probability[CNN_MNIST_CLASSES];
    int best;
} prediction_t;

cnn_status_t begin_training(training_t *training, cnn_model *model, const dataset *data, int batch);
void end_training(training_t *training);

// 每批独立更新模型。中途失败时保留此前已完成的更新，不写入本轮平均损失。
cnn_status_t train_epoch(training_t *training, int count, double rate, double *mean_loss);
cnn_status_t classify(const cnn_model *model, const double *image, size_t capacity,
                      prediction_t *result);
cnn_status_t evaluate_sample(const cnn_model *model, const dataset *data, int index, uint32_t *seed,
                             int *label, prediction_t *result);

#endif
