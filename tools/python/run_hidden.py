"""Runs a program that opens windows without showing them: in a KWin of its own that
draws to no screen, with settings, clipboard, pointer and keyboard of its own.

Usage: python3 tools/python/run_hidden.py [--out FOLDER] build/release/bin/landmotun --smoke

--out FOLDER gives the program that folder in place of out/ in the current one, so
that several window checks can run at the same time. A program that lies in out/
itself is then not found.

The program draws on the real graphics card. Its times mean nothing, as there is no
screen to keep pace with: measure (--frame-times) with run_beside.py. The output is the
program's, both streams on standard output, and so is the exit status. If the hidden
KWin can't start or ends too early, the status is 125; never a window on the desktop.

NOTHING STAYS BEHIND: all of it runs in a process space of its own (bwrap
--unshare-pid), which the system empties when the program ends or this script does,
however it ends. The session's D-Bus (BUS) starts no services: those of the desktop, such
as xdg-desktop-portal-kde and ksecretd, don't end with a session. Its socket lies in the
runtime folder, which is the session's own too, and not in /tmp.

Needs kwin_wayland (KDE Plasma 6), dbus-run-session and bwrap.
"""

from __future__ import annotations

import contextlib
import os
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

NO_STATUS = 125  # of the program's own
RUNTIME = os.environ.get("XDG_RUNTIME_DIR", f"/run/user/{os.getuid()}")
BUS = f"""<busconfig>
  <type>session</type>
  <listen>unix:dir={RUNTIME}</listen>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
  </policy>
</busconfig>
"""


def give_up(reason: str) -> int:
    print(f"run_hidden: {reason}", file=sys.stderr, flush=True)
    return NO_STATUS


def closed_off(command: list[str], own_out: str | None) -> list[str]:
    """The command in a process space of its own (NOTHING STAYS BEHIND), with an empty
    folder in place of the one that has the desktop's sockets, and own_out over out/."""
    bwrap = ["bwrap", "--die-with-parent", "--unshare-pid", "--dev-bind", "/", "/", "--proc", "/proc",
             "--perms", "0700", "--tmpfs", RUNTIME]  # fmt: skip
    if own_out:
        own, out = Path(own_out).resolve(), Path.cwd() / "out"
        own.mkdir(parents=True, exist_ok=True)
        out.mkdir(exist_ok=True)
        bwrap += ["--bind", str(own), str(out)]
    return [*bwrap, "--", *command]


def environment(folder: Path) -> dict[str, str]:
    """This one without the way to the desktop's screen, and with folders of its own."""
    own = {name: value for name, value in os.environ.items() if name not in ("DISPLAY", "WAYLAND_DISPLAY")}
    for name in ("config", "cache", "data"):
        (folder / name).mkdir()
        own[f"XDG_{name.upper()}_HOME"] = str(folder / name)
    return own


def stop(session: subprocess.Popen[bytes]) -> None:
    """Ends the session, if it still runs. The first process inside is killed, not bwrap,
    which then ends once the process space is empty."""
    while session.poll() is None:
        with contextlib.suppress(OSError):  # it may end by itself in between
            for first in Path(f"/proc/{session.pid}/task/{session.pid}/children").read_text().split():
                os.kill(int(first), signal.SIGKILL)
        with contextlib.suppress(subprocess.TimeoutExpired):  # bwrap may not have begun yet
            session.wait(timeout=0.2)


def run(command: list[str], own_out: str | None, folder: Path) -> int:
    output, status = folder / "output", folder / "status"
    output.touch()
    inside = folder / "inside.sh"
    inside.write_text(
        f"cd {shlex.quote(os.getcwd())}\n{shlex.join(command)} > {shlex.quote(str(output))} 2>&1\n"
        f"echo $? > {shlex.quote(str(status))}\n"
    )
    bus, log = folder / "bus.conf", folder / "kwin.log"
    bus.write_text(BUS)
    with log.open("wb") as kwin_says, output.open("rb") as program_says:
        session = subprocess.Popen(
            closed_off(
                ["dbus-run-session", f"--config-file={bus}", "--", "kwin_wayland", "--virtual",
                 "--width", "1920", "--height", "1200", "--no-lockscreen", "--socket", "hidden", "--exit-with-session", shlex.join(["sh", str(inside)])],
                own_out,
            ),
            env=environment(folder), stdin=subprocess.DEVNULL, stdout=kwin_says, stderr=kwin_says,
            start_new_session=True,
        )  # fmt: skip
        try:
            running = True
            while running:
                running = session.poll() is None
                sys.stdout.buffer.write(program_says.read())
                sys.stdout.buffer.flush()
                time.sleep(0.1 if running else 0)
        finally:
            stop(session)
    if not status.exists():
        return give_up("the hidden KWin ended before the program did:\n" + log.read_text(errors="replace")[-2000:])
    return int(status.read_text())


def end_once(number: int, _: object) -> None:
    """Ends the script. timeout sends its signal twice: the second must not cut the
    tidying up short."""
    for asked_to_stop in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(asked_to_stop, signal.SIG_IGN)
    sys.exit(128 + number)


def main() -> int:
    command = sys.argv[1:]
    own_out = None
    if command[:1] == ["--out"]:
        own_out, command = (command[1:2] or [""])[0], command[2:]
    if not command or own_out == "":
        raise SystemExit(__doc__)
    for tool in ("kwin_wayland", "dbus-run-session", "bwrap"):
        if not shutil.which(tool):
            return give_up(f"{tool} is not installed")
    for asked_to_stop in (signal.SIGTERM, signal.SIGHUP):
        if signal.getsignal(asked_to_stop) != signal.SIG_IGN:  # as nohup leaves it
            signal.signal(asked_to_stop, end_once)
    with tempfile.TemporaryDirectory(prefix="run-hidden-") as folder:
        return run(command, own_out, Path(folder))


if __name__ == "__main__":
    sys.exit(main())
