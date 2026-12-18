"""Fetch the pinned Tree-sitter sources for qmake. Only required at build time."""
import hashlib
import io
from pathlib import Path
import tarfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
PACKAGES = {
    "tree-sitter": ("0.25.10", "ad5040537537012b16ef6e1210a572b927c7cdc2b99d1ee88d44a7dcdc3ff44c"),
    "tree-sitter-cpp": ("0.23.4", "7a2c55afe3028f4105f25762ea58cc16537d1f5a1dcd9cca90410b3cd5d46051"),
    "tree-sitter-python": ("0.23.6", "630a0f45eccd9b69a66a07bf47d1568e96a9c855a2f30e0921c8af7121e8af96"),
    "tree-sitter-javascript": ("0.23.1", "fc5b8f5a491a6db33ca4854b044b89363ff7615f4291977467f52c1b92a0c032"),
}


def install(name, version, digest):
    dest = ROOT / ".deps" / name
    cache = dest.parent / f"{name}-{version}.tar.gz"
    cache.parent.mkdir(exist_ok=True)
    print(name, version, flush=True)
    if cache.exists():
        data = cache.read_bytes()
    else:
        url = f"https://codeload.github.com/tree-sitter/{name}/tar.gz/refs/tags/v{version}"
        with urllib.request.urlopen(url, timeout=60) as response:
            data = response.read()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"Checksum mismatch for {name}")
    if not cache.exists():
        cache.write_bytes(data)
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as archive:
        for member in archive:
            path = member.name.partition("/")[2]
            if not member.isfile() or not path.startswith(("LICENSE", "lib/src/", "lib/include/", "src/")):
                continue
            target = dest / path
            if dest.resolve() not in target.resolve().parents:
                raise ValueError(path)
            # qmake puts all objects in one directory, so avoid duplicate parser.o/scanner.o.
            if path in ("src/parser.c", "src/scanner.c"):
                target = target.with_name(name + "-" + target.name)
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(archive.extractfile(member).read())


if __name__ == "__main__":
    for package, details in PACKAGES.items():
        install(package, *details)
