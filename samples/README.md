# 示例：Avalonia 识别界面

[AvaloniaViewer](AvaloniaViewer) 是一个基于 [Avalonia UI](https://avaloniaui.net/) 的跨平台桌面示例，
封装了项目的 `cnn predict` 命令，让不熟悉命令行的用户也能选择图片、查看运行日志和识别结果。
同一套代码可在 Ubuntu、Windows 和 macOS 上运行。

## 功能

- 选择图片或把图片拖入窗口（PNG、JPEG、BMP、PGM），支持预览 PNG/JPEG/BMP。
- 点击“批量选择...”可一次选中多张图片，列表显示每张图片的识别状态；点击条目可切换预览，
  并在识别结果区查看该张图片的数字卡片。
- 默认自动判断背景明暗，黑底亮字和白底黑字通常都可直接识别；需要时可勾选“强制反色”。
- 一键运行识别，显示完整日志：执行的命令、标准输出、标准错误、退出码与耗时。
- 结果区用数字卡片展示识别结果：每个数字单独显示置信度进度条；低于阈值的数字标黄，
  标题栏同时显示低置信度数量徽标。
- 数字较多时结果区固定最大高度并显示垂直滚动条，不会挤压下方运行日志。
- 运行时显示进度条，可点击“取消”终止识别进程。
- 结果区提供低置信度阈值（50%–95%，默认 70%）和“仅显示低置信度”筛选，
  低于阈值的数字会标黄提示。
- “复制结果”和“复制日志”按钮可将内容写入剪贴板。
- 在“高级设置”浮层中可以手动指定 `cnn` 可执行文件和模型文件的路径，默认会自动定位到
  `build/ninja-release/bin/cnn`（Windows 为 `cnn.exe`）与 `models/mnist.bin`。

## 环境要求

- .NET 8 SDK
- 已构建好的命令行程序 `cnn`（Windows 为 `cnn.exe`）
- 仓库中的预训练模型 `models/mnist.bin`
- Ubuntu 上需要一个图形桌面会话（X11 或 Wayland），首次还原 NuGet 包时需要网络
- Ubuntu 上显示中文建议安装字体：`sudo apt install fonts-noto-cjk`

## 构建并运行

先在项目根目录构建 C++ 程序（详见根目录的 [README](../README.md)）：

```sh
cmake --preset ninja-release
cmake --build --preset ninja-release
```

Linux 上对应的可执行文件是 `build/ninja-release/bin/cnn`，Windows 上为
`build/ninja-release/bin/cnn.exe`。

然后启动 Avalonia 示例：

```sh
dotnet run --project samples/AvaloniaViewer/CnnViewer.csproj -c Release
```

在 Ubuntu 上如缺少 .NET 8 SDK，可按微软文档安装或使用 `dotnet-install.sh`；
也可用 Visual Studio Code 的 C# 扩展或 Visual Studio 2022 打开 `CnnViewer.csproj` 后运行。

## 使用方式

1. 点击“选择图片...”，或直接把图片拖入窗口。
2. 通常不需要操作反色选项；程序会根据背景明暗自动判断，必要时可强制反色。
3. 点击“开始识别”，等待下方显示结果，完整过程记录在“运行日志”中。
   图片中有多个数字时，按从左到右顺序分割识别并拼接显示；数字相互接触或连笔可能影响分割。

界面实际执行的是：

```text
cnn predict -m <模型路径> -i <图片路径> -v [--invert]
```

程序会在仓库中自动查找 `models/mnist.bin` 和构建出的 `cnn`（Windows 下为 `cnn.exe`）；
若查找不到，可打开“高级设置”浮层手动指定。PGM 图片可以正常识别，但 Avalonia 的图像解码器
无法预览它，此时预览区会提示“无法预览”，不影响识别。

## 打包发布

Linux/macOS 使用：

```sh
bash scripts/package.sh
```

Windows PowerShell 使用：

```powershell
./scripts/package.ps1
```

脚本会构建命令行程序、执行 `dotnet publish`（自包含发布，目标机器无需安装 .NET），
并把界面、`cnn`/`cnn.exe`、`models/mnist.bin`、使用说明和许可证整理到
`dist/CnnViewer-<版本>-<RID>/`，同时生成 `.tar.gz`；Windows 目标生成 `.zip`。

可选参数：

- `--rid RID` / `-Rid RID`：指定目标平台，例如 `linux-x64`、`win-x64`；
- `--preset PRESET` / `-Preset PRESET`：指定构建命令行程序的 CMake 预设，默认 `ninja-release`；
- `--cli PATH` / `-Cli PATH`：使用已构建好的目标平台命令行程序，跳过 CMake 构建；
- `--no-cli-build` / `-NoCliBuild`：不重新构建命令行程序，直接使用 `build/<preset>/bin/` 下已有文件。

在 Linux 上打 Windows 包时，需要先准备 Windows 版的 `cnn.exe` 并通过 `--cli` 指定；
首次执行 `dotnet publish` 需要联网还原 .NET 运行时包。

## 自动发布

仓库包含 GitHub Actions 发布流水线 [`.github/workflows/release.yml`](../.github/workflows/release.yml)：

- 推送形如 `v<版本号>` 的 Git tag 时触发（例如项目版本为 `0.1.0` 时推送 `v0.1.0`）；
- tag 会先与 `CMakeLists.txt` 中的项目版本比对，不一致时流水线失败；
- 在 Ubuntu、macOS、Windows 上分别构建并打包，运行 CTest 后上传产物；
- 所有平台完成后自动创建 GitHub Release（已存在时上传/覆盖产物），附件为
  `CnnViewer-<版本>-<RID>.tar.gz` 或 `.zip`。

发布前请先更新 `CMakeLists.txt`、`CHANGELOG.md` 中的版本，再提交并打 tag：

```sh
git tag v0.1.0
git push origin v0.1.0
```
