#!/usr/bin/env python3
"""port/online/system_link_test.py: the system link check through the
game's own code (system_link_test.cpp): two copies of the game, built from
port/link.py's whole-game link with the native networking, find each other
on the loopback network.

Steps:
1. port/link.py --compiler clang --online-native --tag TAG builds the whole
   game with the port's compiler (clang, Microsoft's layout in ELF objects)
   and its run image (build/port/TAG/), unless --reuse finds that build
   already there.
2. system_link_test.cpp is compiled with the command link.py compiled the
   online folder's game-side files with (read from its log), its names are
   renamed as link.py renamed every object's (GNU ld then keeps Microsoft's
   names whole), and system_link_test_host.c is compiled as host code
   (build_test.py's RUNTIME_CC).
3. They are linked with link.py's run-image command, in place of the port's
   start-up object (port/link/start.cpp, whose main calls the game's main):
   the same objects, the same stand-ins for the names the image lacks.
4. Five copies run, three at a time at most (round 249 of lane 15: all at
   once before), every one on 127.0.0.1 with a port base of its own: a
   host and a client whose broadcasts reach each other
   (PORT_ONLINE_LINK_BASES names the other's base) and a client alone,
   whose broadcasts reach only itself; then a second host and client pair
   in join mode, where the client also joins the session it found (with the
   stand-ins system_link_test.cpp names for what the port build lacks).
   Broadcasts go to 127.255.255.255 (the loopback network's), so nothing
   leaves this machine.

With --windows the copies are Windows programs, run under Wine
(build_windows_program): link.py builds the whole game as a Windows
program too (--windows), the test is compiled as that build compiled the
online folder's game-side file for it (COFF), system_link_test_host.c as
it builds a port C file for Windows (over the runtime's stand-in headers),
and they are linked with the Windows image's own lld-link command in place
of the port's start-up object: the game, the port's code for Windows, the
port's Windows start-up and the import libraries made from Wine's DLLs.
The copies then run under Wine, each with the start-up's time limit
(HALO2_PORT_WINDOWS_SECONDS), so every copy ends itself: nothing here
stops a Wine process. Wine's sockets are the host's, so the copies meet
on the same loopback network. With --mixed the copies are of both kinds:
the host, the lone client and the joining client Windows programs, the
client and the joined host POSIX ones, so a Windows copy finds a POSIX
copy's session and joins one, and the other way round.

Usage, from any directory:

    python3 port/online/system_link_test.py            # link, build, run
    python3 port/online/system_link_test.py --reuse    # keep an earlier link of the same tag
    python3 port/online/system_link_test.py --no-join  # discovery only (three copies)
    python3 port/online/system_link_test.py --windows  # the five copies as Windows programs, under Wine
    python3 port/online/system_link_test.py --windows --windows-library ucrtbase   # with the other C library
    python3 port/online/system_link_test.py --mixed    # Windows and POSIX copies in the same sessions

Output: build/port/TAG/system-link/ (the test program, build.log, each
copy's folder and output), or system-link-windows/ with --windows and
system-link-mixed/ with --mixed. Exit status 0 when every step succeeds
and every check of every copy passes.
"""
import argparse
import importlib.util
import os
import random
import shutil
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
NATIVE_FLAG = "-DPORT_ONLINE_NATIVE"
# link.py's log of the online folder's game-side file: its first line is
# the command the file was compiled with
COMMAND_LOG = os.path.join("obj", "port", "port__online__online_native.log")
START_OBJECT = "port__link__start"
RUN_SECONDS = 90
# --windows: link.py's file under the tag's windows/ folder that keeps
# every command of the Windows build ("$ " and the command's words), and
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


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def free_base(taken):
    """A port base whose game ports (1000 to 1006, and the port's QoS port
    1002) are free for UDP on this machine."""
    for _ in range(200):
        base = random.randrange(20000, 28000, 10)
        if base in taken:
            continue
        ok = True
        for port in range(base + 1000, base + 1007):
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            try:
                s.bind(("0.0.0.0", port))
            except OSError:
                ok = False
            finally:
                s.close()
            if not ok:
                break
        if ok:
            return base
    sys.exit("no free port base found")


def build_program(tag, jobs, reuse, source, work, step, link_args=()):
    """Steps 1 to 3 for a test of the whole game (also online_service_test.py's):
    link.py's build of TAG (unless reuse finds its run image), the test source
    (a file of this folder) compiled and renamed as link.py's objects are,
    system_link_test_host.c built as host code, and link.py's run-image link
    with the test in place of the start-up. link_args go on to link.py.
    work is made afresh. Returns the program's path, or None after printing
    why."""
    env = dict(os.environ, LC_ALL="C", LANG="C")
    out = os.path.join(ROOT, "build", "port", tag)
    base = os.path.splitext(source)[0]

    # 1. the whole game, with the native networking
    image = os.path.join(out, "image-run.elf")
    if not (reuse and os.path.exists(image)):
        p = step("port/link.py --online-native", [sys.executable, "port/link.py", "--tag", tag,
                                                  "--compiler", "clang", "--online-native",
                                                  "--jobs", jobs] + list(link_args))
        if p.returncode or not os.path.exists(image):
            print(p.stdout[-3000:] + p.stderr[-3000:])
            return None
    if os.path.exists(work):
        shutil.rmtree(work)
    os.makedirs(work)

    # 2. the test, compiled as link.py compiled online_native.cpp
    with open(os.path.join(out, COMMAND_LOG)) as f:
        words = f.readline().split()
    if "-c" not in words or NATIVE_FLAG not in words:
        print("link.py's log %s does not hold a native compile command" % COMMAND_LOG)
        return None
    # without -w, so the test's own warnings show
    compile_cmd = [w for w in words[:words.index("-c")] if w != "-w"]
    test_obj = os.path.join(work, base + ".o")
    own_file = os.path.relpath(os.path.join(HERE, source), ROOT)
    p = step("compile " + source, compile_cmd + ["-Wall", "-Wextra", "-c", "-o", test_obj, own_file])
    # the game's headers warn (build.log); the test's own lines must not
    own = [l for l in p.stderr.splitlines() if l.startswith(own_file + ":")]
    if p.returncode or own:
        print("\n".join(own) if own else p.stderr[-4000:])
        return None
    # link.py replaced '@' in every name by one character no name uses: the
    # same one here (read from one of its rename maps)
    maps = sorted(n for n in os.listdir(os.path.join(out, "link-objects")) if n.endswith(".map"))
    with open(os.path.join(out, "link-objects", maps[0])) as f:
        old, new = f.readline().split()
    char = new[old.index("@")]
    nm = subprocess.run(["nm", test_obj], capture_output=True, text=True, env=env).stdout
    names = sorted(set(l.split()[-1] for l in nm.splitlines() if "@" in l))
    rename = os.path.join(work, base + ".map")
    with open(rename, "w") as f:
        f.write("".join("%s %s\n" % (n, n.replace("@", char)) for n in names))
    renamed = os.path.join(work, base + ".renamed.o")
    if step("rename (%d names)" % len(names),
            ["objcopy", "--redefine-syms=" + rename, test_obj, renamed]).returncode:
        return None
    build_test = load("online_build_test", os.path.join(HERE, "build_test.py"))
    host_obj = os.path.join(work, "system_link_test_host.o")
    p = step("compile system_link_test_host.c (host)",
             build_test.RUNTIME_CC + [NATIVE_FLAG, "-c", os.path.join(HERE, "system_link_test_host.c"),
                                      "-o", host_obj])
    if p.returncode or p.stderr.strip():
        print(p.stderr[-4000:])
        return None

    # 3. link.py's run-image command, with the test in place of the start-up
    with open(os.path.join(out, "run-link.log")) as f:
        f.readline()
        words = f.readline().split()
    rsp_word = next((w for w in words if w.startswith("@")), None)
    if "-o" not in words or rsp_word is None:
        print("run-link.log does not hold the run image's link command")
        return None
    with open(os.path.join(ROOT, rsp_word[1:])) as f:
        objects = [l for l in f.read().split("\n") if l.strip()]
    kept = [o for o in objects if START_OBJECT not in os.path.basename(o)]
    if len(kept) != len(objects) - 1:
        print("the start-up object is not once in %s" % rsp_word[1:])
        return None
    rsp = os.path.join(work, "objects.rsp")
    with open(rsp, "w") as f:
        f.write("\n".join(kept) + "\n")
    exe = os.path.join(work, base)
    i = words.index("-o")
    link_cmd = words[:i] + ["-o", exe, renamed, host_obj] + \
        [("@" + rsp) if w == rsp_word else w for w in words[i + 2:]]
    p = step("link " + base, link_cmd)
    missing = sorted(set(l.split("undefined reference to ")[1].strip("`'")
                         for l in p.stderr.splitlines() if "undefined reference to " in l))
    if p.returncode or not os.path.exists(exe) or missing:
        print("missing names: %s" % ", ".join(missing[:20]) if missing else p.stderr[-3000:])
        return None
    return exe


def load_probe():
    """port/probe.py as a module (the Windows commands and wine_ready), or
    None when this tree has none."""
    path = os.path.join(ROOT, "port", "probe.py")
    return load("port_probe", path) if os.path.exists(path) else None


def lld_duplicates(text):
    """The names an lld-link output reports as defined twice."""
    return set(l.split("duplicate symbol:", 1)[1].strip() for l in text.splitlines() if "duplicate symbol:" in l)


def build_windows_program(tag, jobs, reuse, source, work, step, library="msvcrt", link_args=()):
    """Steps 1 to 3 for a Windows program (--windows; also
    online_service_test.py's and system_link_game_test.py's):
    1. link.py's build of TAG with --windows (unless reuse finds its
       Windows image for the C library DLL), which links an image for each
       C library DLL, so a later run with the other one can reuse it;
    2. the test source (a file of this folder) compiled as link.py compiled
       online_native.cpp for the Windows image (its command read from
       windows/link.log: COFF, Microsoft's layout and names, so no renaming
       is needed), and system_link_test_host.c built as the Windows image
       builds a port C file, over the runtime's stand-in headers;
    3. the Windows image's own lld-link command (the last one in
       windows/link.log for that library) with the two in place of the
       port's start-up object, and with no name left missing: the image's
       objects (the port's code for Windows, the game, the start-up and
       its part for the C library DLL), the same import libraries. A name
       defined twice that the image's own link does not have is an error
       (the host part importing a system call the game's objects define
       would be one).
    work is made afresh. Returns the program's path, or None after
    printing why."""
    probe = load_probe()
    needed = ("WINDOWS_PORT_CC", "WINDOWS_HOST_HEADERS", "wine_ready")
    if probe is None or any(not hasattr(probe, n) for n in needed):
        print("this tree's port/probe.py lacks the Windows commands (%s)" % ", ".join(needed))
        return None
    out = os.path.join(ROOT, "build", "port", tag)
    win = os.path.join(out, "windows")
    image = os.path.join(win, "image-%s.exe" % library)
    base = os.path.splitext(source)[0]

    # 1. the whole game, with the native networking, as a Windows program too
    if not (reuse and os.path.exists(image)):
        p = step("port/link.py --online-native --windows", [sys.executable, "port/link.py", "--tag", tag,
                                                            "--compiler", "clang", "--online-native", "--windows",
                                                            "--jobs", jobs] + list(link_args))
        if p.returncode or not os.path.exists(image):
            print(p.stdout[-3000:] + p.stderr[-3000:])
            return None
    if os.path.exists(work):
        shutil.rmtree(work)
    os.makedirs(work)
    with open(os.path.join(out, WINDOWS_COMMAND_LOG), errors="replace") as f:
        commands = [l[2:].split() for l in f if l.startswith("$ ")]

    # 2. the test, compiled as the Windows image's online_native.cpp was
    native = "port/online/online_native.cpp"
    compile_words = next((w for w in commands if native in w and "-c" in w), None)
    if compile_words is None or NATIVE_FLAG not in compile_words:
        print("link.py's %s holds no native compile command for %s" % (WINDOWS_COMMAND_LOG, native))
        return None
    # without -w, so the test's own warnings show
    compile_cmd = [w for w in compile_words[:compile_words.index("-c")] if w != "-w"]
    test_obj = os.path.join(work, base + ".obj")
    own_file = os.path.relpath(os.path.join(HERE, source), ROOT)
    p = step("compile %s (Windows)" % source, compile_cmd + ["-Wall", "-Wextra", "-c", own_file, "-o", test_obj])
    own = [l for l in p.stderr.splitlines() if l.startswith(own_file + ":")]
    if p.returncode or own:
        print("\n".join(own) if own else p.stderr[-4000:])
        return None
    host_src = os.path.relpath(os.path.join(HERE, "system_link_test_host.c"), ROOT)
    host_obj = os.path.join(work, "system_link_test_host.obj")
    host_cc = [c for c in probe.WINDOWS_PORT_CC if c != "-w"] + ["-I" + probe.WINDOWS_HOST_HEADERS, NATIVE_FLAG,
                                                                  "-Wall", "-Wextra"]
    p = step("compile system_link_test_host.c (Windows host)", host_cc + ["-c", host_src, "-o", host_obj])
    if p.returncode or p.stderr.strip():
        print(p.stderr[-4000:])
        return None

    # 3. the image's link, with the test in place of the start-up
    # the image by its real path (a tree may reach its build folder through a link)
    link_words = [w for w in commands if any(x.startswith("/OUT:") and os.path.realpath(x[5:]) ==
                                             os.path.realpath(image) for x in w)]
    rsp_word = next((x for x in link_words[-1] if x.startswith("@")), None) if link_words else None
    if rsp_word is None:
        print("link.py's %s holds no link command for %s" % (WINDOWS_COMMAND_LOG, os.path.basename(image)))
        return None
    with open(rsp_word[1:]) as f:
        objects = [l for l in f.read().split("\n") if l.strip()]
    kept = [o for o in objects if os.path.basename(o.strip('"')) != WINDOWS_START_OBJECT]
    if len(kept) != len(objects) - 1:
        print("the start-up object is not once in %s" % rsp_word[1:])
        return None
    at = objects.index(next(o for o in objects if o not in kept))
    kept[at:at] = ['"%s"' % test_obj, '"%s"' % host_obj]
    rsp = os.path.join(work, "objects.rsp")
    with open(rsp, "w") as f:
        f.write("\n".join(kept) + "\n")
    exe = os.path.join(work, base + ".exe")
    link_cmd = []
    for w in link_words[-1]:
        if w.startswith("/OUT:"):
            w = "/OUT:" + exe
        elif w.startswith("/MAP:"):
            w = "/MAP:" + os.path.splitext(exe)[0] + ".map"
        elif w == rsp_word:
            w = "@" + rsp
        elif w == "/FORCE:UNRESOLVED":
            continue
        link_cmd.append(w)
    p = step("link %s.exe" % base, link_cmd)
    text = p.stdout + p.stderr
    missing = sorted(set(l.split("undefined symbol:", 1)[1].strip() for l in text.splitlines()
                         if "undefined symbol:" in l))
    try:
        with open(os.path.join(win, "link-%s.log" % library), errors="replace") as f:
            image_twice = lld_duplicates(f.read())
    except OSError:
        image_twice = set()
    twice = sorted(lld_duplicates(text) - image_twice)
    if p.returncode or not os.path.exists(exe) or missing or twice:
        print("missing names: %s" % ", ".join(missing[:20]) if missing else
              "defined twice, beyond the image's own link: %s" % ", ".join(twice[:20]) if twice else text[-3000:])
        return None
    return exe


def windows_path(path):
    """A path of this machine as a Windows program under Wine names it (the
    drive Z: is the root of the file system in a Wine prefix)."""
    return "Z:" + os.path.abspath(path)


def wine_command():
    """(Wine's command and the function that turns the host's address
    randomisation off in the child, None), or (None, None, why not): only a
    prefix that needs no update (the probe's wine_ready: no wineboot is
    ever started here)."""
    probe = load_probe()
    wine, why_not = probe.wine_ready() if probe and hasattr(probe, "wine_ready") else (None, "no port/probe.py")
    if not wine:
        return None, None, why_not
    rt = probe.load_runtime_test() if hasattr(probe, "load_runtime_test") else None
    return wine, getattr(rt, "no_randomisation", None), None


def wait_windows(proc, seconds):
    """Waits for a Windows copy run under Wine, which ends itself after
    seconds (the start-up's time limit), and WINDOWS_GRACE_SECONDS more at
    most. Never stops it. Returns its exit status, or a text when it is
    still running."""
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


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link",
                    help="link.py's output folder under build/port (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true",
                    help="use an earlier link.py build of the same tag when it has a run image")
    ap.add_argument("--no-join", action="store_true",
                    help="leave out the join mode pair")
    ap.add_argument("--windows", action="store_true",
                    help="the copies as Windows programs, linked from link.py's Windows build "
                         "(--windows) and run under Wine")
    ap.add_argument("--mixed", action="store_true",
                    help="Windows and POSIX copies in the same sessions: the host, the lone client and the "
                         "joining client as Windows programs under Wine, the client and the joined host as "
                         "POSIX programs (both from one link.py build with --windows)")
    ap.add_argument("--windows-library", default="msvcrt", metavar="NAME",
                    help="with --windows: the C library DLL the program is linked against "
                         "(msvcrt, the default, or ucrtbase)")
    ap.add_argument("--link-arg", action="append", default=[], metavar="ARG",
                    help="an argument passed on to port/link.py (repeatable; write --link-arg=--flag=...)")
    args = ap.parse_args()
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"))

    env = dict(os.environ, LC_ALL="C", LANG="C")
    out = os.path.join(ROOT, "build", "port", args.tag)
    work = os.path.join(out, "system-link-mixed" if args.mixed else "system-link-windows" if args.windows
                        else "system-link")
    log = []

    def step(name, cmd, **kw):
        p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace", **kw)
        log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
        print("%s: exit %d" % (name, p.returncode))
        return p

    def finish(status):
        os.makedirs(work, exist_ok=True)
        with open(os.path.join(work, "build.log"), "w") as f:
            f.write("\n".join(log))
        print("system link test: %s" % ("pass" if status == 0 else "FAIL"))
        return status

    # with --mixed: the Windows program first (its link.py build is the
    # POSIX one too), then the POSIX program from the same build
    exe = posix_exe = None
    if args.mixed and os.path.exists(work):
        shutil.rmtree(work)
    if args.windows or args.mixed:
        exe = build_windows_program(args.tag, args.jobs, args.reuse, "system_link_test.cpp",
                                    os.path.join(work, "windows-build") if args.mixed else work, step,
                                    args.windows_library, args.link_arg)
    if exe is not None and args.mixed:
        posix_exe = build_program(args.tag, args.jobs, True, "system_link_test.cpp", os.path.join(work, "posix-build"),
                                  step, args.link_arg)
        if posix_exe is None:
            exe = None
    elif not args.windows and not args.mixed:
        exe = build_program(args.tag, args.jobs, args.reuse, "system_link_test.cpp", work, step, args.link_arg)
    if exe is None:
        return finish(1)
    wine = no_randomisation = None
    if args.windows or args.mixed:
        wine, no_randomisation, why_not = wine_command()
        if not wine:
            print("built, not run under Wine: %s" % why_not)
            return finish(1)

    # 4. the copies on the loopback network
    bases = []
    for _ in range(3 if args.no_join else 5):
        bases.append(free_base(bases))
    exchange = os.path.join(work, "exchange")
    os.makedirs(exchange)
    roles = [("host", ["host", exchange], bases[0], str(bases[1])),
             ("client", ["client", exchange], bases[1], str(bases[0])),
             ("alone", ["client", exchange, "alone"], bases[2], None)]
    if not args.no_join:
        exchange_join = os.path.join(work, "exchange-join")
        os.makedirs(exchange_join)
        roles += [("join-host", ["host", exchange_join, "join"], bases[3], str(bases[4])),
                  ("join-client", ["client", exchange_join, "join"], bases[4], str(bases[3]))]
    # the join pair once the first three are done, so that no more than
    # three copies run at a time
    status = 0
    for group in (roles[:3], roles[3:]):
        procs = []
        for name, argv, base, others in group:
            folder = os.path.join(work, name)
            os.makedirs(folder)
            run_env = dict(env, PORT_ONLINE_ADDRESS="127.0.0.1", PORT_ONLINE_PORT_BASE=str(base),
                           HALO2_PORT_ROOT=os.path.join(folder, "root"))
            run_env.pop("PORT_ONLINE_BROADCAST", None)     # the loopback network's own
            run_env.pop("PORT_ONLINE_LINK_BASES", None)
            if others:
                run_env["PORT_ONLINE_LINK_BASES"] = others
            command = [exe] + argv
            extra = {}
            # --mixed: the client and the joined host on the POSIX side
            on_windows = args.windows or (args.mixed and name not in ("client", "join-host"))
            if args.mixed and not on_windows:
                command = [posix_exe] + argv
            if on_windows:
                # the folders as the Windows program names them; the start-up's
                # time limit ends the copy; no host gamepad is searched
                command = [wine, exe, argv[0], windows_path(argv[1])] + argv[2:]
                run_env.update(HALO2_PORT_ROOT=windows_path(run_env["HALO2_PORT_ROOT"]), WINEDEBUG="-all",
                               HALO2_PORT_WINDOWS_SECONDS=str(RUN_SECONDS), HALO2_PORT_GAMEPADS="0")
                extra["preexec_fn"] = no_randomisation
            # output in a file, not a pipe (under Wine a service of Wine's may
            # outlive the program and hold a pipe open)
            output = open(os.path.join(folder, "output.txt"), "w")
            procs.append((name, base, output, on_windows, subprocess.Popen(
                command, cwd=folder, env=run_env, stdout=output, stderr=subprocess.STDOUT,
                stdin=subprocess.DEVNULL, **extra)))
            log.append("run %s%s: base %d, link bases %s" % (name, " (Windows, under Wine)" if on_windows else "", base,
                                                             others or "none"))
        deadline = time.time() + RUN_SECONDS
        for name, base, output, on_windows, proc in procs:
            if on_windows:
                code = wait_windows(proc, deadline + WINDOWS_GRACE_SECONDS - time.time())
            else:
                try:
                    code = proc.wait(timeout=max(1, deadline - time.time()))
                except subprocess.TimeoutExpired:
                    proc.terminate()
                    try:
                        code = proc.wait(timeout=10)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        code = proc.wait()
                    code = "time limit (%s)" % code
            output.close()
            with open(os.path.join(work, name, "output.txt"), errors="replace") as f:
                text = f.read().replace("\r", "")
            print("run %s (base %d%s): exit %s" % (name, base, ", Windows" if on_windows and args.mixed else "",
                                                   describe_windows_status(code) if on_windows else code))
            print(text.strip()[-3000:])
            if code != 0:
                status = 1
    return finish(status)


if __name__ == "__main__":
    sys.exit(main())
