#include "data.h"

// jpeglib.h 使用 stdio.h 中的 FILE，必须先包含。
#include <stdio.h>

#include <jpeglib.h>
#include <png.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_SIDE = 4096, MAX_BMP_OFFSET = 16 * 1024 * 1024 };

typedef struct {
    unsigned width, height;
    unsigned char *gray;
    cnn_status_t error;
} bitmap;

static int allocate_bitmap(bitmap *img, unsigned w, unsigned h) {
    if (!w || !h || w > MAX_SIDE || h > MAX_SIDE || w > SIZE_MAX / h)
        return 0;
    img->width = w;
    img->height = h;
    size_t bytes = (size_t)w * h;
    if (!bytes || bytes > (size_t)MAX_SIDE * MAX_SIDE)
        return 0;
    img->gray = malloc(bytes);
    if (!img->gray)
        img->error = CNN_OUT_OF_MEMORY;
    return img->gray != NULL;
}

static int png_read_gray(FILE *file, bitmap *img) {
    // 像素完整时，libpng 的简化接口可能接受截断文件。额外核对末尾的 IEND 块及其校验值。
    static const unsigned char end[] = {0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xae, 0x42, 0x60, 0x82};
    unsigned char tail[sizeof end];
    if (fseek(file, -(long)sizeof tail, SEEK_END) != 0 ||
        fread(tail, 1, sizeof tail, file) != sizeof tail || memcmp(tail, end, sizeof end) != 0 ||
        fseek(file, 0, SEEK_SET) != 0)
        return 0;
    png_image png = {0};
    png.version = PNG_IMAGE_VERSION;
    int ok =
        png_image_begin_read_from_stdio(&png, file) && allocate_bitmap(img, png.width, png.height);
    if (ok) {
        png.format = PNG_FORMAT_GRAY;
        png_color background = {0};
        ok = png_image_finish_read(&png, &background, img->gray, 0, NULL);
    }
    png_image_free(&png);
    return ok;
}

// libjpeg 默认遇到错误会终止进程或打印信息。用跳转返回失败，并把警告也视为失败，
// 避免截断或损坏的 JPEG 被当作不完整的图片继续解码。
typedef struct {
    struct jpeg_error_mgr manager;
    jmp_buf jump;
} jpeg_error_t;

static void jpeg_ignore_output(j_common_ptr info) {
    (void)info;
}

static void jpeg_handle_message(j_common_ptr info, int level) {
    if (level < 0) {
        jpeg_error_t *error = (jpeg_error_t *)info->err;
        longjmp(error->jump, 1);
    }
}

static void jpeg_fail(j_common_ptr info) {
    jpeg_error_t *error = (jpeg_error_t *)info->err;
    longjmp(error->jump, 1);
}

static int jpeg_read(FILE *file, bitmap *img) {
    struct jpeg_decompress_struct *info = calloc(1, sizeof *info);
    if (!info) {
        img->error = CNN_OUT_OF_MEMORY;
        return 0;
    }
    jpeg_error_t error;
    info->err = jpeg_std_error(&error.manager);
    error.manager.error_exit = jpeg_fail;
    error.manager.output_message = jpeg_ignore_output;
    error.manager.emit_message = jpeg_handle_message;
    if (setjmp(error.jump)) {
        jpeg_destroy_decompress(info);
        free(info);
        return 0;
    }

    jpeg_create_decompress(info);
    jpeg_stdio_src(info, file);
    jpeg_read_header(info, TRUE);
    if (!allocate_bitmap(img, info->image_width, info->image_height)) {
        jpeg_destroy_decompress(info);
        free(info);
        return 0;
    }

    // 由 libjpeg 完成颜色转换，直接输出 8 位灰度像素。
    info->out_color_space = JCS_GRAYSCALE;
    jpeg_start_decompress(info);
    if (info->output_width != img->width || info->output_height != img->height ||
        info->output_components != 1) {
        jpeg_destroy_decompress(info);
        free(info);
        return 0;
    }
    while (info->output_scanline < info->output_height) {
        JSAMPROW row = img->gray + (size_t)info->output_scanline * img->width;
        if (jpeg_read_scanlines(info, &row, 1) != 1) {
            jpeg_destroy_decompress(info);
            free(info);
            return 0;
        }
    }
    jpeg_finish_decompress(info);
    jpeg_destroy_decompress(info);
    free(info);
    return 1;
}

static int whitespace(int ch) {
    return ch == ' ' || (ch >= '\t' && ch <= '\r');
}

static int pgm_number(FILE *file, unsigned *out) {
    if (feof(file) || ferror(file))
        return 0;
    int ch;
    do {
        ch = fgetc(file);
        if (ch == EOF)
            return 0;
        if (ch == '#')
            while (ch != EOF && ch != '\n')
                ch = fgetc(file);
    } while (whitespace(ch));
    if (ch < '0' || ch > '9')
        return 0;
    unsigned value = 0;
    do {
        value = value * 10 + (unsigned)(ch - '0');
        if (value > 65535)
            return 0;
        ch = fgetc(file);
    } while (ch >= '0' && ch <= '9');
    if (ferror(file) || (ch != EOF && !whitespace(ch)))
        return 0;
    // P5 最大灰度值后只消费一个分隔符，CRLF 视为一组。再跳过空白可能吞掉首个像素。
    if (ch == '\r') {
        int next = fgetc(file);
        if (next != '\n' && next != EOF)
            ungetc(next, file);
    }
    *out = value;
    return 1;
}

// P5 的双字节像素按高字节在前的顺序存储。
static int pgm_binary_sample(FILE *file, unsigned maximum, unsigned *sample) {
    int high = fgetc(file);
    if (high == EOF)
        return 0;
    *sample = (unsigned)high;
    if (maximum > 255) {
        int low = fgetc(file);
        if (low == EOF)
            return 0;
        *sample = *sample * 256 + (unsigned)low;
    }
    return 1;
}

static int pgm_read(FILE *file, bitmap *img) {
    if (fgetc(file) != 'P')
        return 0;
    int type = fgetc(file);
    if ((type != '2' && type != '5') || !whitespace(fgetc(file)))
        return 0;

    unsigned width, height, maximum;
    if (!pgm_number(file, &width) || !pgm_number(file, &height) || !pgm_number(file, &maximum))
        return 0;
    if (!maximum || !allocate_bitmap(img, width, height))
        return 0;

    for (size_t i = 0; i < (size_t)width * height; ++i) {
        unsigned sample;
        int ok =
            type == '2' ? pgm_number(file, &sample) : pgm_binary_sample(file, maximum, &sample);
        if (!ok || sample > maximum)
            return 0;
        img->gray[i] = (unsigned char)((sample * 255 + maximum / 2) / maximum);
    }
    return 1;
}

static unsigned le16(const unsigned char *p) {
    return p[0] + 256u * p[1];
}

static uint32_t le32(const unsigned char *p) {
    return le16(p) | ((uint32_t)le16(p + 2) << 16);
}

// BMP 的颜色顺序为蓝、绿、红。整数系数之和为 256，加半个单位后取整。
static unsigned char luminance(const unsigned char *p) {
    return (unsigned char)((29u * p[0] + 150u * p[1] + 77u * p[2] + 128u) / 256u);
}

static int read_palette(FILE *file, uint32_t start, uint32_t end, unsigned colors,
                        unsigned char *palette) {
    if (colors > 256 || start + colors * 4 > end || fseek(file, (long)start, SEEK_SET) != 0)
        return 0;

    for (unsigned i = 0; i < colors; ++i) {
        unsigned char entry[4];
        if (fread(entry, 1, sizeof entry, file) != sizeof entry)
            return 0;
        palette[i] = luminance(entry);
    }
    return 1;
}

static int bmp_read(FILE *file, bitmap *img) {
    unsigned char header[54];
    if (fread(header, 1, sizeof header, file) != sizeof header || le32(header + 14) < 40 ||
        le16(header + 26) != 1 || le32(header + 30) != 0)
        return 0;
    unsigned bits = le16(header + 28);
    if (bits != 8 && bits != 24 && bits != 32)
        return 0;
    uint32_t offset = le32(header + 10), dib = le32(header + 14);
    if (offset > MAX_BMP_OFFSET || offset < 54 || dib > offset - 14)
        return 0;

    unsigned char palette[256];
    unsigned colors = le32(header + 46);
    if (bits == 8) {
        if (!colors)
            colors = 256;
        if (!read_palette(file, 14 + dib, offset, colors, palette))
            return 0;
    }

    unsigned w = le32(header + 18), h = le32(header + 22);
    // BMP 用负高度表示自顶向下。按无符号数取绝对值，避免对 INT32_MIN 取负溢出。
    int top_down = h > INT32_MAX;
    if (top_down)
        h = 0u - h;
    if (fseek(file, (long)offset, SEEK_SET) != 0 || !allocate_bitmap(img, w, h))
        return 0;

    // BMP 的每行按 4 字节对齐，正高度表示像素从底行开始存放。
    unsigned stride = ((bits * w + 31) / 32) * 4;
    uint32_t declared_size = le32(header + 2);
    if (declared_size && declared_size < offset + stride * h)
        return 0;
    unsigned char row[MAX_SIDE * 4];
    for (unsigned y = 0; y < h; ++y) {
        if (fread(row, 1, stride, file) != stride)
            return 0;
        unsigned dest = (top_down ? y : h - 1 - y) * w;
        for (unsigned x = 0; x < w; ++x) {
            if (bits == 8 && row[x] >= colors)
                return 0;
            img->gray[dest + x] =
                bits == 8 ? palette[row[x]] : luminance(row + (size_t)x * (bits / 8));
        }
    }
    return 1;
}

static cnn_status_t decode_image(FILE *file, bitmap *img) {
    unsigned char signature[8];
    if (fread(signature, 1, sizeof signature, file) != sizeof signature)
        return ferror(file) ? CNN_IO_ERROR : CNN_INVALID_FORMAT;
    if (fseek(file, 0, SEEK_SET) != 0)
        return CNN_IO_ERROR;

    int ok;
    if (png_sig_cmp(signature, 0, sizeof signature) == 0)
        ok = png_read_gray(file, img);
    else if (signature[0] == 0xff && signature[1] == 0xd8 && signature[2] == 0xff)
        ok = jpeg_read(file, img);
    else if (memcmp(signature, "BM", 2) == 0)
        ok = bmp_read(file, img);
    else
        ok = pgm_read(file, img);

    if (ferror(file))
        return CNN_IO_ERROR;
    return ok ? CNN_OK : img->error;
}

cnn_status_t read_gray_image(const char *path, gray_image *image) {
    if (!path || !*path || !image)
        return CNN_INVALID_ARGUMENT;

    *image = (gray_image){0};
    FILE *file = fopen(path, "rb");
    if (!file)
        return CNN_IO_ERROR;

    bitmap img = {.error = CNN_INVALID_FORMAT};
    cnn_status_t status = decode_image(file, &img);
    if (fclose(file) != 0)
        status = CNN_IO_ERROR;

    if (status != CNN_OK) {
        free(img.gray);
        return status;
    }
    image->width = img.width;
    image->height = img.height;
    image->gray = img.gray;
    return CNN_OK;
}

void release_gray_image(gray_image *image) {
    if (!image)
        return;
    free(image->gray);
    *image = (gray_image){0};
}
