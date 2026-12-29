#!/usr/bin/env python3
"""port/online/system_link_test.py: copies of the game find each other on the
loopback network and join, through the game's own code (system_link_test.cpp).

whole_game.py replaces the game's start-up with the test. link.py builds
the game unless --reuse finds an earlier build with the same tag.

The first group tests discovery. One client must find the host. A second
client can reach only itself and must find nothing. Unless --no-join is
set, a new host and client then test joining the discovered session.

Each copy uses 127.0.0.1 and a distinct port base. PORT_ONLINE_LINK_BASES
lists the other bases its broadcasts reach. Broadcasts stay on loopback
at 127.255.255.255.

With --windows every copy runs under Wine, even with --mixed.
With --mixed alone a POSIX client
discovers a Windows host, the lone client runs under Windows, and a
Windows client discovers and joins a POSIX host.

Each Windows copy enforces its own time limit (HALO2_PORT_WINDOWS_SECONDS).
The runner never stops a Wine process.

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
# the one setting of the caller's that the copies get: how long a frame of the join takes (system_link_test.cpp)
JOIN_FRAME = "PORT_ONLINE_TEST_JOIN_FRAME_MS"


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
    """Builds the test programs this run needs and returns their paths.
    The dictionary uses True for Windows and False for Linux. It contains
    only the requested programs. Returns None if any requested build fails.
    The build replaces the old work folder even with --reuse."""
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
            args.tag, args.jobs, args.reuse or args.mixed, SOURCE,
            os.path.join(work, "posix-build") if args.mixed else work, step, args.link_arg)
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
        """Starts the copy in a new folder of its own. PROGRAMS: what build returns. WINE: Wine's command and what the
        child does first (whole_game.wine_command), or None when no copy runs under Wine."""
        os.makedirs(self.folder)
        env = whole_game.copy_environment(self.folder, JOIN_FRAME)
        env.update(PORT_ONLINE_ADDRESS="127.0.0.1", PORT_ONLINE_PORT_BASE=str(self.base))
        if self.other:
            env["PORT_ONLINE_LINK_BASES"] = str(self.other)
        program = programs[self.on_windows]
        if self.on_windows:
            wine_command, no_randomisation = wine
            role, exchange, *extra = self.words
            command = [wine_command, program, role, whole_game.windows_path(exchange), *extra]
            whole_game.settings_for_windows(env, RUN_SECONDS)
        else:
            command = [program, *self.words]
            no_randomisation = None
        self.process = whole_game.start_copy(command, self.folder, env, no_randomisation)

    def end(self, deadline, tell_kind):
        """Waits for the copy, prints the end of its output and returns whether it exited successfully.
        Gives a POSIX copy at least one second to finish before stopping it and gives Windows extra time to end itself.
        tell_kind labels Windows copies in mixed runs."""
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
    return good and (args.no_join or took_the_frame(work))


def took_the_frame(work):
    """Return True if JOIN_FRAME is empty or unset, or if the joining client
    reports its exact value. The client prints only a nondefault interval,
    in milliseconds, after limiting it to the range 1 through 10000."""
    asked = os.environ.get(JOIN_FRAME)
    if asked and "joining with a frame every %s ms" % asked not in whole_game.output_of(os.path.join(work, "join-client")):
        print("the joining client did not take %s=%s" % (JOIN_FRAME, asked))
        return False
    return True


def main():
    args = options()
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"), keep=(JOIN_FRAME,))
    work = os.path.join(ROOT, "build", "port", args.tag,
                        "system-link" + ("-mixed" if args.mixed else "-windows" if args.windows else ""))
    step = whole_game.Steps()
    good = run(args, work, step)
    step.write(work)
    print("system link test: %s" % ("pass" if good else "FAIL"))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
