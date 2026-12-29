"""link.py's command and the run's environment, the wait for its end, and what is taken out of its logs."""
import os
import re
import shlex
import signal
import subprocess
import sys
import time

from harness import ROOT
from harness.folders import CACHE_DRIVES, cache_folder

LINK = os.path.join(ROOT, "port", "link.py")
# link.py's run takes a time limit: one without a limit gets one that it never reaches
NO_LIMIT_SECONDS = 10 * 365 * 24 * 3600
LINK_MOST = 3600            # seconds that the link may take before the run
# taken out of the run's environment, so that nothing it loads opens a window
DISPLAY_SETTINGS = ("DISPLAY", "WAYLAND_DISPLAY")
# The player's own executable, from which port/library's loader takes the physics library's start-up values
# (port/library/README.md, "Physics start-up"). run.py never opens the file, and no report or kept log names it or
# holds a value taken from it
XBE_SETTING, XBE_SHOWN = "HALO2_PORT_XBE", "(the player's executable)"
RAW_WORDS_RE = re.compile(r"^port link: (?:registers|stack) ")


def link_command(args, tag, script, port_root, use_frame_file, drive=None):
    """link.py's command. With drive, {"file", "script", "log", "held", "opts"}, the driver goes beside the run
    as its --sample-module."""
    cmd = [sys.executable, args.link, "--compiler", "clang", "--tag", tag, "--jobs", str(args.jobs), "--reuse",
           "--port-opt", args.port_opt, "--run", "%g" % args.seconds if args.seconds else str(NO_LIMIT_SECONDS),
           "--port-root", port_root, "--stack-words", "256"]
    if args.trace:
        cmd.append("--trace-files")
    if script:
        cmd += ["--pad-script", script]
    if use_frame_file:
        cmd += ["--frame"] + ([str(args.frames[0])] if args.exact_frame else [])
    for option, values in (("--define", args.define), ("--sample", [str(args.sample)] if args.sample else ()),
                           ("--watch", args.watch)):
        for value in values:
            cmd += [option, value]
    if drive:
        words = [drive["file"], "--script", drive["script"], "--log", drive["log"], "--held", drive["held"]]
        for option in drive["opts"]:
            words += ["--opt", option]
        cmd += ["--sample-module", " ".join(shlex.quote(w) for w in words)]
    return cmd + args.link_arg


def run_environment(args):
    """The run's environment: this one's, with the drives, the graphics choice and the player's executable taken from
    the run's options alone, and without the display settings unless args.keep_display. Every other HALO2_PORT_ setting
    of this environment goes through to the run. The settings of args.env come last and win."""
    env = {name: value for name, value in os.environ.items() if not name.startswith("HALO2_PORT_DRIVE_") and
           name not in (XBE_SETTING, "HALO2_PORT_GRAPHICS")
           and (args.keep_display or name not in DISPLAY_SETTINGS)}
    if args.xbe:
        env[XBE_SETTING] = args.xbe
    if args.data:
        env["HALO2_PORT_DRIVE_D"] = args.data
    folder = cache_folder(args)
    if folder:
        for letter in CACHE_DRIVES:
            env["HALO2_PORT_DRIVE_" + letter.upper()] = os.path.join(folder, letter)
        # (the game's start-up otherwise takes its copies off n:, as the console's does)
        env["HALO2_PORT_KEEP_COPIES"] = "1"
    if args.graphics == "vulkan":
        env["HALO2_PORT_GRAPHICS"] = "vulkan"
    env.update(e.partition("=")[::2] for e in args.env)
    return env


# ---- the run


class Stopped(Exception):
    """The harness was asked to stop (SIGTERM)."""


def stop_signal(signum, frame):
    raise Stopped()


def folder_time(path):
    """A folder's time of change, or None where it is not there: read once, for link.py makes the run's folder again
    while the harness looks."""
    try:
        return os.stat(path).st_mtime
    except OSError:
        return None


def stop_group(proc):
    """Stops link.py and everything it started, its own process group: a terminate, then a kill for
    whatever is left after 30 s."""
    try:
        os.killpg(proc.pid, signal.SIGTERM)
    except ProcessLookupError:
        return
    try:
        proc.wait(30)
    except subprocess.TimeoutExpired:
        pass
    try:
        os.killpg(proc.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    proc.wait()


def watch(cmd, env, log, seconds, run_folder, keeper):
    """Starts link.py and waits for its end, while the keeper copies frames: (link.py's status, or None where the
    harness was stopped from outside, the seconds since the game's start). The game has started when link.py has made
    its folder anew. A fault of the harness's own, or a stop from outside, stops the game's run too. link.py that was
    itself interrupted has a status and has written its files: that run has a report."""
    launched, started = time.time(), None
    limit = launched + seconds + LINK_MOST if seconds else None
    proc = subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                            start_new_session=True)
    previous = signal.signal(signal.SIGTERM, stop_signal)
    try:
        while proc.poll() is None:
            time.sleep(0.25)
            if started is None and (folder_time(run_folder) or 0.0) >= launched:
                started = time.time()
            if started is not None and keeper.wanted():
                keeper.poll(time.time() - started)
            if limit is not None and time.time() > limit:
                stop_group(proc)
        status = proc.returncode
    except (KeyboardInterrupt, Stopped):
        stop_group(proc)
        status = None
    except BaseException:
        stop_group(proc)
        raise
    finally:
        signal.signal(signal.SIGTERM, previous)
    return status, time.time() - (started or launched)


# ---- its logs


def hide_executable(path, xbe):
    """Rewrites a log in place: the executable's path becomes XBE_SHOWN, and each stretch of link.py's raw register and
    stack words, which can hold values taken from it, a line that counts them. How many lines went."""
    if not xbe or not os.path.exists(path):
        return 0
    with open(path, errors="surrogateescape") as f:        # (every other byte stays as it was)
        lines = f.read().split("\n")
    out, taken, stretch = [], 0, 0
    for line in lines + [None]:
        if line is not None and RAW_WORDS_RE.match(line):
            stretch += 1
            continue
        if stretch:
            out.append(
                "port play: %d lines of raw register and stack words taken out (the player's executable was named)" %
                stretch)
            taken, stretch = taken + stretch, 0
        if line is not None:
            out.append(line.replace(xbe, XBE_SHOWN))
    with open(path, "w", errors="surrogateescape") as f:
        f.write("\n".join(out))
    return taken
