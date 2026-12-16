"""使用临时生成的图片和 IDX 文件，离线验证命令行。"""
import base64
import gzip
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

# 8×8 单张横线的 RGB JPEG，用于验证有损格式的解码（不依赖 Pillow）。
JPEG_LINE = base64.b64decode(
    """
    /9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAIBAQEBAQIBAQECAgICAgQDAgICAgUEBAMEBgUGBgYFBg
    YGBwkIBgcJBwYGCAsICQoKCgoKBggLDAsKDAkKCgr/2wBDAQICAgICAgUDAwUKBwYHCgoKCgoKCgoK
    CgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgr/wAARCAAIAAgDAREAAhEBAx
    EB/8QAHwAAAQUBAQEBAQEAAAAAAAAAAAECAwQFBgcICQoL/8QAtRAAAgEDAwIEAwUFBAQAAAF9AQID
    AAQRBRIhMUEGE1FhByJxFDKBkaEII0KxwRVS0fAkM2JyggkKFhcYGRolJicoKSo0NTY3ODk6Q0RFRk
    dISUpTVFVWV1hZWmNkZWZnaGlqc3R1dnd4eXqDhIWGh4iJipKTlJWWl5iZmqKjpKWmp6ipqrKztLW2
    t7i5usLDxMXGx8jJytLT1NXW19jZ2uHi4+Tl5ufo6erx8vP09fb3+Pn6/8QAHwEAAwEBAQEBAQEBAQ
    AAAAAAAAECAwQFBgcICQoL/8QAtREAAgECBAQDBAcFBAQAAQJ3AAECAxEEBSExBhJBUQdhcRMiMoEI
    FEKRobHBCSMzUvAVYnLRChYkNOEl8RcYGRomJygpKjU2Nzg5OkNERUZHSElKU1RVVldYWVpjZGVmZ2
    hpanN0dXZ3eHl6goOEhYaHiImKkpOUlZaXmJmaoqOkpaanqKmqsrO0tba3uLm6wsPExcbHyMnK0tPU
    1dbX2Nna4uPk5ebn6Onq8vP09fb3+Pn6/9oADAMBAAIRAxEAPwD8fv8AhY3/AASy/wCjN/2gP/EltD
    /+YygD/9k=
    """
)

# 同一张横线反色后的 JPEG，配合 --invert 应得到同样的分类。
JPEG_LINE_INVERTED = base64.b64decode(
    """
    /9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAIBAQEBAQIBAQECAgICAgQDAgICAgUEBAMEBgUGBgYFBg
    YGBwkIBgcJBwYGCAsICQoKCgoKBggLDAsKDAkKCgr/2wBDAQICAgICAgUDAwUKBwYHCgoKCgoKCgoK
    CgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgr/wAARCAAIAAgDAREAAhEBAx
    EB/8QAHwAAAQUBAQEBAQEAAAAAAAAAAAECAwQFBgcICQoL/8QAtRAAAgEDAwIEAwUFBAQAAAF9AQID
    AAQRBRIhMUEGE1FhByJxFDKBkaEII0KxwRVS0fAkM2JyggkKFhcYGRolJicoKSo0NTY3ODk6Q0RFRk
    dISUpTVFVWV1hZWmNkZWZnaGlqc3R1dnd4eXqDhIWGh4iJipKTlJWWl5iZmqKjpKWmp6ipqrKztLW2
    t7i5usLDxMXGx8jJytLT1NXW19jZ2uHi4+Tl5ufo6erx8vP09fb3+Pn6/8QAHwEAAwEBAQEBAQEBAQ
    AAAAAAAAECAwQFBgcICQoL/8QAtREAAgECBAQDBAcFBAQAAQJ3AAECAxEEBSExBhJBUQdhcRMiMoEI
    FEKRobHBCSMzUvAVYnLRChYkNOEl8RcYGRomJygpKjU2Nzg5OkNERUZHSElKU1RVVldYWVpjZGVmZ2
    hpanN0dXZ3eHl6goOEhYaHiImKkpOUlZaXmJmaoqOkpaanqKmqsrO0tba3uLm6wsPExcbHyMnK0tPU
    1dbX2Nna4uPk5ebn6Onq8vP09fb3+Pn6/9oADAMBAAIRAxEAPwD9ff8AhXP/AAVN/wCjyP2f/wDxGn
    XP/mzoA//Z
    """
)


def run(*args, code=0):
    result = subprocess.run([sys.argv[1], *args], capture_output=True, encoding="utf-8",
                            errors="replace", timeout=60)
    if result.returncode != code:
        raise RuntimeError((args, result.returncode, result.stdout, result.stderr))
    return result.stdout


def chunk(name, data):
    return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))


def images(folder, model):
    # 同一张横线的不同编码必须得到相同的概率，包含缩放和反色。
    rows = [bytes([255 if y == 3 else 0] * 8) for y in range(8)]
    pixels = b"".join(rows)
    path = folder / "image"
    pgm = b"P5\n# test\n8 8\n255\n" + pixels
    path.write_bytes(pgm)
    args = ("predict", "--model", model, "--input", path, "-v")
    expected = run(*args)
    assert "Prediction: 0" in expected and "P(1)" in expected
    path.write_bytes(b"P2\n8 8\n255\n" + b" ".join(str(255-x).encode() for x in pixels))
    assert run(*args, "--invert") == expected
    assert run(*args) == expected
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 8, 8, 8, 0, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(b"".join(b"\0" + row for row in rows))) + chunk(b"IEND", b""))
    bmp = (struct.pack("<2sIHHIIiiHHIIiiII", b"BM", 54+192, 0, 0, 54, 40, 8, 8, 1, 24, 0, 192, 0, 0, 0, 0)
           + b"".join(row*3 for row in reversed(rows)))
    palette = bytes([0, 0, 0, 0, 255, 255, 255, 0])
    indexed = (struct.pack("<2sIHHIIiiHHIIiiII", b"BM", 126, 0, 0, 62, 40, 8, -8, 1, 8, 0, 64, 0, 0, 2, 0)
               + palette + bytes(x // 255 for x in pixels))
    rgba = (struct.pack("<2sIHHIIiiHHIIiiII", b"BM", 310, 0, 0, 54, 40, 8, -8, 1, 32, 0, 256, 0, 0, 0, 0)
            + b"".join(row * 4 for row in rows))
    wide = b"P5\r\n8 8\r\n65535\r\n" + b"".join(bytes([x, x]) for x in pixels)
    for data in (png, bmp, indexed, rgba, wide, b"P5\n16 16\n255\n" + b"".join(row*4 for row in rows)):
        path.write_bytes(data)
        assert run(*args) == expected
    # JPEG 有损，分类应保持一致，但不能和 PNG 逐字节比较概率。
    path.write_bytes(JPEG_LINE)
    result = run(*args)
    assert "Prediction: 0" in result and "P(1)" in result
    path.write_bytes(JPEG_LINE_INVERTED)
    assert "Prediction: 0" in run(*args, "--invert")
    # 多个数字按从左到右分割、逐个识别并拼接；横线为 0，竖线为 1。
    multi = bytearray(8 * 24)
    for x in range(8):
        multi[3 * 24 + x] = 255
    for y in range(8):
        multi[y * 24 + 16] = 255
    path.write_bytes(b"P5\n24 8\n255\n" + bytes(multi))
    result = run(*args)
    assert "Prediction: 01" in result and "Digit 1: 0" in result and "Digit 2: 1" in result
    multi = bytearray(8 * 24)
    for y in range(8):
        multi[y * 24 + 2] = 255
    for x in range(8):
        multi[3 * 24 + 14 + x] = 255
    path.write_bytes(b"P5\n24 8\n255\n" + bytes(multi))
    result = run(*args)
    assert "Prediction: 10" in result and "Digit 1: 1" in result and "Digit 2: 0" in result
    inverted = bytes(255 - value for value in multi)
    path.write_bytes(b"P5\n24 8\n255\n" + inverted)
    assert "Prediction: 10" in run(*args)
    # 同一数字上下分离的碎块应合并为一个数字。
    fragmented = bytearray(8 * 8)
    for x in range(8):
        fragmented[2 * 8 + x] = 255
        fragmented[5 * 8 + x] = 255
    path.write_bytes(b"P5\n8 8\n255\n" + bytes(fragmented))
    result = run(*args)
    assert "Prediction: 0" in result and "Digit " not in result
    # 首像素即使是空白字节，也不得与二进制头部一起跳过。
    path.write_bytes(b"P5\n8 8\n255\n" + b"\n" + pixels[1:])
    same = run(*args)
    path.write_bytes(b"P2\n8 8\n255\n10 " + b" ".join(str(x).encode() for x in pixels[1:]))
    assert run(*args) == same
    sof = JPEG_LINE.index(b"\xff\xc0")
    oversized_jpeg = JPEG_LINE[:sof+7] + struct.pack(">H", 4097) + JPEG_LINE[sof+9:]
    for data in (png[:30], png[:-1], png[:-12], bmp[:65], indexed[:-1]+b"\x02",
                 bmp[:22]+struct.pack("<I", 2**31)+bmp[26:], wide[:-1], pgm[:-1],
                 b"P2\n1 1\n9\n10", b"P5\n0 1\n255\n", b"P2\n65535 3\n1\n", b"bad",
                 JPEG_LINE[:20], JPEG_LINE[:100], JPEG_LINE[:-2], b"\xff\xd8\xff\xe0",
                 oversized_jpeg, b"P5\n8 8\n255\n" + bytes(64)):
        path.write_bytes(data)
        run(*args, code=1)


def mnist(folder, model):
    # 训练使用压缩数据，评估使用未压缩数据，覆盖不完整的最后一批。
    data = struct.pack(">IIII", 2051, 3, 28, 28) + bytes(3 * 784)
    labels = struct.pack(">II", 2049, 3) + bytes([9, 9, 9])
    for name, content in (("images-idx3-ubyte", data), ("labels-idx1-ubyte", labels)):
        (folder / ("train-" + name + ".gz")).write_bytes(gzip.compress(content))
        (folder / ("t10k-" + name)).write_bytes(content)
    run("train", "-d", folder, "-b", "2", "-e", "1", "-o", model)
    args = ("evaluate", "-m", model, "-d", folder)
    assert "3/3" in run(*args)
    run(*args, "-n", "4", code=1)
    run("evaluate", "-m", model, code=1)
    raw_labels = folder / "t10k-labels-idx1-ubyte"
    compressed = folder / "t10k-labels-idx1-ubyte.gz"
    raw_labels.unlink()
    encoded = gzip.compress(labels)
    for damaged in (encoded[:-1], encoded[:-8], encoded[:-8] + bytes(8), gzip.compress(labels+b"x")):
        compressed.write_bytes(damaged)
        run(*args, code=1)
    compressed.write_bytes(encoded)
    assert "3/3" in run(*args, "--verbose")
    # 存在原始文件时不能静默改读有效的压缩备份。
    for bad in (struct.pack(">II", 2049, 2)+bytes(2), labels+b"x", labels[:-1], labels[:-1]+b"\xff", bytes(11)):
        (folder / "t10k-labels-idx1-ubyte").write_bytes(bad)
        run(*args, code=1)
    raw_labels.write_bytes(labels)
    for header in ((2051, 0, 28, 28), (2051, 60001, 28, 28), (2051, 3, 28, 27), (3, 3, 28, 28)):
        (folder / "t10k-images-idx3-ubyte").write_bytes(struct.pack(">IIII", *header) + data[16:])
        run(*args, code=1)


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    target = root / "test.bin"
    assert "predict" in run("--help")
    assert run("-h") == run("--help")
    assert run("--version").startswith("Cnn v")
    run("train", "--dataset", "synthetic", "--epochs", "1", "--learning-rate", "1",
        "--seed", "4294967295", "--batch-size", "4096", "--samples", "1", "-v", "-o", target)
    run("predict", "-m", target, "-i", root / "missing", code=1)
    run("train", "-o", root, "-n", "1", code=1)
    assert "160/160" in run()
    for option, value in (("-e", "0"), ("-l", "nan"), ("-b", "4097"), ("-s", "4294967296"),
                          ("-n", "-2"), ("--unknown", "abc")):
        run("train", option, value, "-o", target, code=2)
    run("predict", "-m", target, code=2)
    # 每个子命令只接收自己的参数，即使另一个命令支持相同选项。
    run("train", "-m", target, "-o", target, code=2)
    run("predict", "-m", target, "-i", target, "--samples", "1", code=2)
    run("evaluate", "-m", target, "--epochs", "1", code=2)
    run("evaluate", "-m", target, "--invert", code=2)
    run("train", "-o", target, "--learning-rate", "0.03x", code=2)
    run("train", "--output", target, "--seed", "42", "--samples", "160")
    assert "160/160" in run("evaluate", "-m", target)
    images(root, target)
    original = target.read_bytes()
    assert len(original) == 922
    for corrupt in (original[:3]+b"\x02"+original[4:], original[:4]+b"\x09"+original[5:],
                    original[:5]+b"\xff"+original[6:], original[:-1], original+b"x", original[:30]+bytes([original[30]^1])+original[31:]):
        target.write_bytes(corrupt)
        run("evaluate", "-m", target, code=1)
    mnist(root, target)
