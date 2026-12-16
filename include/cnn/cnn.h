#ifndef CNN_CNN_H
#define CNN_CNN_H

/**
 * @file cnn.h
 * @brief 单通道图像分类模型的初始化、训练、预测与读写。
 *
 * 模型由调用方持有。先初始化或加载模型，再按输入边长准备像素和概率缓冲区。
 * 数组容量均以元素个数计。带 _ex 后缀的函数以 CNN_OK（0）表示成功。
 */

#include <cnn/export.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 两种网络的输入尺寸、卷积与池化参数、展平特征数和类别数。 */
enum {
    CNN_SIDE = 8,
    CNN_PIXELS = CNN_SIDE * CNN_SIDE,
    CNN_FILTERS = 4,
    CNN_KERNEL = 3,
    CNN_POOL = 2,
    CNN_POOL_SIDE = (CNN_SIDE - CNN_KERNEL + 1) / CNN_POOL,
    CNN_FEATURES = CNN_FILTERS * CNN_POOL_SIDE * CNN_POOL_SIDE,
    CNN_CLASSES = 2,
    CNN_MNIST_SIDE = 28,
    CNN_MNIST_PIXELS = CNN_MNIST_SIDE * CNN_MNIST_SIDE,
    CNN_MNIST_CLASSES = 10,
    CNN_MNIST_POOL_SIDE = (CNN_MNIST_SIDE - CNN_KERNEL + 1) / CNN_POOL,
    CNN_MNIST_FEATURES = CNN_FILTERS * CNN_MNIST_POOL_SIDE * CNN_MNIST_POOL_SIDE
};

/** @brief 扩展接口的返回值。原有布尔接口仍以 1 表示成功。 */
typedef enum {
    CNN_OK = 0,
    CNN_INVALID_ARGUMENT, /**< 空指针、容量不足或输入超出约定范围。 */
    CNN_OUT_OF_MEMORY,    /**< 分配失败。 */
    CNN_IO_ERROR,         /**< 打开、读写、关闭或替换文件失败。 */
    CNN_INVALID_FORMAT,   /**< 文件结构错误、截断、版本或校验值不符。 */
    CNN_NUMERIC_ERROR     /**< 出现非有限值，或批次步长下溢为零。 */
} cnn_status_t;

/**
 * @brief 卷积层与全连接层的全部参数，可直接按值复制。
 *
 * `kernel[f][y][x]` 是第 f 个卷积核在第 y 行、第 x 列的系数。
 * `weight[c][i]` 将展平后的第 i 个特征连接到类别 c，特征依次按通道、行、列排列。
 *
 * @note 每行预留 CNN_MNIST_FEATURES 项。二分类只用前两行，每行取前 CNN_FEATURES 项。
 */
typedef struct cnn_model {
    int side; /**< 输入边长，由初始化或加载函数设置，请勿单独修改。 */
    double kernel[CNN_FILTERS][CNN_KERNEL][CNN_KERNEL];
    double bias[CNN_FILTERS];
    double weight[CNN_MNIST_CLASSES][CNN_MNIST_FEATURES];
    double output_bias[CNN_MNIST_CLASSES];
} cnn_model;

/**
 * @brief 初始化 8×8 二分类网络，偏置置零。
 * @param[out] model 非空，由调用方持有。
 * @param[in] seed 伪随机种子，允许零。
 * @return 成功返回 1，空指针返回 0。
 */
CNN_API int cnn_init(cnn_model *model, uint32_t seed);

/**
 * @brief 初始化 28×28 十分类网络，偏置置零。
 * @param[out] model 非空，由调用方持有。
 * @param[in] seed 伪随机种子，允许零。
 * @return 成功返回 1，空指针返回 0。
 */
CNN_API int cnn_init_mnist(cnn_model *model, uint32_t seed);

/**
 * @brief 查询类别数，仅检查输入边长。
 * @param[in] model 已初始化的模型或空指针。
 * @return 返回 2 或 10，空指针或未知尺寸返回 0。
 */
CNN_API int cnn_classes(const cnn_model *model);

/**
 * @brief 预测单张图片的类别概率，读取前检查输入和输出容量。
 * @param[in] model 非空、已初始化的模型。
 * @param[in] pixels 非空，按行存放的灰度值，范围 [0, 1]。
 * @param[in] pixel_count 输入缓冲区可读的像素数，至少为边长的平方。
 * @param[out] probabilities 非空，按类别排列，失败时不写入。
 * @param[in] capacity 输出缓冲区可写的概率数，至少为类别数。
 * @return 成功返回 CNN_OK，失败返回 CNN_INVALID_ARGUMENT 或 CNN_NUMERIC_ERROR。
 * @note 模型只读时可并发预测，每次调用须使用独立的输出缓冲区。
 */
CNN_API cnn_status_t cnn_predict_ex(const cnn_model *model, const double *pixels,
                                    size_t pixel_count, double *probabilities, size_t capacity);

/**
 * @brief 预测单张图片，调用方保证缓冲区长度。
 * @param[in] model 非空、已初始化的模型。
 * @param[in] pixels 非空，按行提供 64 或 784 个 [0, 1] 灰度值。
 * @param[out] probabilities 非空，可写 2 或 10 个概率，失败时不变。
 * @return 成功返回 1，失败返回 0。
 */
CNN_API int cnn_predict(const cnn_model *model, const double *pixels, double *probabilities);

/**
 * @brief 一批连续存放的图像及其标签。
 *
 * 下标从零开始。图像 i 的首个像素是 `pixels[i * side * side]`，标签是 `labels[i]`。
 * 训练期间由调用方保持两块缓冲区有效，函数返回后即可复用。
 */
typedef struct {
    const double *pixels; /**< 非空，图内像素按行排列，值域为 [0, 1]。 */
    size_t pixel_count;   /**< 可读像素总数，至少为 count 乘以单图像素数。 */
    const int *labels;    /**< 非空，含 count 个标签，取值范围为 [0, 类别数)。 */
    size_t count;         /**< 样本数，须大于零。 */
} cnn_batch_t;

/** @brief 可跨批次、跨模型复用的训练暂存区，同一时间只能由一次调用使用。 */
typedef struct cnn_workspace cnn_workspace_t;

/**
 * @brief 创建训练暂存区，调用方负责用 cnn_workspace_destroy 释放。
 * @return 成功返回工作区指针，内存不足返回空指针。
 */
CNN_API cnn_workspace_t *cnn_workspace_create(void);

/**
 * @brief 释放工作区，不影响模型与输入。
 * @param[in] workspace 尚未释放的工作区或空指针。
 */
CNN_API void cnn_workspace_destroy(cnn_workspace_t *workspace);

/**
 * @brief 按批内平均梯度执行一次随机梯度下降。
 *
 * 同一批中的所有样本使用更新前的参数。任一样本计算失败时，
 * 整批更新作废，工作区仍可供下一次调用使用。
 *
 * @param[in,out] model 非空、已初始化的模型，失败时不变。
 * @param[in] batch 非空，所有样本与模型形状一致。
 * @param[in] rate 学习率，范围 (0, 1]。
 * @param[out] loss 非空，接收更新前的平均交叉熵，失败时不变。
 * @param[in,out] workspace 可复用工作区，传空指针时临时分配并自动释放。
 * @return 成功返回 CNN_OK，失败返回参数、内存或数值错误。
 * @note 输入、模型、损失和工作区的存储不得重叠。
 */
CNN_API cnn_status_t cnn_train_batch_ex(cnn_model *model, const cnn_batch_t *batch, double rate,
                                        double *loss, cnn_workspace_t *workspace);

/**
 * @brief 用单个样本执行一次随机梯度下降。
 * @param[in,out] model 非空、已初始化的模型，失败时不变。
 * @param[in] pixels 非空，按行提供 64 或 784 个 [0, 1] 灰度值。
 * @param[in] label 从零开始的有效类别索引。
 * @param[in] rate 学习率，范围 (0, 1]。
 * @param[out] loss 非空，接收更新前的交叉熵，失败时不变。
 * @return 成功返回 1，失败返回 0。
 * @see cnn_train_batch_ex 可在多次更新间复用工作区。
 */
CNN_API int cnn_train(cnn_model *model, const double *pixels, int label, double rate, double *loss);

/**
 * @brief 批量训练一次，调用方保证输入长度。
 * @param[in,out] model 非空、已初始化的模型，失败时不变。
 * @param[in] pixels 非空，连续存放 count 张与 cnn_train 输入相同的图片。
 * @param[in] labels 非空，含 count 个从零开始的类别索引。
 * @param[in] count 样本数，须大于零。
 * @param[in] rate 学习率，范围 (0, 1]。
 * @param[out] loss 非空，接收更新前的平均交叉熵，失败时不变。
 * @return 成功返回 1，失败返回 0。
 * @note 此接口临时分配工作区。循环训练时可用 @ref cnn_train_batch_ex 复用工作区。
 */
CNN_API int cnn_train_batch(cnn_model *model, const double *pixels, const int *labels, size_t count,
                            double rate, double *loss);

/**
 * @brief 将有效参数保存为第 1 版模型文件。
 *
 * 仅保存模型实际使用的参数，且每个值都必须有限。
 * 临时文件写入并关闭成功后才替换目标文件。
 *
 * @param[in] model 非空、已初始化的模型。
 * @param[in] path 非空的普通文件路径，父目录须可写。
 * @return 成功返回 CNN_OK，失败返回参数、内存、文件或数值错误。
 * @note 在 POSIX 系统上，目标不能是符号链接。替换后使用新文件的权限。
 */
CNN_API cnn_status_t cnn_save_ex(const cnn_model *model, const char *path);

/**
 * @brief 加载第 1 版模型，校验文件头、参数、校验值和文件长度。
 * @param[out] model 非空，读取失败时内容不变。
 * @param[in] path 非空文件路径。
 * @return 成功返回 CNN_OK，失败返回参数、内存、文件、格式或数值错误。
 */
CNN_API cnn_status_t cnn_load_ex(cnn_model *model, const char *path);

/**
 * @brief 保存模型，文件格式和替换规则见 @ref cnn_save_ex。
 * @param[in] model 非空、已初始化的模型。
 * @param[in] path 非空的普通文件路径。
 * @return 成功返回 1，失败返回 0。
 */
CNN_API int cnn_save(const cnn_model *model, const char *path);

/**
 * @brief 加载模型，文件校验规则见 @ref cnn_load_ex。
 * @param[out] model 非空，失败时内容不变。
 * @param[in] path 非空文件路径。
 * @return 成功返回 1，失败返回 0。
 */
CNN_API int cnn_load(cnn_model *model, const char *path);

#ifdef __cplusplus
}
#endif
#endif
