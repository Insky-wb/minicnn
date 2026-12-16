#include "session.h"

#include <math.h>
#include <stdlib.h>

static int generate_line(double *image, int index, uint32_t *seed) {
    // 每个位置依次生成横线和竖线，标签分别为 0 和 1。
    int label = index % 2;
    int position = (index / 2) % CNN_SIDE;
    for (int i = 0; i < CNN_PIXELS; ++i) {
        *seed = *seed * 1664525u + 1013904223u;
        double noise = (double)(*seed >> 24) / 1024.0;
        int coordinate = label ? i % CNN_SIDE : i / CNN_SIDE;
        image[i] = coordinate == position ? 1.0 - noise : noise;
    }
    return label;
}

static int get_sample(const dataset *data, int index, double *image, uint32_t *seed) {
    if (!data->images)
        return generate_line(image, index, seed);
    const unsigned char *src = data->images + (size_t)index * CNN_MNIST_PIXELS;
    for (int i = 0; i < CNN_MNIST_PIXELS; ++i)
        image[i] = src[i] / 255.0;
    return data->labels[index];
}

void end_training(training_t *training) {
    cnn_workspace_destroy(training->workspace);
    free(training->labels);
    free(training->images);
    *training = (training_t){0};
}

static int matches_data(const cnn_model *model, const dataset *data) {
    return model->side == (data->images ? CNN_MNIST_SIDE : CNN_SIDE);
}

cnn_status_t begin_training(training_t *training, cnn_model *model, const dataset *data,
                            int batch) {
    if (!matches_data(model, data) || batch <= 0)
        return CNN_INVALID_ARGUMENT;
    size_t stride = (size_t)model->side * (size_t)model->side;
    if ((size_t)batch > SIZE_MAX / stride / sizeof(double))
        return CNN_INVALID_ARGUMENT;

    *training = (training_t){
        .model = model,
        .data = data,
        .batch = batch,
        .stride = stride,
        .seed = 11,
    };
    training->images = malloc((size_t)batch * stride * sizeof(double));
    training->labels = malloc((size_t)batch * sizeof(int));
    training->workspace = cnn_workspace_create();
    if (!training->images || !training->labels || !training->workspace) {
        end_training(training);
        return CNN_OUT_OF_MEMORY;
    }
    return CNN_OK;
}

// 返回的批次借用会话缓冲区，必须在准备下一批之前用完。
static cnn_batch_t prepare_batch(training_t *training, int start, int count) {
    for (int i = 0; i < count; ++i) {
        double *image = training->images + (size_t)i * training->stride;
        training->labels[i] = get_sample(training->data, start + i, image, &training->seed);
    }

    return (cnn_batch_t){
        .pixels = training->images,
        .pixel_count = (size_t)count * training->stride,
        .labels = training->labels,
        .count = (size_t)count,
    };
}

cnn_status_t train_epoch(training_t *training, int count, double rate, double *mean_loss) {
    if (count <= 0 || (training->data->images && count > training->data->count))
        return CNN_INVALID_ARGUMENT;

    double total = 0;
    for (int start = 0; start < count;) {
        int remaining = count - start;
        int size = remaining < training->batch ? remaining : training->batch;
        cnn_batch_t batch = prepare_batch(training, start, size);
        double loss;
        cnn_status_t status =
            cnn_train_batch_ex(training->model, &batch, rate, &loss, training->workspace);
        if (status != CNN_OK)
            return status;

        // loss 是批内均值。按样本数加权，避免末批样本较少时占比过高。
        total += loss * size;
        if (!isfinite(total))
            return CNN_NUMERIC_ERROR;
        start += size;
    }
    *mean_loss = total / count;
    return CNN_OK;
}

cnn_status_t classify(const cnn_model *model, const double *image, size_t capacity,
                      prediction_t *result) {
    cnn_status_t status =
        cnn_predict_ex(model, image, capacity, result->probability, CNN_MNIST_CLASSES);
    if (status != CNN_OK)
        return status;

    int classes = cnn_classes(model);
    result->best = 0;
    for (int i = 1; i < classes; ++i)
        if (result->probability[i] > result->probability[result->best])
            result->best = i;
    return CNN_OK;
}

cnn_status_t evaluate_sample(const cnn_model *model, const dataset *data, int index, uint32_t *seed,
                             int *label, prediction_t *result) {
    if (!matches_data(model, data) || index < 0 || (data->images && index >= data->count))
        return CNN_INVALID_ARGUMENT;
    double image[CNN_MNIST_PIXELS];
    *label = get_sample(data, index, image, seed);
    return classify(model, image, CNN_MNIST_PIXELS, result);
}
