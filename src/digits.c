#include "digits.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int x0;
    int y0;
    int x1;
    int y1;
    size_t area;
} digit_box_t;

static int otsu_threshold(const unsigned char *gray, int width, int height, int invert) {
    size_t histogram[256] = {0};
    size_t total = (size_t)width * (size_t)height;
    for (size_t i = 0; i < total; ++i) {
        int value = invert ? 255 - gray[i] : gray[i];
        histogram[value]++;
    }

    double sum = 0.0;
    for (int i = 0; i < 256; ++i)
        sum += (double)i * (double)histogram[i];

    double sum_background = 0.0;
    size_t background = 0;
    double best = -1.0;
    int threshold = 0;
    for (int value = 0; value < 256; ++value) {
        background += histogram[value];
        if (background == 0)
            continue;
        size_t foreground = total - background;
        if (foreground == 0)
            break;
        sum_background += (double)value * (double)histogram[value];
        double mean_background = sum_background / (double)background;
        double mean_foreground = (sum - sum_background) / (double)foreground;
        double difference = mean_background - mean_foreground;
        double variance = (double)background * (double)foreground * difference * difference;
        if (variance > best) {
            best = variance;
            threshold = value;
        }
    }
    return threshold;
}

// invert < 0 表示自动判断：按亮度阈值划分后，数量多的一类视为背景。
static int resolve_invert(const unsigned char *gray, int width, int height, int invert) {
    if (invert >= 0)
        return invert;
    int threshold = otsu_threshold(gray, width, height, 0);
    size_t total = (size_t)width * (size_t)height;
    size_t bright = 0;
    for (size_t i = 0; i < total; ++i) {
        if (gray[i] > threshold)
            bright++;
    }
    return bright > total - bright ? 1 : 0;
}

static int push_box(digit_box_t **boxes, int *count, int *capacity, const digit_box_t *box) {
    if (*count == *capacity) {
        int next = *capacity ? *capacity * 2 : 16;
        digit_box_t *grown = realloc(*boxes, (size_t)next * sizeof *grown);
        if (!grown)
            return 0;
        *boxes = grown;
        *capacity = next;
    }
    (*boxes)[(*count)++] = *box;
    return 1;
}

static int box_width(const digit_box_t *box) {
    return box->x1 - box->x0 + 1;
}

static int box_height(const digit_box_t *box) {
    return box->y1 - box->y0 + 1;
}

// 只合并上下分离且水平重叠较多的碎块，避免把相邻数字错误合并。
static int should_merge(const digit_box_t *a, const digit_box_t *b) {
    int left = a->x0 > b->x0 ? a->x0 : b->x0;
    int right = a->x1 < b->x1 ? a->x1 : b->x1;
    int overlap_x = right - left + 1;
    if (overlap_x <= 0)
        return 0;
    int width_a = box_width(a);
    int width_b = box_width(b);
    int min_width = width_a < width_b ? width_a : width_b;
    if (overlap_x * 2 < min_width)
        return 0;

    int top = a->y0 > b->y0 ? a->y0 : b->y0;
    int bottom = a->y1 < b->y1 ? a->y1 : b->y1;
    int gap_y = top - bottom - 1;
    if (gap_y < 0)
        return 0;
    int height_a = box_height(a);
    int height_b = box_height(b);
    int max_height = height_a > height_b ? height_a : height_b;
    int limit = max_height / 4;
    if (limit < 2)
        limit = 2;
    return gap_y <= limit;
}

static void merge_boxes(digit_box_t *boxes, int *count) {
    int merged = 1;
    while (merged && *count > 1) {
        merged = 0;
        for (int i = 0; i < *count && !merged; ++i) {
            for (int j = i + 1; j < *count; ++j) {
                if (!should_merge(&boxes[i], &boxes[j]))
                    continue;
                if (boxes[j].x0 < boxes[i].x0)
                    boxes[i].x0 = boxes[j].x0;
                if (boxes[j].y0 < boxes[i].y0)
                    boxes[i].y0 = boxes[j].y0;
                if (boxes[j].x1 > boxes[i].x1)
                    boxes[i].x1 = boxes[j].x1;
                if (boxes[j].y1 > boxes[i].y1)
                    boxes[i].y1 = boxes[j].y1;
                boxes[i].area += boxes[j].area;
                boxes[j] = boxes[--(*count)];
                merged = 1;
                break;
            }
        }
    }
}

static int compare_boxes(const void *left, const void *right) {
    const digit_box_t *a = left;
    const digit_box_t *b = right;
    if (a->x0 != b->x0)
        return (a->x0 > b->x0) - (a->x0 < b->x0);
    return (a->y0 > b->y0) - (a->y0 < b->y0);
}

// 按 MNIST 习惯把数字缩放到可用区域，并按像素重心居中，背景留零。
// 仅按外框居中会让上重下轻的数字（如 7）偏离训练样本的重心分布。
static double cell_value(const unsigned char *mask, int width, const digit_box_t *box, int dx,
                         int dy, int new_w, int new_h) {
    int box_w = box_width(box);
    int box_h = box_height(box);
    int sx0 = (dx * box_w) / new_w;
    int sx1 = ((dx + 1) * box_w + new_w - 1) / new_w;
    int sy0 = (dy * box_h) / new_h;
    int sy1 = ((dy + 1) * box_h + new_h - 1) / new_h;
    if (sx1 <= sx0)
        sx1 = sx0 + 1;
    if (sy1 <= sy0)
        sy1 = sy0 + 1;
    if (sx1 > box_w)
        sx1 = box_w;
    if (sy1 > box_h)
        sy1 = box_h;

    double sum = 0.0;
    int count = 0;
    for (int sy = sy0; sy < sy1; ++sy) {
        const unsigned char *row = mask + (size_t)(box->y0 + sy) * (size_t)width;
        for (int sx = sx0; sx < sx1; ++sx) {
            if (row[box->x0 + sx] != 0)
                sum += 1.0;
            count++;
        }
    }
    return sum / (double)count;
}

static void place_digit(const unsigned char *mask, int width, const digit_box_t *box, int side,
                        double *pixels) {
    int box_w = box_width(box);
    int box_h = box_height(box);
    int margin = side / 7;
    int usable = side - 2 * margin;
    if (usable < 1)
        usable = 1;
    int longest = box_w > box_h ? box_w : box_h;
    int new_w = (box_w * usable + longest / 2) / longest;
    int new_h = (box_h * usable + longest / 2) / longest;
    if (new_w < 1)
        new_w = 1;
    if (new_h < 1)
        new_h = 1;
    if (new_w > usable)
        new_w = usable;
    if (new_h > usable)
        new_h = usable;
    memset(pixels, 0, (size_t)side * (size_t)side * sizeof *pixels);

    // 缩放后的数字重心应落在画布中心，与 MNIST 的预处理方式一致。
    double weight = 0.0;
    double center_x = 0.0;
    double center_y = 0.0;
    for (int dy = 0; dy < new_h; ++dy) {
        for (int dx = 0; dx < new_w; ++dx) {
            double value = cell_value(mask, width, box, dx, dy, new_w, new_h);
            weight += value;
            center_x += dx * value;
            center_y += dy * value;
        }
    }

    int offset_x = (side - new_w) / 2;
    int offset_y = (side - new_h) / 2;
    if (weight > 0.0) {
        double middle = (double)(side - 1) / 2.0;
        offset_x = (int)lround(middle - center_x / weight);
        offset_y = (int)lround(middle - center_y / weight);
    }
    if (offset_x < 0)
        offset_x = 0;
    if (offset_y < 0)
        offset_y = 0;
    if (offset_x > side - new_w)
        offset_x = side - new_w;
    if (offset_y > side - new_h)
        offset_y = side - new_h;

    for (int dy = 0; dy < new_h; ++dy) {
        for (int dx = 0; dx < new_w; ++dx) {
            double value = cell_value(mask, width, box, dx, dy, new_w, new_h);
            pixels[(offset_y + dy) * side + offset_x + dx] = value;
        }
    }
}

cnn_status_t extract_digits(const gray_image *image, int invert, int side, digit_set_t *digits) {
    if (!image || !image->gray || !digits || image->width == 0 || image->height == 0 ||
        image->width > 4096 || image->height > 4096 || side <= 0)
        return CNN_INVALID_ARGUMENT;

    *digits = (digit_set_t){0};
    digits->side = side;
    int width = (int)image->width;
    int height = (int)image->height;
    size_t total = (size_t)width * (size_t)height;

    int flipped = resolve_invert(image->gray, width, height, invert);
    int threshold = otsu_threshold(image->gray, width, height, flipped);
    unsigned char *mask = malloc(total);
    if (!mask)
        return CNN_OUT_OF_MEMORY;
    size_t foreground = 0;
    for (size_t i = 0; i < total; ++i) {
        int value = flipped ? 255 - image->gray[i] : image->gray[i];
        if (value > threshold) {
            mask[i] = 1;
            foreground++;
        } else {
            mask[i] = 0;
        }
    }
    if (foreground == 0 || foreground * 10 > total * 9) {
        free(mask);
        return CNN_OK;
    }
    if (foreground > SIZE_MAX / sizeof(int)) {
        free(mask);
        return CNN_OUT_OF_MEMORY;
    }
    int *queue = malloc(foreground * sizeof(int));
    if (!queue) {
        free(mask);
        return CNN_OUT_OF_MEMORY;
    }

    digit_box_t *boxes = NULL;
    int box_count = 0;
    int box_capacity = 0;
    cnn_status_t status = CNN_OK;
    for (int y = 0; y < height && status == CNN_OK; ++y) {
        for (int x = 0; x < width; ++x) {
            int start = y * width + x;
            if (start < 0 || (size_t)start >= total)
                continue;
            if (mask[start] != 1)
                continue;
            size_t head = 0;
            size_t tail = 0;
            mask[start] = 2;
            if (tail < foreground)
                queue[tail++] = start;
            int x0 = x;
            int x1 = x;
            int y0 = y;
            int y1 = y;
            size_t area = 0;
            while (head < tail) {
                int current = queue[head++];
                int current_y = current / width;
                int current_x = current - current_y * width;
                if (current_x < x0)
                    x0 = current_x;
                if (current_x > x1)
                    x1 = current_x;
                if (current_y < y0)
                    y0 = current_y;
                if (current_y > y1)
                    y1 = current_y;
                area++;
                for (int dy = -1; dy <= 1; ++dy) {
                    int next_y = current_y + dy;
                    if (next_y < 0 || next_y >= height)
                        continue;
                    for (int dx = -1; dx <= 1; ++dx) {
                        int next_x = current_x + dx;
                        if (next_x < 0 || next_x >= width)
                            continue;
                        int next = next_y * width + next_x;
                        if (next < 0 || (size_t)next >= total)
                            continue;
                        if (mask[next] == 1) {
                            if (tail >= foreground)
                                continue;
                            mask[next] = 2;
                            queue[tail++] = next;
                        }
                    }
                }
            }
            if (area < 4)
                continue;
            digit_box_t box = {x0, y0, x1, y1, area};
            if (!push_box(&boxes, &box_count, &box_capacity, &box)) {
                status = CNN_OUT_OF_MEMORY;
                break;
            }
        }
    }
    free(queue);
    if (status != CNN_OK) {
        free(boxes);
        free(mask);
        return status;
    }

    // 占据绝大部分画面的前景通常是误判的背景或大面积深色物体。
    int kept = 0;
    for (int i = 0; i < box_count; ++i) {
        if (boxes[i].area * 10 > total * 8)
            continue;
        boxes[kept++] = boxes[i];
    }
    box_count = kept;
    if (box_count == 0) {
        free(boxes);
        free(mask);
        return CNN_OK;
    }

    merge_boxes(boxes, &box_count);

    // 28×28 模型用于手写数字：先排除细长的笔、横线等干扰物，再按与最大数字的
    // 高度和面积比例去除噪点；8×8 线条模型保留原有行为。
    int digits_mode = side >= CNN_MNIST_SIDE;
    if (digits_mode) {
        kept = 0;
        for (int i = 0; i < box_count; ++i) {
            int box_w = box_width(&boxes[i]);
            int box_h = box_height(&boxes[i]);
            if (box_w > box_h * 2 || box_h > box_w * 8)
                continue;
            boxes[kept++] = boxes[i];
        }
        box_count = kept;
    }

    size_t max_area = 0;
    int max_height = 0;
    for (int i = 0; i < box_count; ++i) {
        if (boxes[i].area > max_area)
            max_area = boxes[i].area;
        int box_h = box_height(&boxes[i]);
        if (box_h > max_height)
            max_height = box_h;
    }
    if (box_count > 0 && max_area > 0) {
        int min_height = max_height / 3;
        if (min_height < 2)
            min_height = 2;
        size_t min_area = max_area / 64;
        if (min_area < 4)
            min_area = 4;
        if (digits_mode)
            min_area = max_area / 16;
        kept = 0;
        for (int i = 0; i < box_count; ++i) {
            if (boxes[i].area >= min_area && (!digits_mode || box_height(&boxes[i]) >= min_height))
                boxes[kept++] = boxes[i];
        }
        box_count = kept;
    }
    if (box_count == 0) {
        free(boxes);
        free(mask);
        return CNN_OK;
    }

    qsort(boxes, (size_t)box_count, sizeof *boxes, compare_boxes);

    size_t stride = (size_t)side * (size_t)side;
    if ((size_t)box_count > SIZE_MAX / stride / sizeof(double)) {
        free(boxes);
        free(mask);
        return CNN_OUT_OF_MEMORY;
    }
    double *samples = malloc((size_t)box_count * stride * sizeof(double));
    if (!samples) {
        free(boxes);
        free(mask);
        return CNN_OUT_OF_MEMORY;
    }
    for (int i = 0; i < box_count; ++i)
        place_digit(mask, width, &boxes[i], side, samples + (size_t)i * stride);

    digits->count = box_count;
    digits->pixels = samples;
    free(boxes);
    free(mask);
    return CNN_OK;
}

void release_digits(digit_set_t *digits) {
    if (!digits)
        return;
    free(digits->pixels);
    *digits = (digit_set_t){0};
}
