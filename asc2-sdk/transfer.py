"""Transfer SDK parts between runners without losing file modes or links."""

from pathlib import Path
import hashlib
import sys
import tarfile

action, folder, archive, *names = sys.argv[1:]
root = Path(folder).resolve()
path = Path(archive)
check = path.with_suffix(".sha256")
root.mkdir(parents=True, exist_ok=True)


def digest():
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


if action == "pack":
    with tarfile.open(path, "w", dereference=False) as tar:
        for name in names:
            tar.add(root / name, arcname=name)
    check.write_text(digest() + "\n")
elif action == "unpack":
    if digest() != check.read_text().strip():
        raise ValueError(f"Wrong SHA-256 for {path}")
    with tarfile.open(path) as tar:
        tar.extractall(root, filter="data")
else:
    raise ValueError(action)
