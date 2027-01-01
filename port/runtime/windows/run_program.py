#!/usr/bin/env python3
"""Run one of the port's Windows programs under Wine on Linux.
At the time limit, ask it to exit and report any processes still running.

    python3 port/runtime/windows/run_program.py --seconds 300 --out DIR \\
        [--folder DIR] [--set NAME=VALUE ...] -- PROGRAM [WORD ...]

A timeout on Wine's launcher can leave the program running unseen on its
own desktop. This script follows the program through /proc.

- Run the .exe or .cmd on a private, invisible Wine desktop with empty
  input. Save its output in DIR/output.txt.
- Give each run a distinct PORT_RUN_MARK. Child processes inherit it.
- At the limit, ask the window to close with taskkill without /F.
  Ask by process ID for each matching name. Only windows on this
  desktop get the request.
- If the program stays open, send Ctrl+C to processes identified by
  both the mark and the executable they have mapped.
- Never force a process to exit. List remaining processes by ID and name,
  excluding Wine's shared services.

The default wait after each request is PATIENCE seconds. The program
also gets a later time limit in case this script is stopped. An existing
HALO2_PORT_WINDOWS_SECONDS or a value supplied by --set takes precedence.

Other scripts can call run(words, seconds, out) for a Result.
The command returns 125 if processes remain. Otherwise it returns 124
for "window" or "interrupt" and the low byte of the program's status
for "itself" (0 if unknown). A program that exits before the runner
confirms a window close request can count as "itself" even after the
time limit. The command returns 2 for missing prerequisites, argument
errors or an OSError or ValueError from run. A failure to start inside
Wine can leave the status unknown.
"""
import argparse
import collections
import contextlib
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import time

MARK = "PORT_RUN_MARK"
LIMIT = "HALO2_PORT_WINDOWS_SECONDS"
# Seconds to wait after each request to exit. This is longer than the 15 s after which
# the start-up (start_exit.h) ends a program whose exit-time functions hang.
PATIENCE = 20
# Add at least this many seconds to this script's limit and round down to whole seconds,
# unless the program's own limit is set already. It ends the program in case this script is stopped.
LIMIT_AFTER = 3 * PATIENCE
# Wine programs to leave out of the process list. Some serve other runs too.
SERVICES = {"services.exe", "winedevice.exe", "plugplay.exe", "svchost.exe", "rpcss.exe", "wineserver",
            "wineserver64", "explorer.exe", "tabtip.exe", "wineboot.exe"}

# how records "itself", "window", "interrupt" or "left".
# status is the 32-bit Windows exit status, or None if unknown.
# seconds excludes time spent asking the program to exit.
# left lists remaining processes as (id, name) pairs.
# In Process, files holds the names in /proc maps, including entries like [heap].
# They show whether it runs one of the port's programs.
Result = collections.namedtuple("Result", "how status seconds left")
Process = collections.namedtuple("Process", "id name files")


def processes(mark):
    """Readable processes with the run's mark and a name outside SERVICES, excluding this script."""
    found = []
    for entry in os.listdir("/proc"):
        if not entry.isdigit() or int(entry) == os.getpid():
            continue
        place = pathlib.Path("/proc", entry)
        try:
            if ("%s=%s" % (MARK, mark)).encode() not in (place / "environ").read_bytes().split(b"\0"):
                continue
            words = (place / "cmdline").read_bytes().split(b"\0")
            maps = (place / "maps").read_text(errors="replace")
        except OSError:
            continue
        name = re.split(r"[\\/]", words[0].decode(errors="replace"))[-1] if words[0] else ""
        if not name or name.lower() in SERVICES:
            continue
        rows = (row.split(None, 5) for row in maps.splitlines())
        files = {fields[5] for fields in rows if len(fields) == 6}
        found.append(Process(int(entry), name, files))
    return found


def of_the_port(found, images):
    """those of these processes that run one of the port's programs"""
    return [p for p in found if p.files & images]


def own(mark, images):
    """the run's processes that run one of the port's programs"""
    return of_the_port(processes(mark), images)


def batch_word(word, called=False):
    """Quote one argument for a batch command. Set called for arguments
    after "call", which makes the interpreter read the line twice."""
    if '"' in word or "\n" in word or not word.isascii():
        raise ValueError("a word the start file cannot hold: %r" % word)
    word = word.replace("%", "%%%%" if called else "%%")
    return '"%s"' % word if not word or re.search(r"[\s&|<>^()@!;,=]", word) else word


def windows_path(path):
    return "Z:" + str(path).replace("/", "\\")


def program_file(word, folder=None):
    """the program this word names: a file as it stands, or else one in the
    folder the program is to run in"""
    places = [pathlib.Path(word)] + ([pathlib.Path(folder, word)] if folder else [])
    for place in places:
        if place.is_file():
            return place.resolve()
    raise FileNotFoundError("no program %s" % " or ".join(str(place.resolve()) for place in places))


def run(words, seconds, out, folder=None, settings=None, patience=PATIENCE, size="1280x720", wine="wine", during=None,
        environment=None):
    """Run words[0] with the remaining arguments and return a Result.

    Use out for output and command files, replacing earlier ones.
    Run in folder, defaulting to the program's folder.
    Start with environment or the current environment, then apply settings.

    After seconds, ask the program to exit. If supplied, during(elapsed)
    runs about once a second and can request an earlier exit by returning
    True. Allow patience seconds after each request.
    """
    program = program_file(words[0], folder)
    folder, out = pathlib.Path(folder or program.parent).resolve(), pathlib.Path(out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    mark = "port-run-" + os.urandom(6).hex()
    # A .cmd can start any executable beside it. Match these paths against /proc maps.
    images = {str(p) for p in ([program] if program.suffix.lower() == ".exe"
                               else program.parent.glob("*.[eE][xX][eE]"))}
    env = dict(os.environ if environment is None else environment)
    for name in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(name, None)
    env.setdefault("WINEDEBUG", "-all")
    env.setdefault(LIMIT, str(int(seconds + max(LIMIT_AFTER, 3 * patience))))
    env.update(settings or {}, **{MARK: mark})
    status_file, start = out / "status.txt", out / "start.cmd"
    status_file.unlink(missing_ok=True)
    called = program.suffix.lower() != ".exe"
    command = [batch_word(word, called) for word in [windows_path(program)] + list(words[1:])]
    start.write_bytes(("@echo off\r\ncd /d %s\r\n%s%s > %s 2>&1 < nul\r\n(echo %%errorlevel%%)> %s\r\n" % (
        batch_word(windows_path(folder)), "call " if called else "", " ".join(command),
        batch_word(windows_path(out / "output.txt")), batch_word(windows_path(status_file)))).encode("ascii"))
    desktop = [wine, "explorer", "/desktop=%s,%s,null" % (mark, size)]

    def ended(limit):
        """Return True if the launcher and all port programs exit within limit seconds
        and the batch file writes the status or no marked processes remain.
        Wine's launcher can exit before the batch file starts the program.
        Once the status file exists, helpers alone do not keep this wait going.
        """
        end = time.monotonic() + limit
        while True:
            found = processes(mark)
            if not of_the_port(found, images) and launcher.poll() is not None:
                if not found or status_file.exists():
                    return True
            if time.monotonic() >= end:
                return False
            time.sleep(0.1)

    how, began = "itself", time.monotonic()
    with open(out / "wine.txt", "wb") as said:
        # by its name alone, from its own folder: a path with "%" or
        # brackets does not come whole through the command's line
        launcher = subprocess.Popen(desktop + ["cmd", "/c", start.name], cwd=str(out), env=env,
                                    stdin=subprocess.DEVNULL, stdout=said, stderr=said, start_new_session=True)
        try:
            while not ended(max(0.0, min(1.0, began + seconds - time.monotonic()))):
                passed = time.monotonic() - began
                if passed >= seconds or during and during(passed):
                    how = None
                    break
        except BaseException:
            finish(desktop, env, mark, images, ended, patience, out, said)
            raise
        lasted = time.monotonic() - began
        if how is None:
            how = finish(desktop, env, mark, images, ended, patience, out, said)
    # Check for the program and its helpers in the same process list.
    # If only helpers remain, give them time to exit before reporting them.
    end = time.monotonic() + PATIENCE
    left = processes(mark)
    while left and not of_the_port(left, images) and time.monotonic() < end:
        time.sleep(0.1)
        left = processes(mark)
    if how == "left" and not left:
        how = "interrupt"       # it ended after the last wait, before this look
    text = status_file.read_text(errors="replace").strip() if status_file.exists() else ""
    ended_with = int(text) & 0xffffffff if re.fullmatch(r"-?\d+", text) and not of_the_port(left, images) else None
    return Result("left" if left else how, ended_with, lasted, [(p.id, p.name) for p in left])


def finish(desktop, env, mark, images, ended, patience, out, said):
    """Ask the program to exit and return how the wait ends.

    Return "itself" if a retry finds that the run ends before a window
    close request is confirmed, or "window" if it ends during the wait
    after confirmation.
    Otherwise send Ctrl+C to any remaining port programs. Return
    "interrupt" if the run ends during that wait or "left" if it does not.
    """
    def ask(name, command):
        """Run a Wine command on this desktop and return its output.
        Give it a separate mark so processes() ignores it. The launcher
        can return before the command finishes, so wait for its .done file.
        """
        file, answer, through = (out / (name + end) for end in (".cmd", ".txt", ".done"))
        for old in (answer, through):
            old.unlink(missing_ok=True)
        file.write_bytes(("@echo off\r\n%s > %s 2>&1 < nul\r\necho.> %s\r\n" % (
            command, answer.name, through.name)).encode("ascii"))
        subprocess.run(desktop + ["cmd", "/c", file.name], cwd=str(out),
                       env=dict(env, LC_ALL="C.UTF-8", **{MARK: mark + "-ask"}),
                       stdin=subprocess.DEVNULL, stdout=said, stderr=said, start_new_session=True)
        limit = time.monotonic() + PATIENCE
        while not through.exists() and time.monotonic() < limit:
            time.sleep(0.05)
        return answer.read_text(errors="replace") if answer.exists() else ""

    # Retry until taskkill reports sending a close request for a matching
    # name. Wine's commands can take seconds, so this loop
    # has a separate deadline from the wait for the program to exit.
    end = time.monotonic() + PATIENCE
    asked = False
    while not asked and time.monotonic() < end:
        names = {pathlib.Path(name).name.lower() for p in own(mark, images) for name in p.files & images}
        rows = [row.strip().strip('"').split('","')
                for row in ask("list", "tasklist /fo csv /nh").splitlines()] if names else []
        numbers = [row[1] for row in rows if len(row) > 1 and row[0].lower() in names and row[1].isdigit()]
        if numbers:
            # another run's program of the same name has no window on this
            # desktop: taskkill finds none to ask, and leaves it alone
            asked = "Close message sent" in ask("close", "taskkill " + " ".join("/PID " + number for number in numbers))
        if not asked and ended(0.5):
            return "itself"
    if asked and ended(patience):
        return "window"
    for p in own(mark, images):
        with contextlib.suppress(ProcessLookupError):   # it may have ended since the look
            os.kill(p.id, signal.SIGINT)    # to Wine: a Ctrl+C typed at the program
    return "interrupt" if ended(patience) else "left"


def main():
    ap = argparse.ArgumentParser(description="Runs one of the port's Windows programs under Wine for a set time and "
                                 "asks it to end when that is over.")
    ap.add_argument("--seconds", type=float, required=True, help="how long it may run")
    ap.add_argument("--out", required=True, metavar="DIR", help="a folder for its output (output.txt, status.txt)")
    ap.add_argument("--folder", metavar="DIR", help="the folder it runs in, where PROGRAM is looked for too "
                    "(default: the program's)")
    ap.add_argument("--set", action="append", default=[], metavar="NAME=VALUE", help="a setting for its environment")
    ap.add_argument("--size", default="1280x720", help="the desktop's size (default 1280x720)")
    ap.add_argument("words", nargs="+", metavar="PROGRAM", help="after --: the program (.exe or .cmd) and its words")
    args = ap.parse_args()
    if not shutil.which("wine") or not os.path.isdir("/proc"):
        print("run_program: needs Wine, and a Linux host")
        return 2
    bad = [one for one in args.set if "=" not in one]
    if bad:
        ap.error("--set needs NAME=VALUE, not %s" % bad[0])
    try:
        result = run(args.words, args.seconds, args.out, args.folder, dict(one.split("=", 1) for one in args.set), size=args.size)
    except (OSError, ValueError) as error:
        print("run_program: not started: %s" % error)
        return 2
    print("run_program: %s after %.0f s, status %s" % (
        {"itself": "it ended by itself", "window": "its window was asked to close, and it ended",
         "interrupt": "it was asked by Ctrl+C, and ended", "left": "NOT ALL OF IT HAS ENDED"}[result.how], result.seconds,
        "0x%x" % result.status if result.status is not None else "not known"))
    for number, name in result.left:
        print("run_program: still there: process %d, %s" % (number, name))
    return 125 if result.left else 124 if result.how != "itself" else (result.status or 0) & 0xff


if __name__ == "__main__":
    sys.exit(main())
