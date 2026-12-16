# 编码规范

本指南描述项目使用的 C 编码约定。它刻意保持简短：编译器标志与
`.clang-format`/`.clang-tidy` 文件是可强制执行的基线，本文档记录工具无法
检查的选型背后的意图。

## 语言

- C11，以 CMake 目标特性 `c_std_11` 表达。
- 保持公共代码在 MSVC、GCC、Clang 和 AppleClang 之间可移植。将编译器特定构造隔离在 `include/cnn/compiler.h` 的宏之后，而不是到处散布 `#ifdef` 块。

## 命名

| 对象 | 约定 | 示例 |
| --- | --- | --- |
| 文件与目录 | snake_case | `cnn.c`、`compiler.h` |
| 函数与变量 | snake_case，公共函数以 `cnn_` 开头 | `cnn_predict`、`pool_window` |
| 公共类型 | 以 `cnn_` 开头，描述对象或用途 | `cnn_model`、`cnn_batch_t`、`cnn_status_t` |
| 宏与常量 | UPPER_SNAKE_CASE | `CNN_API`、`CNN_VERSION_MAJOR` |
| Include guards | `CNN_<FILE>_H` | `CNN_COMPILER_H` |

函数式宏使用 UPPER_SNAKE_CASE 书写，函数使用 snake_case。这一区别十分关键：`scripts/check_decl_def.py` 依靠它来区分宏（如 `CNN_DEPRECATED(...)`）与已声明的公共函数。

## 头文件组织

- 公共的跨模块接口位于 `include/cnn/` 下。
- 为每个公共头文件提供名为 `CNN_<FILE>_H` 的 include guard。
- 用 `extern "C"` guard 保持公共头文件可供 C++ 调用方使用。
- 公共头文件只包含它需要的内容。
- 实现私有头文件位于 `src/` 下与其源文件相邻的位置，绝不泄漏到 `include/`。

## 计算代码的可读性

- 让调用顺序反映算法顺序。例如 `cnn_forward` 依次提取特征、计算全连接得分、归一化。
  将单个窗口的计算放在 `pool_window`，外层循环只负责遍历通道和空间位置。
- 同一数学对象在前向和反向使用相同的下标顺序。例如 `model->weight[c][i]` 对应
  `gradient->weight[c][i]`。保留公式中常见的短下标，用完整名称描述维度和中间结果。
- 按校验、计算、提交分段。遇到无效输入尽早返回，把需要一起释放的资源放在同一作用域。
  用空行分隔这些步骤，注释说明并列值处理、数值稳定性和提交时机等约束。

## 格式与静态分析

- `clang-format`（LLVM 基础风格、4 空格缩进、100 列）是格式化的权威。检查脚本运行 `clang-format --dry-run --Werror`。
- `clang-tidy` 在 CI 中以警告即错误运行。本地运行用 `./scripts/check.ps1 -EnableTidy`（Windows）或 `./scripts/check.sh --enable-tidy`（Linux/macOS）。
- `tests/vendor/` 下的第三方 vendored 代码不参与 `clang-format`、`clang-tidy` 和 `cppcheck` 检查。不要手工格式化或手工修复 vendored 代码。

## 注释与 API 文档

- 公共头文件用 Doxygen `/** ... */` 注释记录模块、类型与函数契约。
- 每个公共函数都有一行 `@brief`。非 void 函数有 `@return`，描述每个返回值。`@param` 条目记录 NULL 约束、有效范围、借用指针与拥有指针，以及输出参数的失败状态。
- 结构体与枚举字段仅在含义、单位、范围或所有权从名称看不明显时，才加行尾 `/**< ... */` 注释。
- 实现中的注释用简体中文，紧贴相关代码。优先说明约束、特殊情况和改变顺序的后果，省略从命名就能读出的操作。
- 公式里的符号应能对应到代码变量。涉及数组时说明下标顺序和单位，涉及借用的缓冲区时说明数据何时失效。

## 所有权与错误处理

- 明确所有权：负责分配的函数负责释放，除非所有权被转移并在头文件中记录。
- 优先用状态码报告错误，用输出参数传递结果。例如 `cnn_predict_ex` 只在成功时写入概率数组。

## 文件编码

源文件为 UTF-8 编码，使用 LF 行尾（由 `.gitattributes` 强制执行）。
