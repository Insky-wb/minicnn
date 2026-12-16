#include "forward.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

// 梯度与参数使用相同下标，每行只处理当前网络的有效特征。
typedef struct {
    double kernel[CNN_FILTERS][CNN_KERNEL][CNN_KERNEL];
    double bias[CNN_FILTERS];
    double output_bias[CNN_MNIST_CLASSES];
    double weight[CNN_MNIST_CLASSES][CNN_MNIST_FEATURES];
} gradients_t;

// 批内只累计梯度，其余缓冲区逐样本复用。增加样本数不会扩大工作区。
struct cnn_workspace {
    gradients_t gradient;
    cnn_forward_t pass;
    cnn_trace_t trace;
    double delta[CNN_MNIST_FEATURES];
};

cnn_workspace_t *cnn_workspace_create(void) {
    return malloc(sizeof(cnn_workspace_t));
}

void cnn_workspace_destroy(cnn_workspace_t *workspace) {
    free(workspace);
}

static void clear_gradients(gradients_t *gradient, const cnn_shape_t *shape) {
    memset(gradient->kernel, 0, sizeof gradient->kernel);
    memset(gradient->bias, 0, sizeof gradient->bias);
    memset(gradient->output_bias, 0, sizeof gradient->output_bias);
    for (int c = 0; c < shape->classes; ++c)
        memset(gradient->weight[c], 0, (size_t)shape->features * sizeof(double));
}

static void backward_dense(const cnn_model *model, const cnn_shape_t *shape,
                           cnn_workspace_t *work) {
    gradients_t *gradient = &work->gradient;
    memset(work->delta, 0, (size_t)shape->features * sizeof(double));

    // 设 h 为池化特征，e = p - one_hot(label) 为交叉熵对得分的梯度。
    // 当前样本向前一层回传 Wᵀe，同时向本批权重梯度累加 e hᵀ。
    for (int c = 0; c < shape->classes; ++c) {
        double error = work->pass.probability[c] - (c == work->trace.label);
        gradient->output_bias[c] += error;
        for (int i = 0; i < shape->features; ++i) {
            work->delta[i] += model->weight[c][i] * error;
            gradient->weight[c][i] += error * work->pass.feature[i];
        }
    }
}

static void backward_conv(const cnn_shape_t *shape, const double *pixels, cnn_workspace_t *work) {
    gradients_t *gradient = &work->gradient;
    int area = shape->pool_side * shape->pool_side;

    for (int i = 0; i < shape->features; ++i) {
        // 约定 ReLU 在零点的导数为零，只有正激活需要找回对应的输入窗口。
        if (work->pass.feature[i] == 0)
            continue;

        int filter = i / area;
        const double *window = pixels + work->trace.origin[i];
        double delta = work->delta[i];

        // 同一通道的所有空间位置共享卷积核和偏置，贡献须累加到同一组参数。
        gradient->bias[filter] += delta;
        for (int y = 0; y < CNN_KERNEL; ++y) {
            for (int x = 0; x < CNN_KERNEL; ++x)
                gradient->kernel[filter][y][x] += delta * window[y * shape->side + x];
        }
    }
}

static int prepare_update(double *gradient, const double *params, int count, double step) {
    for (int i = 0; i < count; ++i) {
        gradient[i] = params[i] - step * gradient[i];
        if (!isfinite(gradient[i]))
            return 0;
    }
    return 1;
}

static cnn_status_t apply_sgd(cnn_model *model, gradients_t *next, const cnn_shape_t *shape,
                              double step) {
    // 梯度累加完毕后，复用其存储计算候选参数。
    // 所有候选值都通过检查后再写回，避免某一层溢出时模型只更新了一部分。
    if (!prepare_update(next->bias, model->bias, CNN_FILTERS, step) ||
        !prepare_update(next->output_bias, model->output_bias, shape->classes, step))
        return CNN_NUMERIC_ERROR;

    for (int f = 0; f < CNN_FILTERS; ++f) {
        for (int y = 0; y < CNN_KERNEL; ++y) {
            if (!prepare_update(next->kernel[f][y], model->kernel[f][y], CNN_KERNEL, step))
                return CNN_NUMERIC_ERROR;
        }
    }
    for (int c = 0; c < shape->classes; ++c) {
        if (!prepare_update(next->weight[c], model->weight[c], shape->features, step))
            return CNN_NUMERIC_ERROR;
    }

    memcpy(model->kernel, next->kernel, sizeof model->kernel);
    memcpy(model->bias, next->bias, sizeof model->bias);
    memcpy(model->output_bias, next->output_bias, (size_t)shape->classes * sizeof(double));
    for (int c = 0; c < shape->classes; ++c)
        memcpy(model->weight[c], next->weight[c], (size_t)shape->features * sizeof(double));
    return CNN_OK;
}

static cnn_status_t train_batch(cnn_model *model, const cnn_shape_t *shape,
                                const cnn_batch_t *batch, double rate, double *loss,
                                cnn_workspace_t *work) {
    // 梯度按样本求和。将学习率除以样本数，省去对每个参数的梯度单独求平均。
    double step = rate / (double)batch->count;
    if (step == 0)
        return CNN_NUMERIC_ERROR;

    clear_gradients(&work->gradient, shape);
    double total = 0;
    for (size_t i = 0; i < batch->count; ++i) {
        const double *pixels = batch->pixels + i * (size_t)shape->pixels;
        work->trace.label = batch->labels[i];
        if (work->trace.label < 0 || work->trace.label >= shape->classes)
            return CNN_INVALID_ARGUMENT;

        cnn_status_t status = cnn_forward(model, shape, pixels, &work->pass, &work->trace);
        if (status != CNN_OK)
            return status;
        total += work->trace.loss;
        if (!isfinite(total))
            return CNN_NUMERIC_ERROR;

        backward_dense(model, shape, work);
        backward_conv(shape, pixels, work);
    }

    cnn_status_t status = apply_sgd(model, &work->gradient, shape, step);
    if (status == CNN_OK)
        *loss = total / (double)batch->count;
    return status;
}

cnn_status_t cnn_train_batch_ex(cnn_model *model, const cnn_batch_t *batch, double rate,
                                double *loss, cnn_workspace_t *workspace) {
    const cnn_shape_t *shape = cnn_model_shape(model);
    if (!shape || !batch || !batch->pixels || !batch->labels || !batch->count || !loss ||
        !(rate > 0 && rate <= 1))
        return CNN_INVALID_ARGUMENT;

    // 用除法检查总字节数和可读像素数，避免先计算 count × stride 时溢出。
    size_t stride = (size_t)shape->pixels;
    if (batch->count > SIZE_MAX / sizeof(double) / stride ||
        batch->count > batch->pixel_count / stride)
        return CNN_INVALID_ARGUMENT;

    if (workspace)
        return train_batch(model, shape, batch, rate, loss, workspace);

    cnn_workspace_t *temporary = cnn_workspace_create();
    if (!temporary)
        return CNN_OUT_OF_MEMORY;

    cnn_status_t status = train_batch(model, shape, batch, rate, loss, temporary);
    cnn_workspace_destroy(temporary);
    return status;
}

int cnn_train_batch(cnn_model *model, const double *pixels, const int *labels, size_t count,
                    double rate, double *loss) {
    // 旧接口没有容量参数，只能由调用方保证长度。扩展接口仍检查总字节数溢出。
    const cnn_batch_t batch = {pixels, SIZE_MAX, labels, count};
    return cnn_train_batch_ex(model, &batch, rate, loss, NULL) == CNN_OK;
}

int cnn_train(cnn_model *model, const double *pixels, int label, double rate, double *loss) {
    return cnn_train_batch(model, pixels, &label, 1, rate, loss);
}
