#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)
cd "$REPO_ROOT"

usage() {
    cat <<'EOF'
用法: scripts/package.sh [选项]

把 Avalonia 界面、cnn 命令行程序、预训练模型和许可证打包到 dist/。

选项:
  --rid RID           目标运行时标识，默认当前平台（如 linux-x64、win-x64）
  --preset PRESET     构建命令行程序使用的 CMake 预设，默认 ninja-release
  --cli PATH          使用已构建好的 cnn/cnn.exe，跳过 CMake 构建
  --no-cli-build      不重新构建命令行程序，直接使用 build/<preset>/bin/ 下的文件
  -h, --help          显示帮助

跨平台打包时需要用 --cli 指定目标平台的命令行程序。
首次执行 dotnet publish 需要联网还原运行时包。
EOF
}

host_rid() {
    local os arch
    os=$(uname -s)
    arch=$(uname -m)
    case "$os" in
        Linux)
            case "$arch" in
                x86_64) echo "linux-x64" ;;
                aarch64 | arm64) echo "linux-arm64" ;;
                *) echo "linux-$arch" ;;
            esac
            ;;
        Darwin)
            case "$arch" in
                x86_64) echo "osx-x64" ;;
                arm64) echo "osx-arm64" ;;
                *) echo "osx-$arch" ;;
            esac
            ;;
        *)
            echo "$(echo "$os" | tr '[:upper:]' '[:lower:]')-$arch"
            ;;
    esac
}

RID=""
PRESET="ninja-release"
CLI=""
NO_CLI_BUILD=0

while [ "$#" -gt 0 ]; do
    case "$1" in
        --rid)
            [ "$#" -ge 2 ] || { echo "ERROR: --rid 需要参数" >&2; exit 2; }
            RID="$2"
            shift 2
            ;;
        --preset)
            [ "$#" -ge 2 ] || { echo "ERROR: --preset 需要参数" >&2; exit 2; }
            PRESET="$2"
            shift 2
            ;;
        --cli)
            [ "$#" -ge 2 ] || { echo "ERROR: --cli 需要参数" >&2; exit 2; }
            CLI="$2"
            shift 2
            ;;
        --no-cli-build)
            NO_CLI_BUILD=1
            shift
            ;;
        -h | --help)
            usage
            exit 0
            ;;
        *)
            echo "ERROR: 未知参数 $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

HOST_RID=$(host_rid)
if [ -z "$RID" ]; then
    RID="$HOST_RID"
fi

case "$RID" in
    win*)
        CLI_NAME="cnn.exe"
        EXE_NAME="CnnViewer.exe"
        ;;
    *)
        CLI_NAME="cnn"
        EXE_NAME="CnnViewer"
        ;;
esac

if [ -z "$CLI" ]; then
    if [ "$RID" != "$HOST_RID" ]; then
        echo "ERROR: 目标 $RID 与当前主机 $HOST_RID 不同，请用 --cli 指定目标平台的 $CLI_NAME。" >&2
        exit 1
    fi
    if [ "$NO_CLI_BUILD" -eq 0 ]; then
        cmake --preset "$PRESET"
        cmake --build --preset "$PRESET"
    fi
    CLI="$REPO_ROOT/build/$PRESET/bin/$CLI_NAME"
fi
if [ ! -f "$CLI" ]; then
    echo "ERROR: 找不到命令行程序：$CLI" >&2
    exit 1
fi
if ! command -v dotnet >/dev/null 2>&1; then
    echo "ERROR: 未找到 dotnet，请先安装 .NET SDK 并加入 PATH。" >&2
    exit 1
fi

VERSION=$(sed -n 's/^[[:space:]]*VERSION[[:space:]]\{1,\}\([0-9][0-9.]*\)[[:space:]]*$/\1/p' CMakeLists.txt | head -n 1)
if [ -z "$VERSION" ]; then
    echo "ERROR: 无法从 CMakeLists.txt 读取版本号。" >&2
    exit 1
fi

NAME="CnnViewer-$VERSION-$RID"
DIST_DIR="$REPO_ROOT/dist"
STAGE="$DIST_DIR/$NAME"
rm -rf "$STAGE"
mkdir -p "$STAGE/models" "$STAGE/licenses"

dotnet publish samples/AvaloniaViewer/CnnViewer.csproj -c Release -r "$RID" \
    --self-contained true -p:Version="$VERSION" -p:DebugType=None -p:DebugSymbols=false \
    -o "$STAGE"

cp "$CLI" "$STAGE/$CLI_NAME"
if [[ "$RID" != win* ]]; then
    chmod +x "$STAGE/$CLI_NAME"
    if [ -f "$STAGE/$EXE_NAME" ]; then
        chmod +x "$STAGE/$EXE_NAME"
    fi
fi
cp models/mnist.bin "$STAGE/models/mnist.bin"
cp LICENSE "$STAGE/licenses/LICENSE"
cp samples/AvaloniaViewer/README-PACKAGE.txt "$STAGE/README.txt"
if [ -f "build/$PRESET/_deps/cnn_png-src/LICENSE" ]; then
    cp "build/$PRESET/_deps/cnn_png-src/LICENSE" "$STAGE/licenses/LICENSE-libpng"
fi
if [ -f "build/$PRESET/_deps/cnn_jpeg-source/LICENSE.md" ]; then
    cp "build/$PRESET/_deps/cnn_jpeg-source/LICENSE.md" \
        "$STAGE/licenses/LICENSE-libjpeg-turbo"
fi
if [ -f "build/$PRESET/_deps/cnn_zlib-src/LICENSE" ]; then
    cp "build/$PRESET/_deps/cnn_zlib-src/LICENSE" "$STAGE/licenses/LICENSE-zlib"
fi

if [[ "$RID" == win* ]] && command -v zip >/dev/null 2>&1; then
    ARCHIVE="$DIST_DIR/$NAME.zip"
    rm -f "$ARCHIVE"
    (cd "$DIST_DIR" && zip -qr "$NAME.zip" "$NAME")
else
    ARCHIVE="$DIST_DIR/$NAME.tar.gz"
    rm -f "$ARCHIVE"
    tar -czf "$ARCHIVE" -C "$DIST_DIR" "$NAME"
fi

echo "Package directory: $STAGE"
echo "Archive: $ARCHIVE"
ls -lh "$ARCHIVE"
