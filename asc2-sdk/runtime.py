"""Install the private Python runtime and board tools for one host."""

import hashlib
import io
import json
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import zipfile

from audit import ARCH, MACH, launcher_template

PYTHON = "3.14.11"
PYTHON_URL = f"https://www.python.org/ftp/python/{PYTHON}/"
PYTHON_SOURCE = "700b6544c39dab58dcde2d9358e77a3408995aa1bf9fa6eb51105432fe4e6335"
PYTHON_ZIP = {
    "amd64": "52b9775fe08eb7344068fb2ea161482cd78fdccbbe921603271cd60aaaec5964",
    "arm64": "e3468b4af2bec7dd6390a271f347213b1a18658b0bf33a9d2b73554a2fba536e",
}
PICO = "2.3.1"
# The builds of picotool that the Pico SDK's tools release for a Mac and
# for Windows, which an Arm Windows runs as x86-64; Linux builds its own.
PICO_ZIP = {
    "mac.zip": "7bb3cea5d9f1b000fc758cf4b54774fda5c16a9899d342ef6b0c30138988793b",
    "x64-win.zip": "68730be0813f8f35be2cca147cf7f1572662d5dcf0f5ba468e02a6dd9e85db2b",
}
APIO = "1.6.0"


def fetch(url, dest, digest=None):
    if dest.exists() and digest and hashlib.sha256(dest.read_bytes()).hexdigest() == digest:
        return dest
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=dest.parent, delete=False) as out:
        tmp = Path(out.name)
    try:
        subprocess.run(["curl", "--fail", "--location", "--retry", "3", "--output", tmp, url], check=True)
        if digest and hashlib.sha256(tmp.read_bytes()).hexdigest() != digest:
            raise ValueError(f"Wrong SHA-256 for {url}")
        tmp.replace(dest)
        return dest
    finally:
        tmp.unlink(missing_ok=True)


def windows_python(arch, destination, cache, sources, source):
    arch = "amd64" if arch == "x86_64" else "arm64"
    name = f"python-{PYTHON}-embed-{arch}.zip"
    archive = fetch(PYTHON_URL + name, cache / name, PYTHON_ZIP[arch])
    with zipfile.ZipFile(archive) as z:
        z.extractall(destination)
    paths, = destination.glob("python*._pth")
    paths.write_text(paths.read_text().replace("#import site", "Lib/site-packages\nimport site"))
    site = destination / "Lib/site-packages"
    site.mkdir(parents=True)
    # The embeddable zip omits ensurepip. Use the wheel of this same CPython release.
    with tarfile.open(source) as tar:
        wheel, = [m for m in tar.getmembers() if "/Lib/ensurepip/_bundled/pip-" in m.name and m.name.endswith(".whl")]
        with zipfile.ZipFile(io.BytesIO(tar.extractfile(wheel).read())) as z:
            z.extractall(site)
        external = tar.extractfile(f"Python-{PYTHON}/PCbuild/get_externals.bat").read().decode()
    for tag in re.findall(r"set libraries=%libraries%[ \t]+([\w.-]+)", external):
        if tag.startswith(("tcl-", "tk-")):
            continue
        name = "cpython-dep-" + tag + ".tar.gz"
        if not (sources / name).exists():
            fetch(f"https://github.com/python/cpython-source-deps/archive/{tag}.tar.gz", sources / name)
    return destination / "python.exe"


def install_python(host, destination, cache, sources):
    name = f"Python-{PYTHON}.tar.xz"
    source = fetch(PYTHON_URL + name, sources / name, PYTHON_SOURCE)
    system, arch = host.split("-")
    if system == "windows":
        return windows_python(arch, destination, cache, sources, source)
    libs = cache.parent / "libs"
    env = dict(os.environ, CPPFLAGS=f"-I{libs}/include", LDFLAGS=f"-L{libs}/lib",
               PKG_CONFIG_PATH="", PKG_CONFIG_LIBDIR=str(libs / "lib/pkgconfig"))
    with tempfile.TemporaryDirectory(dir=destination.parent) as temp:
        with tarfile.open(source) as archive:
            archive.extractall(temp, filter="data")
        src = Path(temp) / f"Python-{PYTHON}"
        # These optional modules otherwise find GUI and database libraries of the builder.
        (src / "Modules/Setup.local").write_text("*disabled*\n_tkinter _gdbm _dbm _uuid readline\n")
        # The libintl.h of a Mac's libraries is the stand-in that glib
        # needs, whose functions have other names: Python's locale goes
        # without gettext there, as in the builds of python.org.
        intl = ["ac_cv_header_libintl_h=no"] if sys.platform == "darwin" else []
        subprocess.run([src / "configure", f"--prefix={destination}", f"--with-openssl={libs}",
                        "--with-openssl-rpath=no", "--disable-test-modules", "--with-ensurepip=install",
                        *intl], cwd=src, env=env, check=True)
        subprocess.run(["make", "-j", os.environ.get("SDK_JOBS", "4")], cwd=src, env=env, check=True)
        subprocess.run(["make", "install"], cwd=src, env=env, check=True)
    python = destination / "bin/python3"
    site = Path(subprocess.check_output([python, "-I", "-c",
                "import sysconfig; print(sysconfig.get_path('purelib'))"], text=True).strip())
    cert = subprocess.check_output([python, "-I", "-c",
                                    "from pip._vendor import certifi; print(certifi.where())"], text=True).strip()
    shutil.copyfile(cert, site / "cacert.pem")
    (site / "sitecustomize.py").write_text(
        "import os, ssl\nfrom pathlib import Path\n"
        "if ssl.get_default_verify_paths().cafile is None:\n"
        "    os.environ.setdefault('SSL_CERT_FILE', str(Path(__file__).with_name('cacert.pem')))\n")
    return python


def install_modules(python, modules, sources, report, embedded=False):
    # pip builds a module that comes only as source, such as blackiceprog of
    # apio, in a venv or through PYTHONPATH. The embeddable Python of Windows
    # has neither: setuptools goes into it first, and builds use it there.
    if embedded:
        records = install_modules(python, ["setuptools"], sources, report.with_suffix(".tools.json"))
        options = ["--no-build-isolation"]
    else:
        records = []
        options = []
    subprocess.run([python, "-I", "-m", "pip", "install", "--disable-pip-version-check",
                    "--no-cache-dir", "--no-compile", *options, "--report", report, *modules], check=True)
    for item in json.loads(report.read_text(encoding="utf-8"))["install"]:
        meta = item["metadata"]
        records.append(meta["name"] + " " + meta["version"])
        url = f"https://pypi.org/pypi/{meta['name']}/{meta['version']}/json"
        with urllib.request.urlopen(url) as response:
            files = json.load(response)["urls"]
        candidates = [f for f in files if f["packagetype"] == "sdist"]
        if candidates:
            src, = candidates
            fetch(src["url"], sources / src["filename"], src["digests"]["sha256"])
        elif meta["name"].lower() == "pywin32":
            version = meta["version"]
            fetch(f"https://github.com/mhammond/pywin32/archive/refs/tags/b{version}.tar.gz",
                  sources / f"pywin32-{version}.tar.gz")
        elif item["download_info"]["url"].endswith("-none-any.whl"):
            # A module of Python alone that PyPI has only as a wheel, such as
            # tinyprog of apio: the wheel holds the source itself.
            info = item["download_info"]
            fetch(info["url"], sources / info["url"].rsplit("/", 1)[1],
                  info["archive_info"]["hashes"]["sha256"])
        else:
            raise ValueError("Missing source distribution for " + meta["name"])
    return records


def prune_foreign(root, host):
    # A module may carry native helpers for every system, as debugpy of apio
    # does, and setuptools has launchers for each Windows: those of another
    # system or processor than the Python's cannot run with it. Apio debugs
    # with debugpy.listen, and the helpers that attach debugpy to a running
    # process, which want the C++ runtime of the system, go on every host.
    system, arch = host.split("-")
    for path in list(root.rglob("*")):
        if path.is_symlink() or not path.is_file() or launcher_template(path):
            continue
        with path.open("rb") as f:
            header = f.read(64)
            if header.startswith(b"\x7fELF"):
                keep = system == "linux" and struct.unpack_from("<H", header, 18)[0] == ARCH[arch][0]
            elif header[:4] in MACH:
                keep = system == "macos"
            elif header.startswith(b"MZ") and len(header) == 64:
                f.seek(struct.unpack_from("<I", header, 60)[0])
                pe = f.read(6)
                if pe[:4] != b"PE\0\0":
                    continue
                keep = system == "windows" and struct.unpack_from("<H", pe, 4)[0] == ARCH[arch][1]
            else:
                continue
        if not keep or path.parent.name == "pydevd_attach_to_process":
            path.unlink()


def linux_picotool(stage, build, sources, lib):
    # The picotool of the Pico SDK's tools needs glibc 2.34, so Linux builds
    # its own against the static libusb of the libraries, with the release
    # sources of the Pico SDK and of mbedtls, which its signing uses.
    trees = []
    for url in (f"https://github.com/raspberrypi/picotool/archive/refs/tags/{PICO}.tar.gz",
                f"https://github.com/raspberrypi/pico-sdk/releases/download/{PICO}/pico-sdk-{PICO}.tar.gz",
                "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.6/mbedtls-3.6.6.tar.bz2"):
        name = url.rsplit("/", 1)[1]
        if name.startswith(PICO):
            name = "picotool-" + name
        with tarfile.open(fetch(url, sources / name)) as tar:
            top = tar.getnames()[0].split("/")[0]
            tar.extractall(stage, filter="data")
        trees.append(stage / top)
    src, pico_sdk, mbedtls = trees
    out = stage / "picotool-build"
    prefix = build / "libs"
    env = os.environ.copy()
    env["PKG_CONFIG_PATH"] = str(prefix / "lib/pkgconfig")
    subprocess.run(["cmake", "-S", src, "-B", out, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
                    f"-DPICO_SDK_PATH={pico_sdk}", f"-DPICO_MBEDTLS_PATH={mbedtls}",
                    f"-DCMAKE_PREFIX_PATH={prefix}", f"-DPKG_CONFIG_EXECUTABLE={prefix}/bin/pkg-config-static",
                    "-DPICOTOOL_FLAT_INSTALL=1", f"-DCMAKE_INSTALL_PREFIX={stage / 'picotool-install'}",
                    "-DCMAKE_EXE_LINKER_FLAGS=-static-libgcc -static-libstdc++ -pthread"],
                   env=env, check=True)
    subprocess.run(["cmake", "--build", out, "--parallel", os.environ.get("SDK_JOBS", "4")], check=True)
    subprocess.run(["cmake", "--install", out], check=True)
    shutil.copytree(stage / "picotool-install/picotool", lib / "pico", dirs_exist_ok=True)


def fpga_loader(stage, build, host, lib, sources):
    tarball = fetch("https://github.com/trabucayre/openFPGALoader/archive/refs/tags/v1.1.1.tar.gz",
                    sources / "openFPGALoader-1.1.1.tar.gz")
    with tarfile.open(tarball) as archive:
        archive.extractall(stage, filter="data")
    src = stage / "openFPGALoader-1.1.1"
    out = stage / "fpga-build"
    prefix = build / "libs"
    env = os.environ.copy()
    flags = []
    if not host.startswith("windows"):
        env["PKG_CONFIG_PATH"] = str(prefix / "lib/pkgconfig")
        flags += [f"-DCMAKE_PREFIX_PATH={prefix}", f"-DPKG_CONFIG_EXECUTABLE={prefix}/bin/pkg-config-static"]
    if host.startswith("linux"):
        # Its CMake file adds the directories of the static libraries to the
        # search path of the program, which needs none of them when it runs.
        flags += ["-DCMAKE_EXE_LINKER_FLAGS=-static-libgcc -static-libstdc++", "-DCMAKE_SKIP_RPATH=ON"]
    if host.startswith("windows"):
        # Its cxxopts.hpp calls std::transform without <algorithm>, which the
        # libc++ of MSYS2 brings in by no other header of the Gowin cable.
        flags += ["-DCMAKE_CXX_FLAGS=-include algorithm"]
    if host.startswith("macos"):
        # CMake keeps the frameworks of the static libusb apart from its
        # libraries, and openFPGALoader links only the libraries
        flags += ["-DCMAKE_EXE_LINKER_FLAGS=-framework IOKit -framework CoreFoundation -framework Security"]
    subprocess.run(["cmake", "-S", src, "-B", out, "-G", "Ninja", "-DENABLE_UDEV=OFF",
                    "-DENABLE_CABLE_ALL=OFF", "-DENABLE_FTDI_BASED_CABLE=ON", "-DENABLE_VENDORS_ALL=OFF",
                    "-DENABLE_GOWIN_SUPPORT=ON", "-DENABLE_USB_SCAN=ON", *flags], env=env, check=True)
    subprocess.run(["cmake", "--build", out, "--parallel", "4"], check=True)
    exe = "openFPGALoader.exe" if host.startswith("windows") else "openFPGALoader"
    (lib / "fpga").mkdir(exist_ok=True)
    shutil.copy2(out / exe, lib / "fpga" / exe)


def windows_shell(host, lib, build, sources, cache):
    # BusyBox for Windows, of the release that busybox.sh names: the programs
    # that it has built into build/busybox, as the workflow has it, or those
    # that the author publishes, which a build by hand downloads.
    script = (Path(__file__).with_name("busybox.sh")).read_text()
    revision = re.search(r"^revision=(\S+)$", script, re.M)[1]
    arm = host == "windows-arm64"
    exe = ("busybox-w64a-" if arm else "busybox-w64-") + revision + ".exe"
    built = build / "busybox"
    if (built / exe).is_file():
        box = built / exe
        src = f"busybox-w32-{revision}.tar.gz"
        shutil.copy2(built / src, sources / src)
    else:
        digest = ("ef426a4967f0a4657343242e85c290a8fb3272c6145c230439c587a0a97f9969" if arm else
                  "95343c871869cc0ab57ecec26b2f9af0370eb9c954f7e5ddd017163e4e0d09a0")
        base = "https://frippery.org/files/busybox/"
        box = fetch(base + exe, cache / exe, digest)
        src = f"busybox-w32-{revision}.tgz"
        fetch(base + src, sources / src)
    (lib / "shell").mkdir(exist_ok=True)
    for app in "sh mkdir rm cp dd mv cat".split():
        shutil.copy2(box, lib / "shell" / (app + ".exe"))
    return "BusyBox for Windows " + revision


def main(build, host):
    cache = build / "downloads"
    sources = build / "sources"
    root = build / "parts/runtime"
    lib = root / "lib"
    lib.mkdir(parents=True, exist_ok=True)
    # A Python that Windows on Arm runs as x86-64 can hold its libraries a
    # moment after it exits; what is left in `build` does no harm.
    with tempfile.TemporaryDirectory(dir=build, ignore_cleanup_errors=True) as temp:
        stage = Path(temp)
        python = install_python(host, stage / "python", cache, sources)
        versions = [f"CPython {PYTHON}", f"picotool {PICO}"]
        mods = ["pyserial==3.5"]
        if host in ("linux-x86_64", "macos-arm64", "windows-x86_64"):
            mods.append("apio==" + APIO)
        windows = host.startswith("windows")
        versions += install_modules(python, mods, sources, stage / "pip.json", windows)
        prune_foreign(stage / "python", host)
        if host == "windows-arm64":
            x64 = install_python("windows-x86_64", stage / "apio-python", cache, sources)
            versions += install_modules(x64, ["apio==" + APIO], sources, stage / "apio.json", True)
            prune_foreign(x64.parent, "windows-x86_64")
            shutil.copytree(x64.parent, lib / "apio-python", dirs_exist_ok=True)
        shutil.copytree(stage / "python", lib / "python", symlinks=not host.startswith("windows"),
                        dirs_exist_ok=True, ignore=shutil.ignore_patterns("__pycache__"))
        if host.startswith("linux"):
            linux_picotool(stage, build, sources, lib)
        else:
            suffix = "mac.zip" if host.startswith("macos") else "x64-win.zip"
            name = f"picotool-{PICO}-{suffix}"
            archive = fetch(f"https://github.com/raspberrypi/pico-sdk-tools/releases/download/v{PICO}-0/{name}",
                            cache / name, PICO_ZIP[suffix])
            pico = stage / "pico"
            with zipfile.ZipFile(archive) as z:
                z.extractall(pico)
            exe, = [p for p in pico.rglob("picotool.exe" if host.startswith("windows") else "picotool")
                    if p.is_file()]
            shutil.copytree(exe.parent, lib / "pico", dirs_exist_ok=True)
            (lib / "pico" / exe.name).chmod(0o755)
            fetch(f"https://github.com/raspberrypi/picotool/archive/refs/tags/{PICO}.tar.gz",
                  sources / f"picotool-{PICO}.tar.gz")
            # These builds carry libusb 1.0.30: linked into the program on
            # Windows, beside it on a Mac.
            fetch("https://github.com/libusb/libusb/releases/download/v1.0.30/libusb-1.0.30.tar.bz2",
                  sources / "libusb-1.0.30.tar.bz2")
        fpga_loader(stage, build, host, lib, sources)
        versions.append("openFPGALoader 1.1.1")
        if host.startswith("windows"):
            versions.append(windows_shell(host, lib, build, sources, cache))
        licenses = root / "licenses"
        licenses.mkdir(exist_ok=True)
        (licenses / "runtime.versions").write_text("\n".join(sorted(set(versions))) + "\n")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), sys.argv[2])
