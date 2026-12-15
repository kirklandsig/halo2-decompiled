#!/usr/bin/env python3
"""port/online/build_test.py: build the offline stand-ins
(online_offline.cpp) and their test (online_offline_test.cpp) as game files
are built, link them with the host's C library, run the test, and list the
names the stand-ins define. With --native, build the native networking too
(online_native.cpp as a game file; online_host.c, voice_codec.c and
voice_sound.c as host code; all with PORT_ONLINE_NATIVE), and run both tests: the offline one checks that every
family not yet native still answers offline, and online_native_test.cpp
drives the native families on the loopback interface.

The compile command is port/probe.py's command() (object code at -O1 in
place of the syntax check), so the stand-ins see the same compiler layer and
platform headers as every game file. Without a port/probe.py in the tree, it
falls back to the probe's GCC command as the round prompts give it.

Usage, from any directory:

    python3 port/online/build_test.py                     # the port's compiler: clang, msvc-elf,
                                                          #   gnu++11, __fastcall default
    python3 port/online/build_test.py --cc cdecl --std gnu++98
    python3 port/online/build_test.py --compiler gcc      # GCC, the probe's own command
    python3 port/online/build_test.py --tree DIR          # port/probe.py and the layers of
                                                          #   another checkout (a scratch tree)
    python3 port/online/build_test.py --native            # the native families as well

What it writes under <tree>/build/port/<tag>/ (default tag: online-test):
the objects, the test programs, build.log (every command and its output)
and defined.txt (the external names the game-side objects define, as the
linker sees them: online_offline.o, and online_native.o with --native;
native-defined.txt lists online_native.o's alone). Exit status: 0 when
every step succeeds and every check passes.

With --native it also checks the name rule between the two sides (README,
"On Windows"): no host object may refer to a name the game side defines
with C linkage (the standard-call names the game's objects reference, such
as the socket start-up, clean-up, last error, close and control calls). A
host object that did would get the port's own function instead of the
host's, and on Windows would pull the system library's function of the
same name into the link beside the port's. host-names.txt lists what each
host object refers to.
"""
import argparse
import importlib.util
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCES = ("online_offline.cpp", "online_offline_test.cpp")
NATIVE_SOURCES = ("online_offline.cpp", "online_native.cpp", "online_offline_test.cpp",
                  "online_native_test.cpp")
HOST_SOURCES = ("online_host.c", "voice_codec.c", "voice_sound.c", "online_native_test_host.c")
# the sound headset's test runs with this library in front of the host's
SERVER_SOURCE = "online_native_test_server.c"
SERVER_LIBRARY = "libpulse-simple.so.0"
NATIVE_FLAG = "-DPORT_ONLINE_NATIVE"

# The command this folder's host code (the *.c files) is built with: the
# host's own 32-bit ABI, and the stack realigned on entry, since the game's
# code keeps it 4-byte aligned and the host's code may assume 16 (as the
# port's runtime is built). Without PORT_ONLINE_NATIVE the files are empty.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign",
              "-Wall", "-Wextra"]
GCC_HOST_CC = ["gcc", "-m32"] + RUNTIME_CC[2:]

# The probe's GCC command as the round prompts give it, for a tree without
# port/probe.py.
FALLBACK_GCC = ["g++", "-m32", "-msse", "-msse2", "-std=gnu++98", "-fsyntax-only",
                "-fms-extensions", "-fshort-wchar", "-malign-double", "-fpermissive",
                "-w", "-fmax-errors=50", "-include", "port/compat/msvc.h",
                "-Iport/compat", "-Iport/platform", "-Iinclude", "-Ibuild/port/shim"]


def load_probe(tree):
    path = os.path.join(tree, "port", "probe.py")
    if not os.path.exists(path):
        return None
    spec = importlib.util.spec_from_file_location("port_probe", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def compile_command(probe, args, src):
    """The probe's command for src, turned from a syntax check into an
    object build."""
    if probe is None:
        if args.compiler != "gcc":
            sys.exit("this tree has no port/probe.py; only --compiler gcc has a fallback command")
        cmd = list(FALLBACK_GCC) + [src]
        if args.std:
            cmd = [("-std=" + args.std) if c.startswith("-std=") else c for c in cmd]
    else:
        ns = argparse.Namespace(compiler=args.compiler, target=args.target, std=args.std,
                                cc=args.cc, compat="port/compat", strip_asm=False,
                                objects=True, host_headers=args.host_headers)
        ns.host_dirs = probe.host_include_dirs() if args.host_headers else []
        cmd = probe.command(ns, src, None)
    cmd = [c for c in cmd if c != "-fsyntax-only" and not c.startswith("-fmax-errors")
           and not c.startswith("-ferror-limit") and c != "-w"]
    return cmd[:-1] + ["-Wall", "-Wextra", "-O1", "-c", cmd[-1]]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tree", default=os.path.normpath(os.path.join(HERE, "..", "..")),
                    help="the checkout whose port/probe.py, port/compat and port/platform "
                         "are used (default: this script's own)")
    ap.add_argument("--tag", default="online-test",
                    help="output folder under <tree>/build/port (default: online-test)")
    ap.add_argument("--compiler", choices=("clang", "gcc"), default="clang")
    ap.add_argument("--target", default="msvc-elf",
                    help="clang's target, one port/probe.py names; msvc-elf or linux, since "
                         "the test runs on this host (default: msvc-elf)")
    ap.add_argument("--std", default=None,
                    help="the C++ standard (default: gnu++11 for clang, as the probe's; the "
                         "probe's own for GCC)")
    ap.add_argument("--cc", choices=("cdecl", "fastcall"), default=None,
                    help="the convention of functions that name none (default: fastcall for "
                         "clang, as the console build; GCC has only cdecl)")
    ap.add_argument("--host-headers", action="store_true",
                    help="clang msvc targets: the host's C headers after port/compat")
    ap.add_argument("--native", action="store_true",
                    help="build the native families too (PORT_ONLINE_NATIVE) and run "
                         "online_native_test.cpp as well")
    args = ap.parse_args()

    tree = os.path.abspath(args.tree)
    if args.compiler == "clang":
        args.std = args.std or "gnu++11"
        args.cc = args.cc or "fastcall"
        if args.target == "msvc":
            sys.exit("--target msvc makes COFF objects, which do not link on this host; "
                     "use msvc-elf")
    else:
        if args.cc == "fastcall":
            sys.exit("--cc fastcall needs --compiler clang")
        args.cc = "cdecl"
    probe = load_probe(tree)
    out = os.path.join(tree, "build", "port", args.tag)
    os.makedirs(out, exist_ok=True)
    shim = os.path.join(tree, "build", "port", "shim")
    os.makedirs(shim, exist_ok=True)
    for h in getattr(probe, "SHIM_HEADERS", ("xtl.h", "xonline.h", "xhv.h")):
        if not os.path.exists(os.path.join(shim, h)):
            open(os.path.join(shim, h), "w").close()

    env = dict(os.environ, LC_ALL="C", LANG="C")
    log = []
    objects = []

    def step(name, cmd, cwd=tree, env=env):
        p = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True,
                           errors="replace")
        log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
        text = (p.stdout + p.stderr).strip()
        print("%s: exit %d" % (name, p.returncode))
        if text:
            print(text[-4000:])
        return p

    status = 0
    built = {}
    for src in (NATIVE_SOURCES if args.native else SOURCES):
        obj = os.path.join(out, src[:-4] + ".o")
        cmd = compile_command(probe, args, os.path.join(HERE, src))
        if args.native:
            cmd = cmd[:-1] + [NATIVE_FLAG, cmd[-1]]
        if step("compile " + src, cmd + ["-o", obj]).returncode:
            status = 1
            break
        built[src] = obj
    if args.native and not status:
        host_cc = GCC_HOST_CC if args.compiler == "gcc" else RUNTIME_CC
        for src in HOST_SOURCES:
            obj = os.path.join(out, src[:-2] + ".o")
            cmd = host_cc + [NATIVE_FLAG, "-c", os.path.join(HERE, src), "-o", obj]
            if step("compile " + src + " (host)", cmd).returncode:
                status = 1
                break
            built[src] = obj
    run_env = env
    if args.native and not status:
        # a settings-free environment, and the stand-in sound server
        folder = os.path.join(out, "server")
        os.makedirs(folder, exist_ok=True)
        cmd = host_cc + [NATIVE_FLAG, "-fPIC", "-shared", os.path.join(HERE, SERVER_SOURCE),
                         "-o", os.path.join(folder, SERVER_LIBRARY)]
        if step("build " + SERVER_LIBRARY + " (the test's sound server)", cmd).returncode:
            status = 1
        run_env = {k: v for k, v in env.items() if not k.startswith("PORT_")}
        run_env["LD_LIBRARY_PATH"] = folder + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
    if not status:
        if args.compiler == "gcc":
            link = ["g++", "-m32", "-pthread"]
        else:
            # GNU ld keeps Microsoft's decorated names whole; the msvc
            # targets' code is not position-independent
            link = ["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie",
                    "-pthread"]
        port = [built["online_offline.cpp"]]
        if args.native:
            port += [built["online_native.cpp"], built["online_host.c"], built["voice_codec.c"],
                     built["voice_sound.c"]]
        programs = [("online_offline_test", port + [built["online_offline_test.cpp"]])]
        if args.native:
            programs.append(("online_native_test", port + [built["online_native_test_host.c"],
                                                           built["online_native_test.cpp"]]))
        for name, objs in programs:
            exe = os.path.join(out, name)
            if step("link " + name, link + objs + ["-o", exe]).returncode:
                status = 1
            elif step("run " + name, [exe], cwd=out, env=run_env).returncode:
                status = 1

        def defined(objs):
            names = set()
            for obj in objs:
                nm = subprocess.run(["nm", "-g", "--defined-only", obj], capture_output=True,
                                    text=True, env=env)
                names.update(l.split()[-1] for l in nm.stdout.splitlines() if l.strip())
            return sorted(names)
        game_side = [built["online_offline.cpp"]] + \
            ([built["online_native.cpp"]] if args.native else [])
        names = defined(game_side)
        with open(os.path.join(out, "defined.txt"), "w") as f:
            f.write("".join(n + "\n" for n in names))
        print("defined: %d external names (defined.txt)" % len(names))
        if args.native:
            native = defined([built["online_native.cpp"]])
            with open(os.path.join(out, "native-defined.txt"), "w") as f:
                f.write("".join(n + "\n" for n in native))
            print("of them native: %d (native-defined.txt)" % len(native))
            # the name rule: the game side's C names (standard calls are
            # _Name@N to the linker, an import of one __imp__Name@N) against
            # every name a host object refers to, in any of those forms
            def plain(name):
                return re.sub(r"@\d+$", "", re.sub(r"^(__imp_)?_?", "", name))
            game_c = set(m.group(1) for m in (re.match(r"^_(\w+)@\d+$", n) for n in names) if m)
            clashes, lines = [], []
            for src in HOST_SOURCES:
                nm = subprocess.run(["nm", "-u", built[src]], capture_output=True, text=True, env=env)
                refs = sorted(set(l.split()[-1] for l in nm.stdout.splitlines() if l.strip()))
                lines.append("%s: %s\n" % (src, " ".join(refs)))
                clashes += ["%s refers to %s" % (src, r) for r in refs if plain(r) in game_c]
            with open(os.path.join(out, "host-names.txt"), "w") as f:
                f.write("".join(lines))
            print("name rule: the game side defines %d C names; the host objects refer to %s of them "
                  "(host-names.txt)" % (len(game_c), len(clashes) if clashes else "none"))
            if clashes:
                print("\n".join(clashes))
                status = 1
    with open(os.path.join(out, "build.log"), "w") as f:
        f.write("\n".join(log))
    print("tree %s, %s%s, %s, %s%s: %s" % (tree, args.compiler,
          " " + args.target if args.compiler == "clang" else "", args.std or "probe's std",
          args.cc, ", native" if args.native else "", "pass" if status == 0 else "FAIL"))
    return status


if __name__ == "__main__":
    sys.exit(main())
