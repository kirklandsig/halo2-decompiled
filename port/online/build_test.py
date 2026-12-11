#!/usr/bin/env python3
"""port/online/build_test.py: build the offline stand-ins
(online_offline.cpp) and their test (online_offline_test.cpp) as game files
are built, link them with the host's C library, run the test, and list the
names the stand-ins define.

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

What it writes under <tree>/build/port/<tag>/ (default tag: online-test):
the two objects, the test program, build.log (every command and its output)
and defined.txt (the external names online_offline.o defines, as the
linker sees them). Exit status: 0 when every step succeeds and every check
passes.
"""
import argparse
import importlib.util
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCES = ("online_offline.cpp", "online_offline_test.cpp")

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

    def step(name, cmd):
        p = subprocess.run(cmd, cwd=tree, env=env, capture_output=True, text=True,
                           errors="replace")
        log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
        text = (p.stdout + p.stderr).strip()
        print("%s: exit %d" % (name, p.returncode))
        if text:
            print(text[-4000:])
        return p

    status = 0
    for src in SOURCES:
        obj = os.path.join(out, src[:-4] + ".o")
        cmd = compile_command(probe, args, os.path.join(HERE, src)) + ["-o", obj]
        if step("compile " + src, cmd).returncode:
            status = 1
            break
        objects.append(obj)
    if not status:
        if args.compiler == "gcc":
            link = ["g++", "-m32"]
        else:
            # GNU ld keeps Microsoft's decorated names whole; the msvc
            # targets' code is not position-independent
            link = ["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie"]
        exe = os.path.join(out, "online_offline_test")
        if step("link", link + objects + ["-o", exe]).returncode:
            status = 1
        else:
            status = 1 if step("run", [exe]).returncode else 0
        nm = subprocess.run(["nm", "-g", "--defined-only", objects[0]], capture_output=True,
                            text=True, env=env)
        names = sorted(l.split()[-1] for l in nm.stdout.splitlines() if l.strip())
        with open(os.path.join(out, "defined.txt"), "w") as f:
            f.write("".join(n + "\n" for n in names))
        print("defined: %d external names (defined.txt)" % len(names))
    with open(os.path.join(out, "build.log"), "w") as f:
        f.write("\n".join(log))
    print("tree %s, %s%s, %s, %s: %s" % (tree, args.compiler,
          " " + args.target if args.compiler == "clang" else "", args.std or "probe's std",
          args.cc, "pass" if status == 0 else "FAIL"))
    return status


if __name__ == "__main__":
    sys.exit(main())
