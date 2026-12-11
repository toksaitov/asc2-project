"""Keep the build inputs and their notices with the host parts."""

import hashlib
from pathlib import Path
import shutil
import sys
import tarfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent


def digest(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def main(host, build, dist_dir):
    sources = build / "sources"
    licenses = build / "parts/runtime/licenses"
    sources.mkdir(exist_ok=True)
    licenses.mkdir(parents=True, exist_ok=True)
    # The Linux x86-64 build supplies the originals for all shared components.
    # Each build supplies those of the libraries of its own host, which can
    # differ: glib's stand-in for libintl is a Mac's alone.
    dist = sorted(p for folder in [dist_dir, *ROOT.glob("asc2-*/build/dist"), ROOT / "asc2-linux/rootfs/build/dist"]
                  for p in folder.glob("*") if p.is_file())
    for path in [*dist, *ROOT.glob("asc2-tcc/tcc-*.tar.bz2")]:
        if host == "linux-x86_64" or path.parent == dist_dir:
            dest = sources / path.name
            if dest.exists() and digest(dest) != digest(path):
                raise ValueError(f"Conflicting sources for {dest}")
            if not dest.exists():
                shutil.copy2(path, dest)
    for path in [*ROOT.glob("asc2-*/COPYING*"), *ROOT.glob("asc2-*/LICENSE*"), *ROOT.glob("asc2-*/COPYRIGHT*"),
                 *ROOT.glob("asc2-*/GPL-*"), ROOT / "asc2-linux/Linux-syscall-note"]:
        if path.is_file():
            shutil.copy2(path, licenses / (path.parent.name + "-" + path.name))
    for archive in sorted(set(dist) | set(sources.glob("*"))):
        if not archive.is_file() or not archive.name.endswith((".xz", ".gz", ".bz2", ".tgz")):
            continue
        with tarfile.open(archive, "r|*") as tar:
            for item in tar:
                path = Path(item.name)
                # The top-level notice or the component's named license directory.
                if not item.isfile() or item.size > 2**20 or len(path.parts) > 3 or path.is_absolute() or ".." in path.parts:
                    continue
                if not path.name.upper().startswith(("COPYING", "LICENSE", "LICENCE", "COPYRIGHT", "NOTICE")):
                    continue
                dest = licenses / archive.name / Path(*path.parts[1:])
                if dest == licenses / archive.name:
                    dest /= path.name
                if dest.is_file():
                    continue
                dest.parent.mkdir(parents=True, exist_ok=True)
                with tar.extractfile(item) as src, dest.open("wb") as out:
                    shutil.copyfileobj(src, out)
    records = {p.name: digest(p) for p in dist if p.is_file()}
    records.update({p.name: digest(p) for p in sources.glob("*") if p.is_file()})
    (licenses / "sources.sha256").write_text("".join(f"{val}  {name}\n" for name,val in sorted(records.items())))


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve(), Path(sys.argv[3]).resolve())
