"""Use port/winplay to build and run the Windows game under Wine, find its process and read its report.

Start with winplay_command for the command that runs a script. WindowsProgram is what the watch (watch.py) asks about
the running game. read_winplay_report reads what the run left."""
import argparse
import glob
import json
import os
import re
import shutil
import signal
import sys
import time

from runner import PLAYERS_GAME, PORT_OUT, ROOT, WINPLAY_OUT, WINPLAY_RUN, run_name
from runner.press_times import windows_counter
from runner.processes import descendants
from winplay import image
from winplay.faults import ErrorReader
from winplay.memory import Watcher
from winplay.paths import LINK, wine_path

# the Windows image's link tag. One image serves any number of copies: each run has a folder of its own under
# build/winplay.
WINDOWS_TAG = "menus-win"
WINDOWS_LIBRARY = "msvcrt"
# the two libraries of the films' decoder, as port/library/film_decoder_build.sh leaves them
FILM_DECODER = ("avcodec-*.dll", "avutil-*.dll")
# the start-up's line when the program is asked to end (port/runtime/docs/crashes.md)
INTERRUPT_TEXT = "port windows: Ctrl+C; the program ends through exit"
# how long the harness waits after the time limit before it steps in if the program still runs
GRACE_SECONDS = 60
# a look for the game's process reads every process's state: not each tick
FIND_EVERY = 0.2
CALLERS_SHOWN = 6
OWN_SECOND_RE = re.compile(r"^(?P<own>[\d.]+) s: ")
# A game on the network asks for an online account after the player chooses a profile.
# Scripts for a single copy expect no such question. Keep the game offline unless the script sets PORT_ONLINE_*.
NETWORK_SETTINGS, NETWORK_OFF = "PORT_ONLINE_", "PORT_ONLINE_ADDRESS=off"


def build_windows_image(port_out=None, again=False):
    """Build the Windows image unless one already has the requested settings.
    Set AGAIN to rebuild after source changes. Return None on success or the reason the build failed."""
    args = argparse.Namespace(port_opt=image.DEFAULT_PORT_OPT, define=[], link_arg=list(PLAYERS_GAME),
                              link=LINK, jobs=12, port_out=port_out or PORT_OUT)
    if not again and image.image_ready(args, WINDOWS_TAG, WINDOWS_LIBRARY)[0]:
        return None
    os.makedirs(WINPLAY_OUT, exist_ok=True)
    log = os.path.join(WINPLAY_OUT, "%s-link.out" % WINDOWS_TAG)
    status = image.build_image(args, WINDOWS_TAG, log)
    if status or not image.image_ready(args, WINDOWS_TAG, WINDOWS_LIBRARY)[0]:
        return "port/link.py made no Windows image for the tag %s (exit %s; %s)" % (
            WINDOWS_TAG, status, image.link_refusal(log) or os.path.relpath(log, ROOT))
    return None


def lay_film_decoder(folder, port_out=None):
    """Copy the films' decoder from FOLDER to the program's own folder, where the program looks first (then in the Windows
    system folder). Each link removes the decoder files, so this runs once per pass before the scripts.
    A file that is there already stays.
    Return None on success, or what is wrong with FOLDER, which must have one file for each pattern of FILM_DECODER."""
    beside = os.path.dirname(image.image_files(port_out or PORT_OUT, WINDOWS_TAG, WINDOWS_LIBRARY)[0])
    for pattern in FILM_DECODER:
        found = glob.glob(os.path.join(folder, pattern))
        if len(found) != 1:
            return "--film-decoder: %s named %s in %s" % ("more than one file" if found else "no file", pattern, folder)
        target = os.path.join(beside, os.path.basename(found[0]))
        if not os.path.exists(target):
            part = "%s.%d" % (target, os.getpid())      # (several runners can do this at once)
            shutil.copy(found[0], part)
            os.replace(part, target)
    return None


def winplay_command(play, path, name, settings, env, cache=None, data=None, look=False, out=None, port_out=None,
                    harness=WINPLAY_RUN):
    """Return the command to run script PATH with port/winplay/run.py, or with HARNESS in its place.
    PLAY is port/play's run.py as a module. SETTINGS supplies seconds, tag, every (the seconds between two kept
    pictures) and optional loopback port bases. ENV lists NAME=value settings.
    CACHE names the folder of a cache kept between runs. DATA is the folder with the player's maps folder. LOOK asks
    for a PNG copy of each kept picture. OUT and PORT_OUT replace the folders of the runs and of the builds."""
    cmd = [sys.executable, harness, "--script", path, "--script-delay", "0", "--name", run_name(name),
           "--tag", settings["tag"], "--library", WINDOWS_LIBRARY, "--seconds", "%g" % settings["seconds"],
           "--grace", "%d" % GRACE_SECONDS, "--every", str(settings["every"])]
    cmd += ["--link-arg=" + word for word in PLAYERS_GAME]
    if settings.get("bases"):
        env = play.loopback_env(settings["bases"]) + env
    elif not any(e.startswith(NETWORK_SETTINGS) for e in env):
        env = [NETWORK_OFF] + env
    if cache:
        env = (["HALO2_PORT_DRIVE_%s=%s" % (letter.upper(), wine_path(os.path.join(cache, letter)))
                for letter in play.CACHE_DRIVES] +
               ["HALO2_PORT_KEEP_COPIES=1"] + env)  # Otherwise startup clears the cached menu map.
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
    """Lock a cache for one Windows run and create its drive folders using port/play.
    MODE selects whether to reset, freeze or keep the preferences. close() releases the lock."""

    def __init__(self, play, folder, mode):
        self.play = play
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
        self.play.release_lock(self.lock)
        self.lock = None


class WindowsProgram:
    """Find the game among the harness's processes and translate map addresses to addresses in the running game.
    The watch counts time from the first sight of the startup message announcing the call to main."""

    def __init__(self, tag, name, out=None, port_out=None):
        self.image, self.map_file, _ = image.image_files(port_out or PORT_OUT, tag, WINDOWS_LIBRARY)
        self.run_dir = os.path.join(out or WINPLAY_OUT, run_name(name))
        self.frame_file = os.path.join(self.run_dir, "live", "frame.bmp")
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

    def runtime_address(self, linked):
        """Translate a link address using the base where Wine loaded the image."""
        return self.watcher.base + (linked - image.IMAGE_BASE)

    def address(self, name):
        """A global's address in the running program, or None."""
        if self.rows is None:
            self.rows = image.read_map(self.map_file)[0]
        at = image.symbol_address(self.rows, name)
        return None if at is None else self.runtime_address(at)

    def counter(self, folder):
        """Return the frame counter's runtime address and struct format, or None if the map gives no counter."""
        got = windows_counter(self.map_file, folder)
        return got and (self.runtime_address(got[0]), got[1])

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
        """Asks the game to stop without telling the other players, as {program stops} asks.
        The same interrupt as end() lets the game close its sockets on exit. The runner leaves Wine alone."""
        self.end(game)

    def close(self):
        if self.watcher is not None:
            self.watcher.close()


def read_winplay_report(run_dir):
    """Return the Windows report in the form the menu tables expect from port/play.
    Use a timed step to convert the runtime's timestamps to run seconds when possible.
    Translate the reason the game stopped."""
    with open(os.path.join(run_dir, "report.json")) as f:
        report = json.load(f)
    summary = report.setdefault("summary", {})
    # Winplay estimates the clock offset locally for each numbered step. Use the closest one for a level notice.
    pad = summary.get("gamepad") or []
    times = [(p["script second"], p["run second"]) for p in pad
             if p.get("script second") is not None and p.get("run second") is not None]
    for p in pad:
        m = OWN_SECOND_RE.match(p.get("what", "")) if "line" not in p else None
        if m and times:
            own = float(m.group("own"))
            script, run = min(times, key=lambda pair: abs(pair[0] - own))
            p["what"] += " (at %.3f s of the run)" % (own + (run - script))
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
    """Describe why the Windows game stopped.
    A Windows crash lists possible callers on the stack. Even an unnamed caller counts here.
    For a missing function, show a null caller as '?' and an absent group as 'None'.
    run_report.stop_words handles Linux signals and uses an empty string for an absent group."""
    kind = stop.get("kind")
    if kind == "crash":
        chain = [w.get("text", "") for w in stop.get("stack") or []][:CALLERS_SHOWN]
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
