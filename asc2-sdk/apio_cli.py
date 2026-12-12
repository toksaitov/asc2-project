"""Keep the FPGA tools inside the SDK, including when its path contains spaces."""

from contextlib import contextmanager
from importlib.metadata import distribution
import os
from pathlib import Path
import sys
import tempfile


def permitted(path):
    return all(33 <= ord(ch) <= 126 for ch in str(path))


@contextmanager
def tool_store(home):
    if permitted(home):
        yield home
        return
    # Apio 1.6 checks its home path before starting SCons. A temporary name
    # points at the same directory for the lifetime of Apio and its children.
    base = Path(tempfile.gettempdir())
    if not permitted(base):
        base = Path(os.environ["SystemRoot"]) / "Temp" if os.name == "nt" else Path("/tmp")
    with tempfile.TemporaryDirectory(prefix="apio-", dir=base) as tmp:
        alias = Path(tmp) / "tools"
        if os.name == "nt":
            import _winapi
            _winapi.CreateJunction(str(home), str(alias))
        else:
            alias.symlink_to(home, target_is_directory=True)
        yield alias


def quote_wrappers(packages):
    # A wrapper of oss-cad-suite finds its folder by the real path, which has
    # the spaces that the temporary name hides, and some run their Python by
    # that path without quotes.
    for script in (packages / "oss-cad-suite/bin").glob("*"):
        if script.is_symlink() or not script.is_file() or script.stat().st_size > 65536:
            continue
        text = script.read_bytes()
        fixed = text.replace(b"exec $release_bindir_abs/", b'exec "$release_bindir_abs"/')
        if fixed != text:
            script.write_bytes(fixed)


def main():
    home = Path(__file__).resolve().parents[2] / "lib/apio"
    home.mkdir(exist_ok=True)
    if os.name != "nt" and not permitted(home):
        quote_wrappers(home / "packages")
    if os.name == "nt":
        # The Yosys of apio for Windows, 0.63+173, aborts with "Invalid
        # argument" when it works on several threads, and on two it does not
        # finish; on one it builds a Tang design in six minutes.
        os.environ.setdefault("YOSYS_MAX_THREADS", "1")
    entry, = distribution("apio").entry_points.select(group="console_scripts", name="apio")
    with tool_store(home) as path:
        os.environ["APIO_HOME"] = str(path)
        os.environ["APIO_PACKAGES"] = str(path / "packages")
        return entry.load()()


if __name__ == "__main__":
    sys.exit(main())
