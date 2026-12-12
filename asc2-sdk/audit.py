"""Resolve each native binary's imports within the unpacked SDK or the host ABI."""

import os
from pathlib import Path
import re
import struct
import subprocess
import sys

# The libraries of every Linux with glibc 2.28 or later. The C++ library is
# among them, as manylinux has it, for the wheels from PyPI, such as
# protobuf of apio; the programs of the SDK carry their own.
GLIBC = set("libc.so.6 libm.so.6 libdl.so.2 libpthread.so.0 librt.so.1 libutil.so.1 libresolv.so.2 "
            "libgcc_s.so.1 libstdc++.so.6".split())
ARCH = {"x86_64": (62, 0x8664), "arm64": (183, 0xaa64)}
# ELF machines of programs that no host runs: Alm's, and the Arm and RISC-V
# of the RP2040 and RP2350, whose bootloaders picotool keeps beside itself.
ALM = b"\xc2\xa5"
PICO = {b"\x28\x00", b"\xf3\x00"}
MACH = {bytes.fromhex(s) for s in ("cffaedfe", "feedfacf", "cafebabe", "cafebabf")}


def output(*args):
    return subprocess.check_output(args, text=True, stderr=subprocess.PIPE)


def elf(path, sdk, arch, header):
    machine = struct.unpack_from("<H", header, 18)[0]
    if machine == 0xa5c2:
        return False
    if machine != ARCH[arch][0]:
        raise ValueError(f"{path}: wrong ELF machine {machine}")
    dynamic = output("readelf", "-Wd", path)
    interp = re.search(r"Requesting program interpreter: ([^\]]+)", output("readelf", "-Wl", path))
    loader = "/lib64/ld-linux-x86-64.so.2" if arch == "x86_64" else "/lib/ld-linux-aarch64.so.1"
    if interp and interp[1] != loader:
        raise ValueError(f"{path}: {interp[1]}")
    dirs = []
    for group in re.findall(r"\((?:RUNPATH|RPATH)\).*?\[(.*?)\]", dynamic):
        for entry in group.split(":"):
            entry = entry.replace("${ORIGIN}", "$ORIGIN")
            if entry != "$ORIGIN" and not entry.startswith("$ORIGIN/"):
                raise ValueError(f"{path}: external search path {entry}")
            directory = (path.parent / entry.removeprefix("$ORIGIN").lstrip("/")).resolve()
            if not directory.is_relative_to(sdk):
                raise ValueError(f"{path}: search path leaves SDK")
            dirs.append(directory)
    for name in re.findall(r"\(NEEDED\).*?\[(.*?)\]", dynamic):
        if name not in GLIBC and name != Path(loader).name and not any((d / name).is_file() for d in dirs):
            raise ValueError(f"{path}: unresolved {name}")
    versions = output("readelf", "-WV", path)
    for version in re.findall(r"Name: GLIBC_(\d+)\.(\d+)", versions):
        if tuple(map(int, version)) > (2, 28):
            raise ValueError(f"{path}: needs glibc {'.'.join(version)}")
    # GCC 8, the C++ library of the systems of glibc 2.28, has GLIBCXX_3.4.25.
    for version in re.findall(r"Name: GLIBCXX_3\.4\.(\d+)", versions):
        if int(version) > 25:
            raise ValueError(f"{path}: needs GLIBCXX_3.4.{version}")
    return True


# The oldest macOS that a package runs on: 14 on Intel, 15 on Apple silicon,
# where the libusb that comes with picotool asks for it.
MACOS = {"x86_64": (14, 0), "arm64": (15, 0)}


def macho(path, sdk, arch):
    if arch not in output("lipo", "-archs", path).split():
        raise ValueError(f"{path}: missing {arch} slice")
    loads = output("otool", "-arch", arch, "-l", path)
    for command in loads.split("Load command"):
        if "cmd LC_BUILD_VERSION" in command:
            field = "minos"
        elif "cmd LC_VERSION_MIN_MACOSX" in command:
            field = "version"
        else:
            continue
        version = re.search(r"^\s*" + field + r" (\d+)\.(\d+)", command, re.M)
        if not version or tuple(map(int, version.groups())) > MACOS[arch]:
            raise ValueError(f"{path}: unsupported macOS deployment target: {command.strip()}")
    deps = output("otool", "-arch", arch, "-L", path).splitlines()[1:]
    for line in deps:
        name = line.strip().split(" (compatibility version")[0]
        if name.startswith(("/usr/lib/", "/System/Library/")):
            continue
        if name.startswith("@loader_path/"):
            candidates = [path.parent / name.removeprefix("@loader_path/")]
        elif name.startswith("@rpath/"):
            runpaths = re.findall(r"cmd LC_RPATH\s+cmdsize \d+\s+path (.*?) \(offset", loads)
            candidates = [path.parent / p.removeprefix("@loader_path/") / name[7:]
                          for p in runpaths if p.startswith("@loader_path/")]
            # A dylib lists its own install name as the first entry.
            if output("otool", "-arch", arch, "-D", path).splitlines()[1:] == [name]:
                continue
        else:
            raise ValueError(f"{path}: external install name {name}")
        if not any(p.is_file() and p.resolve().is_relative_to(sdk) for p in candidates):
            raise ValueError(f"{path}: unresolved {name}")
    subprocess.run(["codesign", "--verify", path], check=True)


def launcher_template(path):
    # pip copies these PE files as data when creating a Windows entry point.
    return (path.parent.as_posix().endswith("/pip/_vendor/distlib") and
            re.fullmatch(r"[tw](?:32|64|64-arm)\.exe", path.name) is not None)


def windows(path, sdk, arch, header):
    with path.open("rb") as f:
        f.seek(struct.unpack_from("<I", header, 60)[0])
        if f.read(4) != b"PE\0\0":
            raise ValueError(f"{path}: invalid PE header")
        machine, = struct.unpack("<H", f.read(2))
    private_x64 = path.is_relative_to(sdk / "lib/apio-python") or path.is_relative_to(sdk / "lib/pico")
    if (sdk / "licenses/gcc-host").is_file() and path.is_relative_to(sdk / "lib/gcc"):
        private_x64 = True
    if machine != ARCH[arch][1] and not (arch == "arm64" and private_x64 and machine == ARCH["x86_64"][1]):
        raise ValueError(f"{path}: wrong PE machine {machine}")
    libs = re.findall(r"DLL Name: (\S+)", output("llvm-objdump", "-p", path))
    for dll in libs:
        if dll.lower().startswith(("api-ms-", "ext-ms-")):
            continue
        if (path.parent / dll).is_file():
            continue
        if any(path.is_relative_to(root) and (root / dll).exists()
               for root in (sdk / "lib/python", sdk / "lib/apio-python")):
            continue
        if (Path(os.environ["SystemRoot"]) / "System32" / dll).exists() and not dll.lower().startswith(
                ("vcruntime", "msvcp140", "libstdc", "libgcc", "msys-")):
            continue
        raise ValueError(f"{path}: unresolved {dll}")


def main(sdk, host):
    system, arch = host.split("-")
    count = 0
    for path in sdk.rglob("*"):
        if path.is_symlink():
            if not path.exists() or not path.resolve().is_relative_to(sdk):
                raise ValueError(f"Invalid link: {path}")
            continue
        if not path.is_file() or launcher_template(path):
            continue
        with path.open("rb") as file:
            header = file.read(64)
        if header.startswith(b"\x7fELF"):
            if header[18:20] == ALM or (header[18:20] in PICO and path.is_relative_to(sdk / "lib/pico")):
                continue
            if system != "linux":
                raise ValueError(f"Unexpected ELF: {path}")
            elf(path, sdk, arch, header)
        elif header[:4] in MACH:
            if system != "macos":
                raise ValueError(f"Unexpected Mach-O: {path}")
            macho(path, sdk, arch)
        elif header.startswith(b"MZ"):
            if system != "windows":
                raise ValueError(f"Unexpected PE: {path}")
            windows(path, sdk, arch, header)
        else:
            continue
        count += 1
    if not count:
        raise ValueError("No native programs found")
    print(f"passed: {count} native binaries for {host}")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), sys.argv[2])
