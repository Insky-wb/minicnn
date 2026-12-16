"""下载并校验 MNIST 的四个 gzip 文件，导出第一张测试图供预测示例使用。"""
import argparse
import gzip
import hashlib
from pathlib import Path
from urllib.request import urlopen

BASE = "https://storage.googleapis.com/cvdf-datasets/mnist/"
FILES = {
    "train-images-idx3-ubyte.gz": "440fcabf73cc546fa21475e81ea370265605f56be210a4024d2ca8f203523609",
    "train-labels-idx1-ubyte.gz": "3552534a0a558bbed6aed32b30c495cca23d567ec52cac8be1a0730e8010255c",
    "t10k-images-idx3-ubyte.gz": "8d422c7b0a1c1c79245a5bcf07fe86e33eeafee792b84584aec276f5a2dbc4e6",
    "t10k-labels-idx1-ubyte.gz": "f7ae60f92e00ec6debd23a6088c31dbd2371eca3ffa0defaefb259924204aec6",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, nargs="?", default=Path("build/mnist"))
    root = parser.parse_args().directory
    root.mkdir(parents=True, exist_ok=True)
    for name, digest in FILES.items():
        target = root / name
        if target.exists():
            data = target.read_bytes()
        else:
            with urlopen(BASE + name, timeout=90) as response:
                data = response.read(11_000_000)
        if hashlib.sha256(data).hexdigest() != digest:
            raise SystemExit(f"SHA-256 校验失败，请检查文件 {target}")
        if not target.exists():
            target.write_bytes(data)
        print(f"已校验 {target}")
    with gzip.open(root / "t10k-images-idx3-ubyte.gz") as images:
        images.read(16)
        (root / "digit-7.pgm").write_bytes(b"P5\n28 28\n255\n" + images.read(784))


if __name__ == "__main__":
    main()
