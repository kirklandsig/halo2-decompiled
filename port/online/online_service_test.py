#!/usr/bin/env python3
"""port/online/online_service_test.py: the online service past start-up,
checked through the game's own code (online_service_test.cpp): one copy of
the whole game, built from port/link.py's whole-game link with the native
networking, starts up with its link up and makes every sign-in, presence
and service call it makes after start-up; each answer must send it down
its offline path cleanly.

Steps 1 to 3 are system_link_test.py's (build_program): link.py's
whole-game build with --online-native (unless --reuse finds it), the test
compiled and renamed as link.py's objects are, and link.py's run-image
link with the test in place of the port's start-up. Step 4 runs the test
once on 127.0.0.1 (nothing leaves this machine), with a port base of its
own and its own drives folder.

With --windows the copy is a Windows program, run under Wine: the test is
built and linked as system_link_test.py --windows builds its own
(build_windows_program), and the start-up's time limit ends it if it is
still going (nothing here stops a Wine process).

Usage, from any directory:

    python3 port/online/online_service_test.py            # link, build, run
    python3 port/online/online_service_test.py --reuse    # keep an earlier link of the same tag
    python3 port/online/online_service_test.py --windows  # as a Windows program, under Wine

The tag defaults to system_link_test.py's, so either script can reuse the
other's link. Output: build/port/TAG/online-service/ (the test program,
build.log, output.txt), or online-service-windows/ with --windows. Exit
status 0 when every step succeeds and every check passes.
"""
import argparse
import importlib.util
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
RUN_SECONDS = 60


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link",
                    help="link.py's output folder under build/port (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true",
                    help="use an earlier link.py build of the same tag when it has a run image")
    ap.add_argument("--windows", action="store_true",
                    help="the copy as a Windows program, linked from link.py's Windows build (--windows) "
                         "and run under Wine")
    ap.add_argument("--windows-library", default="msvcrt", metavar="NAME",
                    help="with --windows: the C library DLL the program is linked against "
                         "(msvcrt, the default, or ucrtbase)")
    ap.add_argument("--link-arg", action="append", default=[], metavar="ARG",
                    help="an argument passed on to port/link.py (repeatable; write --link-arg=--flag=...)")
    args = ap.parse_args()
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"))

    system_link = load("online_system_link_test", os.path.join(HERE, "system_link_test.py"))
    env = dict(os.environ, LC_ALL="C", LANG="C")
    work = os.path.join(ROOT, "build", "port", args.tag, "online-service-windows" if args.windows else "online-service")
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
        print("online service test: %s" % ("pass" if status == 0 else "FAIL"))
        return status

    if args.windows:
        exe = system_link.build_windows_program(args.tag, args.jobs, args.reuse, "online_service_test.cpp", work,
                                                step, args.windows_library, args.link_arg)
    else:
        exe = system_link.build_program(args.tag, args.jobs, args.reuse, "online_service_test.cpp", work, step,
                                        args.link_arg)
    if exe is None:
        return finish(1)
    command, extra = [exe], {}
    if args.windows:
        wine, no_randomisation, why_not = system_link.wine_command()
        if not wine:
            print("built, not run under Wine: %s" % why_not)
            return finish(1)
        command, extra = [wine, exe], {"preexec_fn": no_randomisation}

    # 4. one copy, its link up on the loopback address
    base = system_link.free_base([])
    run_env = dict(env, PORT_ONLINE_ADDRESS="127.0.0.1", PORT_ONLINE_PORT_BASE=str(base),
                   HALO2_PORT_ROOT=os.path.join(work, "root"))
    for name in ("PORT_ONLINE_BROADCAST", "PORT_ONLINE_LINK_BASES"):
        run_env.pop(name, None)
    if args.windows:
        # the folder as the Windows program names it; the start-up's time
        # limit ends the copy; no host gamepad is searched
        run_env.update(HALO2_PORT_ROOT=system_link.windows_path(run_env["HALO2_PORT_ROOT"]), WINEDEBUG="-all",
                       HALO2_PORT_WINDOWS_SECONDS=str(RUN_SECONDS), HALO2_PORT_GAMEPADS="0")
    log.append("run: base %d" % base)
    output_path = os.path.join(work, "output.txt")
    with open(output_path, "w") as output:
        proc = subprocess.Popen(command, cwd=work, env=run_env, stdout=output, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL, **extra)
        if args.windows:
            code = system_link.wait_windows(proc, RUN_SECONDS + system_link.WINDOWS_GRACE_SECONDS)
        else:
            try:
                code = proc.wait(timeout=RUN_SECONDS)
            except subprocess.TimeoutExpired:
                proc.terminate()
                try:
                    code = proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    code = proc.wait()
                code = "time limit (%s)" % code
    with open(output_path, errors="replace") as f:
        text = f.read().replace("\r", "")
    print("run (base %d): exit %s" % (base, system_link.describe_windows_status(code) if args.windows else code))
    print(text.strip()[-5000:])
    return finish(0 if code == 0 else 1)


if __name__ == "__main__":
    sys.exit(main())
