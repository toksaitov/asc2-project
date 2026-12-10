"""Collect native tools and target files into a relocatable ASC2 SDK."""

import argparse
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

import native

HERE = Path(__file__).resolve().parent
LLVM = "clang ld.lld lldb llc llvm-mc llvm-ar llvm-ranlib llvm-nm llvm-objcopy llvm-objdump llvm-readelf llvm-strip llvm-dwarfdump"
TOOLS = "asa asc asc_sim asc_reftrace asc_gdb asc_elf2fw asc_krffs alm-elf2flt xv6-mkfs"
PARTS = "llvm gcc gdb qemu tools runtime alm boards"


def commands(host):
    windows = host.startswith("windows-")
    python = "lib/python/python" if windows else "lib/python/bin/python3"
    names = {name: "lib/asc2/" + name for name in TOOLS.split()}
    names.update({"alm-" + name: "lib/llvm/bin/" + name for name in LLVM.split()})
    names.update({"alm-elf-" + name: "lib/gcc/alm-elf/bin/" + name
                  for name in "as ld ar ranlib nm objdump".split()})
    names.update({"alm-tcc": "lib/tcc/tcc", "make": "lib/make/make",
                  "alm-elf-gcc": "lib/gcc/bin/alm-elf-gcc", "alm-elf-gdb": "lib/gdb/bin/alm-elf-gdb",
                  "qemu-system-alm": "lib/qemu/bin/qemu-system-alm",
                  "asc2-python": python, "picotool": "lib/pico/picotool",
                  "openFPGALoader": "lib/fpga/openFPGALoader"})
    scripts = {"bridge": "bridge.py", "asc2-sdk-check": "check.py"}
    if host in ("linux-x86_64", "macos-arm64", "windows-x86_64", "windows-arm64"):
        scripts["apio"] = "apio_cli.py"
    for name in scripts:
        names[name] = "lib/apio-python/python" if name == "apio" and host == "windows-arm64" else python
    if host.startswith("linux-"):
        names["qemu-alm"] = "lib/qemu/bin/qemu-alm"
    return names, scripts


def collect(args, sdk):
    windows = args.host.startswith("windows-")
    ext = ".exe" if windows else ""
    for part in PARTS.split():
        shutil.copytree(args.build / "parts" / part, sdk, dirs_exist_ok=True, symlinks=not windows)
    names, scripts = commands(args.host)
    (sdk / "bin").mkdir(exist_ok=True)
    if "apio" in scripts:
        (sdk / "lib/apio").mkdir(exist_ok=True)
    for name, path in names.items():
        target = sdk / (path + ext)
        public = sdk / "bin" / (name + ext)
        if not target.is_file():
            raise FileNotFoundError(target)
        if windows or name in scripts:
            cc = [os.environ.get("CC", "cc"), "-O2", f'-DTOOL="{path}{ext}"']
            if name in scripts:
                cc.append(f'-DSCRIPT="lib/asc2/{scripts[name]}"')
            if windows and name == "make":
                cc.append("-DMAKE_SHELL")
            subprocess.run([*cc, HERE / "launcher.c", "-o", public], check=True)
        else:
            public.symlink_to("../" + path)
    for name in scripts.values():
        src = HERE.parent / "asc2-bridge/host" if name == "bridge.py" else HERE
        shutil.copy2(src / name, sdk / "lib/asc2" / name)
    shutil.copytree(HERE / "examples", sdk / "examples")
    shutil.copy2(HERE.parent / "asc2-firmware/hello.s", sdk / "examples/bare/hello.s")
    for family in (["cmd", "ps1"] if windows else ["sh"]):
        shutil.copy2(HERE / ("env." + family), sdk)
    shutil.copy2(HERE / "Guide.md", sdk / "Readme.md")
    for lib in ("lib/gcc/lib/gcc/alm-elf/*/libgcc.a", "lib/llvm/lib/clang/*/lib/alm/libclang_rt.builtins.a"):
        runtime, = sdk.glob(lib)
        for name in ("start.o", "console.o", "firmware.ld"):
            shutil.copy2(sdk / "alm/bare" / name, runtime.parent)
        if runtime.name == "libgcc.a":
            shutil.copy2(HERE / "gcc.specs", runtime.parent / "specs")
    for name in ("start.o", "console.o"):
        shutil.copy2(sdk / "alm/bare" / name, sdk / "lib/tcc")
    (sdk / "licenses").mkdir(exist_ok=True)
    shutil.copy2(HERE.parent / "LICENSE", sdk / "licenses/ASC2")
    if windows:
        native.windows(sdk, args.build)
    elif args.host.startswith("macos-"):
        native.macos(sdk)
    for extra in sorted((sdk / "licenses").glob("*-sources.sha256")):
        with (sdk / "licenses/sources.sha256").open("a") as manifest:
            manifest.write(extra.read_text())
        extra.unlink()
    lines = [f"ASC2 SDK {args.version} for {args.host}", "commit " + args.commit]
    for component in ("llvm", "gcc", "gdb", "qemu", "tcc", "linux", "musl"):
        makefile = (HERE.parent / ("asc2-" + component) / "Makefile").read_text()
        version = re.search(r"^VERSION\s*=\s*(.+)$", makefile, re.M)[1]
        lines.append(component + " " + version)
    if (sdk / "licenses/gcc-host").is_file():
        note = "GCC in this package runs under Windows x86-64 emulation on Arm."
        lines.append(note)
        guide = sdk / "Readme.md"
        guide.write_text(guide.read_text().replace("For assembly, copy", note + "\n\nFor assembly, copy", 1))
    lines.append("Upstream archives and SHA-256: licenses/sources.sha256")
    for path in sorted((sdk / "licenses").glob("*.versions")):
        lines.extend(path.read_text().splitlines())
    (sdk / "VERSION").write_text("\n".join(lines) + "\n", encoding="ascii")
    for path in sdk.rglob("*"):
        if path.is_symlink() and (not path.exists() or not path.resolve().is_relative_to(sdk)):
            raise ValueError(f"Invalid package link: {path}")


def archive(args, scratch):
    sdk = args.build / "asc2-sdk"
    stamp = (sdk / "VERSION").read_text(encoding="ascii").splitlines()[:2]
    if stamp != [f"ASC2 SDK {args.version} for {args.host}", "commit " + args.commit]:
        raise ValueError("Collected SDK has a different host, version or commit")
    name = f"asc2-sdk-{args.version}-{args.host}"
    if args.host.startswith("windows-"):
        out = scratch / (name + ".zip")
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
            for path in sorted(sdk.rglob("*")):
                z.write(path, path.relative_to(args.build))
    else:
        out = scratch / (name + ".tar.xz")
        with tarfile.open(out, "w:xz") as tar:
            tar.add(sdk, arcname="asc2-sdk")
    out.replace(args.build / out.name)


def build_checkout(build, make, settings):
    # A previous source build may have configured LLVM without LLDB or
    # compiled the emulator against another curses. Start with source files.
    root = HERE.parent
    files = subprocess.check_output(["git", "ls-files", "-z", "--", "."], cwd=root)
    build.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        stage = Path(tmp)
        source = stage / "platform"
        for name in files.rstrip(b"\0").split(b"\0"):
            path = Path(os.fsdecode(name))
            dest = source / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(root / path, dest, follow_symlinks=False)
        out = stage / "build"
        subprocess.run([make, "-C", source / "asc2-sdk", "build-parts", "BUILD=" + str(out),
                        *settings], check=True)
        for path in [out / "parts", out / "sources", out / "asc2-sdk",
                     *out.glob("asc2-sdk-*.tar.xz"), *out.glob("asc2-sdk-*.zip")]:
            install(path, build / path.name, stage / ("previous-" + path.name))


def install(path, dest, previous):
    if dest.exists():
        dest.rename(previous)
    try:
        path.rename(dest)
    except OSError:
        if previous.exists():
            previous.rename(dest)
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["collect", "archive"])
    parser.add_argument("build", type=Path)
    parser.add_argument("host", choices=[s + "-" + m for s in ("linux", "macos", "windows")
                                         for m in ("x86_64", "arm64")])
    parser.add_argument("version")
    parser.add_argument("commit")
    args = parser.parse_args()
    args.build = args.build.resolve()
    if not args.version or any(c not in "0123456789abcdefghijklmnopqrstuvwxyz.-" for c in args.version):
        parser.error("Invalid version")
    with tempfile.TemporaryDirectory(dir=args.build) as work:
        scratch = Path(work)
        if args.action == "archive":
            archive(args, scratch)
        else:
            stage = scratch / "asc2-sdk"
            collect(args, stage)
            dest = args.build / "asc2-sdk"
            previous = scratch / "previous"
            install(stage, dest, previous)


if __name__ == "__main__":
    if sys.argv[1:2] == ["build"]:
        build_checkout(Path(sys.argv[2]).resolve(), sys.argv[3], sys.argv[4:])
    else:
        main()
