# 0001 C11 与 CMake 工具链策略

## 背景

核心库可独立构建，也可由其他项目通过 CMake 引入。Windows、Linux 和 macOS 上的编译器、
SDK 和编辑器各不相同。编译器与代码分析工具需要使用相同的语言标准、宏定义和头文件搜索路径。

## 备选方案

- 在各平台的 IDE 工程中分别维护构建参数。开发者可以使用熟悉的工具，但每次调整依赖都要同步多份配置。
- 统一使用 Ninja。编译数据库的位置可预测，但希望使用 Visual Studio 或 Xcode 生成器的项目需要单独配置。
- 用 CMake 目标声明编译要求，提供 Ninja 预设和允许自行选择生成器的预设。

## 决策

在 [CMakeLists.txt](../../CMakeLists.txt) 中为核心库公开声明 `c_std_11`，通过目标传递头文件目录与编译定义。
[构建预设](../../CMakePresets.json)中的 `ninja-*` 供日常开发和 CI 使用。
`debug`、`release` 等预设由调用方选择生成器。编译器和 SDK 的本机路径放在用户预设或环境变量中。

## 影响

链接 `Cnn::cnn_core` 的 C 目标会继承 C11 要求。VS Code 默认使用 `ninja-debug`，
clangd 从 `build/ninja-debug/compile_commands.json` 读取编译参数。
切换生成器时应使用独立构建目录，并为编辑器选择对应的编译配置。操作步骤见 [CMake 指南](../guides/cmake.md)。
