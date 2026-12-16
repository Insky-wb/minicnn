using System.Collections.ObjectModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Input.Platform;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Platform.Storage;
using Avalonia.Threading;

namespace CnnViewer;

public partial class MainWindow : Window
{
    // 单数字输出含 probability；多位数字输出只有 "Prediction: 5432"，
    // 之后每个数字各有一行 "Digit N: d  probability=..."。
    private static readonly Regex PredictionRegex = new(
        @"Prediction:\s*(\d+)(?:\s*\(([^)]+)\))?(?:\s+probability=([0-9.eE+\-]+))?",
        RegexOptions.Compiled | RegexOptions.CultureInvariant);
    private static readonly Regex DigitRegex = new(
        @"Digit\s+(\d+):\s*(\d+)(?:\s*\([^)]*\))?\s+probability=([0-9.eE+\-]+)",
        RegexOptions.Compiled | RegexOptions.CultureInvariant);
    private static readonly double[] ConfidenceThresholds = { 0.5, 0.6, 0.7, 0.8, 0.9, 0.95 };

    private static readonly IBrush NormalTextBrush = new SolidColorBrush(Color.Parse("#111827"));
    private static readonly IBrush MutedTextBrush = new SolidColorBrush(Color.Parse("#6B7280"));
    private static readonly IBrush WarningTextBrush = new SolidColorBrush(Color.Parse("#B45309"));
    private static readonly IBrush ErrorTextBrush = new SolidColorBrush(Color.Parse("#B91C1C"));
    private static readonly IBrush AccentBrush = new SolidColorBrush(Color.Parse("#2563EB"));
    private static readonly IBrush TileBackgroundBrush = new SolidColorBrush(Color.Parse("#F9FAFB"));
    private static readonly IBrush TileBorderBrush = new SolidColorBrush(Color.Parse("#E5E7EB"));
    private static readonly IBrush WarningBackgroundBrush = new SolidColorBrush(Color.Parse("#FFFBEB"));
    private static readonly IBrush WarningBorderBrush = new SolidColorBrush(Color.Parse("#F59E0B"));

    private sealed record DigitResult(string Digit, string? Name, double Probability);
    private sealed record ResultInfo(string Prediction, List<DigitResult> Digits);

    private readonly ObservableCollection<string> _queueDisplay = new();
    private readonly List<string> _queuePaths = new();
    private readonly List<ResultInfo?> _itemResults = new();
    private readonly List<string?> _itemErrors = new();
    private double _confidenceThreshold = 0.7;

    private bool _running;
    private bool _cancelRequested;
    private Process? _currentProcess;
    private Bitmap? _previewBitmap;
    private string _lastResultCopy = string.Empty;
    private ResultInfo? _currentResult;

    public MainWindow()
    {
        InitializeComponent();
        queueList.ItemsSource = _queueDisplay;
        cmbThreshold.SelectedIndex = 2;
        DragDrop.SetAllowDrop(this, true);
        AddHandler(DragDrop.DragOverEvent, Window_DragOver);
        AddHandler(DragDrop.DropEvent, Window_Drop);
        LoadDefaultPaths();
    }

    private static string ExecutableName => OperatingSystem.IsWindows() ? "cnn.exe" : "cnn";

    private void LoadDefaultPaths()
    {
        string? root = FindRepoRoot();
        if (root is not null)
        {
            string model = Path.Combine(root, "models", "mnist.bin");
            if (File.Exists(model))
                txtModelPath.Text = model;

            string? exe = FindExecutable(root);
            if (exe is not null)
                txtExePath.Text = exe;
        }

        // 发布包中没有仓库的 CMakeLists.txt，按相对程序目录的固定布局查找。
        string[] baseDirs = { AppContext.BaseDirectory, Environment.CurrentDirectory };
        if (string.IsNullOrEmpty(txtModelPath.Text))
        {
            foreach (string baseDir in baseDirs)
            {
                string[] candidates =
                {
                    Path.Combine(baseDir, "models", "mnist.bin"),
                    Path.Combine(baseDir, "share", "cnn", "models", "mnist.bin"),
                };
                string? found = candidates.FirstOrDefault(File.Exists);
                if (found is not null)
                {
                    txtModelPath.Text = found;
                    break;
                }
            }
        }
        if (string.IsNullOrEmpty(txtExePath.Text))
        {
            foreach (string baseDir in baseDirs)
            {
                string[] candidates =
                {
                    Path.Combine(baseDir, ExecutableName),
                    Path.Combine(baseDir, "bin", ExecutableName),
                };
                string? found = candidates.FirstOrDefault(File.Exists);
                if (found is not null)
                {
                    txtExePath.Text = found;
                    break;
                }
            }
        }
    }

    // 从程序所在目录和当前目录向上查找项目根目录（含 CMakeLists.txt 与 src）。
    private static string? FindRepoRoot()
    {
        foreach (string start in new[] { AppContext.BaseDirectory, Environment.CurrentDirectory })
        {
            var dir = new DirectoryInfo(start);
            for (int i = 0; i < 10 && dir is not null; i++, dir = dir.Parent)
            {
                if (File.Exists(Path.Combine(dir.FullName, "CMakeLists.txt")) &&
                    Directory.Exists(Path.Combine(dir.FullName, "src")))
                    return dir.FullName;
            }
        }
        return null;
    }

    private static string? FindExecutable(string root)
    {
        string name = ExecutableName;
        string[] candidates =
        {
            Path.Combine(root, "build", "ninja-release", "bin", name),
            Path.Combine(root, "build", "release", "bin", name),
            Path.Combine(root, "build", "ninja-debug", "bin", name),
            Path.Combine(root, "build", "debug", "bin", name),
            Path.Combine(root, "build", "bin", "Release", name),
            Path.Combine(root, "build", "bin", "Debug", name),
            Path.Combine(root, "install", "bin", name),
        };
        foreach (string candidate in candidates)
        {
            if (File.Exists(candidate))
                return candidate;
        }

        string buildDir = Path.Combine(root, "build");
        if (Directory.Exists(buildDir))
        {
            try
            {
                return Directory
                    .EnumerateFiles(buildDir, name, SearchOption.AllDirectories)
                    .FirstOrDefault();
            }
            catch (IOException)
            {
            }
            catch (UnauthorizedAccessException)
            {
            }
        }

        string? pathVariable = Environment.GetEnvironmentVariable("PATH");
        if (pathVariable is not null)
        {
            foreach (string folder in pathVariable.Split(Path.PathSeparator))
            {
                if (string.IsNullOrWhiteSpace(folder))
                    continue;
                string candidate = Path.Combine(folder.Trim(), name);
                if (File.Exists(candidate))
                    return candidate;
            }
        }
        return null;
    }

    private async Task<string?> PickFileAsync(string title, FilePickerFileType[] types)
    {
        IReadOnlyList<IStorageFile> files = await StorageProvider.OpenFilePickerAsync(
            new FilePickerOpenOptions
            {
                Title = title,
                AllowMultiple = false,
                FileTypeFilter = types,
            });
        return files.Count > 0 ? files[0].TryGetLocalPath() : null;
    }

    private async Task<IReadOnlyList<string>> PickImageFilesAsync(string title, bool multiple)
    {
        IReadOnlyList<IStorageFile> files = await StorageProvider.OpenFilePickerAsync(
            new FilePickerOpenOptions
            {
                Title = title,
                AllowMultiple = multiple,
                FileTypeFilter = new[]
                {
                    new FilePickerFileType("图片文件")
                    {
                        Patterns = new[] { "*.png", "*.jpg", "*.jpeg", "*.bmp", "*.pgm", "*.pnm" },
                    },
                    new FilePickerFileType("所有文件") { Patterns = new[] { "*" } },
                },
            });
        var paths = new List<string>();
        foreach (IStorageFile file in files)
        {
            string? path = file.TryGetLocalPath();
            if (IsSupportedImage(path))
                paths.Add(path!);
        }
        return paths;
    }

    private async void BrowseImage_Click(object? sender, RoutedEventArgs e)
    {
        IReadOnlyList<string> paths = await PickImageFilesAsync("选择图片", multiple: false);
        if (paths.Count > 0)
            SetImageQueue(paths);
    }

    private async void BrowseBatch_Click(object? sender, RoutedEventArgs e)
    {
        IReadOnlyList<string> paths = await PickImageFilesAsync("批量选择图片", multiple: true);
        if (paths.Count > 0)
            SetImageQueue(paths);
    }

    private async void BrowseExe_Click(object? sender, RoutedEventArgs e)
    {
        string? path = await PickFileAsync("选择 cnn 可执行文件", new[]
        {
            new FilePickerFileType("所有文件") { Patterns = new[] { "*" } },
        });
        if (path is not null)
            txtExePath.Text = path;
    }

    private async void BrowseModel_Click(object? sender, RoutedEventArgs e)
    {
        string? path = await PickFileAsync("选择模型文件", new[]
        {
            new FilePickerFileType("模型文件 (*.bin)") { Patterns = new[] { "*.bin" } },
            new FilePickerFileType("所有文件") { Patterns = new[] { "*" } },
        });
        if (path is not null)
            txtModelPath.Text = path;
    }

    private void ResetPaths_Click(object? sender, RoutedEventArgs e)
    {
        txtExePath.Text = string.Empty;
        txtModelPath.Text = string.Empty;
        LoadDefaultPaths();
        AppendLog("已重新自动查找程序与模型路径。");
    }

    private void Advanced_Click(object? sender, RoutedEventArgs e)
    {
        if (!_running)
            settingsOverlay.IsVisible = true;
    }

    private void CloseSettings_Click(object? sender, RoutedEventArgs e)
    {
        settingsOverlay.IsVisible = false;
    }

    private void SetImageQueue(IReadOnlyList<string> paths)
    {
        _queuePaths.Clear();
        _queueDisplay.Clear();
        _itemResults.Clear();
        _itemErrors.Clear();
        foreach (string path in paths)
        {
            _queuePaths.Add(path);
            _queueDisplay.Add(Path.GetFileName(path));
            _itemResults.Add(null);
            _itemErrors.Add(null);
        }
        queuePanel.IsVisible = _queuePaths.Count > 1;
        if (_queuePaths.Count > 0)
        {
            queueList.SelectedIndex = 0;
            ShowQueueItem(0);
            ShowResultForIndex(0);
        }
    }

    private void ShowQueueItem(int index)
    {
        if (index < 0 || index >= _queuePaths.Count)
            return;
        string path = _queuePaths[index];
        txtImagePath.Text = path;
        txtResultFile.Text = Path.GetFileName(path);
        LoadPreview(path);
    }

    private void QueueList_SelectionChanged(object? sender, SelectionChangedEventArgs e)
    {
        if (queueList.SelectedIndex >= 0)
        {
            ShowQueueItem(queueList.SelectedIndex);
            if (!_running)
                ShowResultForIndex(queueList.SelectedIndex);
        }
    }

    private void LoadPreview(string path)
    {
        try
        {
            var bitmap = new Bitmap(path);
            _previewBitmap?.Dispose();
            _previewBitmap = bitmap;
            imgPreview.Source = bitmap;
            txtPreviewHint.IsVisible = false;
        }
        catch (Exception)
        {
            // Avalonia 的图像解码器不支持 PGM，但 cnn 程序仍可识别它。
            _previewBitmap?.Dispose();
            _previewBitmap = null;
            imgPreview.Source = null;
            txtPreviewHint.Text = "无法预览";
            txtPreviewHint.IsVisible = true;
        }
    }

    private static bool IsSupportedImage(string? path)
    {
        if (string.IsNullOrEmpty(path))
            return false;
        string extension = Path.GetExtension(path).ToLowerInvariant();
        return extension is ".png" or ".jpg" or ".jpeg" or ".bmp" or ".pgm" or ".pnm";
    }

    private static List<string> DroppedImageFiles(IDataObject data)
    {
        var paths = new List<string>();
        IEnumerable<IStorageItem>? files = data.GetFiles();
        if (files is null)
            return paths;
        foreach (IStorageItem item in files)
        {
            string? path = item.TryGetLocalPath();
            if (IsSupportedImage(path))
                paths.Add(path!);
        }
        return paths;
    }

    private void Window_DragOver(object? sender, DragEventArgs e)
    {
        e.DragEffects = !_running && DroppedImageFiles(e.Data).Count > 0
            ? DragDropEffects.Copy
            : DragDropEffects.None;
        e.Handled = true;
    }

    private void Window_Drop(object? sender, DragEventArgs e)
    {
        if (!_running)
        {
            List<string> paths = DroppedImageFiles(e.Data);
            if (paths.Count > 0)
                SetImageQueue(paths);
        }
        e.Handled = true;
    }

    private ProcessStartInfo BuildStartInfo(string exePath, string modelPath, string imagePath)
    {
        var startInfo = new ProcessStartInfo
        {
            FileName = exePath,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            CreateNoWindow = true,
            WorkingDirectory = Path.GetDirectoryName(exePath) ?? Environment.CurrentDirectory,
            StandardOutputEncoding = Encoding.UTF8,
            StandardErrorEncoding = Encoding.UTF8,
        };
        startInfo.ArgumentList.Add("predict");
        startInfo.ArgumentList.Add("-m");
        startInfo.ArgumentList.Add(modelPath);
        startInfo.ArgumentList.Add("-i");
        startInfo.ArgumentList.Add(imagePath);
        startInfo.ArgumentList.Add("-v");
        if (chkInvert.IsChecked == true)
            startInfo.ArgumentList.Add("--invert");
        return startInfo;
    }

    private async void Run_Click(object? sender, RoutedEventArgs e)
    {
        if (_running)
            return;

        if (_queuePaths.Count == 0)
        {
            const string message = "请先选择图片。";
            AppendLog(message);
            SetResult("无法开始", message, success: false);
            return;
        }

        string exePath = (txtExePath.Text ?? string.Empty).Trim();
        string modelPath = (txtModelPath.Text ?? string.Empty).Trim();
        if (!ValidateExecutableAndModel(exePath, modelPath, out string inputError))
        {
            AppendLog(inputError);
            SetResult("无法开始", inputError, success: false);
            return;
        }

        var targets = new List<string>(_queuePaths);
        bool batch = targets.Count > 1;
        int successCount = 0;
        int failureCount = 0;
        SetRunning(true);
        _cancelRequested = false;
        settingsOverlay.IsVisible = false;
        for (int i = 0; i < targets.Count; ++i)
        {
            if (i < _queueDisplay.Count)
                _queueDisplay[i] = Path.GetFileName(targets[i]);
            if (i < _itemResults.Count)
            {
                _itemResults[i] = null;
                _itemErrors[i] = null;
            }
        }

        try
        {
            for (int i = 0; i < targets.Count; ++i)
            {
                if (_cancelRequested)
                    break;

                string imagePath = targets[i];
                if (!File.Exists(imagePath))
                {
                    failureCount++;
                    AppendLog($"图片不存在：{imagePath}");
                    SetQueueStatus(i, "失败：文件不存在");
                    SetItemError(i, $"图片不存在：{imagePath}");
                    if (!batch)
                        SetResult("识别失败", $"图片不存在：{imagePath}", success: false);
                    continue;
                }

                if (batch)
                {
                    SetResult($"正在识别 {i + 1}/{targets.Count}...",
                        $"正在处理：{Path.GetFileName(imagePath)}", success: true);
                }
                else
                {
                    SetResult("识别中...", "正在运行 cnn 程序，请稍候。", success: true);
                }
                AppendLog($"开始识别：{imagePath}");
                var stopwatch = Stopwatch.StartNew();

                try
                {
                    ProcessStartInfo startInfo = BuildStartInfo(exePath, modelPath, imagePath);
                    AppendLog("> " + FormatCommand(startInfo));

                    using Process? process = Process.Start(startInfo);
                    if (process is null)
                    {
                        failureCount++;
                        AppendLog("无法启动 cnn 进程。");
                        SetQueueStatus(i, "失败：无法启动");
                        SetItemError(i, "无法启动 cnn 进程。");
                        if (!batch)
                            SetResult("识别失败", "无法启动 cnn 进程。", success: false);
                        continue;
                    }

                    _currentProcess = process;
                    Task<string> outputTask = process.StandardOutput.ReadToEndAsync();
                    Task<string> errorTask = process.StandardError.ReadToEndAsync();
                    await process.WaitForExitAsync();
                    _currentProcess = null;
                    string output = await outputTask;
                    string error = await errorTask;
                    stopwatch.Stop();

                    if (!string.IsNullOrWhiteSpace(output))
                        AppendLog(output.TrimEnd());
                    if (!string.IsNullOrWhiteSpace(error))
                        AppendLog(error.TrimEnd());
                    AppendLog($"进程退出码：{process.ExitCode}，耗时 {stopwatch.Elapsed.TotalSeconds:F2} 秒");

                    if (_cancelRequested)
                    {
                        AppendLog("识别已取消。");
                        SetQueueStatus(i, "已取消");
                        SetItemError(i, "识别任务已由用户取消。");
                        if (!batch)
                            SetResult("已取消", "识别任务已由用户取消。", success: false);
                        break;
                    }
                    if (process.ExitCode != 0)
                    {
                        failureCount++;
                        SetQueueStatus(i, $"失败（退出码 {process.ExitCode}）");
                        string message = $"程序退出码为 {process.ExitCode}，详情见运行日志。";
                        SetItemError(i, message);
                        if (!batch)
                            SetResult("识别失败", message, success: false);
                        continue;
                    }

                    ResultInfo? resultInfo = ParseOutput(output);
                    if (resultInfo is null)
                    {
                        failureCount++;
                        SetQueueStatus(i, "未能解析结果");
                        string message = "程序运行成功，但没有找到预测结果，详情见运行日志。";
                        SetItemError(i, message);
                        if (!batch)
                            SetResult("未能解析结果", message, success: false);
                        continue;
                    }

                    successCount++;
                    if (i < _itemResults.Count)
                        _itemResults[i] = resultInfo;
                    SetQueueStatus(i, DescribeResult(resultInfo));
                    AppendLog("识别完成。");
                    if (!batch)
                        ShowResultInfo(resultInfo);
                }
                catch (Exception ex)
                {
                    stopwatch.Stop();
                    failureCount++;
                    AppendLog(ex.ToString());
                    SetQueueStatus(i, "失败：" + ex.Message);
                    SetItemError(i, ex.Message);
                    if (!batch)
                        SetResult("运行失败", ex.Message, success: false);
                }
                finally
                {
                    _currentProcess = null;
                }
            }

            if (batch)
            {
                if (_cancelRequested)
                    SetResult("批量识别已取消",
                        $"已完成 {successCount} 张，失败 {failureCount} 张（共 {targets.Count} 张）。",
                        success: false);
                else if (successCount == 0)
                    SetResult($"批量识别完成（0/{targets.Count}）",
                        "全部图片识别失败，详情见上方列表和运行日志。", success: false);
                else
                {
                    int selected = queueList.SelectedIndex;
                    if (selected < 0 || selected >= _itemResults.Count ||
                        _itemResults[selected] is null)
                    {
                        selected = 0;
                        while (selected < _itemResults.Count && _itemResults[selected] is null)
                            selected++;
                    }
                    if (selected < _queuePaths.Count)
                    {
                        if (queueList.SelectedIndex != selected)
                            queueList.SelectedIndex = selected;
                        ShowQueueItem(selected);
                        ShowResultForIndex(selected);
                    }
                    AppendLog($"批量识别完成：成功 {successCount} 张，失败 {failureCount} 张。");
                }
            }
        }
        finally
        {
            _currentProcess = null;
            SetRunning(false);
        }
    }

    private void Cancel_Click(object? sender, RoutedEventArgs e)
    {
        if (!_running || _currentProcess is null)
            return;
        _cancelRequested = true;
        AppendLog("正在取消识别...");
        try
        {
            if (!_currentProcess.HasExited)
                _currentProcess.Kill(entireProcessTree: true);
        }
        catch (InvalidOperationException)
        {
            // 进程可能恰好已经退出。
        }
        catch (Exception ex)
        {
            AppendLog($"取消失败：{ex.Message}");
        }
    }

    private void ClearLog_Click(object? sender, RoutedEventArgs e)
    {
        txtLog.Text = string.Empty;
        SetResult("尚未运行", string.Empty, success: true);
    }

    private async void CopyResult_Click(object? sender, RoutedEventArgs e)
    {
        await CopyToClipboardAsync(_lastResultCopy);
    }

    private async void CopyLog_Click(object? sender, RoutedEventArgs e)
    {
        await CopyToClipboardAsync(txtLog.Text ?? string.Empty);
    }

    private async Task CopyToClipboardAsync(string text)
    {
        if (string.IsNullOrEmpty(text))
            return;
        IClipboard? clipboard = TopLevel.GetTopLevel(this)?.Clipboard;
        if (clipboard is null)
        {
            AppendLog("剪贴板不可用。");
            return;
        }
        try
        {
            await clipboard.SetTextAsync(text);
            AppendLog("已复制到剪贴板。");
        }
        catch (Exception ex)
        {
            AppendLog($"复制失败：{ex.Message}");
        }
    }

    private static bool ValidateExecutableAndModel(string exePath, string modelPath, out string error)
    {
        error = string.Empty;
        if (string.IsNullOrWhiteSpace(exePath) || !File.Exists(exePath))
            error = "未找到 cnn 可执行文件，请先构建项目，或在“高级设置”中指定程序路径。";
        else if (string.IsNullOrWhiteSpace(modelPath) || !File.Exists(modelPath))
            error = "未找到模型文件，请在“高级设置”中指定 models/mnist.bin 的路径。";
        return error.Length == 0;
    }

    private static string FormatCommand(ProcessStartInfo info)
    {
        var parts = new List<string> { Quote(info.FileName) };
        parts.AddRange(info.ArgumentList.Select(Quote));
        return string.Join(" ", parts);
    }

    private static string Quote(string value)
    {
        if (string.IsNullOrEmpty(value))
            return "\"\"";
        bool needQuote = value.Any(char.IsWhiteSpace) || value.Contains('"');
        return needQuote ? "\"" + value.Replace("\"", "\\\"") + "\"" : value;
    }

    private static string DescribeResult(ResultInfo result)
    {
        if (result.Digits.Count == 1)
        {
            DigitResult digit = result.Digits[0];
            string label = string.IsNullOrEmpty(digit.Name) ? digit.Digit : $"{digit.Digit} {digit.Name}";
            return $"预测 {label}（{digit.Probability * 100:0.##}%）";
        }
        return $"预测数字串 {string.Concat(result.Digits.Select(digit => digit.Digit))}";
    }

    private void AddDigitTile(string digit, string? name, double probability)
    {
        bool low = probability < _confidenceThreshold;
        var digitText = new TextBlock
        {
            Text = digit,
            FontSize = 30,
            FontWeight = FontWeight.SemiBold,
            Foreground = low ? WarningTextBrush : NormalTextBrush,
            HorizontalAlignment = HorizontalAlignment.Center,
        };
        var stack = new StackPanel { Spacing = 2 };
        stack.Children.Add(digitText);
        if (!string.IsNullOrEmpty(name))
        {
            stack.Children.Add(new TextBlock
            {
                Text = name,
                FontSize = 10,
                Foreground = MutedTextBrush,
                HorizontalAlignment = HorizontalAlignment.Center,
            });
        }
        // 用固定宽度的轨道和填充条绘制置信度，避免进度条控件在卡片内被错误拉伸。
        const double barWidth = 54;
        double value = Math.Clamp(probability, 0, 1);
        var bar = new Grid
        {
            Height = 4,
            Width = barWidth,
            HorizontalAlignment = HorizontalAlignment.Center,
            Margin = new Thickness(0, 4, 0, 4),
        };
        bar.Children.Add(new Border
        {
            Background = TileBorderBrush,
            CornerRadius = new CornerRadius(2),
        });
        bar.Children.Add(new Border
        {
            Width = Math.Max(2, value * barWidth),
            HorizontalAlignment = HorizontalAlignment.Left,
            Background = low ? WarningBorderBrush : AccentBrush,
            CornerRadius = new CornerRadius(2),
        });
        stack.Children.Add(bar);
        stack.Children.Add(new TextBlock
        {
            Text = $"{probability * 100:0.#}%",
            FontSize = 11,
            Foreground = low ? WarningTextBrush : MutedTextBrush,
            HorizontalAlignment = HorizontalAlignment.Center,
        });
        resultPanel.Children.Add(new Border
        {
            Width = 82,
            Margin = new Thickness(0, 0, 10, 8),
            Padding = new Thickness(8, 8, 8, 6),
            CornerRadius = new CornerRadius(8),
            BorderThickness = new Thickness(1),
            BorderBrush = low ? WarningBorderBrush : TileBorderBrush,
            Background = low ? WarningBackgroundBrush : TileBackgroundBrush,
            Child = stack,
        });
    }

    private ResultInfo? ParseOutput(string output)
    {
        Match match = PredictionRegex.Match(output);
        if (!match.Success)
            return null;

        string classId = match.Groups[1].Value;
        string name = match.Groups[2].Value;
        var digits = new List<DigitResult>();
        if (match.Groups[3].Success)
        {
            if (!TryParseProbability(match.Groups[3].Value, out double probability))
                return null;
            digits.Add(new DigitResult(classId, string.IsNullOrEmpty(name) ? null : name, probability));
        }
        else
        {
            foreach (Match digitMatch in DigitRegex.Matches(output))
            {
                if (!TryParseProbability(digitMatch.Groups[3].Value, out double probability))
                    continue;
                digits.Add(new DigitResult(digitMatch.Groups[2].Value, null, probability));
            }
        }
        if (digits.Count == 0)
            return null;

        string prediction = match.Groups[3].Success
            ? (string.IsNullOrEmpty(name)
                ? $"预测类别：{classId}"
                : $"预测类别：{classId}（{name}）")
            : $"预测数字串：{classId}";
        return new ResultInfo(prediction, digits);
    }

    private void ShowResultInfo(ResultInfo result)
    {
        _currentResult = result;
        UpdateResultTiles();
        ResetResultScroll();
    }

    private void ShowResultForIndex(int index)
    {
        if (index < 0 || index >= _itemResults.Count)
            return;
        if (_itemResults[index] is ResultInfo result)
        {
            ShowResultInfo(result);
            return;
        }
        if (!string.IsNullOrEmpty(_itemErrors[index]))
        {
            SetResult("识别失败", _itemErrors[index]!, success: false);
            return;
        }
        SetResult("尚未运行", string.Empty, success: true);
    }

    private void UpdateResultTiles()
    {
        if (_currentResult is null)
            return;

        bool lowOnly = chkLowOnly.IsChecked == true;
        int lowCount = 0;
        int shown = 0;
        resultPanel.Children.Clear();
        foreach (DigitResult digit in _currentResult.Digits)
        {
            bool low = digit.Probability < _confidenceThreshold;
            if (low)
                lowCount++;
            if (lowOnly && !low)
                continue;
            AddDigitTile(digit.Digit, digit.Name, digit.Probability);
            shown++;
        }

        if (shown == 0)
        {
            txtResult.Text = "没有低置信度的数字";
            txtResult.FontSize = 16;
            txtResult.Foreground = MutedTextBrush;
            txtResult.IsVisible = true;
            txtResultDetail.IsVisible = false;
            resultPanel.IsVisible = false;
        }
        else
        {
            txtResult.IsVisible = false;
            txtResultDetail.IsVisible = false;
            resultPanel.IsVisible = true;
        }
        resultBadge.IsVisible = lowCount > 0;
        if (lowCount > 0)
            txtResultBadge.Text = $"{lowCount} 个低置信度";

        var copyLines = new List<string> { _currentResult.Prediction };
        foreach (DigitResult digit in _currentResult.Digits)
        {
            string suffix = digit.Probability < _confidenceThreshold ? "，偏低" : string.Empty;
            copyLines.Add($"{digit.Digit}（{digit.Probability * 100:0.##}%{suffix}）");
        }
        _lastResultCopy = string.Join(Environment.NewLine, copyLines);
    }

    private static bool TryParseProbability(string text, out double probability)
    {
        return double.TryParse(text, NumberStyles.Float, CultureInfo.InvariantCulture,
            out probability);
    }

    private void Threshold_SelectionChanged(object? sender, SelectionChangedEventArgs e)
    {
        int index = cmbThreshold.SelectedIndex;
        if (index >= 0 && index < ConfidenceThresholds.Length)
            _confidenceThreshold = ConfidenceThresholds[index];
        UpdateResultTiles();
    }

    private void LowOnly_Click(object? sender, RoutedEventArgs e)
    {
        UpdateResultTiles();
    }

    private void SetResult(string title, string detail, bool success, bool warning = false)
    {
        _currentResult = null;
        txtResult.Text = title;
        txtResult.FontSize = 22;
        txtResultDetail.Text = detail;
        txtResult.IsVisible = true;
        txtResultDetail.IsVisible = !string.IsNullOrEmpty(detail);
        txtResult.Foreground = success
            ? (warning ? WarningTextBrush : NormalTextBrush)
            : ErrorTextBrush;
        txtResultDetail.Foreground = success
            ? (warning ? WarningTextBrush : MutedTextBrush)
            : ErrorTextBrush;
        resultPanel.IsVisible = false;
        resultPanel.Children.Clear();
        resultBadge.IsVisible = false;
        _lastResultCopy = string.IsNullOrEmpty(detail) ? title : $"{title}{Environment.NewLine}{detail}";
        ResetResultScroll();
    }

    private void ResetResultScroll()
    {
        Dispatcher.UIThread.Post(
            () => resultScroll.Offset = new Vector(0, 0),
            DispatcherPriority.Background);
    }

    private void SetQueueStatus(int index, string status)
    {
        if (index < 0 || index >= _queueDisplay.Count || index >= _queuePaths.Count)
            return;
        string display = $"{Path.GetFileName(_queuePaths[index])}  →  {status}";
        if (display.Length > 38)
            display = display[..37] + "…";
        _queueDisplay[index] = display;
    }

    private void SetItemError(int index, string message)
    {
        if (index >= 0 && index < _itemErrors.Count)
            _itemErrors[index] = message;
    }

    private void SetRunning(bool running)
    {
        _running = running;
        btnRun.IsEnabled = !running;
        btnCancel.IsEnabled = running;
        btnBrowseImage.IsEnabled = !running;
        btnBrowseBatch.IsEnabled = !running;
        btnAdvanced.IsEnabled = !running;
        btnBrowseExe.IsEnabled = !running;
        btnBrowseModel.IsEnabled = !running;
        btnAutoPaths.IsEnabled = !running;
        btnClearLog.IsEnabled = !running;
        chkInvert.IsEnabled = !running;
        cmbThreshold.IsEnabled = !running;
        chkLowOnly.IsEnabled = !running;
        queueList.IsEnabled = !running;
        btnRun.Content = running ? "识别中..." : "开始识别";
        progress.IsVisible = running;
    }

    private void AppendLog(string message)
    {
        string stamp = DateTime.Now.ToString("HH:mm:ss", CultureInfo.InvariantCulture);
        txtLog.Text = (txtLog.Text ?? string.Empty) +
                      $"[{stamp}] {message}{Environment.NewLine}";
        Dispatcher.UIThread.Post(
            () => logScroll.Offset = new Vector(logScroll.Offset.X, logScroll.Extent.Height),
            DispatcherPriority.Background);
    }
}
