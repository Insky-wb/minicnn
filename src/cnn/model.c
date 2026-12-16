#if defined(__unix__) || defined(__APPLE__)
#include <sys/stat.h>
#include <unistd.h>
#elif defined(_WIN32)
#include <windows.h>
#endif

#include "shape.h"
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(double) == 8 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
               "binary64 doubles required");

enum { MODEL_VERSION = 1, HEADER_SIZE = 6, CHECKSUM_SIZE = 4 };

static const uint32_t fnv_offset_basis = 2166136261u;
static const uint32_t fnv_prime = 16777619u;

// 读写共用同一套遍历顺序。FNV-1a 校验覆盖文件头和参数，不含末尾的校验值。
typedef struct {
    FILE *file;
    uint32_t hash;
    int writing;
    cnn_status_t status;
} model_stream_t;

static int read_bytes(model_stream_t *stream, unsigned char *data, size_t length) {
    if (fread(data, 1, length, stream->file) == length)
        return 1;
    stream->status = ferror(stream->file) ? CNN_IO_ERROR : CNN_INVALID_FORMAT;
    return 0;
}

static int write_bytes(model_stream_t *stream, const unsigned char *data, size_t length) {
    if (fwrite(data, 1, length, stream->file) == length)
        return 1;
    stream->status = CNN_IO_ERROR;
    return 0;
}

static int transfer(model_stream_t *stream, unsigned char *data, size_t length) {
    int ok = stream->writing ? write_bytes(stream, data, length) : read_bytes(stream, data, length);
    if (!ok)
        return 0;
    for (size_t i = 0; i < length; ++i)
        stream->hash = (stream->hash ^ data[i]) * fnv_prime;
    return 1;
}

// 用 memcpy 保留浮点数的位模式，再按小端序逐字节传输，避免依赖宿主字节序。
static int transfer_values(model_stream_t *stream, double *params, int count) {
    for (int i = 0; i < count; ++i) {
        uint64_t bits = 0;
        unsigned char bytes[8] = {0};
        if (stream->writing) {
            memcpy(&bits, &params[i], sizeof bits);
            for (int k = 0; k < 8; ++k)
                bytes[k] = (unsigned char)(bits >> (8 * k));
        }
        if (!transfer(stream, bytes, sizeof bytes))
            return 0;
        if (!stream->writing) {
            for (int k = 0; k < 8; ++k)
                bits |= (uint64_t)bytes[k] << (8 * k);
            memcpy(&params[i], &bits, sizeof bits);
        }
        if (!isfinite(params[i])) {
            stream->status = CNN_NUMERIC_ERROR;
            return 0;
        }
    }
    return 1;
}

static cnn_status_t finish_stream(model_stream_t *stream) {
    unsigned char expected[CHECKSUM_SIZE];
    for (int k = 0; k < CHECKSUM_SIZE; ++k)
        expected[k] = (unsigned char)(stream->hash >> (8 * k));

    if (stream->writing)
        return write_bytes(stream, expected, sizeof expected) ? CNN_OK : stream->status;

    unsigned char actual[CHECKSUM_SIZE];
    if (!read_bytes(stream, actual, sizeof actual))
        return stream->status;
    if (memcmp(actual, expected, sizeof actual) != 0 || fgetc(stream->file) != EOF)
        return CNN_INVALID_FORMAT;
    return ferror(stream->file) ? CNN_IO_ERROR : CNN_OK;
}

static cnn_status_t serialize(model_stream_t *stream, cnn_model *model) {
    unsigned char header[HEADER_SIZE] = {
        'C', 'N', 'N', MODEL_VERSION, (unsigned char)model->side, CNN_FILTERS};
    if (!transfer(stream, header, sizeof header))
        return stream->status;

    const cnn_shape_t *shape = cnn_shape(header[4]);
    if (!shape || memcmp(header, "CNN", 3) != 0 || header[3] != MODEL_VERSION ||
        header[5] != CNN_FILTERS)
        return CNN_INVALID_FORMAT;
    model->side = shape->side;

    // 第 1 版只保存各层的有效参数，跳过结构体填充和权重行尾的空余容量。
    for (int f = 0; f < CNN_FILTERS; ++f) {
        for (int y = 0; y < CNN_KERNEL; ++y) {
            if (!transfer_values(stream, model->kernel[f][y], CNN_KERNEL))
                return stream->status;
        }
    }
    if (!transfer_values(stream, model->bias, CNN_FILTERS))
        return stream->status;

    for (int c = 0; c < shape->classes; ++c) {
        if (!transfer_values(stream, model->weight[c], shape->features))
            return stream->status;
    }
    if (!transfer_values(stream, model->output_bias, shape->classes))
        return stream->status;

    return finish_stream(stream);
}

// 在目标目录独占创建临时文件，既避免覆盖同名文件，也确保替换发生在同一文件系统内。
static FILE *open_temporary(const char *path, char *name, size_t capacity) {
#if defined(__unix__) || defined(__APPLE__)
    struct stat info;
    if (lstat(path, &info) == 0) {
        if (!S_ISREG(info.st_mode) || access(path, W_OK) != 0)
            return NULL;
    } else if (errno != ENOENT)
        return NULL;
    if (snprintf(name, capacity, "%s.XXXXXX", path) < 0)
        return NULL;
    int descriptor = mkstemp(name);
    if (descriptor < 0)
        return NULL;
    FILE *file = fdopen(descriptor, "wb");
    if (!file) {
        close(descriptor);
        remove(name);
    }
    return file;
#else
    for (int i = 0; i < 100; ++i) {
        if (snprintf(name, capacity, "%s.tmp%02d", path, i) < 0)
            return NULL;
        FILE *file = fopen(name, "wbx");
        if (file || errno != EEXIST)
            return file;
    }
    return NULL;
#endif
}

static int replace_file(const char *name, const char *path) {
#ifdef _WIN32
    return MoveFileExA(name, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return rename(name, path) == 0;
#endif
}

cnn_status_t cnn_save_ex(const cnn_model *model, const char *path) {
    if (!cnn_classes(model) || !path || !*path)
        return CNN_INVALID_ARGUMENT;

    size_t length = strlen(path);
    if (length > SIZE_MAX - sizeof ".XXXXXX")
        return CNN_INVALID_ARGUMENT;

    size_t capacity = length + sizeof ".XXXXXX";
    char *name = malloc(capacity);
    cnn_model *copy = malloc(sizeof *copy);
    if (!name || !copy) {
        free(copy);
        free(name);
        return CNN_OUT_OF_MEMORY;
    }

    cnn_status_t status = CNN_IO_ERROR;
    FILE *file = open_temporary(path, name, capacity);
    if (file) {
        *copy = *model;
        model_stream_t stream = {.file = file, .hash = fnv_offset_basis, .writing = 1};
        status = serialize(&stream, copy);
        // 缓冲写入的错误可能直到关闭时才暴露，此前必须保留原文件。
        if (fclose(file) != 0)
            status = CNN_IO_ERROR;
        if (status == CNN_OK && !replace_file(name, path))
            status = CNN_IO_ERROR;
        if (status != CNN_OK)
            remove(name);
    }
    free(copy);
    free(name);
    return status;
}

cnn_status_t cnn_load_ex(cnn_model *model, const char *path) {
    if (!model || !path || !*path)
        return CNN_INVALID_ARGUMENT;

    FILE *file = fopen(path, "rb");
    if (!file)
        return CNN_IO_ERROR;

    // 在副本中解码，未写入文件的参数槽保持为零。校验或关闭失败都不改动原模型。
    cnn_model *copy = calloc(1, sizeof *copy);
    model_stream_t stream = {.file = file, .hash = fnv_offset_basis};
    cnn_status_t status = copy ? serialize(&stream, copy) : CNN_OUT_OF_MEMORY;
    if (fclose(file) != 0)
        status = CNN_IO_ERROR;

    if (status == CNN_OK)
        *model = *copy;
    free(copy);
    return status;
}

int cnn_save(const cnn_model *model, const char *path) {
    return cnn_save_ex(model, path) == CNN_OK;
}

int cnn_load(cnn_model *model, const char *path) {
    return cnn_load_ex(model, path) == CNN_OK;
}
