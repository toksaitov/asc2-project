"""Build the two FPGA projects and their matching bridge firmware."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

PLATFORM = Path(__file__).resolve().parents[1]
TANG = PLATFORM / "asc2-targets/tang-nano-20k"
BRIDGE = PLATFORM / "asc2-bridge/firmware"


def main(build, chip):
    boards = build / "parts/boards/boards"
    boards.mkdir(parents=True, exist_ok=True)
    subprocess.run(["make", "-C", TANG, "build", "build-8m", f"CHIP_DIR={chip}"], check=True)
    for project, folder in [("apio", "tang-20k"), ("apio-8m", "tang-20k-8m")]:
        src = TANG / "build" / project
        shutil.copytree(src, boards / folder, dirs_exist_ok=True, ignore=shutil.ignore_patterns("_build"))
        shutil.copy2(src / "_build/default/hardware.fs", boards / folder / "hardware.fs")
    disk = build / "parts/alm/boards/linux/disk.img"
    sectors, remainder = divmod(disk.stat().st_size, 4096)
    if remainder or not 0 < sectors <= 920:
        raise ValueError("Invalid RP2350-Tiny Linux disk size")
    notices = build / "parts/boards/licenses"
    notices.mkdir(exist_ok=True)
    shutil.copy2(chip / "LICENSE", notices / "Almurut-II")
    pico = Path(os.environ["PICO_SDK_PATH"])
    for license in sorted(pico.glob("LICENSE*")):
        if license.is_file():
            shutil.copy2(license, notices / ("pico-sdk-" + license.name))
    firmware = boards / "bridge"
    firmware.mkdir(exist_ok=True)
    for name, board, options in [
        ("pico", "pico", []), ("pico-8m", "pico", ["-DBRIDGE_WINDOW=0x2C000"]),
        ("tiny", "waveshare_rp2350_tiny", []),
        ("tiny-linux", "waveshare_rp2350_tiny", [f"-DDISK_SECS={sectors}"]),
        ("pico-plus2-psram", "pimoroni_pico_plus2_rp2350", ["-DBRIDGE_MEM=psram"]),
    ]:
        with tempfile.TemporaryDirectory(dir=build) as out:
            subprocess.run(["cmake", "-S", BRIDGE, "-B", out, "-G", "Ninja", f"-DPICO_BOARD={board}",
                            "-DPICO_SDK_PATH=" + os.environ["PICO_SDK_PATH"], *options], check=True)
            subprocess.run(["cmake", "--build", out, "--parallel", "4"], check=True)
            shutil.copy2(Path(out) / "bridge.uf2", firmware / (name + ".uf2"))


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
