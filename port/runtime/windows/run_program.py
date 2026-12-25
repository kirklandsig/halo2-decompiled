#!/usr/bin/env python3
"""port/runtime/windows/run_program.py: starts one of the port's Windows
programs under Wine for a set time, and sees to it that it has ended.

    python3 port/runtime/windows/run_program.py --seconds 300 --out DIR \\
        [--folder DIR] [--set NAME=VALUE ...] -- PROGRAM [WORD ...]

Why it is there: a time limit on Wine's own command (timeout 300 wine ...)
ends that command and not the program. A program started on a desktop of its
own is no child of the command that started it: it goes on, unseen, and
takes a processor or more for as long as nobody looks.

What it does:

- the program (an .exe, or a .cmd that starts one) runs on a Wine desktop of
  its own that shows nothing, with no display in its environment, its input
  empty and its output in DIR/output.txt;
- every process of the run has a word of the run's own in its environment
  (PORT_RUN_MARK), which Wine hands on to each process that one starts, so
  the run's processes are found in /proc and never taken for another run's;
- when the time is over the program is asked to end, in the ways a player
  ends it: first its window's close button (Wine's taskkill without /F, on
  the run's own desktop, where no other program has a window; by process
  id, since by name it asks only the first program of that name in the
  whole Wine folder, which may be another run's), then, if it
  has not ended, Ctrl+C (the signal goes to the program's own process, found
  by the mark and by the file it runs). Each time it has PATIENCE seconds
  (the asking itself takes as many at most, where no window answers),
  a few more than the port's start-up gives the exit-time functions;
- it never stops a process by force, and never signals one of Wine's own:
  what is still there at the end is named, with its process id;
- should this script itself be stopped by force, the program's own time limit
  (HALO2_PORT_WINDOWS_SECONDS, unless --set gives another) ends it a little
  later.

Other scripts import it: run(words, seconds, out) gives a Result. The
command's own status is the program's lowest byte where it ended by itself,
124 where it was asked to end and did (as timeout's), 125 where something is
left, 2 where it was not started. Only for a Linux host.
"""
import argparse
import collections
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
# the start-up ends a program whose exit-time functions hang after 15 s
PATIENCE = 20
# how long after the limit the program's own time limit comes
LIMIT_AFTER = 3 * PATIENCE
# Wine's own programs, which serve every program of the Wine folder and stay
# after the one that made Wine start them
SERVICES = {"services.exe", "winedevice.exe", "plugplay.exe", "svchost.exe", "rpcss.exe", "wineserver",
            "wineserver64", "explorer.exe", "tabtip.exe", "wineboot.exe"}

# how: "itself", "window" or "interrupt" (what it took to end it), or "left";
# status: the program's own, as Windows gives it, or None; seconds: how long
# it ran; left: the processes still there, as (id, name)
Result = collections.namedtuple("Result", "how status seconds left")
Process = collections.namedtuple("Process", "id began name files")


def processes(mark):
    """this user's processes with the run's mark, Wine's services left out"""
    found = []
    for entry in os.listdir("/proc"):
        if not entry.isdigit() or int(entry) == os.getpid():
            continue
        place = pathlib.Path("/proc", entry)
        try:
            if ("%s=%s" % (MARK, mark)).encode() not in (place / "environ").read_bytes().split(b"\0"):
                continue
            # the time it began: a process id is used again, this pair is not
            began = (place / "stat").read_text(errors="replace").rpartition(")")[2].split()[19]
            words = (place / "cmdline").read_bytes().split(b"\0")
            maps = (place / "maps").read_text(errors="replace")
        except (OSError, IndexError):
            continue        # it has ended, or is another user's
        name = re.split(r"[\\/]", words[0].decode(errors="replace"))[-1] if words[0] else ""
        if not name or name.lower() in SERVICES:
            continue
        files = {row.split(None, 5)[5] for row in maps.splitlines() if len(row.split(None, 5)) == 6}
        found.append(Process(int(entry), began, name, files))
    return found


def of_the_port(found, images):
    """those of these processes that run one of the port's programs"""
    return [p for p in found if p.files & images]


def own(mark, images):
    """the run's processes that run one of the port's programs"""
    return of_the_port(processes(mark), images)


def batch_word(word, called=False):
    """a word of a batch file's command, whole; called: behind "call",
    which reads the line a second time"""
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
    """Runs the program words[0] with the other words for at most this many
    seconds (above). out: a folder of the run's own for its output;
    folder: where it runs (words[0]'s if None); settings: names and values
    for its environment; during, if given, is called about once a second
    with the seconds since the start, and ends the run when it returns
    True."""
    program = program_file(words[0], folder)
    folder, out = pathlib.Path(folder or program.parent).resolve(), pathlib.Path(out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    mark = "port-run-" + os.urandom(6).hex()
    # a start file starts a program that lies beside it
    images = {str(p) for p in ([program] if program.suffix.lower() == ".exe" else program.parent.glob("*.[eE][xX][eE]"))}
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
        end = time.monotonic() + limit
        while own(mark, images) or launcher.poll() is None:
            if time.monotonic() >= end:
                return False
            time.sleep(0.1)
        return True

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
    # what is left, and whether the program is among it, by one look: it may end
    # at any moment. Once it has, a helper of Wine's that started it may take a
    # moment longer on a busy host: that is nothing left behind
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
    """asks the program to end; what it took, or "left" """
    def ask(name, command):
        """one of Wine's own commands on the run's desktop; what it said.
        It has another mark: it is none of the run's processes. The one who
        starts a command on a desktop that is there does not wait for it,
        so the command file says when it is through"""
        file, answer, through = (out / (name + end) for end in (".cmd", ".txt", ".done"))
        for old in (answer, through):
            old.unlink(missing_ok=True)
        file.write_bytes(("@echo off\r\n%s > %s 2>&1 < nul\r\necho.> %s\r\n" % (
            command, answer.name, through.name)).encode("ascii"))
        subprocess.run(desktop + ["cmd", "/c", file.name], cwd=str(out), env=dict(env, LC_ALL="C.UTF-8", **{MARK: mark + "-ask"}),
                       stdin=subprocess.DEVNULL, stdout=said, stderr=said, start_new_session=True)
        limit = time.monotonic() + PATIENCE
        while not through.exists() and time.monotonic() < limit:
            time.sleep(0.05)
        return answer.read_text(errors="replace") if answer.exists() else ""

    # a program that is still starting is not in the list yet, and one that
    # is may not have opened its window: so until a window was asked. The
    # asking has a time of its own: on a busy host each of Wine's commands
    # takes seconds, however short the wait for the program's end is
    end = time.monotonic() + PATIENCE
    asked = False
    while not asked and time.monotonic() < end:
        names = {pathlib.Path(name).name.lower() for p in own(mark, images) for name in p.files & images}
        rows = [row.strip().strip('"').split('","') for row in ask("list", "tasklist /fo csv /nh").splitlines()] if names else []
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
        os.kill(p.id, signal.SIGINT)        # to Wine: a Ctrl+C typed at the program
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
