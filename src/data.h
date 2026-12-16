#ifndef CNN_DATA_H
#define CNN_DATA_H
#include <cnn/cnn.h>

// 零初始化表示按需生成线条样本。加载 MNIST 后，数据集拥有图像和标签两块内存。
// 图像按样本连续存放，每个像素占一个字节，取样时才转换为归一化的 double。
typedef struct {
    unsigned char *images;
    unsigned char *labels;
    int count;
} dataset;

// 解码后的整幅 8 位灰度图，像素按行连续存放，由调用方释放。
typedef struct {
    unsigned width;
    unsigned height;
    unsigned char *gray;
} gray_image;

// 传入零初始化或已加载的数据集。成功时释放旧数据并接管新数据，失败时保留原状。
cnn_status_t read_mnist(dataset *data, const char *dir, int train);
void release_dataset(dataset *data);

// 解码单张图片并输出整幅灰度图，不缩放也不反色。
cnn_status_t read_gray_image(const char *path, gray_image *image);
void release_gray_image(gray_image *image);
#endif
