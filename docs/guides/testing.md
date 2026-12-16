# 测试指南

在项目根目录运行以下命令。默认测试需要 Python 3.10+。测试会生成小型数据集，无需下载 MNIST。

```sh
cmake --preset ninja-debug
cmake --build --preset ninja-debug
ctest --preset ninja-debug --output-on-failure
```

只运行某一项时，可用 `ctest --preset ninja-debug -R '^cnn_network_tests$' --output-on-failure`。
各项测试在 [Tests.cmake](../../cmake/Tests.cmake) 中注册。

## 核心库与命令行

| 测试 | 验证内容 |
| --- | --- |
| [cnn_network_tests](../../tests/test_cnn.c) | 梯度、批量更新、输入容量、极端得分、并列池化、零激活、数值错误与工作区复用 |
| [cnn_model_tests](../../tests/test_model.c) | 模型读写往返、预训练模型加载、读取失败时模型不变、保存失败时目标文件完好 |
| [cnn_scalar_tests](../../tests/test_scalar.c) | 标量位宽、整数取值范围和布尔值 |
| [cnn_digits_tests](../../tests/test_digits.c) | 数字分割、背景自动判断、干扰物过滤、空白图和碎块合并 |
| [cnn_cli_tests](../../tests/test_cli.py) | PNG、JPEG、BMP、PGM 解码，多数字分割与顺序拼接，原始和压缩 IDX 读取，末批处理、异常输入与退出码 |

数值梯度测试对横竖线模型的 114 个参数逐一计算中心差分，步长为 `1e-6`，绝对误差须小于 `1e-7`。
批量更新测试从相同的初始权重出发，分别执行两次独立的单样本更新，将两组权重的均值与批量结果比较。
每个权重的容差为 `1e-13 × (1 + |参考值|)`。

模型测试在构建目录中使用预训练文件的副本。命令行测试在临时目录中生成同一张图片的多种编码，
通过比较预测概率检查解码结果；JPEG 使用测试文件内嵌的压缩样本，避免引入 Pillow 依赖。
测试输出应写入独立路径，避免覆盖 `models/mnist.bin`。

## MNIST 实验

完整训练与评估独立于 CTest。按照 [README 的训练与评估步骤](../../README.md#训练与评估)准备数据。
先用预训练模型预测第一张测试图，再评估全部 10,000 张图片。参考结果为数字 7 和 **97.41%** 的测试准确率。

从头训练时，使用相同的数据顺序、种子、学习率和批大小，记录每轮平均交叉熵与最终测试准确率。
不同平台的浮点计算可能存在细微差异，跨平台验证时应比较损失和准确率，并记录编译器与构建配置。

## 工程检查

| CTest 名称 | 检查内容 |
| --- | --- |
| [cnn_decl_def_check](../../scripts/check_decl_def.py) | 公共函数声明在源码中有对应定义，且扫描结果非空 |
| [cnn_version_consistency](../../scripts/check_version_consistency.py) | CMake、生成的版本头、更新日志和已构建的命令行程序版本一致 |
| [cnn_docs_check](../../scripts/check_docs.py) | 相对链接、标题锚点、代码围栏与 README 文档索引 |
| [cnn_gate_behaviors](../../scripts/tests/test_gate_behaviors.py) | 检查脚本能识别错误样例并返回非零退出码 |
| [cnn_cpack_config](../../scripts/check-cpack-config.py) | 启用安装规则时检查 CPack 配置 |

只修改文档时，可直接运行 `python3 scripts/check_docs.py . --mode all`。
检查脚本使用 UTF-8 输出诊断信息。自测通过 `PYTHONIOENCODING=cp1252` 验证其他控制台编码下的行为。

## 构建与集成验证

| 验证目标 | 操作 |
| --- | --- |
| C 源码与公共头文件 | Linux/macOS 运行 `./scripts/check.sh --enable-tidy`，Windows 运行 `./scripts/check.ps1 -EnableTidy` |
| 静态库与共享库 | 分别运行 `ninja-release` 和 `ninja-shared` 预设，安装到独立前缀 |
| 下游项目 | 运行[安装包测试](cmake.md#安装与下游集成)和[子项目测试](cmake.md#作为子项目使用) |
| 内存与未定义行为 | 在支持的平台运行 `ninja-asan` 预设，检查 AddressSanitizer 和 UBSan 报告 |
| CI 配置 | 运行 `git diff --check` 和 YAML 静态检查 |

[安装包测试](../../tests/package_smoke)使用 C 和 C++ 分别调用安装后的库。
还应直接启动各安装目录下的命令行程序，确认共享库能被找到。
[子项目测试](../../tests/subproject_smoke)校验 `add_subdirectory()` 集成及示例、测试、安装规则的默认开关。
手动验证时记录平台、命令和实际结果。调试入口见 [VS Code 调试说明](../../README.md#在-vs-code-中调试)。

## 编写测试

C 单元测试使用随项目提供的 [Unity](../../tests/vendor/unity)。每个测试程序定义 `setUp()` 和 `tearDown()`，
在 `UNITY_BEGIN()` 与 `UNITY_END()` 之间用 `RUN_TEST()` 注册用例。添加构建目标见[添加测试](cmake.md#添加测试)。

- 公共接口覆盖成功路径与失败路径，尤其要验证失败后模型和输出缓冲区的状态。
- 数值计算覆盖边界值、溢出和不可导点。修复缺陷时添加能复现该问题的测试。
- 工程检查脚本应在独立样例中验证错误输入，检查非零退出码及诊断信息中的文件与行号。
- CI 运行 clang-format、clang-tidy、cppcheck 和 YAML 检查。第三方源码不参与项目的格式和静态分析检查。
  覆盖率可通过 `scripts/coverage_ratchet.py` 单独检查，比较结果时使用相同的平台和工具链。
