"""Place native libraries beside their consumers before auditing the SDK."""

import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
from urllib.parse import quote

from audit import launcher_template
from runtime import fetch
from sources import digest

MACH = {bytes.fromhex(s) for s in ("cffaedfe", "feedfacf", "cafebabe", "cafebabf")}


def output(*args):
    return subprocess.check_output(args, text=True).strip()


def windows(root, build):
    mingw = Path(os.environ["SDK_MINGW_BIN"])
    system = Path(os.environ["SystemRoot"]) / "System32"
    owners = set()
    local = {}
    queue = []
    for file in root.rglob("*"):
        if not launcher_template(file) and file.suffix.lower() in (".dll", ".exe", ".pyd"):
            queue.append(file)
            if file.suffix.lower() == ".dll":
                local.setdefault(file.name.lower(), file)
    for file in queue:
        for name in re.findall(r"DLL Name: (\S+)", output("llvm-objdump", "-p", file)):
            lower = name.lower()
            if lower.startswith(("api-ms-", "ext-ms-")) or (file.parent / name).is_file():
                continue
            if lower.startswith("msys-"):
                raise ValueError(f"{file}: MSYS runtime dependency {name}")
            if (system / name).is_file() and not lower.startswith(("vcruntime", "msvcp140", "libstdc", "libgcc")):
                continue
            if any(file.is_relative_to(d) and (d / name).is_file()
                   for d in (root / "lib/python", root / "lib/apio-python")):
                continue
            source = mingw / name
            if source.is_file():
                owners.add(output("pacman", "-Qoq", output("cygpath", "-u", source)))
            else:
                source = local.get(lower)
            if source is None or not source.is_file():
                raise ValueError(f"{file}: missing {name}")
            dest = file.parent / name
            shutil.copy2(source, dest)
            queue.append(dest)
    licenses = root / "licenses"
    licenses.mkdir(exist_ok=True)
    versions = []
    records = []
    for owner in sorted(owners):
        package, version = output("pacman", "-Q", owner).split()
        versions.append(package + " " + version)
        desc = Path(output("cygpath", "-aw", f"/var/lib/pacman/local/{package}-{version}/desc")).read_text(encoding="utf-8")
        base = re.search(r"^%BASE%\n(.+)", desc, re.M)
        name = (base[1] if base else package) + "-" + version.split(":")[-1] + ".src.tar.zst"
        archive = fetch("https://repo.msys2.org/mingw/sources/" + quote(name), build / "sources" / name)
        records.append(f"{digest(archive)}  {name}\n")
        for line in output("pacman", "-Qlq", owner).splitlines():
            if "/share/licenses/" in line and not line.endswith("/"):
                dest = licenses / package / line.split("/share/licenses/")[1]
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(Path(output("cygpath", "-aw", line)), dest)
    with (licenses / "sources.sha256").open("a") as source_list:
        source_list.writelines(sorted(set(records)))
    (licenses / "msys2.versions").write_text("\n".join(versions) + "\n")


def macos(root):
    libraries = {}
    files = []
    for file in root.rglob("*"):
        if file.is_symlink():
            if file.suffix == ".dylib" and file.is_file():
                libraries[file.name] = file.resolve()
            continue
        if not file.is_file():
            continue
        with file.open("rb") as f:
            if f.read(4) not in MACH:
                continue
        files.append(file)
        if file.suffix == ".dylib":
            libraries[file.name] = file
    for file in files:
        # A dylib's own install name, which may name the file it was built
        # as, goes to @rpath. A universal file lists the names of each of its
        # architectures, under a line that ends in a colon.
        ids = {line.strip() for line in output("otool", "-D", file).splitlines()[1:]
               if not line.endswith(":")}
        changes = ["-id", "@rpath/" + file.name] if ids else []
        seen = set(ids)
        for line in output("otool", "-L", file).splitlines()[1:]:
            name = line.strip().split(" (compatibility version")[0]
            if name.endswith(":") or name in seen:
                continue
            seen.add(name)
            if name.startswith(("/usr/lib/", "/System/Library/", "@loader_path/")):
                continue
            target = libraries.get(Path(name).name)
            if target is not None:
                changes += ["-change", name, "@loader_path/" + os.path.relpath(target, file.parent)]
        if changes:
            subprocess.run(["install_name_tool", *changes, file], check=True)
        subprocess.run(["codesign", "--force", "--sign", "-", file], check=True)

if __name__ == "__main__":
    # Preserve the x86-64 GCC DLLs with the compiler if it travels to Arm.
    root = Path(sys.argv[1]).resolve()
    build = Path(sys.argv[2]).resolve()
    windows(root, build)
    for name in ("sources.sha256", "msys2.versions"):
        (root / "licenses" / name).replace(root / "licenses" / ("gcc-" + name))
