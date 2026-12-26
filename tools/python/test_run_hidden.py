"""Tests for run_hidden.py, with small programs in place of the app. Needs what it needs.

Usage: python3 tools/python/test_run_hidden.py
"""

from __future__ import annotations

import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent / "run_hidden.py"
SHOW = "import os, sys; print([os.environ.get(name) for name in sys.argv[1:]])"


class RunHidden(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)

    def run_hidden(self, *arguments: str, **environment: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, SCRIPT, *arguments], cwd=self.root, env={**os.environ, **environment},
            capture_output=True, text=True, timeout=20,
        )  # fmt: skip

    def left(self) -> list[str]:
        """The processes that a run of this test has started and that still run."""
        found = []
        for process in Path("/proc").glob("[0-9]*"):
            try:
                if str(self.root).encode() in (process / "environ").read_bytes():
                    found.append((process / "cmdline").read_text().replace("\0", " "))
            except OSError:  # another user's, or gone
                continue
        return found

    def test_output_and_status_are_the_programs(self) -> None:
        run = self.run_hidden("sh", "-c", 'pwd; echo "$1"; echo wrong >&2; exit 3', "sh", "two  words; $HOME")
        self.assertEqual((run.returncode, run.stderr), (3, ""))
        self.assertEqual(run.stdout, f"{self.root}\ntwo  words; $HOME\nwrong\n")

    def test_away_from_the_desktop(self) -> None:
        names = ["DISPLAY", "WAYLAND_DISPLAY", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME"]
        desktop = {name: f"the desktop's {name}" for name in names}
        shown = self.run_hidden(sys.executable, "-c", SHOW, *names, **desktop).stdout
        display, wayland, *folders = eval(shown)
        self.assertIsNone(display)
        self.assertEqual(wayland, "hidden")
        for folder, name in zip(folders, ("config", "cache", "data"), strict=True):
            self.assertRegex(folder, rf"/run-hidden-[^/]+/{name}$")

    def test_a_bus_of_its_own(self) -> None:
        list_names = ["gdbus", "call", "--session", "--dest", "org.freedesktop.DBus", "--object-path", "/",
                      "--method", "org.freedesktop.DBus.ListActivatableNames"]  # fmt: skip
        run = self.run_hidden("sh", "-c", 'echo "$DBUS_SESSION_BUS_ADDRESS"; "$@"', "sh", *list_names)
        address, names = run.stdout.splitlines()
        self.assertRegex(address, rf"^unix:path={os.environ['XDG_RUNTIME_DIR']}/dbus-")
        self.assertEqual(names, "(['org.freedesktop.DBus'],)")

    def test_the_desktops_sockets_are_out_of_reach(self) -> None:
        shown = self.run_hidden("sh", "-c", 'ls "$XDG_RUNTIME_DIR"').stdout.split()
        self.assertIn("hidden", shown)
        self.assertEqual([name for name in shown if name == "bus" or name.startswith("wayland-")], [])

    def test_output_comes_while_it_runs(self) -> None:
        # Counted from the first line, as KWin takes long to start on a busy computer.
        run = subprocess.Popen(
            [sys.executable, SCRIPT, "sh", "-c", "echo first; sleep 5"], cwd=self.root, stdout=subprocess.PIPE
        )
        self.assertEqual(run.stdout.readline(), b"first\n")
        shown = time.monotonic()
        self.assertEqual(run.communicate(timeout=60)[0], b"")
        self.assertGreater(time.monotonic() - shown, 2)

    def test_nothing_stays_behind(self) -> None:
        # A service that leaves its session, as those of D-Bus do.
        run = self.run_hidden("sh", "-c", "setsid sleep 5 & echo begun", TMPDIR=str(self.root))
        self.assertEqual((run.returncode, run.stdout), (0, "begun\n"))
        self.assertEqual(self.left(), [])
        self.assertEqual(os.listdir(self.root), [])

    def test_stopped_with_the_script(self) -> None:
        # It is writing when the signal comes, so the script has to wait for its end before it tidies up.
        write = """while [ $((n += 1)) != 4000 ]; do
            mkdir "$XDG_DATA_HOME/$n"
            [ $n != 50 ] || echo begun
        done"""
        for number in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT, signal.SIGKILL):
            with self.subTest(number.name):
                run = subprocess.Popen(
                    [sys.executable, SCRIPT, "sh", "-c", f"setsid sleep 5 & {write}"],
                    cwd=self.root, env={**os.environ, "TMPDIR": str(self.root)},
                    stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                )  # fmt: skip
                self.assertEqual(run.stdout.readline(), b"begun\n")
                run.send_signal(number)
                while number == signal.SIGTERM and run.poll() is None:  # timeout sends it twice
                    run.send_signal(number)
                    time.sleep(0.002)
                run.wait(timeout=10)
                run.stdout.close()
                # Python ends by itself at Ctrl-C, which a shell shows as 128 + SIGINT too.
                self.assertIn(run.returncode, (128 + number, -number))
                if number == signal.SIGKILL:
                    time.sleep(0.5)  # nobody waits for the rest to end
                else:
                    self.assertEqual(os.listdir(self.root), [])
                self.assertEqual(self.left(), [])

    def test_goes_on_after_nohup(self) -> None:
        run = subprocess.Popen(
            ["nohup", sys.executable, SCRIPT, "sh", "-c", "echo begun; sleep 1; echo ended"],
            cwd=self.root, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
        )  # fmt: skip
        self.assertEqual(run.stdout.readline(), b"begun\n")
        run.send_signal(signal.SIGHUP)
        self.assertEqual(run.communicate(timeout=20)[0], b"ended\n")
        self.assertEqual(run.returncode, 0)

    def test_kwin_ends_too_early(self) -> None:
        # A stand-in, which starts the program, its last argument, and ends before it.
        tools = self.root / "tools"
        tools.mkdir()
        stand_in = tools / "kwin_wayland"
        stand_in.write_text('#!/bin/sh\nfor session; do :; done\nsh -c "$session" &\nsleep 1\n')
        stand_in.chmod(0o755)
        run = self.run_hidden("sh", "-c", "echo begun; sleep 5", PATH=f"{tools}:{os.environ['PATH']}")
        self.assertEqual((run.returncode, run.stdout), (125, "begun\n"))
        self.assertIn("ended before the program did", run.stderr)

    def test_own_out_folders_side_by_side(self) -> None:
        (self.root / "out").mkdir()
        (self.root / "out/kept").write_text("the tree's")
        write = 'ls out; echo "$1" > out/mine; sleep 2; cat out/mine'
        runs = [
            subprocess.Popen(
                [sys.executable, SCRIPT, "--out", folder, "sh", "-c", write, "sh", folder],
                cwd=self.root, stdout=subprocess.PIPE, text=True,
            )
            for folder in ("out/a", "b")
        ]  # fmt: skip
        self.assertEqual([run.communicate(timeout=60)[0] for run in runs], ["out/a\n", "b\n"])
        self.assertEqual((self.root / "out/a/mine").read_text(), "out/a\n")
        self.assertEqual((self.root / "b/mine").read_text(), "b\n")
        self.assertEqual(sorted(os.listdir(self.root / "out")), ["a", "kept"])

    def test_never_on_the_desktop_instead(self) -> None:
        tools = self.root / "tools"
        tools.mkdir()
        for name in ("dbus-run-session", "bwrap"):
            (tools / name).symlink_to(shutil.which(name))
        run = self.run_hidden("/usr/bin/touch", "ran", PATH=str(tools))
        self.assertEqual((run.returncode, run.stderr), (125, "run_hidden: kwin_wayland is not installed\n"))
        broken = tools / "kwin_wayland"
        broken.write_text("#!/bin/sh\necho no screen >&2\nexit 1\n")
        broken.chmod(0o755)
        run = self.run_hidden("/usr/bin/touch", "ran", PATH=f"{tools}:/usr/bin:/bin")
        self.assertEqual(run.returncode, 125)
        self.assertIn("no screen", run.stderr)
        self.assertFalse((self.root / "ran").exists())

    def test_usage(self) -> None:
        for arguments in ((), ("--out",), ("--out", "folder")):
            run = self.run_hidden(*arguments)
            self.assertEqual(run.returncode, 1)
            self.assertIn("Usage:", run.stderr)


if __name__ == "__main__":
    unittest.main()
