"""The port's Windows program under Wine: its image, its command, its process and its report, by port/winplay's own
functions."""
import argparse
import json
import os
import re
import signal
import sys
import time

from runner import PORT_OUT, ROOT, WINPLAY_OUT, WINPLAY_RUN
from runner.press_times import windows_counter
from runner.processes import descendants
from winplay import image
from winplay.faults import ErrorReader
from winplay.memory import Watcher
from winplay.paths import LINK, wine_path

# the link tags of the Windows images: one for the paths that play alone, off the network (NETWORK_OFF below), one for
# those whose copies meet on it (port/play's --online-loopback). One image serves any number of copies: each run has a
# folder of its own under build/winplay.
WINDOWS_TAG, WINDOWS_TAG_NATIVE = "menus-win", "menus-win-native"
WINDOWS_LIBRARY = "msvcrt"
# the start-up's line when the program is asked to end (port/runtime/README.md, "Ctrl+C and the console's other events")
INTERRUPT_TEXT = "port windows: Ctrl+C; the program ends through exit"
# how long the harness waits after the time limit before it steps in: the runner ends every run long before
GRACE_SECONDS = 60
# a look for the game's process reads every process's state: not each tick
FIND_EVERY = 0.2
OWN_SECOND_RE = re.compile(r"^(?P<own>[\d.]+) s: ")
# port/link.py's option for an image on the native network
NATIVE = "--online-native"
# a run on its own is kept off the network, as port/link.py keeps a Linux run with no window: on it, the game asks for
# an online account after a profile is chosen, which no path without other copies expects. A path that gives a setting
# of the network's itself is left as it asks.
NETWORK_SETTINGS, NETWORK_OFF = "PORT_ONLINE_", "PORT_ONLINE_ADDRESS=off"


def build_windows_image(native, port_out=None, again=False):
    """Links the image a run needs (NATIVE: on the native network), by port/winplay's own functions, so that its runs
    find it built with their settings; an image that is there is linked again only with AGAIN (the game's or the port's
    files changed). Returns None or why there is none."""
    args = argparse.Namespace(port_opt=image.DEFAULT_PORT_OPT, stand_in=[], define=[], link_arg=[NATIVE] if native
                              else [], link=LINK, jobs=12, port_out=port_out or PORT_OUT)
    tag = WINDOWS_TAG_NATIVE if native else WINDOWS_TAG
    if not again and image.image_ready(args, tag, WINDOWS_LIBRARY)[0]:
        return None
    os.makedirs(WINPLAY_OUT, exist_ok=True)
    log = os.path.join(WINPLAY_OUT, "%s-link.out" % tag)
    status = image.build_image(args, tag, log)
    if status or not image.image_ready(args, tag, WINDOWS_LIBRARY)[0]:
        return "port/link.py made no Windows image for the tag %s (exit %s; %s)" % (
            tag, status, image.link_refusal(log) or os.path.relpath(log, ROOT))
    return None


def winplay_command(play, path, name, settings, env, cache=None, data=None, look=False, out=None, port_out=None,
                    harness=WINPLAY_RUN):
    """port/winplay/run.py's command for a path's followed script. SETTINGS are the runner's own (seconds, tag, every,
    bases), ENV the settings for the run beside those, CACHE a kept cache's folder."""
    cmd = [sys.executable, harness, "--script", path, "--script-delay", "0", "--name", "menus-" + name,
           "--tag", settings["tag"], "--library", WINDOWS_LIBRARY, "--seconds", "%g" % settings["seconds"],
           "--grace", "%d" % GRACE_SECONDS, "--every", str(settings["every"])]
    if settings.get("bases"):
        cmd += ["--link-arg=" + NATIVE]
        env = play.loopback_env(settings["bases"]) + env
    elif not any(e.startswith(NETWORK_SETTINGS) for e in env):
        env = [NETWORK_OFF] + env
    if cache:
        env = (["HALO2_PORT_DRIVE_%s=%s" % (letter.upper(), wine_path(os.path.join(cache, letter)))
                for letter in play.CACHE_DRIVES] +
               ["HALO2_PORT_KEEP_COPIES=1"] + env)  # (a start takes the menu's away without it)
    cmd += ["--env=%s" % e for e in env]
    if look:
        cmd.append("--png")
    if data:
        cmd += ["--data", data]
    if out:
        cmd += ["--out", out]
    if port_out:
        cmd += ["--port-out", port_out]
    return cmd


class HeldCache:
    """A kept cache held for one run, as port/play holds it: its lock taken, its drives' folders there, its preferences
    put as MODE says. port/play's own functions do each; port/winplay has no such option."""

    def __init__(self, play, folder, mode):
        self.play, self.folder, self.lock = play, folder, None
        self.lock = play.cache_lock(folder)
        for letter in play.CACHE_DRIVES:
            os.makedirs(os.path.join(folder, letter), exist_ok=True)
        if mode == "frozen":
            self.did = "frozen (%s, %d bytes)" % play.freeze_preferences(folder)
        elif mode == "reset":
            self.did = "reset (%d deleted)" % play.forget_preferences(folder)
        else:
            self.did = "kept"

    def close(self):
        self.play.cache_unlock(self.lock)
        self.lock = None


class WindowsProgram:
    """The game of one Windows run, as the watch reads it: found among the run's own processes, its memory at the
    addresses the image's map gives, its seconds from the start-up's line that it calls main (the second the harness's
    report counts from)."""

    def __init__(self, tag, name, out=None, port_out=None):
        self.image, self.map_file, _ = image.image_files(port_out or PORT_OUT, tag, WINDOWS_LIBRARY)
        self.run_dir = os.path.join(out or WINPLAY_OUT, "menus-" + name)
        self.frame_file = os.path.join(self.run_dir, "live", "frame.bmp")
        self.saves_root = os.path.join(self.run_dir, "root")
        self.since = time.time()
        self.reader = self.watcher = self.rows = None
        self.looked = 0.0

    def sessions(self, pid):
        """The sessions started below PID (the harness puts each program it starts in one of its own)."""
        own, got = os.getsid(pid), []
        for p in descendants(pid):
            try:
                s = os.getsid(p)
            except OSError:
                continue
            if s != own and s not in got:
                got.append(s)
        return got

    def find(self, pid):
        """The game's process once the start-up has called main, or None."""
        now = time.time()
        if now - self.looked < FIND_EVERY:
            return None
        self.looked = now
        errors = os.path.join(self.run_dir, "stderr.txt")
        try:
            if os.stat(errors).st_mtime < self.since:
                return None     # an earlier run's
        except OSError:
            return None
        if self.reader is None:
            self.reader = ErrorReader(errors)
        self.reader.poll()
        if self.reader.started is None:
            return None
        if self.watcher is None:
            self.watcher = Watcher(self.image, self.map_file, [])
        for session in self.sessions(pid):
            if self.watcher.find(session):
                return self.watcher.pid
        return None

    def address(self, name):
        """A global's address in the running program, or None."""
        if self.rows is None:
            self.rows = image.read_map(self.map_file)[0]
        at = image.symbol_address(self.rows, name)
        return None if at is None else at + self.watcher.base - image.IMAGE_BASE

    def counter(self, folder):
        """The place of the graphics device's count of frames (press_times.py)."""
        got = windows_counter(self.map_file, folder)
        return got and (got[0] + self.watcher.base - image.IMAGE_BASE, got[1])

    def started(self, game):
        return self.reader.started

    def end(self, game):
        """Asks the program to end: the interrupt, which its own handler takes and ends it through exit. Nothing of
        Wine's is stopped."""
        try:
            os.kill(game, signal.SIGINT)
        except OSError:
            pass

    def stop(self, game):
        """For a program that is to stop without a word: the same interrupt. The game says nothing to the others then
        either (its exit closes the sockets), and no Wine process is killed."""
        self.end(game)

    def close(self):
        if self.watcher is not None:
            self.watcher.close()


def read_winplay_report(run_dir):
    """port/winplay's report as the tables read port/play's: the runtime's level lines with their second in the words
    port/play adds, and a run its own handler ended named as interrupted."""
    with open(os.path.join(run_dir, "report.json")) as f:
        report = json.load(f)
    summary = report.setdefault("summary", {})
    for p in summary.get("gamepad") or []:
        m = OWN_SECOND_RE.match(p.get("what", "")) if "line" not in p else None
        if m:
            p["what"] += " (at %s s of the run)" % m.group("own")
    stop = summary.setdefault("stop", {})
    if was_said(run_dir, INTERRUPT_TEXT):
        stop["ended"] = {"kind": "interrupt"}
    elif stop.get("kind") == "time limit":
        stop["time limit"] = True
    else:
        stop["text"] = stop_text(stop)
    return report


def was_said(run_dir, text):
    """Whether the run's standard error holds TEXT."""
    try:
        with open(os.path.join(run_dir, "stderr.txt"), errors="replace") as f:
            return text in f.read()
    except OSError:
        return False


def stop_text(stop):
    """A Windows run's stop in words (run_report.py's are for a Linux run's record)."""
    kind = stop.get("kind")
    if kind == "crash":
        chain = [w.get("text", "") for w in stop.get("stack") or []][:6]
        return "%s at %s%s%s" % (stop.get("what", "a crash"), (stop.get("at") or {}).get("text", "?"),
                                 " (%s)" % stop["access"] if stop.get("access") else "",
                                 " (chain: %s)" % " <- ".join(chain) if chain else "")
    if kind == "missing":
        return "a missing function, %s (%s), called from %s" % (
            stop.get("missing"), stop.get("group"), (stop.get("called from") or {}).get("text", "?"))
    if kind == "stopped by the harness":
        return "stopped by port/winplay: %s" % stop.get("why")
    return "the program ended by itself with status %s%s" % (
        stop.get("status"), " (signal %s)" % stop["by signal"] if stop.get("by signal") else "")
