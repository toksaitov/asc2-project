"""Install the private Python runtime and board tools for one host."""

import hashlib
import io
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import zipfile

PYTHON = "3.14.11"
PYTHON_URL = f"https://www.python.org/ftp/python/{PYTHON}/"
PYTHON_SOURCE = "700b6544c39dab58dcde2d9358e77a3408995aa1bf9fa6eb51105432fe4e6335"
PYTHON_ZIP = {
    "amd64": "52b9775fe08eb7344068fb2ea161482cd78fdccbbe921603271cd60aaaec5964",
    "arm64": "e3468b4af2bec7dd6390a271f347213b1a18658b0bf33a9d2b73554a2fba536e",
}
PICO = "2.3.1"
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


def release_asset(repo, tag, name, cache):
    # Immutable release metadata names the digest of each uploaded asset.
    with urllib.request.urlopen(f"https://api.github.com/repos/{repo}/releases/tags/{tag}") as response:
        assets = json.load(response)["assets"]
    item, = [a for a in assets if a["name"] == name]
    algorithm, digest = item["digest"].split(":")
    if algorithm != "sha256":
        raise ValueError(f"No SHA-256 for {name}")
    return fetch(item["browser_download_url"], cache / name, digest)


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


def install_modules(python, modules, sources, report):
    subprocess.run([python, "-I", "-m", "pip", "install", "--disable-pip-version-check",
                    "--no-cache-dir", "--no-compile", "--report", report, *modules], check=True)
    records = []
    for item in json.loads(report.read_text())["install"]:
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
        flags += ["-DCMAKE_EXE_LINKER_FLAGS=-static-libgcc -static-libstdc++"]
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


def windows_shell(host, lib, sources, cache):
    arm = host == "windows-arm64"
    revision = "FRP-6354-g5f09fb446"
    exe = ("busybox-w64a-" if arm else "busybox-w64-") + revision + ".exe"
    digest = ("ef426a4967f0a4657343242e85c290a8fb3272c6145c230439c587a0a97f9969" if arm else
              "95343c871869cc0ab57ecec26b2f9af0370eb9c954f7e5ddd017163e4e0d09a0")
    base = "https://frippery.org/files/busybox/"
    box = fetch(base + exe, cache / exe, digest)
    src = f"busybox-w32-{revision}.tgz"
    fetch(base + src, sources / src)
    (lib / "shell").mkdir(exist_ok=True)
    for app in "sh mkdir rm cp dd mv cat".split():
        shutil.copy2(box, lib / "shell" / (app + ".exe"))


def main(build, host):
    cache = build / "downloads"
    sources = build / "sources"
    root = build / "parts/runtime"
    lib = root / "lib"
    lib.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as temp:
        stage = Path(temp)
        python = install_python(host, stage / "python", cache, sources)
        versions = [f"CPython {PYTHON}", f"picotool {PICO}"]
        mods = ["pyserial==3.5"]
        if host in ("linux-x86_64", "macos-arm64", "windows-x86_64"):
            mods.append("apio==" + APIO)
        versions += install_modules(python, mods, sources, stage / "pip.json")
        if host == "windows-arm64":
            x64 = install_python("windows-x86_64", stage / "apio-python", cache, sources)
            versions += install_modules(x64, ["apio==" + APIO], sources, stage / "apio.json")
            shutil.copytree(x64.parent, lib / "apio-python", dirs_exist_ok=True)
        shutil.copytree(stage / "python", lib / "python", symlinks=not host.startswith("windows"),
                        dirs_exist_ok=True, ignore=shutil.ignore_patterns("__pycache__"))
        suffix = {"linux-x86_64": "x86_64-lin.tar.gz", "linux-arm64": "aarch64-lin.tar.gz",
                  "macos-x86_64": "mac.zip", "macos-arm64": "mac.zip",
                  "windows-arm64": "x64-win.zip", "windows-x86_64": "x64-win.zip"}[host]
        name = f"picotool-{PICO}-{suffix}"
        archive = release_asset("raspberrypi/pico-sdk-tools", f"v{PICO}-0", name, cache)
        pico = stage / "pico"
        if name.endswith(".zip"):
            with zipfile.ZipFile(archive) as z:
                z.extractall(pico)
        else:
            with tarfile.open(archive) as tar:
                tar.extractall(pico, filter="data")
        exe, = [p for p in pico.rglob("picotool.exe" if host.startswith("windows") else "picotool") if p.is_file()]
        shutil.copytree(exe.parent, lib / "pico", dirs_exist_ok=True)
        (lib / "pico" / exe.name).chmod(0o755)
        fetch(f"https://github.com/raspberrypi/picotool/archive/refs/tags/{PICO}.tar.gz",
              sources / f"picotool-{PICO}.tar.gz")
        fpga_loader(stage, build, host, lib, sources)
        versions.append("openFPGALoader 1.1.1")
        if host.startswith("windows"):
            windows_shell(host, lib, sources, cache)
            versions.append("BusyBox for Windows FRP-6354-g5f09fb446")
        licenses = root / "licenses"
        licenses.mkdir(exist_ok=True)
        (licenses / "runtime.versions").write_text("\n".join(sorted(set(versions))) + "\n")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), sys.argv[2])
