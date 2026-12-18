# 从输入到参数更新

入口在 [main.c](../../src/main.c)，计算库在 [src/cnn](../../src/cnn)。
想看一张图如何变成概率，可以从 `cnn_predict_ex` 跟到 `cnn_forward`。
想看一次更新，沿 `train_epoch → cnn_train_batch_ex → train_batch → apply_sgd` 阅读。

## 模块依赖

箭头指向被调用模块或使用的声明。核心库只依赖 C 运行库与数学库，
不解析命令行、不识别数据集文件名，也不直接打印错误。

```mermaid
flowchart TD
    CLI["main.c 命令调度与输出"] --> Opt["options.c 参数"]
    CLI --> Image["image.c 图片解码"]
    CLI --> Digits["digits.c 分割与归一化"]
    CLI --> IDX["mnist.c 文件与数据集所有权"]
    CLI --> Session["session.c 样本、轮次和分类"]
    Image --> PNG["libpng"]
    Image --> JPEG["libjpeg-turbo"]
    IDX --> GZ["zlib"]
    CLI --> API["cnn.h 公共接口"]
    Session --> API
    subgraph Core["cnn_core"]
        API --> Init["cnn.c 初始化、形状查询与预测"]
        API --> Train["train.c 批次、反向传播与 SGD"]
        API --> File["model.c 模型读写与校验"]
        File --> Init
        Init --> Forward["forward.c 特征、得分与概率"]
        Train --> Forward
        Forward --> Shape["shape.h 有效维度"]
        File --> Shape
        Train --> Shape
    end
```

`digits.c` 只属于命令行应用：它把解码后的整幅灰度图分割成单个数字并缩放到模型输入边长，
核心库不参与分割。`main.c` 再将归一化样本逐个交给 `cnn_predict_ex`，
并由 `session.c` 的 `classify` 选出最大概率类别。

私有头 `forward.h` 描述一次前向传播的结果和可选训练记录。
`data.h` 与 `session.h` 只供应用使用。共享库只导出标有 `CNN_API` 的函数。
公共头文件不包含工作区定义。取舍见 [ADR 0002](../adr/0002-model-workspace.md)。

## 网络和张量

```mermaid
flowchart LR
    X["单通道 S×S"] --> K["4 个 3×3 核"]
    K --> Z["4×(S-2)×(S-2)"]
    Z --> R["ReLU"]
    R --> P["2×2 最大池化，步长 2"]
    P --> H["展平 4×P×P"]
    H --> W["全连接 C 类"]
    W --> Soft["Softmax"]
```

| 网络 | 边长 S | 池化边长 P | 特征 F | 类别 C | 有效参数 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 横竖线 | 8 | 3 | 36 | 2 | 114 |
| MNIST | 28 | 13 | 676 | 10 | 6,810 |

卷积核执行互相关，步长 1，无填充。有效参数总数为 `4 × (3 × 3 + 1) + C × (F + 1)`。
卷积核采用 He 均匀初始化，全连接层采用 Xavier 均匀初始化。两层共用同一伪随机序列，
先生成卷积核，再按类别生成全连接权重。所有偏置初始化为零。
输入下标为 `y*S+x`，特征下标为 `(filter*P+row)*P+col`。
权重与梯度统一用 `weight[c][i]` 表示类别 c 的第 i 个特征。每行预留 676 个槽，仅前 F 个有效。
二分类的两行各用 36 个槽，跨行读取必须考虑行距。

## 前向传播

```mermaid
flowchart TD
    Input["检查形状、容量、像素范围"] --> Pool["每个池化窗口计算四个互相关值"]
    Pool --> Best["与零比较，保留最大值"]
    Best --> Features["按通道、行、列写入特征"]
    Best -.训练时.-> Origin["保存获胜窗口的输入下标"]
    Features --> Dense["得分 z = W h + b"]
    Dense --> Shift["减去最大得分 m"]
    Shift --> Prob["指数归一化得到概率"]
    Shift -.训练时.-> Loss["交叉熵 log Σ exp(z-m) - (z_y-m)"]
```

`extract_features` 决定特征的排列顺序，`pool_window` 处理一个窗口，`convolve` 计算一个位置的得分。
从零开始比较同时完成 ReLU 与不重叠的最大池化，不保存整幅卷积图。
并列取行优先的第一个正值。平移后最大指数为 1，目标概率即使下溢为零，
仍能从有限的平移得分求损失。推理跳过位置记录和对数计算。

## 反向传播

```mermaid
flowchart TD
    Loss["交叉熵"] --> Error["得分梯度 e = p - one_hot(y)"]
    Error --> DW["累计全连接梯度 e hᵀ 与 e"]
    Error --> Delta["用本批原始权重计算 Wᵀ e"]
    Delta --> Route["跳过零激活，按获胜下标取输入窗口"]
    Route --> DK["累计卷积核与偏置梯度"]
    DK --> End{"已遍历本批？"}
    DW --> End
    End -->|否| Next["同一模型计算下一样本"]
    End -->|是| Check["梯度区改存候选参数，检查每个值"]
    Check -->|有限| Commit["写回有效参数及平均损失"]
    Check -->|失败| Keep["保留原模型与输出"]
```

批大小为 B，更新量为 `-(rate/B) × Σ gradient`。在批次结束前禁止就地修改某一层。
梯度溢出、损失不可表示或步长下溢为零均返回数值错误。失败后再次使用工作区时会先清零有效梯度。

## 训练和推理

```mermaid
flowchart TD
    Command{"运行方式"} -->|无参数或 train| Init["初始化权重和批次缓冲"]
    Init --> Epoch["按文件顺序或合成序列取样"]
    Epoch --> Batch["归一化、批量更新、加权累计损失"]
    Batch -->|继续训练| Epoch
    Batch -->|train 完成| Save["临时文件关闭后替换模型"]
    Batch -->|演示完成| Eval["逐张分类并统计命中"]
    Command -->|evaluate 或 predict| Load["校验文件并加载参数"]
    Load -->|evaluate| Eval
    Load -->|predict| Decode["解码、可选反色"]
    Decode --> Segment["阈值分割、过滤与归一化"]
    Segment --> Predict["逐个识别并输出数字串"]
```

- `dataset` 零初始化表示按需生成线条，训练与评估噪声种子分别为 11 和 777。
  MNIST 通过 `read_mnist` 先构造新对象，检查大端 IDX 头、维度、数量、解压后长度和标签再交付。
  全部图片与标签在内存中按字节存放，最终由 `release_dataset` 释放。
- `training_t` 借用模型和数据集，拥有一批归一化图片、标签与一个工作区。末批按实际样本数更新。
  单张图的中间量在同一批内反复使用。评估不创建训练会话。
- 图像最长边 4096。PNG 用 libpng 输出灰度并校验末尾 IEND，JPEG 用 libjpeg-turbo 输出灰度并
  拒绝损坏或截断的文件，BMP 处理调色板、行对齐和正负高度，PGM 支持文本及大端 16 位二进制样本。
  统一量化到 8 位整幅存放。
- 预测时 `digits.c` 默认根据 Otsu 阈值两侧像素数量自动判断背景明暗，`--invert` 可强制反转；
  二值化后通过 8 连通域统计前景块，过滤占据绝大部分画面的背景块，
  合并上下分离且水平重叠的同一数字碎片；手写数字模型还会排除细长干扰物，
  并按与最大数字的高度、面积比例过滤小噪点，最后按左边界从左到右排序。
  每个数字保持宽高比缩放到目标边长的内容区（28×28 使用 20×20 内容区），
  按区域平均二值掩码并让像素重心落在画布中心，背景为零；无法检测到数字时预测失败。
- 模型文件依次为 6 字节头（`CNN`、版本 1、输入边长、卷积核数），卷积核、卷积偏置、
  全连接有效权重、输出偏置，最后为 4 字节 FNV-1a 校验值。参数为小端 binary64，
  校验覆盖头和参数。多余或缺失的字节、非有限参数均会被拒绝。

## 训练时的内存占用

估算训练所需的内存时，可以分别计算模型、工作区、数据集和批次缓冲区的大小。
下表以 64 位 Linux 上训练 MNIST 为例，`double` 占 8 字节，`int` 占 4 字节。

| 对象 | 占用 | 生命周期 |
| --- | ---: | --- |
| `cnn_model` | 约 53 KiB | 调用方持有，可用于训练、预测和保存 |
| `cnn_workspace_t` | 约 65 KiB | 每个训练任务独占，跨批次复用 |
| 60,000 张原始图片与标签 | 约 45 MiB | 读取 IDX 后持有，直至释放数据集 |
| 32 张归一化图片与标签 | 约 196 KiB | 训练会话持有，每批覆盖 |

批大小为 B、输入边长为 S 时，批次缓冲区占用 `B × (S² × sizeof(double) + sizeof(int))` 字节。
工作区逐张复用前向结果和反向传播记录，大小与 B 无关。减小批次能节省缓冲区空间，
但数据集仍会完整载入内存。单图预测只需模型、输入输出缓冲区和一次前向计算的临时空间。

## 扩展步骤

新增激活函数时，先明确零点的导数以及反向传播需要的缓存。当前的零起点最大池化只适合 ReLU，
允许负输出时必须调整最大值初始化与回传条件。先写小窗口的手算测试，再做避开不可导点的中心差分。
新增有参数的层还需定义参数布局、初始化、梯度与候选值提交，评估是否需要新的模型格式版本。

增加数据集时，先实现读取、校验、释放，在应用层接入样本转换与模型匹配。只要能生成已有形状的
归一化图片和标签，计算库无需识别新文件格式。新增源文件登记在 [Sources.cmake](../../cmake/Sources.cmake)，
测试入口见 [测试指南](testing.md)。
