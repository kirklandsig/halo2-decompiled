"""port/online/whole_game.py: what the tests of the whole game share: building
a test into the game in place of the port's start-up, starting the copies, and
the maps they play.

A test's source is a file of this folder (system_link_test.cpp and others). It
is compiled with the very command port/link.py built the game's files with, and
linked with link.py's own link command, so the program is the player's game but
for its first function. system_link_test_host.c is its host side.

port/test_settings.py's rule holds for every script that uses this module: it
calls test_settings.own first."""
import os
import random
import shutil
import socket
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(ROOT, "port"))
from build_test import NATIVE_FLAG, RUNTIME_CC, load_probe  # noqa: E402

HOST_SOURCE = "system_link_test_host.c"
# link.py's log of this folder's game-side file: its first line is the
# command the file was compiled with
COMMAND_LOG = os.path.join("obj", "port", "port__online__online_native.log")
START_OBJECT = "port__link__start"
# the same for Windows: link.py's file under the tag's windows/ folder that
# keeps every command of the Windows build ("$ " and the command's words), and
# the port's start-up object in its image's object list
WINDOWS_COMMAND_LOG = os.path.join("windows", "link.log")
WINDOWS_START_OBJECT = "port__link__start.obj"
# the port's Windows start-up's exit status when its time limit
# (HALO2_PORT_WINDOWS_SECONDS) ends a program, and its crash report's
# (port/runtime/windows/start.c)
WINDOWS_TIME_STATUS = 5
WINDOWS_CRASH_STATUS = 3
# how long a script waits past a Windows copy's own time limit before it
# stops waiting (it never stops the copy: the copy ends itself)
WINDOWS_GRACE_SECONDS = 60


# ---------------------------------------------------------------- the programs

class Steps:
    """Runs the steps of a build in the repository's root, says how each ended
    (with only_failures: those that fail) and keeps what they wrote."""

    def __init__(self, only_failures=False):
        self.only_failures, self.log = only_failures, []

    def __call__(self, name, command, **more):
        p = subprocess.run(command, cwd=ROOT, env=dict(os.environ, LC_ALL="C", LANG="C"), capture_output=True, text=True,
                           errors="replace", **more)
        self.log.append("$ " + " ".join(command) + "\n" + p.stdout + p.stderr)
        if p.returncode or not self.only_failures:
            print("%s: exit %d" % (name, p.returncode))
        return p

    def write(self, folder):
        os.makedirs(folder, exist_ok=True)
        with open(os.path.join(folder, "build.log"), "w") as f:
            f.write("\n".join(self.log))


def link_the_game(tag, jobs, reuse, image, windows, step, link_args):
    """link.py's build of TAG with the native networking, unless reuse finds
    its image there: whether there is one."""
    if reuse and os.path.exists(image):
        return True
    options = ["--online-native"] + (["--windows"] if windows else [])
    p = step("port/link.py " + " ".join(options), [sys.executable, "port/link.py", "--tag", tag, "--compiler", "clang"] +
             options + ["--jobs", jobs] + list(link_args))
    if p.returncode or not os.path.exists(image):
        print(p.stdout[-3000:] + p.stderr[-3000:])
        return False
    return True


def fresh_folder(folder):
    if os.path.exists(folder):
        shutil.rmtree(folder)
    os.makedirs(folder)


def compile_test(name, command, source, obj, step):
    """The test, by the command one of the game's files was compiled with, up to
    its "-c": whether it compiles with no warning of its own (the game's headers
    warn too, and build.log keeps that)."""
    own_file = os.path.relpath(os.path.join(HERE, source), ROOT)
    # without -w, so the test's own warnings show
    p = step(name, [w for w in command[:command.index("-c")] if w != "-w"] + ["-Wall", "-Wextra", "-c", "-o", obj, own_file])
    own = [line for line in p.stderr.splitlines() if line.startswith(own_file + ":")]
    if p.returncode or own:
        print("\n".join(own) if own else p.stderr[-4000:])
        return False
    return True


def compile_host_side(name, command, obj, step):
    """The tests' host side: whether it compiles with no warning."""
    p = step(name, command + ["-c", os.path.relpath(os.path.join(HERE, HOST_SOURCE), ROOT), "-o", obj])
    if p.returncode or p.stderr.strip():
        print(p.stderr[-4000:])
        return False
    return True


def without_start_up(rsp, is_start_up):
    """The objects that a link's response file names, less the port's start-up
    object, and where that one was; None when it is not there once."""
    with open(os.path.join(ROOT, rsp)) as f:
        objects = [line for line in f.read().split("\n") if line.strip()]
    places = [i for i, o in enumerate(objects) if is_start_up(o)]
    if len(places) != 1:
        print("the start-up object is not once in %s" % rsp)
        return None
    return objects[:places[0]] + objects[places[0] + 1:], places[0]


def write_objects(folder, objects):
    rsp = os.path.join(folder, "objects.rsp")
    with open(rsp, "w") as f:
        f.write("\n".join(objects) + "\n")
    return rsp


def rename_as_the_link(out, obj, renamed, step):
    """link.py replaces the '@' in every name by one character that no name uses
    (GNU ld then keeps Microsoft's names whole): the same in the test's object,
    with the character read from one of its rename maps."""
    maps = sorted(n for n in os.listdir(os.path.join(out, "link-objects")) if n.endswith(".map"))
    with open(os.path.join(out, "link-objects", maps[0])) as f:
        old, new = f.readline().split()
    char = new[old.index("@")]
    nm = subprocess.run(["nm", obj], capture_output=True, text=True, env=dict(os.environ, LC_ALL="C")).stdout
    names = sorted(set(line.split()[-1] for line in nm.splitlines() if "@" in line))
    rename = os.path.splitext(obj)[0] + ".map"
    with open(rename, "w") as f:
        f.write("".join("%s %s\n" % (n, n.replace("@", char)) for n in names))
    return step("rename (%d names)" % len(names), ["objcopy", "--redefine-syms=" + rename, obj, renamed]).returncode == 0


def build_program(tag, jobs, reuse, source, work, step, link_args=()):
    """A test as a program for this host, in work, which is made afresh: link.py's
    build of TAG (unless reuse finds its run image), the test and its host side,
    and link.py's run-image link with the two in place of the start-up. LINK_ARGS go on
    to link.py. The program's path, or None after printing why."""
    out, base = os.path.join(ROOT, "build", "port", tag), os.path.splitext(source)[0]
    if not link_the_game(tag, jobs, reuse, os.path.join(out, "image-run.elf"), False, step, link_args):
        return None
    fresh_folder(work)
    with open(os.path.join(out, COMMAND_LOG)) as f:
        command = f.readline().split()
    if "-c" not in command or NATIVE_FLAG not in command:
        print("link.py's log %s does not hold a native compile command" % COMMAND_LOG)
        return None
    obj, renamed, host_obj = (os.path.join(work, name) for name in (base + ".o", base + ".renamed.o", "system_link_test_host.o"))
    if not (compile_test("compile " + source, command, source, obj, step) and rename_as_the_link(out, obj, renamed, step) and
            compile_host_side("compile %s (host)" % HOST_SOURCE, RUNTIME_CC + [NATIVE_FLAG], host_obj, step)):
        return None
    with open(os.path.join(out, "run-link.log")) as f:
        f.readline()
        words = f.readline().split()
    rsp_word = next((w for w in words if w.startswith("@")), None)
    if "-o" not in words or rsp_word is None:
        print("run-link.log does not hold the run image's link command")
        return None
    kept = without_start_up(rsp_word[1:], lambda o: START_OBJECT in os.path.basename(o))
    if kept is None:
        return None
    rsp, exe, i = write_objects(work, kept[0]), os.path.join(work, base), words.index("-o")
    p = step("link " + base, words[:i] + ["-o", exe, renamed, host_obj] + [("@" + rsp) if w == rsp_word else w for w in words[i + 2:]])
    missing = sorted(set(line.split("undefined reference to ")[1].strip("`'")
                         for line in p.stderr.splitlines() if "undefined reference to " in line))
    if p.returncode or not os.path.exists(exe) or missing:
        print("missing names: %s" % ", ".join(missing[:20]) if missing else p.stderr[-3000:])
        return None
    return exe


def lld_names(text, what):
    """The names an lld-link output reports as WHAT."""
    return set(line.split(what, 1)[1].strip() for line in text.splitlines() if what in line)


def windows_link_is_whole(p, exe, image_log):
    """Whether a link of lld-link's made the program with no name missing or
    defined twice that the image's own link does not report too (a host object
    that imports a system call the game's objects define would be one)."""
    text = p.stdout + p.stderr
    try:
        with open(image_log, errors="replace") as f:
            image_text = f.read()
    except OSError:
        image_text = ""
    missing, twice = (sorted(lld_names(text, what) - lld_names(image_text, what)) for what in ("undefined symbol:", "duplicate symbol:"))
    if p.returncode or not os.path.exists(exe) or missing or twice:
        print("missing names, beyond the image's own link: %s" % ", ".join(missing[:20]) if missing else
              "defined twice, beyond the image's own link: %s" % ", ".join(twice[:20]) if twice else text[-3000:])
        return False
    return True


def build_windows_program(tag, jobs, reuse, source, work, step, library="msvcrt", link_args=()):
    """The same as a Windows program, by the commands in windows/link.log: link.py
    links an image for each C library DLL, so a later run with the other one
    can reuse its build. The objects are COFF with Microsoft's own names, so
    nothing is renamed; the host side is built as the Windows image builds a
    port C file, over the runtime's stand-in headers."""
    probe = load_probe(ROOT)
    needed = ("WINDOWS_PORT_CC", "WINDOWS_HOST_HEADERS", "wine_ready")
    if probe is None or any(not hasattr(probe, n) for n in needed):
        print("this tree's port/probe.py lacks the Windows commands (%s)" % ", ".join(needed))
        return None
    out, base = os.path.join(ROOT, "build", "port", tag), os.path.splitext(source)[0]
    image = os.path.join(out, "windows", "image-%s.exe" % library)
    if not link_the_game(tag, jobs, reuse, image, True, step, link_args):
        return None
    fresh_folder(work)
    with open(os.path.join(out, WINDOWS_COMMAND_LOG), errors="replace") as f:
        commands = [line[2:].split() for line in f if line.startswith("$ ")]
    native = "port/online/online_native.cpp"
    command = next((w for w in commands if native in w and "-c" in w), None)
    if command is None or NATIVE_FLAG not in command:
        print("link.py's %s holds no native compile command for %s" % (WINDOWS_COMMAND_LOG, native))
        return None
    obj, host_obj = os.path.join(work, base + ".obj"), os.path.join(work, "system_link_test_host.obj")
    host_cc = [c for c in probe.WINDOWS_PORT_CC if c != "-w"] + ["-I" + probe.WINDOWS_HOST_HEADERS, NATIVE_FLAG, "-Wall", "-Wextra"]
    if not (compile_test("compile %s (Windows)" % source, command, source, obj, step) and
            compile_host_side("compile %s (Windows host)" % HOST_SOURCE, host_cc, host_obj, step)):
        return None
    # the image by its real path (a tree may reach its build folder through a link)
    links = [w for w in commands if any(x.startswith("/OUT:") and os.path.realpath(x[5:]) == os.path.realpath(image) for x in w)]
    rsp_word = next((x for x in links[-1] if x.startswith("@")), None) if links else None
    if rsp_word is None:
        print("link.py's %s holds no link command for %s" % (WINDOWS_COMMAND_LOG, os.path.basename(image)))
        return None
    kept = without_start_up(rsp_word[1:], lambda o: os.path.basename(o.strip('"')) == WINDOWS_START_OBJECT)
    if kept is None:
        return None
    objects, at = kept
    objects[at:at] = ['"%s"' % obj, '"%s"' % host_obj]
    exe = os.path.join(work, base + ".exe")
    ours = {"/OUT:": "/OUT:" + exe, "/MAP:": "/MAP:" + os.path.splitext(exe)[0] + ".map", rsp_word: "@" + write_objects(work, objects)}
    p = step("link %s.exe" % base, [ours.get(w if w == rsp_word else w[:5], w) for w in links[-1]])
    return exe if windows_link_is_whole(p, exe, os.path.join(out, "windows", "link-%s.log" % library)) else None


def build_quietly(args, work, test, source, windows=False):
    """A test's program by its --tag, --jobs and --reuse, with a word for a step that
    fails alone; None, and TEST's failure told, when it is not built."""
    step, build = Steps(only_failures=True), build_windows_program if windows else build_program
    program = build(args.tag, args.jobs, args.reuse, source, work, step)
    step.write(work)
    if program is None:
        print("%s: FAIL (not built)" % test)
    return program


# ---------------------------------------------------------------- the copies

def free_base(taken):
    """A port base whose game ports (1000 to 1006, and the port's QoS port
    1002) are free for UDP on this machine."""
    def is_free(port):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            try:
                s.bind(("0.0.0.0", port))
            except OSError:
                return False
        return True

    for _ in range(200):
        base = random.randrange(20000, 28000, 10)
        if base not in taken and all(is_free(port) for port in range(base + 1000, base + 1007)):
            return base
    sys.exit("no free port base found")


def copy_environment(folder, *kept):
    """The environment of a copy whose output and drives are in FOLDER: none of
    the port's settings but these KEPT ones, no display and no gamepad of the host's."""
    env = {k: v for k, v in os.environ.items()
           if k in kept or not k.startswith(("PORT_ONLINE", "PORT_TEST", "HALO2_PORT_")) and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(LC_ALL="C", HALO2_PORT_ROOT=os.path.join(folder, "root"), HALO2_PORT_GAMEPADS="0")
    return env


def start_copy(command, folder, env, before=None):
    """Starts a copy in its folder. Its output goes to a file and not a pipe:
    under Wine a service of Wine's may outlive the program and hold a pipe open.
    BEFORE: what the child does first (wine_command's)."""
    with open(os.path.join(folder, "output.txt"), "w") as output:
        return subprocess.Popen(command, cwd=folder, env=env, stdout=output, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL, preexec_fn=before)


def output_of(folder):
    """What a copy wrote."""
    with open(os.path.join(folder, "output.txt"), errors="replace") as f:
        return f.read().replace("\r", "")


def end_of(process, seconds):
    """Waits for a copy and stops one that is still running after SECONDS: its
    exit status, or a text when it was stopped."""
    try:
        return process.wait(timeout=max(1, seconds))
    except subprocess.TimeoutExpired:
        process.terminate()
    try:
        code = process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        process.kill()
        code = process.wait()
    return "time limit (%s)" % code


def windows_path(path):
    """A path of this machine as a Windows program under Wine names it (the
    drive Z: is the root of the file system in a Wine prefix)."""
    return "Z:" + os.path.abspath(path)


def wine_command():
    """(Wine's command and the function that turns the host's address
    randomisation off in the child, None), or (None, None, why not): only a
    prefix that needs no update (the probe's wine_ready: no wineboot is
    ever started here)."""
    probe = load_probe(ROOT)
    wine, why_not = probe.wine_ready() if probe and hasattr(probe, "wine_ready") else (None, "no port/probe.py")
    if not wine:
        return None, None, why_not
    rt = probe.load_runtime_test() if hasattr(probe, "load_runtime_test") else None
    return wine, getattr(rt, "no_randomisation", None), None


def wait_windows(proc, seconds):
    """Waits for a Windows copy run under Wine, which ends itself by the
    start-up's time limit. Never stops it. Returns its exit status, or a text
    when it is still running after SECONDS."""
    try:
        return proc.wait(timeout=max(1, seconds))
    except subprocess.TimeoutExpired:
        return "still running after %d s (left to end itself; not stopped)" % seconds


def describe_windows_status(code):
    """A Windows copy's exit status, with the start-up's two own ones named."""
    if code == WINDOWS_TIME_STATUS:
        return "%d (the start-up's time limit)" % code
    if code == WINDOWS_CRASH_STATUS:
        return "%d (the start-up's crash report)" % code
    return str(code)


# ---------------------------------------------------------------- the maps

def multiplayer_maps(folder):
    """The map files in folder, by name, that are neither one of the maps
    the game's source names itself (the main menu and the two shared maps)
    nor a campaign level (their names begin with a digit)."""
    own = ("mainmenu", "shared", "single_player_shared")
    names = (os.path.splitext(name) for name in sorted(os.listdir(folder)))
    return [stem for stem, extension in names if extension.lower() == ".map" and stem.lower() not in own and stem[:1].isalpha()]


def first_multiplayer_map(folder):
    """The first of them, or None."""
    return next(iter(multiplayer_maps(folder)), None)
