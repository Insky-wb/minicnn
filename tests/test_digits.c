#include "digits.h"

#include <string.h>
#include <unity.h>

void setUp(void) {}
void tearDown(void) {}

static void fill_image(gray_image *image, unsigned char value) {
    memset(image->gray, value, (size_t)image->width * (size_t)image->height);
}

static void draw_rect(gray_image *image, int x0, int y0, int x1, int y1, unsigned char value) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            image->gray[(size_t)y * image->width + (size_t)x] = value;
}

static void add_four_rectangles(gray_image *image, unsigned char ink) {
    draw_rect(image, 20, 40, 39, 69, ink);
    draw_rect(image, 60, 42, 79, 73, ink);
    draw_rect(image, 100, 38, 117, 70, ink);
    draw_rect(image, 140, 41, 157, 68, ink);
}

static void auto_detects_digits_and_ignores_clutter(void) {
    unsigned char pixels[200 * 100];
    gray_image image = {200, 100, pixels};
    fill_image(&image, 255);
    // 模拟横放的笔和页面上的小噪点，均不应被当作数字。
    draw_rect(&image, 10, 5, 190, 20, 0);
    draw_rect(&image, 30, 85, 31, 86, 0);
    draw_rect(&image, 120, 88, 121, 89, 0);
    add_four_rectangles(&image, 0);

    digit_set_t digits = {0};
    TEST_ASSERT_EQUAL_INT(CNN_OK, extract_digits(&image, -1, CNN_MNIST_SIDE, &digits));
    TEST_ASSERT_EQUAL_INT(4, digits.count);
    TEST_ASSERT_EQUAL_INT(CNN_MNIST_SIDE, digits.side);
    for (int i = 0; i < digits.count; ++i) {
        double sum = 0.0;
        const double *sample = digits.pixels + (size_t)i * CNN_MNIST_PIXELS;
        for (int p = 0; p < CNN_MNIST_PIXELS; ++p)
            sum += sample[p];
        TEST_ASSERT_TRUE(sum > 0.0);
    }
    release_digits(&digits);
    TEST_ASSERT_NULL(digits.pixels);
    TEST_ASSERT_EQUAL_INT(0, digits.count);
}

static void dark_background_detected_automatically(void) {
    unsigned char pixels[200 * 100];
    gray_image image = {200, 100, pixels};
    fill_image(&image, 0);
    add_four_rectangles(&image, 255);

    digit_set_t digits = {0};
    TEST_ASSERT_EQUAL_INT(CNN_OK, extract_digits(&image, -1, CNN_MNIST_SIDE, &digits));
    TEST_ASSERT_EQUAL_INT(4, digits.count);
    release_digits(&digits);
}

static void blank_images_have_no_digits(void) {
    unsigned char white_pixels[64 * 64];
    unsigned char black_pixels[64 * 64];
    gray_image white = {64, 64, white_pixels};
    gray_image black = {64, 64, black_pixels};
    fill_image(&white, 255);
    fill_image(&black, 0);
    digit_set_t digits = {0};
    TEST_ASSERT_EQUAL_INT(CNN_OK, extract_digits(&white, -1, CNN_MNIST_SIDE, &digits));
    TEST_ASSERT_EQUAL_INT(0, digits.count);
    TEST_ASSERT_EQUAL_INT(CNN_OK, extract_digits(&black, -1, CNN_MNIST_SIDE, &digits));
    TEST_ASSERT_EQUAL_INT(0, digits.count);
    release_digits(&digits);
}

static void vertical_fragments_merge_into_one_digit(void) {
    unsigned char pixels[100 * 100];
    gray_image image = {100, 100, pixels};
    fill_image(&image, 255);
    draw_rect(&image, 40, 20, 59, 39, 0);
    draw_rect(&image, 40, 44, 59, 63, 0);

    digit_set_t digits = {0};
    TEST_ASSERT_EQUAL_INT(CNN_OK, extract_digits(&image, -1, CNN_MNIST_SIDE, &digits));
    TEST_ASSERT_EQUAL_INT(1, digits.count);
    release_digits(&digits);
}

static void places_digit_by_center_of_mass(void) {
    unsigned char pixels[28 * 28];
    gray_image image = {28, 28, pixels};
    fill_image(&image, 255);
    // 上横重、竖画轻的 7 形，外框已居中但像素重心偏上。
    draw_rect(&image, 6, 4, 21, 6, 0);
    draw_rect(&image, 16, 7, 18, 23, 0);

    digit_set_t digits = {0};
    TEST_ASSERT_EQUAL_INT(CNN_OK, extract_digits(&image, -1, CNN_MNIST_SIDE, &digits));
    TEST_ASSERT_EQUAL_INT(1, digits.count);
    const double *sample = digits.pixels;
    double weight = 0.0;
    double center_y = 0.0;
    for (int y = 0; y < CNN_MNIST_SIDE; ++y) {
        for (int x = 0; x < CNN_MNIST_SIDE; ++x) {
            double value = sample[y * CNN_MNIST_SIDE + x];
            weight += value;
            center_y += y * value;
        }
    }
    TEST_ASSERT_TRUE(weight > 0.0);
    double middle_y = center_y / weight;
    TEST_ASSERT_TRUE(middle_y > 12.0 && middle_y < 15.0);
    release_digits(&digits);
}

static void rejects_invalid_arguments(void) {
    unsigned char pixels[4 * 4];
    gray_image image = {4, 4, pixels};
    fill_image(&image, 0);
    digit_set_t digits = {0};
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT, extract_digits(NULL, -1, 28, &digits));
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT, extract_digits(&image, -1, 28, NULL));
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT, extract_digits(&image, -1, 0, &digits));
    gray_image empty = {0, 4, pixels};
    TEST_ASSERT_EQUAL_INT(CNN_INVALID_ARGUMENT, extract_digits(&empty, -1, 28, &digits));
    release_digits(NULL);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(auto_detects_digits_and_ignores_clutter);
    RUN_TEST(dark_background_detected_automatically);
    RUN_TEST(blank_images_have_no_digits);
    RUN_TEST(vertical_fragments_merge_into_one_digit);
    RUN_TEST(places_digit_by_center_of_mass);
    RUN_TEST(rejects_invalid_arguments);
    return UNITY_END();
}
