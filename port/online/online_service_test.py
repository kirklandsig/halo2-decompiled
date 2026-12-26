#!/usr/bin/env python3
"""port/online/online_service_test.py: the online service past start-up, through
the game's own code (online_service_test.cpp): one copy of the whole game starts
up with its link up and tries sign-in, presence and service calls the game makes
after start-up; each answer must send it down its offline path cleanly.

The program is the whole game with the test in place of its start-up
(whole_game.py). It runs once on 127.0.0.1, with a port base and a drives folder
of its own; nothing leaves this machine. With --windows it is a Windows program,
run under Wine, and the start-up's time limit ends it if it is still going
(nothing here stops a Wine process).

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
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
import whole_game  # noqa: E402
RUN_SECONDS = 60


def run(args, work, step):
    """Build and run one copy on loopback. Return True if the build
    succeeds and the test exits with status zero."""
    source, no_randomisation = "online_service_test.cpp", None
    if args.windows:
        exe = whole_game.build_windows_program(args.tag, args.jobs, args.reuse, source, work, step,
                                               args.windows_library, args.link_arg)
    else:
        exe = whole_game.build_program(args.tag, args.jobs, args.reuse, source, work, step, args.link_arg)
    if exe is None:
        return False
    command = [exe]
    if args.windows:
        wine, no_randomisation, why_not = whole_game.wine_command()
        if not wine:
            print("built, not run under Wine: %s" % why_not)
            return False
        command = [wine, exe]
    base = whole_game.free_base([])
    env = whole_game.copy_environment(work)
    env.update(PORT_ONLINE_ADDRESS="127.0.0.1", PORT_ONLINE_PORT_BASE=str(base))
    if args.windows:
        env.update(HALO2_PORT_ROOT=whole_game.windows_path(env["HALO2_PORT_ROOT"]), WINEDEBUG="-all",
                   HALO2_PORT_WINDOWS_SECONDS=str(RUN_SECONDS))
    copy = whole_game.start_copy(command, work, env, no_randomisation)
    if args.windows:
        code = whole_game.wait_windows(copy, RUN_SECONDS + whole_game.WINDOWS_GRACE_SECONDS)
    else:
        code = whole_game.end_of(copy, RUN_SECONDS)
    print("run (base %d): exit %s" % (base, whole_game.describe_windows_status(code) if args.windows else code))
    print(whole_game.output_of(work).strip()[-5000:])
    return code == 0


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

    work = os.path.join(ROOT, "build", "port", args.tag, "online-service-windows" if args.windows else "online-service")
    step = whole_game.Steps()
    good = run(args, work, step)
    step.write(work)
    print("online service test: %s" % ("pass" if good else "FAIL"))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
