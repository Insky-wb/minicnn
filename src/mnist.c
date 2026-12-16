#include "data.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

enum { MAX_SAMPLES = 60000 };
// IDX 魔数的低两字节分别表示元素类型和维数。图像为三维字节数组，标签为一维。
typedef enum { IDX_IMAGES = 2051, IDX_LABELS = 2049 } idx_type_t;

static uint32_t big_endian(const unsigned char *b) {
    return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
}

static cnn_status_t read_exact(gzFile file, unsigned char *buffer, unsigned length) {
    if (gzread(file, buffer, length) == (int)length)
        return CNN_OK;
    int error = Z_OK;
    gzerror(file, &error);
    if (error == Z_MEM_ERROR)
        return CNN_OUT_OF_MEMORY;
    return error == Z_ERRNO ? CNN_IO_ERROR : CNN_INVALID_FORMAT;
}

static cnn_status_t decode_idx(gzFile file, idx_type_t type, unsigned char **output, int *count) {
    // 两类文件都以大端序的魔数和样本数开头，图像文件还包含行数与列数。
    unsigned char header[16];
    cnn_status_t status = read_exact(file, header, type == IDX_IMAGES ? 16u : 8u);
    if (status != CNN_OK)
        return status;

    uint32_t rows = big_endian(header + 4);
    if (!rows || rows > MAX_SAMPLES || big_endian(header) != (uint32_t)type)
        return CNN_INVALID_FORMAT;
    if (type == IDX_IMAGES &&
        (big_endian(header + 8) != CNN_MNIST_SIDE || big_endian(header + 12) != CNN_MNIST_SIDE))
        return CNN_INVALID_FORMAT;

    unsigned bytes = rows * (type == IDX_IMAGES ? CNN_MNIST_PIXELS : 1u);
    unsigned char *data = malloc(bytes);
    if (!data)
        return CNN_OUT_OF_MEMORY;
    status = read_exact(file, data, bytes);
    // 读满预期长度后再读一次，既能发现多余字节，也让 zlib 有机会校验流尾。
    if (status == CNN_OK) {
        int extra = gzgetc(file);
        int error = Z_OK;
        gzerror(file, &error);
        if (extra != -1 || !gzeof(file) || error != Z_OK)
            status = error == Z_ERRNO ? CNN_IO_ERROR : CNN_INVALID_FORMAT;
    }
    if (status != CNN_OK) {
        free(data);
        return status;
    }
    *output = data;
    *count = (int)rows;
    return CNN_OK;
}

static cnn_status_t read_file(const char *dir, const char *split, idx_type_t type,
                              unsigned char **output, int *count) {
    char path[4096];
    int n = snprintf(path, sizeof path, "%s/%s-%s", dir, split,
                     type == IDX_IMAGES ? "images-idx3-ubyte" : "labels-idx1-ubyte");
    if (n < 0 || (size_t)n + sizeof ".gz" > sizeof path)
        return CNN_INVALID_ARGUMENT;

    // 只有原始文件不存在时才尝试压缩文件，避免权限错误导致数据源意外切换。
    gzFile file = gzopen(path, "rb");
    if (!file && errno == ENOENT) {
        memcpy(path + n, ".gz", sizeof ".gz");
        file = gzopen(path, "rb");
    }
    if (!file)
        return CNN_IO_ERROR;

    cnn_status_t status = decode_idx(file, type, output, count);
    int result = gzclose(file);
    if (result == Z_ERRNO)
        return CNN_IO_ERROR;
    return result == Z_OK ? status : CNN_INVALID_FORMAT;
}

void release_dataset(dataset *data) {
    free(data->images);
    free(data->labels);
    *data = (dataset){0};
}

cnn_status_t read_mnist(dataset *data, const char *dir, int train) {
    if (!data || !dir || !*dir)
        return CNN_INVALID_ARGUMENT;

    const char *split = train ? "train" : "t10k";
    dataset next = {0};
    int label_count = 0;
    cnn_status_t status = read_file(dir, split, IDX_IMAGES, &next.images, &next.count);
    if (status == CNN_OK)
        status = read_file(dir, split, IDX_LABELS, &next.labels, &label_count);
    if (status == CNN_OK && next.count != label_count)
        status = CNN_INVALID_FORMAT;
    if (status != CNN_OK) {
        release_dataset(&next);
        return status;
    }

    for (int i = 0; i < label_count; ++i) {
        if (next.labels[i] >= CNN_MNIST_CLASSES) {
            release_dataset(&next);
            return CNN_INVALID_FORMAT;
        }
    }

    release_dataset(data);
    *data = next;
    return CNN_OK;
}
