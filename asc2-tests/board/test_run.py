#!/usr/bin/env python3
"""Exercise a board run with a stand-in for the bridge and real child processes."""

import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

RUNNER = Path(__file__).with_name("run.py").resolve()
TESTS = RUNNER.parent.parent


class BoardRun(unittest.TestCase):
    def setUp(self):
        scratch = TESTS / "build" / "tmp"
        scratch.mkdir(parents=True, exist_ok=True)
        work = tempfile.TemporaryDirectory(dir=scratch)
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        with socket.socket() as unused:
            unused.bind(("127.0.0.1", 0))
            self.port = unused.getsockname()[1]
        self.backups = self.root / "kept disks"
        self.log = self.root / "calls"
        self.bridge = self.root / "bridge.py"
        self.bridge.write_text("""import os, sys
from pathlib import Path
args = sys.argv[1:]
with open(os.environ["CALLS"], "a") as file:
    print(args[-1] if args == ["board"] else "disk", file=file)
if args == ["board"]:
    print("12345678")
else:
    assert args[0] == "--board-file" and Path(args[1]).read_text().strip() == "12345678"
    assert args[2:4] == ["disk", "get"]
    Path(args[4]).write_bytes(b"saved disk")
    sys.exit(int(os.environ.get("DISK_STATUS", "0")))
""")
        self.make = self.root / "make"
        self.make.write_text("""#!/bin/sh
set -eu
make -s -f "$TEST_MAKEFILE" check
echo "make $*" >> "$CALLS"
""")
        self.make.chmod(0o755)
        self.makefile = self.root / "Makefile"
        self.makefile.write_text('check:\n\t@"$$PYTHON" -I "$$TEST_FILE" --runner --check\n')

    def invoke(self, *goals, **env):
        return subprocess.run([sys.executable, "-I", __file__, "--runner", str(self.backups),
                               str(self.make), *goals, "--", sys.executable, str(self.bridge)],
                              env=dict(os.environ, CALLS=str(self.log), TEST_PORT=str(self.port),
                                       TEST_FILE=str(Path(__file__).resolve()), TEST_MAKEFILE=str(self.makefile),
                                       PYTHON=sys.executable, **env),
                              capture_output=True, text=True)

    def test_two_goals_share_one_backup_and_lock(self):
        result = self.invoke("board-suite", "board-kernel")
        self.assertEqual(result.returncode, 0, result.stderr)
        calls = self.log.read_text().splitlines()
        self.assertEqual(calls[:2], ["board", "disk"])
        self.assertEqual(len(calls), 3)
        self.assertIn("board-suite board-kernel", calls[2])
        self.assertEqual(next(self.backups.glob("*/disk.img")).read_bytes(), b"saved disk")

    def test_failed_read_never_starts_make(self):
        self.assertNotEqual(self.invoke("board-kernel", DISK_STATUS="1").returncode, 0)
        self.assertEqual(self.log.read_text().splitlines(), ["board", "disk"])

    def test_retry_after_parent_sync_failure(self):
        sys.path.insert(0, str(RUNNER.parent))
        import run

        def sync(fd):
            if os.path.samestat(os.fstat(fd), self.root.stat()):
                raise OSError("backup parent sync failed")
            os.fsync(fd)

        args = [self.backups, str(self.make), "board-kernel", "--", "bridge"]
        with patch.object(run, "BENCH", ("127.0.0.1", self.port)), \
             patch.object(run, "sync_to_disk", sync), \
             patch.object(subprocess, "check_output", return_value="12345678"), \
             patch.object(subprocess, "run", side_effect=AssertionError("started disk transfer")):
            for attempt in range(2):
                with self.assertRaisesRegex(OSError, "backup parent sync failed"):
                    run.main(args)

    def test_read_only_target_skips_backup(self):
        result = self.invoke("board-keys")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("disk", self.log.read_text().splitlines())

    def test_busy_bench_refuses_before_opening_bridge(self):
        with socket.socket() as owner:
            owner.bind(("127.0.0.1", self.port))
            result = self.invoke("board-suite")
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("bench is busy", result.stderr)
            self.assertFalse(self.log.exists())
        self.assertEqual(self.invoke("board-screen").returncode, 0)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--runner"]:
        # Each test uses a private port, so a software check can run during a board run.
        sys.path.insert(0, str(RUNNER.parent))
        import run
        run.BENCH = ("127.0.0.1", int(os.environ["TEST_PORT"]))
        run.main(sys.argv[2:])
    else:
        unittest.main()
