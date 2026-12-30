"""Starts and ends a kept program of the game, and makes the settings it runs with, the same way for every tool.
A kept program is one that was built before and is run again without a build."""
import importlib.util
import os
import signal
import subprocess
import sys

from measure import builds
from measure.folders import PLAY

INTERVAL_US = 2000              # microseconds of processor time a sample
END_SECONDS = 20                # that a run has to end after it was asked to
DISPLAYS = ("DISPLAY", "WAYLAND_DISPLAY")


def play_harness():
    """port/play/run.py as a module, for its gamepad scripts."""
    spec = importlib.util.spec_from_file_location("port_play_run", PLAY)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def script_path(name):
    """The gamepad script of that name in port/play, or a path; None for none."""
    return play_harness().find_script(name) if name else None


def settings(words):
    """{name: value} of the NAME=VALUE words of --env."""
    return dict(word.partition("=")[::2] for word in words)


def environment(root, script=None, data=None, xbe=None, graphics="software", own=(), spelled=os.path.abspath, base=None):
    """A run's environment: the caller's (or BASE) with none of its settings of the port and no display, so that no
    window can open; ROOT for the game's writable drives, the gamepad SCRIPT, the game's DATA folder and the player's
    executable XBE; the drawing GRAPHICS ("software", "vulkan" or "quiet"); then OWN, the caller's NAME=VALUE words.
    "quiet" sets the Vulkan path alone. The caller must add the card: with quiet_card, or for a Windows program with
    builds.build_quiet_card_windows. SPELLED writes a path as the program names it."""
    env = {name: value for name, value in (os.environ if base is None else base).items()
           if not name.startswith("HALO2_PORT_") and name not in DISPLAYS}
    env.update({"HALO2_PORT_ROOT": spelled(root), "HALO2_PORT_GAMEPADS": "0"})
    for name, path in (("HALO2_PORT_GAMEPAD_SCRIPT", script), ("HALO2_PORT_DRIVE_D", data), ("HALO2_PORT_XBE", xbe)):
        if path:
            env[name] = spelled(path)
    if graphics != "software":
        env["HALO2_PORT_GRAPHICS"] = "vulkan"
    env.update(settings(own))
    return env


def quiet_card(folder, env):
    """Build the quiet card in FOLDER (host/quiet_card.c, a Vulkan device that takes every call and draws nothing).
    Return the LD_LIBRARY_PATH setting that puts it before the library path of the run's environment ENV."""
    return {"LD_LIBRARY_PATH": os.pathsep.join(
        filter(None, [builds.build_quiet_card(folder), env.get("LD_LIBRARY_PATH")]))}


def sampler(preload, samples, interval_us=INTERVAL_US):
    """The settings that load the sampler (host/sampler.c) into a run and have it write the file SAMPLES.
    PRELOAD: the LD_PRELOAD that builds.build_sampler returns."""
    return {"LD_PRELOAD": preload, "HALO2_SPEED_SAMPLES": samples, "HALO2_SPEED_INTERVAL_US": "%d" % interval_us}


def start(program, folder, env, log, processors=None, before=()):
    """Start PROGRAM in the "run" folder inside a run's FOLDER, which must exist, and return its process.
    The program gets a process group of its own, prints to the open file LOG and is held to PROCESSORS when they are
    given. BEFORE: the words of what starts it, such as Wine.
    From here on SIGTERM, as from a time limit around the tool, makes the tool exit with status 1 through its own
    clean-up, so that it ends its run too."""
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))
    return subprocess.Popen(list(before) + [os.path.abspath(program)], cwd=os.path.join(folder, "run"), env=env, stdout=log,
                            stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True,
                            preexec_fn=(lambda: os.sched_setaffinity(0, processors)) if processors else None)


def end(process):
    """End a run: ask its process group to end, then kill the group if the program is still there after END_SECONDS.
    A stopped run is continued, so that it can take the signal. Do nothing if the program has ended already."""
    for ask in (signal.SIGTERM, signal.SIGKILL):
        if process.poll() is not None:
            return
        try:
            os.killpg(process.pid, ask)
            os.killpg(process.pid, signal.SIGCONT)
            process.wait(END_SECONDS)
        except (ProcessLookupError, subprocess.TimeoutExpired):
            pass
