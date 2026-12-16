param(
    [string]$Rid = "",
    [string]$Preset = "ninja-release",
    [string]$Cli = "",
    [switch]$NoCliBuild
)

$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent $scriptDir
Set-Location $repoRoot

function Show-Usage {
    Write-Host "用法: ./scripts/package.ps1 [-Rid <RID>] [-Preset <预设>] [-Cli <路径>] [-NoCliBuild]"
    Write-Host "把 Avalonia 界面、cnn 命令行程序、预训练模型和许可证打包到 dist/。"
    Write-Host "跨平台打包时需要用 -Cli 指定目标平台的 cnn/cnn.exe。"
}

function Get-HostRid {
    $arch = if ([System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture -eq
        [System.Runtime.InteropServices.Architecture]::Arm64) { "arm64" } else { "x64" }
    if ([System.Runtime.InteropServices.RuntimeInformation]::IsOSPlatform(
            [System.Runtime.InteropServices.OSPlatform]::Windows)) {
        return "win-$arch"
    }
    if ([System.Runtime.InteropServices.RuntimeInformation]::IsOSPlatform(
            [System.Runtime.InteropServices.OSPlatform]::OSX)) {
        return "osx-$arch"
    }
    return "linux-$arch"
}

if ($Rid -eq "") { $Rid = Get-HostRid }
$hostRid = Get-HostRid
$isWin = $Rid.StartsWith("win")
if ($isWin) {
    $cliName = "cnn.exe"
    $exeName = "CnnViewer.exe"
} else {
    $cliName = "cnn"
    $exeName = "CnnViewer"
}

if ($Cli -eq "") {
    if ($Rid -ne $hostRid) {
        throw "目标 $Rid 与当前主机 $hostRid 不同，请用 -Cli 指定目标平台的 $cliName。"
    }
    if (-not $NoCliBuild) {
        cmake --preset $Preset
        if ($LASTEXITCODE -ne 0) { throw "CMake 配置失败" }
        cmake --build --preset $Preset
        if ($LASTEXITCODE -ne 0) { throw "CMake 构建失败" }
    }
    $Cli = Join-Path "build/$Preset/bin" $cliName
}
if (-not (Test-Path $Cli)) { throw "找不到命令行程序：$Cli" }
if (-not (Get-Command dotnet -ErrorAction SilentlyContinue)) {
    throw "未找到 dotnet，请先安装 .NET SDK 并加入 PATH。"
}

$match = Select-String -Path "CMakeLists.txt" -Pattern '^\s*VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)' |
    Select-Object -First 1
if (-not $match) { throw "无法从 CMakeLists.txt 读取版本号。" }
$version = $match.Matches[0].Groups[1].Value

$name = "CnnViewer-$version-$Rid"
$distDir = Join-Path $repoRoot "dist"
$stage = Join-Path $distDir $name
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force -Path (Join-Path $stage "models"), (Join-Path $stage "licenses") | Out-Null

dotnet publish samples/AvaloniaViewer/CnnViewer.csproj -c Release -r $Rid `
    --self-contained true "-p:Version=$version" "-p:DebugType=None" "-p:DebugSymbols=false" `
    -o $stage
if ($LASTEXITCODE -ne 0) { throw "dotnet publish 失败" }

Copy-Item $Cli (Join-Path $stage $cliName) -Force
Copy-Item models/mnist.bin (Join-Path $stage "models/mnist.bin") -Force
Copy-Item LICENSE (Join-Path $stage "licenses/LICENSE") -Force
Copy-Item samples/AvaloniaViewer/README-PACKAGE.txt (Join-Path $stage "README.txt") -Force

$pngLicense = "build/$Preset/_deps/cnn_png-src/LICENSE"
if (Test-Path $pngLicense) {
    Copy-Item $pngLicense (Join-Path $stage "licenses/LICENSE-libpng") -Force
}
$jpegLicense = "build/$Preset/_deps/cnn_jpeg-source/LICENSE.md"
if (Test-Path $jpegLicense) {
    Copy-Item $jpegLicense (Join-Path $stage "licenses/LICENSE-libjpeg-turbo") -Force
}
$zlibLicense = "build/$Preset/_deps/cnn_zlib-src/LICENSE"
if (Test-Path $zlibLicense) {
    Copy-Item $zlibLicense (Join-Path $stage "licenses/LICENSE-zlib") -Force
}

if ($isWin) {
    $archive = Join-Path $distDir "$name.zip"
    if (Test-Path $archive) { Remove-Item $archive -Force }
    Compress-Archive -Path $stage -DestinationPath $archive -Force
} else {
    $archive = Join-Path $distDir "$name.tar.gz"
    if (Test-Path $archive) { Remove-Item $archive -Force }
    tar -czf $archive -C $distDir $name
    if ($LASTEXITCODE -ne 0) { throw "打包归档失败" }
}

Write-Host "Package directory: $stage"
Write-Host "Archive: $archive"
