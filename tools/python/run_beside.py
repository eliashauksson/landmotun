"""Runs a program so that its windows open on the workspace (virtual desktop) of the
terminal this was started from, and not on the one being looked at.

Usage: python3 tools/python/run_beside.py build/release/bin/landmotun --smoke

For KDE Plasma 6, where a Wayland program cannot choose its workspace but a script
in the window manager can: for as long as the program runs, KWin holds a script that
moves each window of the program's process to the workspace of the terminal's window,
the nearest of this process's ancestors that has one. While another workspace is shown,
the keyboard stays with the window that had it. Nothing is left behind in KWin's
settings. Elsewhere the program is run all the same, with a warning. The exit status is
the program's. Needs only the standard library and gdbus.
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

KWIN_SCRIPT = """
const ancestors = %(ancestors)s;  // the nearest first
const program = %(program)d;
function terminal() {
    for (const pid of ancestors) {
        const found = workspace.windowList().find(w => w.pid === pid && w.normalWindow);
        if (found) {
            return found;
        }
    }
    return null;
}
let before = workspace.activeWindow;  // the last active window that is not the program's
function remember(w) {
    if (w && w.pid !== program) {
        before = w;
    }
}
function place(w) {
    const beside = w.pid === program ? terminal() : null;
    if (!beside) {
        return;
    }
    w.desktops = beside.desktops;
    // KWin has already given the new window the keyboard, and leaves it there when the
    // window moves to a workspace that is not shown.
    const shown = w.desktops.length === 0 || w.desktops.includes(workspace.currentDesktop);
    if (!shown && before) {
        workspace.activeWindow = before;
    }
}
workspace.windowActivated.connect(remember);
workspace.windowAdded.connect(place);
"""


def ancestors() -> list[int]:
    """The processes above this one, the nearest first, without init."""
    found = []
    pid = os.getppid()
    while pid > 1:
        found.append(pid)
        # The name, in brackets, can hold anything; the parent is the second field after it.
        pid = int(Path(f"/proc/{pid}/stat").read_text().rpartition(")")[2].split()[1])
    return found


def kwin(path: str, method: str, *arguments: str) -> str:
    return subprocess.run(
        ["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", path,
         "--method", method, *arguments],
        check=True, capture_output=True, text=True, timeout=5,
    ).stdout  # fmt: skip


def load(program: int, name: str) -> None:
    text = KWIN_SCRIPT % {"ancestors": ancestors(), "program": program}
    with tempfile.NamedTemporaryFile("w", suffix=".js") as file:
        file.write(text)
        file.flush()
        answer = kwin("/Scripting", "org.kde.kwin.Scripting.loadScript", file.name, name)
        number = int(re.search(r"-?\d+", answer)[0])
        if number < 0:
            raise OSError("KWin did not take the script")
        kwin(f"/Scripting/Script{number}", "org.kde.kwin.Script.run")


def main() -> int:
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    ready, go = os.pipe()
    program = os.fork()
    if program == 0:  # waits until KWin knows its process number, which exec keeps
        os.close(go)
        os.read(ready, 1)
        os.close(ready)
        try:
            os.execvp(sys.argv[1], sys.argv[1:])
        except OSError as error:
            print(f"{sys.argv[1]}: {error.strerror}", file=sys.stderr, flush=True)
            os._exit(127)
    os.close(ready)
    name = f"landmotun-beside-{program}"
    try:
        load(program, name)
    except (OSError, subprocess.SubprocessError) as error:
        print(f"run_beside: the window opens where it will: {error}", file=sys.stderr, flush=True)
    os.close(go)
    try:
        status = os.waitpid(program, 0)[1]
    finally:
        subprocess.run(
            ["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/Scripting",
             "--method", "org.kde.kwin.Scripting.unloadScript", name],
            capture_output=True,
        )  # fmt: skip
    return os.waitstatus_to_exitcode(status) % 256


if __name__ == "__main__":
    sys.exit(main())
