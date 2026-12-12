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
4. Five copies run at once, every one on 127.0.0.1 with a port base of its
   own: a host and a client whose broadcasts reach each other
   (PORT_ONLINE_LINK_BASES names the other's base), a client alone, whose
   broadcasts reach only itself, and a second host and client pair in join
   mode, where the client also joins the session it found (with the
   stand-ins system_link_test.cpp names for what the port build lacks).
   Broadcasts go to 127.255.255.255 (the loopback network's), so nothing
   leaves this machine.

Usage, from any directory:

    python3 port/online/system_link_test.py            # link, build, run
    python3 port/online/system_link_test.py --reuse    # keep an earlier link of the same tag
    python3 port/online/system_link_test.py --no-join  # discovery only (three copies)

Output: build/port/TAG/system-link/ (the test program, build.log, each
copy's folder and output). Exit status 0 when every step succeeds and every
check of every copy passes.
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
NATIVE_FLAG = "-DPORT_ONLINE_NATIVE"
# link.py's log of the online folder's game-side file: its first line is
# the command the file was compiled with
COMMAND_LOG = os.path.join("obj", "port", "port__online__online_native.log")
START_OBJECT = "port__link__start"
RUN_SECONDS = 90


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


def build_program(tag, jobs, reuse, source, work, step):
    """Steps 1 to 3 for a test of the whole game (also online_service_test.py's):
    link.py's build of TAG (unless reuse finds its run image), the test source
    (a file of this folder) compiled and renamed as link.py's objects are,
    system_link_test_host.c built as host code, and link.py's run-image link
    with the test in place of the start-up. work is made afresh. Returns the
    program's path, or None after printing why."""
    env = dict(os.environ, LC_ALL="C", LANG="C")
    out = os.path.join(ROOT, "build", "port", tag)
    base = os.path.splitext(source)[0]

    # 1. the whole game, with the native networking
    image = os.path.join(out, "image-run.elf")
    if not (reuse and os.path.exists(image)):
        p = step("port/link.py --online-native", [sys.executable, "port/link.py", "--tag", tag,
                                                  "--compiler", "clang", "--online-native",
                                                  "--jobs", jobs])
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


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link",
                    help="link.py's output folder under build/port (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true",
                    help="use an earlier link.py build of the same tag when it has a run image")
    ap.add_argument("--no-join", action="store_true",
                    help="leave out the join mode pair")
    args = ap.parse_args()

    env = dict(os.environ, LC_ALL="C", LANG="C")
    out = os.path.join(ROOT, "build", "port", args.tag)
    work = os.path.join(out, "system-link")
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

    exe = build_program(args.tag, args.jobs, args.reuse, "system_link_test.cpp", work, step)
    if exe is None:
        return finish(1)

    # 4. three copies on the loopback network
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
    procs = []
    for name, argv, base, others in roles:
        folder = os.path.join(work, name)
        os.makedirs(folder)
        run_env = dict(env, PORT_ONLINE_ADDRESS="127.0.0.1", PORT_ONLINE_PORT_BASE=str(base),
                       HALO2_PORT_ROOT=os.path.join(folder, "root"))
        run_env.pop("PORT_ONLINE_BROADCAST", None)     # the loopback network's own
        run_env.pop("PORT_ONLINE_LINK_BASES", None)
        if others:
            run_env["PORT_ONLINE_LINK_BASES"] = others
        output = open(os.path.join(folder, "output.txt"), "w")
        procs.append((name, base, output, subprocess.Popen(
            [exe] + argv, cwd=folder, env=run_env, stdout=output, stderr=subprocess.STDOUT,
            stdin=subprocess.DEVNULL)))
        log.append("run %s: base %d, link bases %s" % (name, base, others or "none"))
    status = 0
    deadline = time.time() + RUN_SECONDS
    for name, base, output, proc in procs:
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
            text = f.read()
        print("run %s (base %d): exit %s" % (name, base, code))
        print(text.strip()[-3000:])
        if code != 0:
            status = 1
    return finish(status)


if __name__ == "__main__":
    sys.exit(main())
