#!/usr/bin/env python3
"""port/online/system_link_test.py: copies of the game find each other on the
loopback network and join, through the game's own code (system_link_test.cpp).

The program is the whole game with the test in place of its start-up
(whole_game.py): link.py builds the game first, unless --reuse finds an
earlier build of the same tag. Five copies run, three at a time at the most,
every one on 127.0.0.1 with a port base of its own: a host and a client whose
broadcasts reach each other (PORT_ONLINE_LINK_BASES names the other's base),
and a client alone, whose broadcasts reach only itself; then a second host and
client, and this client joins the session it found (with the stand-ins that
system_link_test.cpp names for what the test leaves out). Broadcasts go to
127.255.255.255, so nothing leaves this machine.

With --windows the copies are Windows programs, run under Wine, whose sockets
are the host's. Each has the start-up's time limit (HALO2_PORT_WINDOWS_SECONDS)
and so ends itself: nothing here stops a Wine process. With --mixed the host,
the lone client and the joining client are Windows programs and the other two
are not, so a Windows copy finds a POSIX copy's session and joins one, and the
other way round.

Usage, from any directory:

    python3 port/online/system_link_test.py            # link, build, run
    python3 port/online/system_link_test.py --reuse    # keep an earlier link of the same tag
    python3 port/online/system_link_test.py --no-join  # finding only (three copies)
    python3 port/online/system_link_test.py --windows  # the five copies as Windows programs, under Wine
    python3 port/online/system_link_test.py --windows --windows-library ucrtbase   # with the other C library
    python3 port/online/system_link_test.py --mixed    # Windows and POSIX copies in the same sessions

Output: build/port/TAG/system-link/ (the test program, build.log, each
copy's folder and output), or system-link-windows/ with --windows and
system-link-mixed/ with --mixed. Exit status 0 when every step succeeds
and every check of every copy passes.
"""
import argparse
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
import whole_game  # noqa: E402
RUN_SECONDS = 90
SOURCE = "system_link_test.cpp"


def options():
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
    return ap.parse_args()


def build(args, work, step):
    """{True: the Windows program, False: the Linux one}, as far as the run needs
    them; None when one is not built."""
    programs = {}
    if args.mixed and os.path.exists(work):
        shutil.rmtree(work)
    if args.windows or args.mixed:
        # first: with --mixed its link.py build is the Linux one's too
        programs[True] = whole_game.build_windows_program(
            args.tag, args.jobs, args.reuse, SOURCE, os.path.join(work, "windows-build") if args.mixed else work, step,
            args.windows_library, args.link_arg)
    if not args.windows and None not in programs.values():
        programs[False] = whole_game.build_program(
            args.tag, args.jobs, args.reuse or args.mixed, SOURCE, os.path.join(work, "posix-build") if args.mixed else work, step,
            args.link_arg)
    return None if None in programs.values() else programs


class Copy:
    """A copy of the game: its name, what it does, and the base of the one its
    broadcasts go to besides itself, if any."""

    def __init__(self, args, work, name, words, base, other):
        self.name, self.words, self.base, self.other = name, words, base, other
        self.folder = os.path.join(work, name)
        # --mixed: the client and the joined host on the POSIX side
        self.on_windows = args.windows or (args.mixed and name not in ("client", "join-host"))

    def start(self, programs, wine):
        os.makedirs(self.folder)
        env = whole_game.copy_environment(self.folder)
        env.update(PORT_ONLINE_ADDRESS="127.0.0.1", PORT_ONLINE_PORT_BASE=str(self.base))
        if self.other:
            env["PORT_ONLINE_LINK_BASES"] = str(self.other)
        command = [programs[self.on_windows]] + self.words
        if self.on_windows:
            # the folders as the Windows program names them; the start-up's time limit ends the copy
            command[:3] = [wine[0], command[0], command[1], whole_game.windows_path(command[2])]
            env.update(HALO2_PORT_ROOT=whole_game.windows_path(env["HALO2_PORT_ROOT"]), WINEDEBUG="-all",
                       HALO2_PORT_WINDOWS_SECONDS=str(RUN_SECONDS))
        self.process = whole_game.start_copy(command, self.folder, env, wine[1] if self.on_windows else None)

    def end(self, deadline, tell_kind):
        """Waits for it and shows what it wrote: whether every check passed."""
        if self.on_windows:
            code = whole_game.wait_windows(self.process, deadline + whole_game.WINDOWS_GRACE_SECONDS - time.time())
            code = whole_game.describe_windows_status(code) if code else code
        else:
            code = whole_game.end_of(self.process, deadline - time.time())
        print("run %s (base %d%s): exit %s" % (self.name, self.base, ", Windows" if self.on_windows and tell_kind else "", code))
        print(whole_game.output_of(self.folder).strip()[-3000:])
        return code == 0


def the_copies(args, work):
    """The copies in groups of three at the most, one group after another."""
    bases = []
    for _ in range(3 if args.no_join else 5):
        bases.append(whole_game.free_base(bases))
    find, join = os.path.join(work, "exchange"), os.path.join(work, "exchange-join")
    os.makedirs(find)
    groups = [[Copy(args, work, "host", ["host", find], bases[0], bases[1]),
               Copy(args, work, "client", ["client", find], bases[1], bases[0]),
               Copy(args, work, "alone", ["client", find, "alone"], bases[2], None)]]
    if not args.no_join:
        os.makedirs(join)
        groups.append([Copy(args, work, "join-host", ["host", join, "join"], bases[3], bases[4]),
                       Copy(args, work, "join-client", ["client", join, "join"], bases[4], bases[3])])
    return groups


def run(args, work, step):
    """Builds the programs and runs the copies: whether every check of every one passes."""
    programs, wine = build(args, work, step), None
    if programs is None:
        return False
    if True in programs:
        command, no_randomisation, why_not = whole_game.wine_command()
        if not command:
            print("built, not run under Wine: %s" % why_not)
            return False
        wine = (command, no_randomisation)
    good = True
    for group in the_copies(args, work):
        for copy in group:
            copy.start(programs, wine)
        deadline = time.time() + RUN_SECONDS
        for copy in group:
            good = copy.end(deadline, args.mixed) and good
    return good


def main():
    args = options()
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"))
    work = os.path.join(ROOT, "build", "port", args.tag, "system-link" + ("-mixed" if args.mixed else "-windows" if args.windows else ""))
    step = whole_game.Steps()
    good = run(args, work, step)
    step.write(work)
    print("system link test: %s" % ("pass" if good else "FAIL"))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
