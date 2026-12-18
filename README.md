# CNN · 用 C11 识别手写数字

这个小型卷积神经网络用 C11 实现，支持训练、预测和评估。仓库自带的[手写数字模型](models/mnist.bin)有 6,810 个参数，在 MNIST 的 10,000 张测试图中识别正确 9,741 张，准确率为 **97.41%**。

[快速开始](#快速开始)
[识别图片](#识别图片)
[训练与评估](#训练与评估)
[命令行参数](#命令行参数)
[网络结构](#网络结构)
[集成核心库](#集成核心库)
[测试与调试](#测试与调试)

## 快速开始

准备 C11 编译器、CMake 3.21+ 和 Ninja。默认启用的测试需要 Python 3.10+。命令行程序依赖 zlib、libpng 1.6 和 libjpeg-turbo。Ubuntu 可安装 `zlib1g-dev`、`libpng-dev` 和`libjpeg-turbo8-dev`，Windows 见[环境配置](docs/guides/environment.md)。

<details>
<summary>没有安装 libpng 或 libjpeg-turbo 时如何构建？</summary>

CMake 会自动下载并校验 libpng 和 libjpeg-turbo 源码（MSVC 下还包括 zlib）。离线构建可提前将源码包放在
`build/zlib.tar.gz`、`build/libpng.tar.gz` 和 `build/libjpeg-turbo.tar.gz`，下载地址和 SHA-256 见
[依赖配置](cmake/Dependencies.cmake)。libjpeg-turbo 会作为独立的外部项目构建为静态库。

</details>

在项目根目录运行以下命令。Windows 下可执行文件带 `.exe` 后缀。

```sh
cmake --preset ninja-release
cmake --build --preset ninja-release
./build/ninja-release/bin/cnn
```

无参数运行时，程序在内存中学习区分**横线和竖线**，无需下载数据，也不会写入模型文件。每轮生成 160 张带噪声的 8×8 图片，训练 10 轮后用相同位置、不同噪声的线条评估。最后一行应为`Test accuracy: 160/160 (100.00%)`。

![横竖线分类示例的前两张测试图、预测概率及十轮平均交叉熵曲线](docs/images/training.svg)

<details open>
<summary>如何保存并评估横竖线模型？</summary>

分别运行训练和评估命令。标签 0 表示横线，1 表示竖线。

```sh
./build/ninja-release/bin/cnn train -o build/lines.bin
./build/ninja-release/bin/cnn evaluate -m build/lines.bin
```

</details>

## 识别图片

将 `digit.png` 换成自己的图片路径。使用仓库自带的模型时，**无需下载 MNIST 或重新训练**。

```sh
./build/ninja-release/bin/cnn predict -m models/mnist.bin -i digit.png -v
```

- 程序默认根据图像自动判断背景明暗，**黑底亮字**和**白底黑字**通常都可直接预测；`--invert` 可强制反转灰度。`-v` 显示每个数字的预测概率。
- 每张图可以包含一个或多个数字。程序会将整张图转为灰度，按亮度阈值自动分割出各个数字，按从左到右的顺序逐个识别，并输出拼接后的数字串；未检测到数字时会报错。
- 建议每个数字书写清晰、彼此分开、尽量位于画面中央；数字相互接触、连笔、严重重叠或光照严重不均时，自动分割可能失败。
- 支持 PNG、JPEG（`.jpg`、`.jpeg`）、未压缩 BMP（8 位调色板、24 位、32 位）和 PGM（P2、P5）。宽、高均不能超过 4096 像素。

单数字输出保持一行预测结果；多个数字时先输出数字串，再逐行列出每个数字及概率：

```text
Prediction: 5432
Digit 1: 5  probability=0.997621
Digit 2: 4  probability=0.988536
```

拍照时的光照、背景和构图都会影响识别效果。想复现模型在 MNIST 上的结果，可用[第一张测试图](#验证预训练模型)试跑。

## 训练与评估

### 验证预训练模型

[下载脚本](scripts/download_mnist.py)将四个 gzip 文件保存到 `build/mnist/`，总计约 12 MB。脚本会校验 SHA-256，复用已有文件，并将第一张测试图导出为 `digit-7.pgm`。

```sh
python3 scripts/download_mnist.py
./build/ninja-release/bin/cnn predict -m models/mnist.bin -i build/mnist/digit-7.pgm
./build/ninja-release/bin/cnn evaluate -m models/mnist.bin -d build/mnist
```

本地运行结果如下。第一行是单张图片的预测概率，第二行是整个测试集的准确率。

```text
Prediction: 7  probability=0.999828
Test accuracy: 9741/10000 (97.41%)
```

### 从头训练 MNIST 模型

以下命令按文件顺序遍历 60,000 张训练图，每批 32 张，共训练 5 轮，再用独立的 10,000 张测试图评估。

```sh
./build/ninja-release/bin/cnn train -d build/mnist -e 5 -b 32 -l 0.05 -s 42 -o build/my-mnist.bin
./build/ninja-release/bin/cnn evaluate -m build/my-mnist.bin -d build/mnist
```

| 训练轮次 | 1 | 2 | 3 | 4 | 5 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 本地平均交叉熵 | 0.314290 | 0.152503 | 0.114185 | 0.097641 | 0.088160 |

`train` 每次都从初始权重开始。想先检查流程，可将 `-e 5` 改为 `-e 1 -n 1000`，并另选输出文件。**训练成功会替换 `-o` 指定的文件**，请保留仓库中的 `models/mnist.bin`。

<details>
<summary>使用自己的 IDX 数据集</summary>

将 `-d` 指向包含下列文件的目录。每个文件均可带 `.gz` 后缀，同名文件优先读取未压缩版本。

| 用途 | 图像文件 | 标签文件 |
| --- | --- | --- |
| 训练 | `train-images-idx3-ubyte` | `train-labels-idx1-ubyte` |
| 评估 | `t10k-images-idx3-ubyte` | `t10k-labels-idx1-ubyte` |

图像须为 28×28 的单通道字节数组，标签为 0 到 9。每对文件的样本数必须相同，范围为 1 到 60,000。

</details>

## 命令行参数

`train` 和 `evaluate` 默认使用合成线条数据。**评估数字模型时须指定 `-d`**，否则会提示模型与数据集类型不匹配。

| 参数 | 适用命令 | 用法 |
| --- | --- | --- |
| `-m, --model` | predict、evaluate | 必填，已保存的模型路径 |
| `-i, --input` | predict | 必填，单张图片路径，可包含多个数字 |
| `--invert` | predict | 强制反转灰度；默认会自动判断背景，通常无需指定 |
| `-d, --dataset` | train、evaluate | `synthetic`（默认）或 MNIST 格式的 IDX 目录 |
| `-n, --samples` | train、evaluate | 每轮或评估取前 N 个样本。默认生成 160 张线条图，或使用全部 IDX 样本 |
| `-e, --epochs` | train | 训练轮数，默认 10 |
| `-b, --batch-size` | train | 每批 1 到 4096 张，默认 1，即单样本更新 |
| `-l, --learning-rate` | train | 学习率，范围 (0, 1]，默认 0.03 |
| `-s, --seed` | train | 权重初始化种子，默认 42 |
| `-o, --output` | train | 输出路径，默认 `model.bin`，父目录须可写 |
| `-v, --verbose` | 三个子命令 | 显示训练配置、识别概率或逐样本评估结果 |

运行 `./build/ninja-release/bin/cnn --help`（或 `-h`）查看帮助，使用 `--version` 查看版本。
退出码为 `0` 表示成功，`1` 表示运行失败，`2` 表示参数错误。

## 网络结构

两种任务共用一套计算流程。卷积步长为 1，不填充边界。最大池化使用 2×2 窗口，步长为 2。

```mermaid
flowchart LR
    A["灰度图"] --> B["4 个 3×3 卷积核"] --> C["ReLU"]
    C --> D["2×2 最大池化"] --> E["展平与全连接"] --> F["Softmax"]
```

| 任务 | 输入 | 卷积输出 | 池化输出 | 特征数 | 类别数 | 参数量 |
| --- | --- | --- | --- | ---: | ---: | ---: |
| 手写数字 | 28×28 | 4×26×26 | 4×13×13 | 676 | 10 | 6,810 |
| 横竖线 | 8×8 | 4×6×6 | 4×3×3 | 36 | 2 | 114 |

[前向传播](src/cnn/forward.c)在池化时同时完成 ReLU，训练时记录最大值的位置。
[反向传播](src/cnn/train.c)用同一组权重计算整批样本的交叉熵梯度，再按平均梯度执行一次 SGD 更新。
末批按实际样本数计算。张量下标、梯度公式与扩展步骤见[架构指南](docs/guides/architecture.md)。

## 集成核心库

核心库可供 C 和 C++ 调用，不依赖 libpng、libjpeg-turbo 或 zlib。完成快速开始后，可将库、头文件、命令行程序和模型安装到本地目录。

```sh
cmake --install build/ninja-release --prefix install
```

安装后，程序位于 `install/bin/cnn`，预训练模型位于 `install/share/cnn/models/mnist.bin`。配置下游项目时，将 `CMAKE_PREFIX_PATH` 指向安装目录的绝对路径。在定义目标 `app` 后链接核心库。

```cmake
find_package(Cnn CONFIG REQUIRED)
target_link_libraries(app PRIVATE Cnn::cnn_core)
```

也可用 [add_subdirectory](docs/guides/cmake.md#作为子项目使用) 直接集成源码。若只需独立构建核心库，可在单独的构建目录中关闭命令行程序和测试，省去图像、压缩库和 Python 依赖。

```sh
cmake -S . -B build/core -G Ninja -DCNN_BUILD_EXAMPLE=OFF -DCNN_BUILD_TESTING=OFF
cmake --build build/core
```

### 接口约定

包含 [`<cnn/cnn.h>`](include/cnn/cnn.h)。模型由调用方持有，输入为按行排列、归一化到 [0, 1] 的 `double` 数组。

| 操作 | 推荐接口 | 注意事项 |
| --- | --- | --- |
| 初始化 | `cnn_init`、`cnn_init_mnist` | 分别用于横竖线和手写数字分类 |
| 加载 | `cnn_load_ex` | 加载失败时保留原模型 |
| 预测 | `cnn_classes`、`cnn_predict_ex` | 先查询类别数，再为每个类别预留一个 `double` 存放概率 |
| 训练 | `cnn_train_batch_ex` | 可跨批次复用 `cnn_workspace_t`，损失值为更新前的批次平均值 |
| 保存 | `cnn_save_ex` | 先在目标目录写入临时文件，成功关闭后再替换目标。POSIX 平台拒绝符号链接和特殊文件 |

**带 `_ex` 后缀的函数成功返回 `CNN_OK`（0），布尔接口成功返回 1。**
完整示例、接口选择与错误处理见 [C 接口指南](docs/guides/api.md)。

## 测试与调试

构建 Release 后可直接运行测试，无需下载 MNIST。测试覆盖[数值梯度与批量更新](tests/test_cnn.c)、[模型读写与失败回滚](tests/test_model.c)、[命令行、图片解码和 IDX 校验](tests/test_cli.py)。

```sh
ctest --preset ninja-release --output-on-failure
```

完整本地检查使用 `./scripts/check.sh --enable-tidy`，Windows 使用 `./scripts/check.ps1 -EnableTidy`。
GitHub Actions 配置见[构建与测试](.github/workflows/ci.yml)和[静态分析](.github/workflows/static-analysis.yml)。

### 在 VS Code 中调试

安装 Microsoft **C/C++** 扩展，确保 Linux 或 Windows 能启动 GDB，macOS 使用 LLDB。
在「运行和调试」中选择 **CNN · 训练与预测** 或 **CNN · 网络单元测试**，按 **F5**。[启动配置](.vscode/launch.json)会调用[构建任务](.vscode/tasks.json)编译 Debug 版本并停在 `main`。

| 想观察的过程 | 建议断点 | 观察变量 |
| --- | --- | --- |
| 准备一批样本 | [session.c](src/session.c) 的 `train_epoch` 调用 `cnn_train_batch_ex` 处 | `batch.pixels`、`batch.labels`、`batch.count` |
| 归一化类别概率 | [forward.c](src/cnn/forward.c) 的 `softmax` 返回前 | `scores` |
| 更新卷积核 | [train.c](src/cnn/train.c) 的 `apply_sgd` 首次复制前 | `model->kernel`、`next->kernel` |
| 核对梯度 | [test_cnn.c](tests/test_cnn.c) 的 `check_gradient` 最后一行断言 | `numerical`、`(original - updated) / 0.01` |

按 **F9** 设置断点，**F5** 继续，**F10** 单步执行，**F11** 进入函数。
先运行 `python3 scripts/download_mnist.py` 生成 `build/mnist/`（含 `digit-7.pgm`），
随后还可调试小样本训练、单图预测和完整评估。
小样本训练取前 1,000 张图，写入 `build/debug-mnist.bin`。预测与评估读取 `models/mnist.bin`。

## 文档与贡献

| 主题 | 入口 |
| --- | --- |
| 开发环境 | [环境配置](docs/guides/environment.md) · [CMake 与安装](docs/guides/cmake.md) · [测试指南](docs/guides/testing.md) |
| 阅读源码 | [架构与数据流](docs/guides/architecture.md) · [C 接口与示例](docs/guides/api.md) |
| 桌面界面与打包 | [Avalonia 示例与发布脚本](samples/README.md) |
| 设计决策 | [ADR 索引](docs/adr/README.md) · [工具链策略](docs/adr/0001-c11-cmake-toolchain-policy.md) · [模型与工作区](docs/adr/0002-model-workspace.md) |
| 发布说明 | [v0.1.0 发布说明](docs/releases/v0.1.0.md) |
| 参与项目 | [编码规范](docs/guides/coding-style.md) · [贡献指南](CONTRIBUTING.md) · [安全策略](SECURITY.md) · [更新日志](CHANGELOG.md) |

本项目采用 [MIT 许可证](LICENSE)。
