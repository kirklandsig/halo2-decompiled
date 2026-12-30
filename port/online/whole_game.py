"""Build and run copies of the game for the online tests.

Start with build_program for this host or build_windows_program for Windows.
Each test replaces the port's startup object with a C++ file from this
folder and its host code, system_link_test_host.c. The build takes its
compiler and linker commands from port/link.py's logs.

Use start_copy to launch each copy. At the time limit, end_of stops
a host copy. Under Wine, wait_windows leaves the Windows copy to stop itself.

Test scripts should call test_settings.own first (port/test_settings.py)."""
import collections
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
import private_network  # noqa: E402
from build_test import NATIVE_FLAG, RUNTIME_CC, load_probe  # noqa: E402

HOST_SOURCE = "system_link_test_host.c"
# link.py's log of this folder's game-side file: its first line is the
# command the file was compiled with
COMMAND_LOG = os.path.join("obj", "port", "port__online__online_native.log")
START_OBJECT = "port__link__start"
# the same for Windows: link.py's file under the tag's windows/ folder that
# keeps the port's compile and link commands ("$ " and the command's words), and
# the port's start-up object in its image's object list
WINDOWS_COMMAND_LOG = os.path.join("windows", "link.log")
WINDOWS_START_OBJECT = "port__link__start.obj"
# the port's Windows start-up's exit status when its time limit
# (HALO2_PORT_WINDOWS_SECONDS) ends a program, and its crash report's
# (port/runtime/windows/start_watch.h and start_crash.h)
WINDOWS_TIME_STATUS = 5
WINDOWS_CRASH_STATUS = 3
# how long a script waits past a Windows copy's own time limit before it
# stops waiting (it never stops the copy: the copy ends itself)
WINDOWS_GRACE_SECONDS = 60
TERMINATE_GRACE_SECONDS = 10  # Time for a host copy to exit after terminate() before kill().


# ---------------------------------------------------------------- the programs

class Steps:
    """Runs the steps of a build in the repository's root, says how each ended
    (with only_failures: those that fail) and keeps what they wrote."""

    def __init__(self, only_failures=False):
        self.only_failures, self.log = only_failures, []

    def __call__(self, name, command, **more):
        p = subprocess.run(command, cwd=ROOT, env=dict(os.environ, LC_ALL="C", LANG="C"),
                           capture_output=True, text=True, errors="replace", **more)
        self.log.append("$ " + " ".join(command) + "\n" + p.stdout + p.stderr)
        if p.returncode or not self.only_failures:
            print("%s: exit %d" % (name, p.returncode))
        return p

    def write(self, folder):
        os.makedirs(folder, exist_ok=True)
        with open(os.path.join(folder, "build.log"), "w") as f:
            f.write("\n".join(self.log))


def link_the_game(tag, jobs, reuse, image, windows, step, link_args):
    """Build tag with native networking, or reuse its image if requested.
    Return True if the image is ready."""
    if reuse and os.path.exists(image):
        return True
    options = ["--online-native"] + (["--windows"] if windows else [])
    p = step("port/link.py " + " ".join(options),
             [sys.executable, "port/link.py", "--tag", tag, "--compiler", "clang"] +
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
    """Compile source with the game's flags and warnings enabled. Fail on
    diagnostics from the test itself. Header warnings stay in build.log."""
    own_file = os.path.relpath(os.path.join(HERE, source), ROOT)
    p = step(name, [w for w in command[:command.index("-c")] if w != "-w"] +
             ["-Wall", "-Wextra", "-c", "-o", obj, own_file])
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
    """Read the linker's object list from response file rsp.
    Return (remaining objects, index of the removed start-up object).
    Return None unless the response file contains exactly one start-up object."""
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
    """Write a copy of the test object with its symbols renamed as in the game.
    Return True if objcopy succeeds. Microsoft's names contain '@', which the
    linker reads as a version mark. link.py puts a character that no name uses
    in its place, so GNU ld keeps the names whole. Read that character from
    one of link.py's rename maps."""
    maps = sorted(n for n in os.listdir(os.path.join(out, "link-objects")) if n.endswith(".map"))
    with open(os.path.join(out, "link-objects", maps[0])) as f:
        old, new = f.readline().split()
    char = new[old.index("@")]
    nm = subprocess.run(["nm", obj], capture_output=True, text=True, env=dict(os.environ, LC_ALL="C")).stdout
    names = sorted(set(line.split()[-1] for line in nm.splitlines() if "@" in line))
    rename = os.path.splitext(obj)[0] + ".map"
    with open(rename, "w") as f:
        f.write("".join("%s %s\n" % (n, n.replace("@", char)) for n in names))
    return step("rename (%d names)" % len(names),
                ["objcopy", "--redefine-syms=" + rename, obj, renamed]).returncode == 0


def build_program(tag, jobs, reuse, source, work, step, link_args=()):
    """Build the test for this host and return its path, or print why it fails and return None.

    Run link.py for tag with link_args unless reuse finds the game's run image.
    Once the image is ready, replace work and its contents. Compile the test
    and its host code there. Repeat the game's link command with these two
    objects in place of the startup object."""
    out, base = os.path.join(ROOT, "build", "port", tag), os.path.splitext(source)[0]
    if not link_the_game(tag, jobs, reuse, os.path.join(out, "image-run.elf"), False, step, link_args):
        return None
    fresh_folder(work)
    with open(os.path.join(out, COMMAND_LOG)) as f:
        command = f.readline().split()
    if "-c" not in command or NATIVE_FLAG not in command:
        print("link.py's log %s does not hold a native compile command" % COMMAND_LOG)
        return None
    obj, renamed, host_obj = (os.path.join(work, name) for name in
                              (base + ".o", base + ".renamed.o", "system_link_test_host.o"))
    if not (compile_test("compile " + source, command, source, obj, step) and
            rename_as_the_link(out, obj, renamed, step) and
            compile_host_side("compile %s (host)" % HOST_SOURCE, RUNTIME_CC + [NATIVE_FLAG], host_obj, step)):
        return None
    with open(os.path.join(out, "run-link.log")) as f:
        # The first line is the command that assembles the stand-ins. The second is the link command.
        f.readline()
        words = f.readline().split()
    rsp_word = next((w for w in words if w.startswith("@")), None)
    if "-o" not in words or rsp_word is None:
        print("run-link.log does not hold the run image's link command")
        return None
    kept = without_start_up(rsp_word[1:], lambda o: START_OBJECT in os.path.basename(o))
    if kept is None:
        return None
    rsp = write_objects(work, kept[0])
    exe = os.path.join(work, base)
    output_at = words.index("-o")
    p = step("link " + base, words[:output_at] + ["-o", exe, renamed, host_obj] +
             [("@" + rsp) if w == rsp_word else w for w in words[output_at + 2:]])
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
    """True if lld-link produced the executable and reported no undefined
    or duplicate symbols beyond those in the game's own link log."""
    text = p.stdout + p.stderr
    try:
        with open(image_log, errors="replace") as f:
            image_text = f.read()
    except OSError:
        image_text = ""
    missing, twice = (sorted(lld_names(text, what) - lld_names(image_text, what))
                      for what in ("undefined symbol:", "duplicate symbol:"))
    if p.returncode or not os.path.exists(exe) or missing or twice:
        print("missing names, beyond the image's own link: %s" % ", ".join(missing[:20]) if missing else
              "defined twice, beyond the image's own link: %s" % ", ".join(twice[:20]) if twice else text[-3000:])
        return False
    return True


def windows_test_argument(word, rsp_word, rsp, exe):
    """Redirect the image's object list, executable and map to the Windows test build."""
    if word == rsp_word:
        return "@" + rsp
    if word.startswith("/OUT:"):
        return "/OUT:" + exe
    if word.startswith("/MAP:"):
        return "/MAP:" + os.path.splitext(exe)[0] + ".map"
    return word


def build_windows_program(tag, jobs, reuse, source, work, step, library="msvcrt", link_args=()):
    """Build the Windows test program and return its path, or None on failure.

    Once the game's image is ready, replace work and its contents.
    Link the test and its host code in place of the game's startup object.
    Use windows/link.log for the selected C library DLL. COFF keeps Microsoft's names, so no renaming
    is needed. The host code uses the runtime's stand-in headers.
    By default link.py builds an image for each available C library DLL, so a later run with
    another DLL can reuse the same build."""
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
    host_cc = [c for c in probe.WINDOWS_PORT_CC if c != "-w"] + [
        "-I" + probe.WINDOWS_HOST_HEADERS, NATIVE_FLAG, "-Wall", "-Wextra"]
    if not (compile_test("compile %s (Windows)" % source, command, source, obj, step) and
            compile_host_side("compile %s (Windows host)" % HOST_SOURCE, host_cc, host_obj, step)):
        return None
    # Match the image by real path because the build folder may be a symbolic link.
    links = [w for w in commands if any(x.startswith("/OUT:") and
                                         os.path.realpath(x[5:]) == os.path.realpath(image) for x in w)]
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
    rsp = write_objects(work, objects)
    p = step("link %s.exe" % base, [windows_test_argument(w, rsp_word, rsp, exe) for w in links[-1]])
    return exe if windows_link_is_whole(p, exe, os.path.join(out, "windows", "link-%s.log" % library)) else None


def build_for_systems(args, source, work, step):
    """Build the test's programs for the systems that --windows and --mixed name, and return {True: the Windows program,
    False: the Linux one} with those that were asked for, or None when one is not built. The build replaces work and its
    contents even with --reuse. With --mixed each program has a folder of its own there."""
    programs = {}
    if args.mixed and os.path.exists(work):
        shutil.rmtree(work)
    if args.windows or args.mixed:
        # first: with --mixed its link.py build is the Linux one's too
        programs[True] = build_windows_program(
            args.tag, args.jobs, args.reuse, source, os.path.join(work, "windows-build") if args.mixed else work, step,
            args.windows_library, args.link_arg)
    if not args.windows and None not in programs.values():
        programs[False] = build_program(
            args.tag, args.jobs, args.reuse or bool(args.mixed), source,
            os.path.join(work, "posix-build") if args.mixed else work, step, args.link_arg)
    return None if None in programs.values() else programs


def build_quietly(args, work, test, source, windows=False):
    """Build the test and return its path, or report the failure and return None.

    Use --tag, --jobs and --reuse. The build replaces work and its contents.
    Report only failed steps and save the full build log in work/build.log."""
    step, build = Steps(only_failures=True), build_windows_program if windows else build_program
    program = build(args.tag, args.jobs, args.reuse, source, work, step)
    step.write(work)
    if program is None:
        print("%s: FAIL (not built)" % test)
    return program


# ---------------------------------------------------------------- the copies

def free_base(taken):
    """Choose a base outside taken with UDP ports base + 1000 through
    base + 1006 free, including base + 1002 for quality-of-service probes."""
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


OWN_SETTINGS = ("PORT_ONLINE", "PORT_TEST", "HALO2_PORT_")     # setting prefixes these online tests handle


def copy_environment(folder, *kept):
    """Return the environment for a copy of the game: this script's own, with the
    copy's drives under folder/root and the host's gamepads off. Leave out the
    display and settings whose names start with a prefix in OWN_SETTINGS, except the names in kept."""
    env = {k: v for k, v in os.environ.items()
           if k in kept or not k.startswith(OWN_SETTINGS) and
           k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(LC_ALL="C", HALO2_PORT_ROOT=os.path.join(folder, "root"), HALO2_PORT_GAMEPADS="0")
    return env


def start_copy(command, folder, env, before=None):
    """Starts a copy in its folder. Its output goes to a file and not a pipe:
    under Wine a service of Wine's may outlive the program and hold a pipe open.
    BEFORE: what the child does first (wine_command's)."""
    with open(os.path.join(folder, "output.txt"), "w") as output:
        return subprocess.Popen(command, cwd=folder, env=env, stdout=output, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL, preexec_fn=before)


# the word MAP_ID of system_link_game_test.cpp and full_house_test.cpp (their usage lines), when the run gives the map by its
# name. With "tables" in the name's place it stands for the first multiplayer map of the game's level tables
MAP_ID = "0"


def copy_name(number):
    """What the test programs and their scripts call a session's copy by its place: host, client, client2 and so on."""
    return "client%d" % number if number > 1 else "client" if number else "host"


def start_in_network(args, program, work, number, members, holder, *kept, **settings):
    """Starts a session's copy NUMBER of MEMBERS, a system_link_game_test that plays one game of --map-seconds, in its PC's
    network (HOLDER, private_network.start). Returns its folder, WORK and its name, and its process. The copies find each
    other in work/exchange. KEPT: names of this script's settings that the copy gets too; SETTINGS: more for the copy."""
    name, exchange = copy_name(number), os.path.join(work, "exchange")
    folder = os.path.join(work, name)
    os.makedirs(folder)
    env = copy_environment(folder, "HALO2_PORT_XBE", *kept)
    # (the time limit 0 is none: the kind's own would end an hour's game after 8 minutes)
    env.update(settings, HALO2_PORT_DRIVE_D=os.path.abspath(args.drive_d), PORT_ONLINE_TRACE="1",
               PORT_TEST_MAP_SECONDS=str(args.map_seconds), PORT_TEST_MEMBERS=str(members), PORT_TEST_CLIENT=str(number),
               PORT_TEST_SECOND_GAME="0", PORT_TEST_TIME_LIMIT="0")
    words = ["client", exchange] if number else ["host", exchange, MAP_ID, args.map]
    return folder, start_copy(private_network.enter(holder) + [program] + words, folder, env)


def output_of(folder):
    """What a copy wrote."""
    with open(os.path.join(folder, "output.txt"), errors="replace") as f:
        return f.read().replace("\r", "")


# What a copy's output says of its end. checks: its line with the number of checks that passed, or None when it came to no
# end. failed: the lines of the checks that failed. starts, stops: how often its transport started and stopped, by the lines
# of PORT_ONLINE_TRACE.
Ending = collections.namedtuple("Ending", "checks failed starts stops")


def ending_of(text):
    """What a copy's output says of its end, as an Ending."""
    lines = text.splitlines()
    checks = [line for line in lines if line.endswith("checks pass")]
    return Ending(checks[-1] if checks else None, [line for line in lines if line.startswith("FAIL")],
                  *(text.count("port online: call %s " % call) for call in ("XOnlineStartup", "XOnlineCleanup")))


def end_of(process, seconds):
    """Waits for a copy and stops one that is still running after the timeout.
    The timeout is SECONDS or one second, whichever is longer.
    Returns its exit status, or a text when it was stopped."""
    try:
        return process.wait(timeout=max(1, seconds))
    except subprocess.TimeoutExpired:
        process.terminate()
    try:
        code = process.wait(timeout=TERMINATE_GRACE_SECONDS)
    except subprocess.TimeoutExpired:
        process.kill()
        code = process.wait()
    return "time limit (%s)" % code


def windows_path(path):
    """A path of this machine as a Windows program under Wine names it (the
    drive Z: is the root of the file system in a Wine prefix)."""
    return "Z:" + os.path.abspath(path)


def settings_for_windows(env, seconds):
    """Turn a copy's settings into those of a Windows program under Wine: files are named as Windows names them,
    the program ends itself after so many seconds, and Wine adds no messages of its own."""
    for key, value in env.items():
        if key.startswith(OWN_SETTINGS) and value.startswith("/"):
            env[key] = windows_path(value)
    env.update(WINEDEBUG="-all", HALO2_PORT_WINDOWS_SECONDS=str(int(seconds)))


def wine_command():
    """Return (Wine command, optional child setup function, None), or
    (None, None, reason). The setup function disables address randomization.
    wine_ready requires an existing prefix that needs no update."""
    probe = load_probe(ROOT)
    wine, why_not = probe.wine_ready() if probe and hasattr(probe, "wine_ready") else (None, "no port/probe.py")
    if not wine:
        return None, None, why_not
    rt = probe.load_runtime_test() if hasattr(probe, "load_runtime_test") else None
    return wine, getattr(rt, "no_randomization", None), None


def wait_windows(proc, seconds):
    """Waits for a Windows copy run under Wine, which ends itself by the
    start-up's time limit. Never stops it. Returns its exit status, or a text
    when it is still running after the timeout. The timeout is SECONDS
    or one second, whichever is longer."""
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
    """Return map names without extensions, in filename order. Keep names
    beginning with a letter and exclude the menu and both shared maps."""
    excluded_maps = ("mainmenu", "shared", "single_player_shared")
    names = (os.path.splitext(name) for name in sorted(os.listdir(folder)))
    return [stem for stem, extension in names
            if extension.lower() == ".map" and stem.lower() not in excluded_maps and stem[:1].isalpha()]


def first_multiplayer_map(folder):
    """Return the first multiplayer map name in filename order, or None if none qualifies."""
    return next(iter(multiplayer_maps(folder)), None)
