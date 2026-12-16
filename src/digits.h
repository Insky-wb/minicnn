#ifndef CNN_DIGITS_H
#define CNN_DIGITS_H

#include "data.h"

// 分割并归一化后的数字样本，第 i 张图位于 pixels + i * side * side。
typedef struct {
    int count;
    int side;
    double *pixels;
} digit_set_t;

// 对整幅灰度图做阈值、连通域分割和 MNIST 风格缩放。未找到数字时 count 为 0。
cnn_status_t extract_digits(const gray_image *image, int invert, int side, digit_set_t *digits);
void release_digits(digit_set_t *digits);

#endif
