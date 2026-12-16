#include "forward.h"

#include <math.h>

_Static_assert(CNN_MNIST_PIXELS <= UINT16_MAX, "pool index too small");

// 按互相关计算，不翻转卷积核。窗口借用原图，相邻两行仍相隔整幅图的宽度。
static double convolve(const cnn_model *model, const double *window, int filter) {
    double value = model->bias[filter];
    for (int y = 0; y < CNN_KERNEL; ++y) {
        for (int x = 0; x < CNN_KERNEL; ++x)
            value += window[y * model->side + x] * model->kernel[filter][y][x];
    }
    return value;
}

// max(ReLU(x)) = max(0, max(x))，因此可以在池化时直接完成激活。
// 只在严格大于时更新位置，让并列的正最大值中只有第一个接收梯度。
static double pool_window(const cnn_model *model, const double *pixels, int filter, int base,
                          uint16_t *origin) {
    double best = 0;
    int winner = base;

    for (int y = 0; y < CNN_POOL; ++y) {
        for (int x = 0; x < CNN_POOL; ++x) {
            int start = base + y * model->side + x;
            double value = convolve(model, pixels + start, filter);
            // 先检查再比较，否则负溢出和 NaN 都可能被最大值运算掩盖。
            if (!isfinite(value))
                return value;
            if (value > best) {
                best = value;
                winner = start;
            }
        }
    }

    if (origin)
        *origin = (uint16_t)winner;
    return best;
}

static cnn_status_t extract_features(const cnn_model *model, const cnn_shape_t *shape,
                                     const double *pixels, double *features, cnn_trace_t *trace) {
    // 遍历顺序决定全连接权重的列顺序，须与已保存的模型一致。
    int index = 0;
    for (int filter = 0; filter < CNN_FILTERS; ++filter) {
        for (int row = 0; row < shape->pool_side; ++row) {
            for (int col = 0; col < shape->pool_side; ++col) {
                int base = CNN_POOL * (row * shape->side + col);
                uint16_t *origin = trace ? &trace->origin[index] : NULL;
                double value = pool_window(model, pixels, filter, base, origin);
                if (!isfinite(value))
                    return CNN_NUMERIC_ERROR;
                features[index++] = value;
            }
        }
    }
    return CNN_OK;
}

static cnn_status_t dense(const cnn_model *model, const cnn_shape_t *shape, const double *features,
                          double *scores) {
    for (int c = 0; c < shape->classes; ++c) {
        double score = model->output_bias[c];
        for (int i = 0; i < shape->features; ++i)
            score += model->weight[c][i] * features[i];
        if (!isfinite(score))
            return CNN_NUMERIC_ERROR;
        scores[c] = score;
    }
    return CNN_OK;
}

// 所有得分减去同一最大值，概率不变，最大的指数项恰好为 1。
static cnn_status_t softmax(double *scores, int classes, cnn_trace_t *trace) {
    double peak = scores[0];
    for (int c = 1; c < classes; ++c)
        peak = fmax(peak, scores[c]);

    // 先保留目标类的平移得分。即使概率下溢为零，也无需对零取对数。
    double target = trace ? scores[trace->label] - peak : 0;
    double sum = 0;
    for (int c = 0; c < classes; ++c) {
        scores[c] = exp(scores[c] - peak);
        sum += scores[c];
    }
    for (int c = 0; c < classes; ++c)
        scores[c] /= sum;

    if (!trace)
        return CNN_OK;

    trace->loss = log(sum) - target;
    return isfinite(trace->loss) ? CNN_OK : CNN_NUMERIC_ERROR;
}

cnn_status_t cnn_forward(const cnn_model *model, const cnn_shape_t *shape, const double *pixels,
                         cnn_forward_t *pass, cnn_trace_t *trace) {
    // 对整个区间判断取反，NaN 也会被拒绝。
    for (int i = 0; i < shape->pixels; ++i) {
        if (!(pixels[i] >= 0 && pixels[i] <= 1))
            return CNN_INVALID_ARGUMENT;
    }

    cnn_status_t status = extract_features(model, shape, pixels, pass->feature, trace);
    if (status != CNN_OK)
        return status;

    status = dense(model, shape, pass->feature, pass->probability);
    if (status != CNN_OK)
        return status;

    return softmax(pass->probability, shape->classes, trace);
}
