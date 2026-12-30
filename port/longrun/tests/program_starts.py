"""Test how evening.py, trouble.py and keys.py start the program on Linux and Windows (starts/), and what they put before it.

Start at program_starts(), the last function. It builds the stand-ins and runs the checks.
Small programs in host/ exercise the stand-in clock and sound card. Temporary drives exercise
write restrictions and a full disk. The Windows checks run without starting Wine. They check the start's settings and
batch file, which process is the game's, the names in a map file, and what the sound and gamepad libraries export.
The export checks need 32-bit Windows DLLs in a Wine installation directory."""

import mmap
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import time
from types import SimpleNamespace
from unittest import mock

import trouble
from linker.link_copies import LINK_NAME_CHARS
from person import reading
from rules.saves import saves
from starts import stand_ins, wine
from starts.linux import CLOCK_NIGHT, Run
from starts.wine import UnderWine, image_at, own_prefix, windows_symbols
from tests.checks import ROOT, check


def built(folder, name):
    """Compile host/NAME.c in FOLDER and return the executable's path."""
    program = folder / name
    subprocess.run(["clang", "--target=i686-linux-gnu", "-std=gnu99", "-O1", "-Wall", "-Wextra", "-Werror", "-D_FILE_OFFSET_BITS=64",
                    "-D_TIME_BITS=64", str(stand_ins.HOST / (name + ".c")), "-o", str(program), "-lpthread", "-ldl"], check=True)
    return program


REQUESTED_WAIT_SECONDS = 0.1  # wait_ns in waits_by_the_clock.c
WAIT_LIMIT_SECONDS = 2
CLOCK_JUMP_TOLERANCE_SECONDS = 20


def clock(folder):
    """Check the clock jump and the duration of each wait on both sides of it."""
    ask = folder / "clock.txt"
    ask.write_text("0\n")
    p = subprocess.Popen([str(built(folder, "waits_by_the_clock"))], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
                         env=dict(os.environ, LD_PRELOAD=str(folder / "clock.so"), STAND_IN_CLOCK=str(ask)))
    first = p.stdout.readline().split()
    (folder / "clock.new").write_text("%d\n" % CLOCK_NIGHT)
    os.replace(folder / "clock.new", ask)
    try:
        rest = p.communicate("\n", timeout=30)[0].split()
    except subprocess.TimeoutExpired:       # a wait that ends in the night to come
        p.kill()
        rest = p.communicate()[0].split()
    # The program prints three waits and "go", then how far the clock jumped and the three waits again, in seconds.
    waits = [float(w) for w in first[:3] + rest[1:]]
    return check(len(waits) == 6 and all(REQUESTED_WAIT_SECONDS <= w < WAIT_LIMIT_SECONDS for w in waits)
                 and abs(float(rest[0]) - CLOCK_NIGHT) < CLOCK_JUMP_TOLERANCE_SECONDS,
                 "a night on the steady clock, and waits as long as before", "%s %s" % (first, rest))


# plays_to_the_card asks for a 300 ms outage just before block 5.
MAX_LOST_BLOCK = 7
MIN_REOPEN_MS = 200
REOPEN_LIMIT_MS = 3000


def card(folder):
    """Check that the stand-in card disappears and returns on request.
    In a second run it must kill the process only when a new temporary save appears."""
    ask = folder / "card.txt"
    command = [str(built(folder, "plays_to_the_card"))]
    env = dict(os.environ, HALO2_PORT_SOUND_PULSE_LIBRARY=str(folder / "card.so"), STAND_IN_CARD_ASK=str(ask),
               SOUND_STAND_IN_LOST="0" * 20, SOUND_STAND_IN_SPEAKERS="1,2")
    p = subprocess.run(command, capture_output=True, text=True, timeout=60, env=env)
    readings = re.findall(r"\d+", p.stdout)
    recovered = False
    if p.returncode == 0 and len(readings) == 2:
        lost_block, reopen_ms = readings
        recovered = int(lost_block) <= MAX_LOST_BLOCK and MIN_REOPEN_MS <= int(reopen_ms) < REOPEN_LIMIT_MS
    bad = check(recovered and not ask.exists(),
                "a card that is taken away when asked, and comes back", "%s %s %s" % (p.returncode, p.stdout, p.stderr))
    save_folder = folder / "00000001"
    kill_delay_ms = 5
    save_folder.mkdir()
    (save_folder / "save.port-new-00000001").write_text("left")
    ask.write_text("end %d %s\n" % (kill_delay_ms, save_folder))
    p = subprocess.Popen(command + ["waits"], stdout=subprocess.PIPE, text=True, env=env)
    p.stdout.readline()
    time.sleep(0.3)
    early = p.poll()
    (save_folder / "save.port-new-00000002").write_text("being written")
    try:
        ended = p.wait(20)
    except subprocess.TimeoutExpired:
        p.kill()
        # The cleanup kill gives the same status as the stand-in's kill.
        p.wait()
        ended = "timed out"
    return bad + check(early is None and ended == -signal.SIGKILL and not ask.exists(),
                       "a program that is gone in the middle of a save, and not before",
                       "before the save it had %s; it ended with %s; its request %s" % (
                           "not ended" if early is None else "ended with %s" % early, ended,
                           "is still there" if ask.exists() else "is gone"))


def a_start(folder, case):
    """Delete the case's old drives and prepare a Run for CASE with one complete save. Leave the process unstarted."""
    args = SimpleNamespace(image=pathlib.Path("/bin/sleep"), disk="1m", out=folder, pictures=False, graphics="vulkan")
    run = Run(args, case, None, None, folder / case, folder / (case + "-drives"), 1)
    shutil.rmtree(run.drives, ignore_errors=True)
    for part in ("u/a", "z"):
        (run.drives / part).mkdir(parents=True)
    (run.drives / "u" / "a" / "save").write_text("whole")
    return run


def writes(path):
    try:
        data = b"x" * 200000
        path.write_bytes(data)
        return path.stat().st_size == len(data)
    except OSError:
        return False


def blocked(run):
    """Apply the case's write restrictions, try four writes, then lift the restrictions.
    Return success flags for the existing save, a new file at the drive root, one beside the save and one on z."""
    run.block(True)
    written = [writes(run.drives / p) for p in ("u/a/save", "u/new", "u/a/new", "z/new")]
    run.block(False)
    return written


def folders(folder):
    if os.geteuid() == 0:
        print("not tried: a folder closed to writing (the administrator writes everywhere)")
        return 0
    run = a_start(folder, "folder-marked")
    shut = blocked(run)
    bad = check(shut == [False, False, False, True] and writes(run.drives / "u" / "a" / "save") and writes(run.drives / "u" / "new"),
                "the saves' folder and files marked against writing and free again, the cache's never marked", shut)
    run = a_start(folder, "folder-no-new")
    shut = blocked(run)
    return bad + check(shut == [True, False, False, True] and writes(run.drives / "u" / "a" / "new"),
                       "the saves' folder taking no new file, the ones there written, and open again", shut)


def closed_folder(folder):
    """Check that only the child process loses write access to the saves folder.
    Changing directory permissions must not restore access. Lifting the restriction must restore it."""
    run = a_start(folder, "folder-closed")
    # Wait for the shell before writing to its pipe. If unshare fails it closes the pipe immediately.
    tries = ('echo ready; while read x; do for f in u/new u/a/save z/new; do '
             'chmod 777 "$1/${f%/*}"; (echo x > "$1/$f") && echo 1 || echo 0; done; done')
    p = run.process = subprocess.Popen(["unshare", "-rm", "sh", "-c", tries, "sh", str(run.drives)], stdin=subprocess.PIPE,
                                       stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)

    def written():
        p.stdin.write("\n")
        p.stdin.flush()
        return [p.stdout.readline().strip() for _ in range(3)]
    if p.stdout.readline() != "ready\n" or written() != ["1"] * 3:
        print("not tried: a folder closed to writing (this machine lets no user mount one)")
        p.communicate()
        return 0
    run.block(True)
    shut, outside = written(), writes(run.drives / "u" / "a" / "save")
    run.block(False)
    again = written()
    p.communicate()
    return check((shut, outside, again) == (["0", "0", "1"], True, ["1"] * 3),
                 "the saves' folder closed for the program alone and open again, the cache's never closed",
                 "%s %s %s" % (shut, outside, again))


def small_disk(folder):
    """Checks how saves are listed and whether filling and freeing a private disk stops and restores writes."""
    run = a_start(folder, "folder-closed")
    (run.drives / "u" / "a" / "save.port-new-0a0b0c0d").write_text("half")
    (run.drives / "u" / "port~saves.lock").write_text("")
    whole, left = saves(run.drives)
    bad = check(list(whole) == ["u/a/save"] and left == ["u/a/save.port-new-0a0b0c0d"],
                "the saves' files, one that was not finished, and none of the port's own", "%s %s" % (whole, left))
    run = a_start(folder, "folder-full")

    # Keep the shell alive so the test can reach its private disk through run.inside().
    mounts = 'mount -t tmpfs -o size=1m none "$1" && echo there && read x'
    p = subprocess.Popen(["unshare", "-rm", "sh", "-c", mounts, "sh", str(run.drives)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL, text=True)
    if p.stdout.readline() != "there\n":
        print("not tried: a small disk that is full (this machine lets no user mount one)")
    else:
        run.process = p
        disk = pathlib.Path(run.inside(run.drives))
        before = writes(disk / "one")
        run.block(True)
        full = writes(disk / "two")
        run.block(False)
        bad += check((before, full, writes(disk / "three")) == (True, False, True) and not (run.drives / "one").exists(),
                     "a small disk of the run's own, full and with room again", "%s %s" % (before, full))
    p.communicate("\n")
    return bad


def symbol_address(index):
    """Return the address of the four-byte global at INDEX in a simulated symbol table."""
    return 0x500000 + index * 4


def linux_names():
    """Check symbol addresses from a Linux image's symbol table, for '@' and each sign that link.py can write in its place.
    A member of a class with a global's name is another variable."""
    names, wrong = sorted(reading.NAMES), []
    expected = {name: symbol_address(i) for i, name in enumerate(names)}
    for sign in "@" + LINK_NAME_CHARS:
        table = "".join("%08x B %s\n" % (symbol_address(i), n if n == reading.SOUND else ("?%s@@3HA" % n).replace("@", sign))
                        for i, n in enumerate(names))
        table = ("00400000 B ?%s@c_other@@2HA\n" % reading.TIME).replace("@", sign) + table
        with mock.patch.object(reading.subprocess, "run", return_value=SimpleNamespace(stdout=table)):
            try:
                got = reading.symbols("image-run.elf", names)
            except SystemExit as e:
                got = e
        if got != expected:
            wrong.append("with '%s': %s" % (sign, got))
    return check(not wrong, "the names of a Linux image from its symbol table", "; ".join(wrong))


def windows_names(folder):
    """Check symbol addresses from a Windows map file.
    Then distinguish a process running an executable from one that only maps it for reading."""
    image, names = folder / "image.exe", sorted(set(trouble.NAMES))
    image.with_suffix(".map").write_text(" Address         Publics by Value              Rva+Base       Lib:Object\n\n" + "".join(
        " 0003:%08x       %s 00000000%08x     one.obj\n" % (i * 4, "?%s@@3HA" % n if i % 2 else "_" + n, symbol_address(i))
        for i, n in enumerate(names)))
    bad = check(windows_symbols(image, names) == {n: symbol_address(i) for i, n in enumerate(names)},
                "the names of a Windows image from its map file")
    program = folder / "one image.exe"
    shutil.copy(os.path.realpath(sys.executable), program)
    game = subprocess.Popen([str(program), "-c", "print(1, flush=True); input()"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            env=dict(os.environ, PYTHONHOME=sys.base_prefix))
    game.stdout.readline()
    with open(program, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ):
        bad += check(image_at(game.pid, program) and image_at(os.getpid(), program) is None,
                     "the game's own process is found, not one that has its file in memory")
    game.communicate(b"\n")
    return bad


def windows_process(folder):
    """Check that attach() selects the process in which the game has begun.
    The program may start a second copy of itself and wait for that copy to finish."""
    run = UnderWine.__new__(UnderWine)
    run.prefix, run.args = folder, SimpleNamespace(image=folder / "image.exe", symbols={})
    waits, plays = [subprocess.Popen(["sleep", "20"], env=dict(os.environ, WINEPREFIX=str(folder))) for _ in range(2)]

    class Begun:
        """The memory of a process: only that of PLAYS has a game in it."""
        def __init__(self, pid, *_):
            self.pid = pid

        def pointed(self, *_):
            return None if self.pid == waits.pid else 7
    try:
        time.sleep(0.2)
        with mock.patch.object(wine, "below", lambda top: [waits.pid, plays.pid]), \
                mock.patch.object(wine, "image_at", lambda pid, image: 0x400000), mock.patch.object(wine, "Memory", Begun):
            return check(run.attach().pid == plays.pid and run.game_process == plays.pid,
                         "of two processes of the program the one is taken in which the game has begun")
    finally:
        for p in (waits, plays):
            p.kill()
            p.wait()


def windows_settings(folder, case):
    """Check the run's Wine prefix, environment, Windows paths and exit status."""
    source_prefix, drive = folder / "wine", "Z:" + str(folder).replace("/", "\\")
    args = SimpleNamespace(out=folder / "out", data="/games", xbe="/games/one.xbe", pictures=False, graphics="software",
                           windows=True, wine_prefix=source_prefix,
                           image=folder / "image.exe")
    run_seconds = 100
    run = UnderWine(args, case, None, None, folder / case, folder / (case + "-drives"), run_seconds)
    run.folder.mkdir()
    own_prefix(source_prefix, run.prefix)
    env, batch = run.environment(), (run.folder / "start.bat").read_text()
    paths = {"HALO2_PORT_ROOT": drive + "\\" + case + "-drives", "HALO2_PORT_DRIVE_D": "Z:\\games", "WINEPREFIX": str(run.prefix),
             "HALO2_PORT_WINDOWS_SECONDS": str(run_seconds + 30), "HALO2_PORT_GRAPHICS": args.graphics}
    not_windows = [name for name in env if name.startswith("SDL_") or name in ("DISPLAY", "HALO2_PORT_WINDOW_DRIVER")]
    bad = check(paths.items() <= env.items() and not not_windows and ("LD_PRELOAD" in env) == (case == "sleep-night") and
                env.get("HALO2_PORT_CAMPAIGN_PLAYERS") == ("4" if case == "level4" else None) and
                drive + "\\image.exe" in batch,
                "%s: the settings of the Windows program, its paths as it sees them and a time limit" % case)
    none = run.status()
    (run.folder / "status.txt").write_text("0 \n")
    bad += check(none is None and run.status() == 0, "%s: its status from the batch file" % case)
    return bad + check((run.prefix / "user.reg").read_text() == "user.reg" and
                       (run.prefix / "drive_c").resolve() == (source_prefix / "drive_c").resolve(),
                       "%s: a Wine folder of its own" % case)


def windows_libraries(folder):
    """Check that card.dll and gamepads.dll export the calls that the Windows program asks its libraries for."""
    try:
        stand_ins.build_windows(folder)
    except SystemExit as e:
        print("not tried: the libraries for Windows (%s)" % str(e).splitlines()[0])
        return 0
    probe = stand_ins.load("probe", ROOT / "port" / "probe.py")
    card, gamepads = (stand_ins.quiet([probe.windows_tools()["readobj"], "--coff-exports", folder / name])
                      for name in ("card.dll", "gamepads.dll"))
    wanted = {"waveOut" + n for n in ("Open", "PrepareHeader", "UnprepareHeader", "Write", "Reset", "Close", "Pause", "Restart",
                                      "GetPosition")}
    return check(set(re.findall(r"Name: (wave\w+)", card)) == wanted, "the sound card as the wave library of Windows", card[-200:]) + \
        check(re.findall(r"Name: (\w+)$", gamepads, re.M) == sorted(stand_ins.GAMEPAD_CALLS), "the gamepads as a library of Windows",
              gamepads[-200:])


def program_starts(folder):
    if not shutil.which("clang"):
        return check(False, "clang builds the stand-ins")
    stand_ins.build(folder)
    bad = clock(folder) + card(folder) + folders(folder) + closed_folder(folder) + small_disk(folder)
    bad += linux_names() + windows_names(folder) + windows_process(folder)
    (folder / "wine" / "drive_c").mkdir(parents=True)
    for name in ("system.reg", "user.reg", "userdef.reg", ".update-timestamp"):
        (folder / "wine" / name).write_text(name)
    return bad + windows_settings(folder, "closes-menus") + windows_settings(folder, "sleep-night") + \
        windows_settings(folder, "level4") + windows_libraries(folder)
