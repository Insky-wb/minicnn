# C 接口指南

链接 `Cnn::cnn_core`，包含 [cnn.h](../../include/cnn/cnn.h)。公共头支持 C11 和 C++。
模型由调用方持有，生命周期内没有内部堆指针。首次使用前调用 `cnn_init`、`cnn_init_mnist`
或成功加载文件。模型约 53 KiB，栈空间有限时可像下面的示例一样单独分配。

## 训练与预测

下面的程序训练一个两样本批次，再预测第一张图。实际训练时可在创建和销毁工作区之间重复调用
`cnn_train_batch_ex`。调用方必须提供真实容量，单位为元素数。

```c
#include <cnn/cnn.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    cnn_model *model = malloc(sizeof *model);
    cnn_workspace_t *work = cnn_workspace_create();
    if (!model || !work) {
        free(model);
        cnn_workspace_destroy(work);
        return 1;
    }
    cnn_init(model, 42);
    double images[2 * CNN_PIXELS] = {0};
    for (int i = 0; i < CNN_SIDE; ++i) {
        images[3 * CNN_SIDE + i] = 1;
        images[CNN_PIXELS + i * CNN_SIDE + 3] = 1;
    }
    const int labels[] = {0, 1};
    const cnn_batch_t batch = {images, 2 * CNN_PIXELS, labels, 2};
    double loss, probabilities[CNN_CLASSES];
    cnn_status_t status = cnn_train_batch_ex(model, &batch, 0.03, &loss, work);
    if (status == CNN_OK)
        status = cnn_predict_ex(model, images, CNN_PIXELS, probabilities, CNN_CLASSES);
    if (status == CNN_OK)
        printf("loss=%.6f p0=%.6f\n", loss, probabilities[0]);
    cnn_workspace_destroy(work);
    free(model);
    return status == CNN_OK ? 0 : 1;
}
```

## 约束与所有权

- 单图为行优先的单通道 `double`，像素范围为 [0, 1]。批次紧密排列，标签长度为
  `count`，类别从 0 开始。二分类为 64 个输入和 2 个输出，MNIST 为 784 个输入和 10 个输出。
- `cnn_classes` 仅按边长查询类别，不能验证任意内存是否是一个完整的已初始化模型。
- 输入、模型、输出和工作区使用独立存储。输入和标签只在调用期间借用。每个并发训练任务独占模型与工作区。
  模型没有写入者时可并发推理，各线程使用独立输出缓冲。
- `cnn_workspace_create` 失败返回空指针。工作区可在两种网络间切换，失败后可复用。
  `cnn_workspace_destroy(NULL)` 安全。向批量接口传空工作区时，库自动申请并释放临时工作区。
- 一次训练成功后返回更新前的平均损失。失败时该批次不改变模型和损失，已完成的其他批次仍然生效。
  预测失败保留原概率缓冲。加载失败保留原模型。

## 接口选择

初始化时，用 `cnn_init` 创建横竖线模型，用 `cnn_init_mnist` 创建手写数字模型。
两者成功返回 1，失败返回 0。加载已有文件时，直接调用 `cnn_load_ex` 即可。

| 操作 | 接口 | 调用约定 |
| --- | --- | --- |
| 预测 | `cnn_predict_ex` | 提供可读像素数和可写概率数，二者均按元素计 |
| 训练 | `cnn_train_batch_ex` | 用 `cnn_batch_t` 描述连续样本，单张图片将 `count` 设为 1 |
| 读写 | `cnn_load_ex`、`cnn_save_ex` | 传入模型和文件路径，根据状态码区分文件错误与数值错误 |

只需判断成败时，可使用 `cnn_predict`、`cnn_train`、`cnn_train_batch`、`cnn_load` 和 `cnn_save`。
这些函数成功返回 1，失败返回 0。预测和训练时由调用方保证数组容量，训练函数每次调用都会分配临时工作区。

## 状态码

带 `_ex` 后缀的函数返回 `cnn_status_t`。请用 `status == CNN_OK` 判断成功，**`CNN_OK` 的值为 0**。

| 状态码 | 含义 |
| --- | --- |
| `CNN_OK` | 操作成功 |
| `CNN_INVALID_ARGUMENT` | 必需指针为空、容量不足或输入超出范围 |
| `CNN_OUT_OF_MEMORY` | 无法分配所需内存 |
| `CNN_IO_ERROR` | 文件打开、读写、关闭或替换失败 |
| `CNN_INVALID_FORMAT` | 模型文件的结构、版本、长度或校验值不符 |
| `CNN_NUMERIC_ERROR` | 出现非有限值，或批次步长下溢为零 |

## 模型文件

保存需要对父目录有写权限。同目录临时文件写入、关闭并替换成功才返回成功。
POSIX 使用 `mkstemp` 与 `rename`，目标为符号链接或特殊文件时拒绝保存，权限按新文件处理。
Windows 使用独占创建和 `MoveFileExA`。替换会改变文件身份，不保留原硬链接关系。
不保证断电持久性或并发写入顺序。第 1 版文件的校验值只能发现意外损坏，无法验证来源。
