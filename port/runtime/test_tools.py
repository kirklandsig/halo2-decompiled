"""port/runtime/test_tools.py: what the runtime's tests share: how a game object is built, a folder of its own and a bare
environment for each test, the results by call, and programs under Wine. test.py has the tests.

Start at test_environment and StandIns, which keep the tests away from the player's folders. Results holds the checks of
a test, and Part adds up the runs of a report. linux_start, run_under_wine and run_under_wine_terminal start a program.
game_cxx gives the command for a game object, and game_units the game's files that a test is linked with."""

import importlib.util
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402
RUNTIME = ROOT / "port" / "runtime"
OUT = ROOT / "build" / "port" / "runtime"
# What test.py was started with, for the test of saves that are cut off
# (saves_test.py): how many times it ends the program at a random moment, None
# for that file's own number (KILLS); and whether it tries every simulated disk
# under Wine too, not every fourth
SAVE_KILLS = None   # --kills
EVERY_CUT = False   # --every-cut


def run(cmd, log, **kw):
    cmd = [str(word) for word in cmd]
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", **kw)
    log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
    return p


# ---------------------------------------------------------------------------
# The results

class Results:
    """What a test showed, by the call that each of its checks is about."""

    def __init__(self):
        self.calls = {}

    def add(self, checks):
        """checks: (PASS or FAIL, the call, what)"""
        for state, call, what in checks:
            self.calls.setdefault(call, []).append((state, what))

    def read(self, output):
        """the lines a test program writes (test.h)"""
        self.add(re.findall(r"^(PASS|FAIL) (\S+) (.*)$", output, re.M))

    @property
    def good(self):
        return sorted(call for call, checks in self.calls.items() if all(state == "PASS" for state, _ in checks))

    @property
    def bad(self):
        return sorted(set(self.calls) - set(self.good))

    @property
    def count(self):
        return sum(map(len, self.calls.values()))

    @property
    def passed(self):
        return sum(state == "PASS" for checks in self.calls.values() for state, _ in checks)

    def failures(self):
        """the report's lines"""
        return ["  FAIL %s: %s" % (call, what) for call in self.bad for state, what in self.calls[call] if state == "FAIL"]


def run_faults(results, output, code, status=0):
    """What is wrong with a finished run beside the checks that failed: another exit status than the one it is to have, no
    last line (the "done ..." that each test prints), or no check at all. RESULTS has the checks that OUTPUT tells of."""
    ended_early = "\ndone " not in "\n" + output
    if results.bad and not ended_early:
        return []                   # (its checks say what is wrong, and give it that status)
    return ["exit %s, not %d" % (code, status)] * (code != status) + \
        ["it ended before its last line"] * ended_early + ["it made no check"] * (not results.count)


class BuildFailed(Exception):
    """something that does not compile or link: the report's words"""


class Part:
    """What a part of the tests showed: its lines for the report, its text for the log, and the counts of the last line."""

    def __init__(self):
        self.lines, self.log = [], []
        self.failed = False
        self.programs, self.runs, self.checks, self.passed = 0, 0, 0, 0
        self.wrong_runs = []                 # their names
        self.good, self.bad = set(), set()   # the calls

    def say(self, line, wrong=False):
        self.lines.append(line)
        self.failed = self.failed or wrong

    def count(self, results, wrong, name):
        """Adds one run to the counts. wrong: whether the run failed. name: what wrong_runs calls it then."""
        self.runs += 1
        self.wrong_runs += [name] * bool(wrong)
        self.checks += results.count
        self.passed += results.passed
        self.good.update(results.good)
        self.bad.update(results.bad)
        self.failed = self.failed or wrong

    def judge(self, name, results, output, code, status=0, more=()):
        """counts a finished run, and tells of what is wrong with it beside its checks: MORE, and run_faults"""
        faults = [*more, *run_faults(results, output, code, status)]
        if faults:
            self.say("  FAIL %s: %s" % (name, "; ".join(faults)))
        self.count(results, bool(results.bad or faults), name)

    def add(self, other):
        self.lines += other.lines
        self.log += other.log
        self.failed = self.failed or other.failed
        for name in ("programs", "runs", "wrong_runs", "checks", "passed"):
            setattr(self, name, getattr(self, name) + getattr(other, name))
        self.good |= other.good
        self.bad |= other.bad


# ---------------------------------------------------------------------------
# A test's own folder and environment: no test may reach the player's

# the variables by which the gamepad backends find maps and lists of devices, beside the port's own settings
GAMEPAD_MAP_VARIABLES = ("SDL_GAMECONTROLLERCONFIG", "SDL_GAMECONTROLLERCONFIG_FILE",
                         "SDL_GAMECONTROLLER_IGNORE_DEVICES", "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT",
                         "SDL_GAMECONTROLLER_USE_BUTTON_LABELS")
# the port's settings, by how their names begin: none reaches a test but the
# ones the test is given
PORT_SETTINGS = ("HALO2_PORT_", "PORT_")
# the folders of the user's that the port has its drives in where no setting
# says (paths.c)
HOME_FOLDERS = ("XDG_DATA_HOME", "LOCALAPPDATA")
# what a folder has to hold for a test to write in it, and how a test ends
# that was given another (test_root.h)
TEST_ROOT_MARK = "a test may write here.txt"
TEST_ROOT_STATUS = 9


def test_environment(**own):
    """the environment a test starts with: this script's own without any
    setting of the port's, without the gamepad maps', and without the
    folders the port falls back on, so nothing in it names a folder of the
    player's; then the test's own settings"""
    env = {name: value for name, value in os.environ.items()
           if not name.startswith(PORT_SETTINGS) and name not in GAMEPAD_MAP_VARIABLES + HOME_FOLDERS}
    return dict(dict(env, LC_ALL="C"), **own)


def mark_test_root(folder):
    """lets the tests write in a folder this script made for them"""
    (pathlib.Path(folder) / TEST_ROOT_MARK).write_text("made by port/runtime/test.py\n")


class StandIns:
    """stand-ins for the player's folders. While the tests run, every
    setting that names a folder or a file of the player's names one of
    these: a setting that still reaches a test shows here, and not in the
    copy of the game or the saves of whoever runs the tests"""

    FILES = {"HALO2_PORT_GAMEPAD_SCRIPT": "script.txt", "HALO2_PORT_GAMEPAD_MAP_FILE": "maps.txt",
             "HALO2_PORT_WINDOWS_PLACES_FILE": "places.txt", "HALO2_PORT_XBE": "drive/game.xbe",
             "SDL_GAMECONTROLLERCONFIG_FILE": "maps.txt"}

    def __init__(self, prefix=""):
        self.top = pathlib.Path(tempfile.mkdtemp(prefix="not-the-tests-", dir=OUT))
        for name in ("drive", "drive/maps", "root", "root/d", "root/u", "root/z", "home/halo2-port/u", "input"):
            (self.top / name).mkdir(parents=True, exist_ok=True)
            (self.top / name / "kept.bin").write_bytes(b"the player's\n")
        for name in self.FILES.values():
            (self.top / name).write_bytes(b"# the player's\n")
        where = prefix + str(self.top)
        self.settings = {"HALO2_PORT_DRIVE_%c" % letter: where + "/drive" for letter in range(ord("A"), ord("Z") + 1)}
        self.settings.update({name: where + "/home" for name in HOME_FOLDERS})
        self.settings.update({name: where + "/" + file for name, file in self.FILES.items()})
        self.settings.update(HALO2_PORT_ROOT=where + "/root", HALO2_PORT_INPUT_DIR=where + "/input")
        os.environ.update(self.settings)
        self.before = self.listing()

    def listing(self):
        return {str(path.relative_to(self.top)): (path.lstat().st_mtime_ns, path.lstat().st_size)
                for path in self.top.rglob("*")}

    def end(self):
        """takes them away: (whether they were as they were made, the
        report's line)"""
        after = self.listing()
        changed = sorted(name for name in set(self.before) | set(after) if self.before.get(name) != after.get(name))
        shutil.rmtree(self.top)
        return not changed, "stand-ins for the player's folders, named by %d settings: %s" % (
            len(self.settings), "FAIL, a test changed " + ", ".join(changed) if changed else "as they were")


def refusal_checks(start, prefix=""):
    """Checks that a test program refuses a folder that is not its own, given
    as the root and then as a drive. It has to end at once with
    TEST_ROOT_STATUS and leave that folder as it is. start(settings) runs the
    program and returns (its output, its status). prefix is what the program
    needs before a host path. Returns the checks as Results.add takes them."""
    checks = []
    with tempfile.TemporaryDirectory(prefix="refused-", dir=OUT) as top:
        own, other = pathlib.Path(top) / "own", pathlib.Path(top) / "own of the player"
        for folder in (own, other):
            folder.mkdir()
        mark_test_root(own)
        for setting, settings in (("HALO2_PORT_ROOT", {"HALO2_PORT_ROOT": other}),
                                  ("HALO2_PORT_DRIVE_D", {"HALO2_PORT_ROOT": own, "HALO2_PORT_DRIVE_D": other})):
            output, code = start({name: prefix + str(folder) for name, folder in settings.items()})
            wrong = [] if code == TEST_ROOT_STATUS and "REFUSED: %s " % setting in output else ["exit %s" % code]
            wrong += ["it left %s there" % path.name for path in other.iterdir()]
            checks.append(("FAIL" if wrong else "PASS", "own-folder", "refuses a %s that is not the test's own%s" % (
                setting, " (%s)" % ", ".join(wrong) if wrong else "")))
    return checks


# a small disk, for the look at the room the copies of the maps may take: a
# folder of the host's that anyone may write in, on a disk of its own
DRIVES_SMALL_DISKS = ("/run/lock", "/dev/shm", "/tmp")


def small_disk():
    """a folder with less than 1 GB of free room, or None. That is too little
    for the copies of the maps, which take 1.5 GB"""
    for folder in DRIVES_SMALL_DISKS:
        try:
            disk = os.statvfs(folder)
        except OSError:
            continue
        if os.access(folder, os.W_OK) and 0 < disk.f_bavail * disk.f_frsize < 1000000000:
            return folder
    return None


def small_folder():
    """Makes a marked folder of a test's own on the small disk and returns its
    path. Ask small_disk first: without a small disk the folder is made in
    the system's temporary folder. The caller removes it."""
    folder = tempfile.mkdtemp(prefix="port-runtime-test-", dir=small_disk())
    mark_test_root(folder)
    return folder


# files with a write time of their own, in nanoseconds since 1970, for the
# file tests on both hosts (files_test.cpp's y:\times, the host layer
# test's times folder under its root): two in one second, the later one a
# single unit of 100 ns before the next second, and one from 2000. The
# tests hold the same numbers in the game's units, so the Linux and the
# Windows program must read one time from one file. A link to
# the first has the first's time.
KEPT_TIMES = {"one.bin": 1766454400123456789, "two.bin": 1766454400999999999, "old.bin": 946684800000000199}
KEPT_TIMES_FOLDER = {"files_test": "y/times", "host_layer_test": "times"}


def make_kept_times(root, stem):
    """Prepares a test's fresh root. Every test's root gets the mark that lets
    the test write there. The two tests in KEPT_TIMES_FOLDER also get the
    files of KEPT_TIMES, and the file test a folder with a link whose file is
    gone."""
    mark_test_root(root)
    if stem not in KEPT_TIMES_FOLDER:
        return
    folder = root / KEPT_TIMES_FOLDER[stem]
    folder.mkdir(parents=True)
    for name, when in KEPT_TIMES.items():
        (folder / name).write_bytes(b"kept\n")
        os.utime(folder / name, ns=(when, when))
    (folder / "link.bin").symlink_to("one.bin")
    if stem == "files_test":
        # a folder with a file and a link whose file is gone, for the search
        links = root / "y" / "links"
        links.mkdir()
        (links / "here.bin").write_bytes(b"here\n")
        (links / "gone.bin").symlink_to("no such file")


# ---------------------------------------------------------------------------
# How a test's program is started

# Windows tests that run with the host's address randomization off. With it
# on something of the host's sits in one of the program's fixed places
# (host_memory.h) in about 1 start in 11 under Wine, whose own host side
# shares the program's 32-bit space, and in 1 in 14 on Linux.
# The program then starts again by itself, so every test, the memory test
# among them, runs with it on, as a player's PC has it, but for the one
# that counts those starts
FIXED_LAYOUT = {"places_test.cpp"}
ADDR_NO_RANDOMIZE = 0x0040000


def no_randomization():
    """Turns the host's address randomization off (personality(2), Linux).
    Call it in the test's process before the program starts. The value
    0xffffffff changes nothing and only asks for the present setting."""
    import ctypes
    libc = ctypes.CDLL(None, use_errno=True)
    persona = libc.personality(0xffffffff)
    if persona != -1:
        libc.personality(persona | ADDR_NO_RANDOMIZE)


def stack_limit(room):
    """Sets the stack's soft limit to room bytes and turns the address
    randomization off. Call it in the test's process before the program
    starts. A hard limit below room leaves the stack's limit as it is."""
    import resource
    no_randomization()
    hard = resource.getrlimit(resource.RLIMIT_STACK)[1]
    if hard == resource.RLIM_INFINITY or hard >= room:
        resource.setrlimit(resource.RLIMIT_STACK, (room, hard))


def linux_start(exe, log, settings):
    """a test program started with these settings alone: (output, status)"""
    try:
        p = run([exe], log, env=test_environment(**settings), timeout=60)
        return p.stdout, p.returncode
    except subprocess.TimeoutExpired:
        return "", "timeout"


def windows_path(path):
    """a file of this PC's by the name Wine's programs know it by"""
    return "Z:" + str(path).replace("/", "\\")


def wine_error_path(out_path):
    """The file of a Wine run's standard error, beside that of its output."""
    return pathlib.Path(str(out_path) + ".err")


def take_wine_output(out_path, log, start):
    """Take the carriage returns out of a finished Wine run's output file, and return the output. The log gets START, the
    line on how the program was started, the output and the standard error."""
    output = out_path.read_text(errors="replace").replace("\r", "")
    log.append(start + output + wine_error_path(out_path).read_text(errors="replace"))
    out_path.write_text(output)
    return output


def run_under_wine(cmd, log, out_path, **kw):
    """Runs a Windows program with its output in files (out_path and
    out_path.err), not pipes, and waits for the program alone. Wine may
    start background services for the program (its device services, when
    the system's gamepad library is loaded) that inherit the program's
    output and outlive it; a pipe would then stay open after the program
    has ended. Returns the output without carriage returns and the exit
    status ("timeout" when it did not end in time)."""
    with open(out_path, "wb") as stdout_file, open(wine_error_path(out_path), "wb") as err_file:
        try:
            code = subprocess.run(cmd, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=stdout_file, stderr=err_file,
                                  **kw).returncode
        except subprocess.TimeoutExpired:
            code = "timeout"
    return take_wine_output(out_path, log, "$ %s\n" % " ".join(str(c) for c in cmd)), code


def run_under_wine_terminal(cmd, log, out_path, wait_line, presses, timeout=120, delay=0.3, before_start=None,
                            key=b"\x03", then=(), **kw):
    """Runs a Windows program as run_under_wine does, and types keys while it
    runs. The program's standard input is a terminal of its own (a
    pseudo-terminal, in a session of its own), which makes Wine give the
    program a console. Its output still goes to the two files.
    When wait_line shows in either file, key is typed presses times: first
    delay seconds after the line, then 1 s apart. Only that terminal's own
    program gets it. The default key is the byte 03, a keyboard's Ctrl+C.
    Any other key also waits until Wine's console has taken the terminal from
    line mode, which it does as it begins to read: a key typed before that is
    thrown away.
    then: more keys, (line, key), each typed once after the ones before.
    timeout: the seconds after which the program is killed.
    before_start, if given, runs in the program's process before it starts.
    Returns the output, the exit status ("timeout" when it did not end in
    time) and the number of keys typed."""
    import fcntl
    import pty
    import termios
    err_path = wine_error_path(out_path)
    master, slave = pty.openpty()

    def own_terminal():
        os.setsid()
        fcntl.ioctl(0, termios.TIOCSCTTY, 0)
        if before_start:
            before_start()

    typed, seen, code = 0, None, None
    with open(out_path, "wb") as stdout_file, open(err_path, "wb") as err_file:
        p = subprocess.Popen(cmd, cwd=ROOT, stdin=slave, stdout=stdout_file, stderr=err_file,
                             preexec_fn=own_terminal, close_fds=True, **kw)
        os.close(slave)
        began = time.time()
        steps = [(wait_line, key, presses)] + [(line, more, 1) for line, more in then]
        while time.time() - began < timeout:
            code = p.poll()
            if code is not None:
                break
            line, letter, times = steps[0] if steps else ("", b"", 0)
            if times and seen is None and (line.encode() in out_path.read_bytes() or line.encode() in err_path.read_bytes()) and \
                    (letter == b"\x03" or not termios.tcgetattr(master)[3] & termios.ICANON):
                seen, done = time.time(), 0
            if times and seen is not None and time.time() - seen >= delay + done:
                os.write(master, letter)
                typed, done = typed + 1, done + 1
                if done == times:
                    steps, seen = steps[1:], None
            time.sleep(0.02)
        if code is None:
            p.kill()
            p.wait()
            code = "timeout"
    os.close(master)
    output = take_wine_output(out_path, log, "$ %s (a terminal of its own; %s typed %d times)\n" % (
        " ".join(str(c) for c in cmd), "Ctrl+C" if key == b"\x03" else "a key", typed))
    return output, code, typed


# ---------------------------------------------------------------------------
# How a test is built

GAME_OPT = "-O1"
_PROBE = None


def load_probe():
    """port/probe.py as a module: its command for a game file, and what a Windows build needs"""
    global _PROBE
    if _PROBE is None:
        sys.dont_write_bytecode = True
        spec = importlib.util.spec_from_file_location("port_probe", ROOT / "port" / "probe.py")
        probe = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(probe)
        _PROBE = probe      # (once it is whole: pc_check_test.py builds in two threads)
    return _PROBE


def game_command(target):
    """the probe's command for a game file for one of clang's targets ("msvc-elf" for the host, "msvc" for Windows),
    without the file"""
    probe = load_probe()
    return probe.command(probe.settings(target=target), "-", OUT)[:-1]


def game_cxx(target="msvc-elf"):
    """the command for a game object: at -O1, in the place of the probe's syntax check"""
    return [word for word in game_command(target) if word != "-fsyntax-only" and not word.startswith("-ferror-limit")] + [GAME_OPT]


# The game's files a test is linked with; it needs the compiler layer's runtime then. (file, names): a file with inline
# functions that others call, which the compiler keeps only where their addresses are taken.
GAME_SOURCES = {
    "time_stamp_test.cpp": ["timing_counters_and_fixups.cpp", "physlib_processor_clock.cpp"],
    "game_files_test.cpp": ["files.cpp", "file_search.cpp"],
    "game_input_test.cpp": ["input_gamepads.cpp"],
    "gamepad_range_test.cpp": ["input_gamepads.cpp", "input_gamepad_mapping.cpp"],
    "game_async_test.cpp": [("async.cpp", ["async_task_submit", "async_wait_until_done"]),
                            "async_file_tasks.cpp", "string_append.cpp", "file_reference_path.cpp",
                            "file_search.cpp"],
    # the five socket calls among the names are port/online's
    "namesakes_test.cpp": ["port/online/online_offline.cpp", "port/online/online_service_offline.cpp"],
}


def game_units(test, folder):
    """Yields (the game file, the file to compile for it) for each game file a test is linked with. The two are the same
    unless GAME_SOURCES gives names: then a file that takes the addresses of those functions is written into folder."""
    for file in GAME_SOURCES.get(test, ()):
        file, names = (file, ()) if isinstance(file, str) else file
        source = file if file.startswith("port/") else source_tree.path_of(file)
        if not names:
            yield source, source
            continue
        stem = pathlib.Path(source).stem
        unit = folder / ("keep_%s_%s.cpp" % (pathlib.Path(test).stem, stem))
        unit.write_text('/* generated by test_tools.py: %s with its inline functions kept */\n#include "%s"\n'
                        'void *port_keep_%s[] = {\n%s};\n' % (source, (ROOT / source).as_posix(), stem,
                                                              "".join("\t(void *)&%s,\n" % name for name in names)))
        yield source, unit


def nm_tool():
    for tool in ("llvm-nm", "llvm-nm-18", "nm"):
        if shutil.which(tool):
            return tool
    sys.exit("test.py: no nm tool found")


def symbols(obj, defined):
    """the names an object defines, or the ones it needs when defined is false. nm's letters: T, D, B and R are code, data,
    zeroed data and read-only data that other objects can use, and U is a name the object needs"""
    names = []
    for line in subprocess.run([nm_tool(), obj], capture_output=True, text=True).stdout.splitlines():
        parts = line.split()
        if defined and len(parts) == 3 and parts[1] in "TDBR":
            names.append(parts[2])
        elif not defined and len(parts) == 2 and parts[0] == "U":
            names.append(parts[1])
    return names


# ---------------------------------------------------------------------------
# The host layer's test, which both systems run

HOST_TEST = "windows/host_layer_test.c"
# the host layer's test writes three lines to the standard output: printf's,
# one made with fputs, fprintf and fputc to stdout, and printf's again; they
# must come out whole and in this order, which shows that stdout is the
# stream printf writes to (on Windows each C library DLL gives that stream
# its own way: windows/start_msvcrt.c, windows/start_ucrtbase.c)
HOST_STDOUT_LINES = "STDOUT one: printf\nSTDOUT two: fputs, fprintf 2, fputc!\nSTDOUT three: printf\n"


def host_stdout_check(output):
    """(PASS or FAIL, the call, what) for the three lines in output"""
    return ("PASS" if HOST_STDOUT_LINES in output.replace("\r", "") else "FAIL", "stdout",
            "is printf's stream: what fputs, fprintf and fputc send to it comes out in its place")
