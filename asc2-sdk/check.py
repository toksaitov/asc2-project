"""Exercise the installed commands from a writable directory outside the SDK."""

from contextlib import contextmanager
import hashlib
import importlib.util
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import threading
import zlib

SDK = Path(__file__).resolve().parents[2]
IMAGES = [
    ("hello-s", "hello-s.expect", 252, 0xf8e36c53),
    ("hello-tcc", "hello.expect", 74354, 0x6a4804f8),
    ("hello-clang", "hello.expect", 40221, 0x102a74a7),
    ("hello-gcc", "hello.expect", 53684, 0x84570073),
]


def run(*args, contains=(), timeout=240):
    result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
    text = result.stdout.decode(errors="replace")
    if result.returncode or any(item not in text for item in contains):
        raise RuntimeError(f"{list(map(str, args))}\n{text}")
    return text


def check_tools():
    tools = """asa asc asc_sim asc_reftrace asc_gdb asc_elf2fw asc_krffs alm-elf2flt xv6-mkfs
               alm-tcc alm-clang alm-ld.lld alm-lldb alm-llc alm-llvm-mc alm-llvm-ar alm-llvm-ranlib
               alm-llvm-nm alm-llvm-objcopy alm-llvm-objdump alm-llvm-readelf alm-llvm-strip
               alm-llvm-dwarfdump alm-elf-gcc alm-elf-as alm-elf-ld alm-elf-ar alm-elf-ranlib
               alm-elf-nm alm-elf-objdump alm-elf-gdb qemu-system-alm make asc2-python bridge
               picotool openFPGALoader asc2-sdk-check""".split()
    host = (SDK / "VERSION").read_text().splitlines()[0].split()[-1]
    if host.startswith("linux-"):
        tools.append("qemu-alm")
    if host in ("linux-x86_64", "macos-arm64", "windows-x86_64", "windows-arm64"):
        tools.append("apio")
        run("apio", "--version")
    for name in tools:
        found = shutil.which(name)
        if not found or Path(found).parent.resolve() != SDK / "bin":
            raise RuntimeError(f"{name} resolves to {found}")
    for file in ["boards/tang-20k/hardware.fs", "boards/tang-20k-8m/hardware.fs",
                 "boards/linux/disk.img", "boards/linux/loader.bin",
                 *["boards/bridge/" + n + ".uf2" for n in ("pico", "pico-8m", "tiny", "tiny-linux", "pico-plus2-psram")]]:
        if not (SDK / file).stat().st_size:
            raise ValueError(file)
    run("make", "--version", contains=["GNU Make"])
    run("bridge", "--help", contains=["Runs a program"])
    run("picotool", "version")
    run("openFPGALoader", "--Version", contains=["openFPGALoader"])
    argument = 'a space and a "quote"'
    run("asc2-python", "-I", "-c", "import bz2,ctypes,lzma,sqlite3,ssl,sys; assert ssl.create_default_context().get_ca_certs(); print(sys.argv[1])", argument, contains=[argument])
    print("passed: installed commands", flush=True)


def check_images():
    for name, expected, retired, checksum in IMAGES:
        path = Path("examples/bare", name + ".bin")
        want = (path.parent / expected).read_bytes()
        value = 0x811c9dc5
        for byte in path.read_bytes():
            value = ((value ^ byte) * 0x01000193) & 0xffffffff
        if value != checksum:
            raise ValueError(f"{name}: firmware checksum {value:08x}, expected {checksum:08x}")
        until = ["-u", "Almurut II!"] if name == "hello-s" else []
        program = path if until else path.with_suffix(".elf")
        count = run("asc_reftrace", "-q", "-c", *until, "-o", "console", program).strip()
        if count != f"retired {retired}" or Path("console").read_bytes() != want:
            raise ValueError(f"{program}: {count}, expected {retired} and {expected}")
        run("asc_sim", *until, "-o", "console", program)
        if program.suffix == ".elf":
            output = run("asc", "--console", program).replace("\r\n", "\n")
            if output != want.decode():
                raise ValueError(f"Emulator console differs from {expected}")
        if Path("console").read_bytes() != want:
            raise ValueError(f"Chip console differs from {expected}")
        machine = "asc2,max-retired=10000000" + (",until=Almurut II!" if until else "")
        run("qemu-system-alm", "-M", machine, "-display", "none", "-monitor", "none",
            "-serial", "file:console", "-bios", path)
        if Path("console").read_bytes() != want:
            raise ValueError(f"QEMU console differs from {expected}")
        print(f"passed: {name}, {count}", flush=True)


def check_bridge():
    spec = importlib.util.spec_from_file_location("bridge", SDK / "lib/asc2/bridge.py")
    bridge = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(bridge)
    elf = Path("examples/bare/hello-tcc.elf")
    firmware = elf.with_suffix(".bin").read_bytes()

    class Monitor:
        def must(self, command):
            if command != "stat":
                raise ValueError(command)
            return [], "ok stat ram_size=196608"

        def write(self, data):
            self.data = data

        def answer(self, timeout=5):
            if self.data == bridge.MONITOR_KEY + f"load {len(firmware)}\n".encode():
                return [], "ok send"
            if self.data != firmware:
                raise ValueError("Bridge sent different firmware bytes")
            return [], f"ok load crc={zlib.crc32(firmware):08x}"

    bridge.Bridge.load(Monitor(), elf)
    print("passed: bridge sent the firmware bytes of a linked ELF to a monitor stand-in", flush=True)


def stop(child):
    if child.poll() is None:
        if os.name == "nt":
            subprocess.run(["taskkill.exe", "/PID", str(child.pid), "/T", "/F"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        else:
            child.kill()
    child.wait(timeout=10)


def check_boot(guest, welcome, disk):
    master = SDK / "images" / guest / disk
    def checksum():
        with master.open("rb") as file:
            return hashlib.file_digest(file, "sha256").digest()
    before = checksum()
    output = bytearray()
    ready = threading.Event()
    with subprocess.Popen(["asc", "--boot", guest], stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as child:
        def read_console():
            while chunk := child.stdout.read1(4096):
                output.extend(chunk)
                if welcome in output:
                    ready.set()
                    return
        reader = threading.Thread(target=read_console)
        reader.start()
        try:
            if not ready.wait(120):
                raise ValueError(f"{guest} boot: {output[-1024:]!r}")
        finally:
            stop(child)
            reader.join()
    if before != checksum():
        raise ValueError(f"Boot changed {master}")
    print(f"passed: asc --boot {guest}, master disk unchanged", flush=True)


def check_systems():
    for guest, text, disk in [("rach2", b"Rach2 for Almurut II", "system.img"),
                              ("xv6", b"init: starting sh", "fs.img"), ("linux", b"BusyBox", "disk.img")]:
        check_boot(guest, text, disk)
    run("make", "-C", "examples/rach2", "run")
    rach2 = Path("examples/rach2")
    for name in ("session", "hello"):
        if (rach2 / (name + ".txt")).read_bytes() != (rach2 / (name + ".expect")).read_bytes():
            raise ValueError(f"Rach2 {name} differs")
    run("asc_krffs", "check", rach2 / "after.img", contains=["the file system is sound"])
    run("asc_reftrace", "--ram", "8M", "-q", "-n", "1000000000", "-u", "$ ", "-o", "console",
        "-d", "images/xv6/fs.img", "images/xv6/xv6.bin")
    if b"init: starting sh" not in Path("console").read_bytes():
        raise ValueError("xv6 did not start its shell")
    run("qemu-system-alm", "-M", "asc2,max-retired=0,until=$ ", "-m", "8M", "-display", "none",
        "-monitor", "none", "-serial", "file:console", "-drive", "file=images/xv6/fs.img,format=raw",
        "-bios", "images/xv6/xv6.bin")
    if b"init: starting sh" not in Path("console").read_bytes():
        raise ValueError("xv6 did not start its shell in QEMU")
    expected = ["Hello from Linux on Alm!", "argument 1: one", "argument 2: two"]
    run("make", "-C", "examples/linux", "run", contains=expected, timeout=900)
    run("qemu-system-alm", "-M", "asc2,max-retired=0,input=examples/linux/session.in,prompt=# ,until=System halted",
        "-m", "8M", "-display", "none", "-monitor", "none", "-serial", "file:console",
        "-drive", "file=examples/linux/disk.img,format=raw", "-bios", "images/linux/loader.bin")
    if any(word not in Path("console").read_text(encoding="utf-8", errors="replace") for word in expected):
        raise ValueError("Linux session in QEMU differs")
    if sys.platform.startswith("linux"):
        run("qemu-alm", "examples/linux/hello", "one", "two", contains=expected)
        run("qemu-alm", "examples/linux/hello-s", contains=["Hello from assembly!"])
    print("passed: Rach2, xv6 and Linux", flush=True)


@contextmanager
def server(program):
    with open("server.log", "wb") as log, subprocess.Popen(
            ["asc_gdb", "-g", "0", program], stdout=log, stderr=log) as child:
        try:
            end = time.monotonic() + 15
            while time.monotonic() < end and child.poll() is None:
                found = re.search(rb"Waiting for a debugger on port (\d+)\r?\n", Path("server.log").read_bytes())
                if found:
                    yield "127.0.0.1:" + found[1].decode()
                    return
                time.sleep(0.05)
            raise RuntimeError(Path("server.log").read_text(encoding="utf-8", errors="replace"))
        finally:
            stop(child)


def frame(body):
    escaped = bytearray()
    for byte in body:
        if byte in b"#$}*":
            escaped.append(ord("}"))
            byte ^= 0x20
        escaped.append(byte)
    return b"$" + escaped + b"#%02x" % (sum(escaped) & 0xff)


def check_xml(program, directory):
    requests = bytearray()
    expected = bytearray()
    for name in ("target.xml", "alm-core.xml", "alm-sys.xml", "alm-dot.xml"):
        xml = (directory / name).read_bytes()
        if not xml:
            raise ValueError(name + " is empty")
        for start in range(0, len(xml), 256):
            part = xml[start:start + 256]
            end = b"l" if start + len(part) == len(xml) else b"m"
            requests += frame(f"qXfer:features:read:{name}:{start:x},100".encode()) + b"+"
            expected += b"+" + frame(end + part)
    result = subprocess.run(["asc_gdb", "-o", "debug.out", program], input=requests,
                            stdout=subprocess.PIPE, timeout=20)
    if result.stdout != expected:
        raise ValueError("The debug server returned a different target description")
    print("passed: four XML register descriptions over the debug pipe", flush=True)


def check_debuggers():
    elf = "examples/bare/hello-clang.elf"
    check_xml(elf, SDK / "lib/asc2")
    with server(elf) as addr:
        reply = run("alm-elf-gdb", "-batch", elf, "-ex", "target remote " + addr, "-ex", "break main",
            "-ex", "continue", "-ex", "print divisor", "-ex", "info registers cr0", "-ex", "kill",
            contains=["Breakpoint 1, main", "$1 = 7"])
        if not re.search(r"^cr0\s+0x[0-9a-f]+", reply, re.M):
            raise ValueError(reply)
    with server(elf) as addr:
        run("alm-lldb", "-b", elf, "-o", "gdb-remote " + addr, "-o", "breakpoint set -n main",
            "-o", "continue", "-o", "target variable divisor", "-o", "register read cr0", "-o", "process kill",
            contains=["stop reason = breakpoint 1", "divisor = 7", "cr0 = 0x"])
    print("passed: GDB and LLDB", flush=True)


def check():
    check_tools()
    for directory in ("examples", "images"):
        shutil.copytree(SDK / directory, directory, copy_function=shutil.copyfile)
        for root, dirs, files in os.walk(directory):
            os.chmod(root, 0o755)
    before = set(Path("examples").rglob("*"))
    run("make", "-C", "examples")
    check_images()
    check_bridge()
    check_systems()
    check_debuggers()
    for args in [("alm-clang", "-print-resource-dir"), ("alm-elf-gdb", "-batch", "-ex", "show data-directory")]:
        location = run(*args).replace("\\", "/").casefold()
        if SDK.as_posix().casefold() not in location:
            raise ValueError(location)
    run("qemu-system-alm", "-display", "help", contains=["none"])
    run("qemu-system-alm", "-M", "asc2,max-retired=10000000", "-display", "none", "-monitor", "none",
        "-serial", "file:console", "-vnc", "127.0.0.1:0,to=99", "-k", "de", "-bios", "examples/bare/hello-tcc.bin")
    if Path("console").read_bytes() != Path("examples/bare/hello.expect").read_bytes():
        raise ValueError("Incorrect console output with VNC")
    Path("array.c").write_text("#include <alm_array.h>\nint main(void) { return 0; }\n")
    run("alm-clang", "-c", "array.c")
    run("alm-elf-ar", "rc", "libhello.a", "examples/bare/hello-gcc.o")
    run("alm-elf-ranlib", "libhello.a")
    run("alm-elf-nm", "--print-armap", "libhello.a", contains=["main in hello-gcc.o"])
    run("make", "-C", "examples", "clean")
    if before != set(Path("examples").rglob("*")):
        raise ValueError("make clean left example products")


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, lambda signum, stack: sys.exit(128 + signum))
    previous = Path.cwd()
    with tempfile.TemporaryDirectory(prefix="asc2 sdk ") as tmp:
        try:
            os.chdir(tmp)
            check()
        finally:
            os.chdir(previous)
    print("passed")
