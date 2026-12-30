#!/usr/bin/env python3
"""port/checks/menus_runner.py: port/menus/run.py for one group of menu paths, with checkers in the game's build and a folder
for their reports. menus.py names it to port/menus/suite.py, which calls it in the place of port/menus/run.py. The words
on its command line are that file's own, and the first of them is the group's first path.

On Linux the game has both checkers, on Windows the one that undefined.c is for, and on either the race detector instead where
menus.py was asked for it. The Windows program is laid where port/menus looks for its own; the suite asks for it by --relink
before the first path. port/winplay hands no setting of the environment on to its program. So with the race detector
port/menus calls this file once more, in the place of port/winplay/run.py, to add the numbers of drawing threads."""

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
CHECKS = Path(__file__).resolve().parent
if str(CHECKS) not in sys.path:
    sys.path.append(str(CHECKS))
import run as checks  # noqa: E402

RUNNER = checks.ROOT / "port" / "menus" / "run.py"
WINPLAY = checks.ROOT / "port" / "winplay" / "run.py"
FOLDER = checks.OUT / "menus"           # the reports of a group: in the folder with its first path's name
THREADS = checks.OUT / "menus-threads"  # the same from a game with the race detector
THREADS_SETTING = "PORT_CHECKS_MENUS_THREADS"   # menus.py sets it to ask for the race detector: the suite has no option for that
WINDOWS = checks.OUT / "menus-windows"  # those of a path: in what its program wrote to the standard error
WINDOWS_THREADS = checks.OUT / "menus-threads-windows"

sys.path.append(str(RUNNER.parent))
from runner import PLAYERS_GAME, windows_program as menus_windows  # noqa: E402
from winplay import image  # noqa: E402


def drawing_threads():
    """How many threads draw in a game with the race detector (run.py's drawing_threads), each setting as NAME=value."""
    return ["%s=%s" % setting for setting in checks.drawing_threads().items()]


def build_windows(folder, threads):
    """Links the checked Windows program and lays it out for port/menus in the folder of its reports; the exit status."""
    options, env = checks.windows_link(threads)
    tag = "checks-" + folder.name
    status = subprocess.run([sys.executable, str(checks.LINK), *image.AS_PLAYERS_GET_IT, "--tag", tag, "--jobs", "6",
                             "--port-opt", image.DEFAULT_PORT_OPT, *options, "--windows"], cwd=checks.ROOT, env=env).returncode
    if status:
        return status
    lay_windows(folder, image.image_files(str(checks.ROOT / "build" / "port"), tag, menus_windows.WINDOWS_LIBRARY))
    return 0


def windows_files(folder):
    """(the image, its map, the note of its settings): where port/menus looks for them when its --port-out is the folder
    "programs" in this one."""
    return image.image_files(str(folder / "programs"), menus_windows.WINDOWS_TAG, menus_windows.WINDOWS_LIBRARY)


def lay_windows(folder, made):
    """Copies a linked image and its map to where port/menus looks for its Windows image, and writes the note of settings
    beside them. The note names the settings of port/menus' own image and not those this one was made with, so that
    port/menus takes this image and does not link its own."""
    laid = windows_files(folder)
    Path(laid[0]).parent.mkdir(parents=True, exist_ok=True)
    for source, target in zip(made[:2], laid):
        shutil.copy(source, target)
    asked = argparse.Namespace(port_opt=image.DEFAULT_PORT_OPT, define=[], link_arg=list(PLAYERS_GAME))
    Path(laid[2]).write_text(json.dumps(image.build_settings(asked)))


def linux_words(group):
    """port/menus/run.py's options for a group on a game with both checkers, or with the race detector. Also makes the folder
    for the group's reports, and puts the compiler driver's setting into this process's environment, which the runner keeps."""
    threads = THREADS_SETTING in os.environ
    found = checks.settings(threads=True) if threads else checks.settings(address=True, undefined=checks.UNDEFINED_DEFAULT)
    folder = (THREADS if threads else FOLDER) / group
    folder.mkdir(parents=True, exist_ok=True)
    os.environ[checks.OVERRIDE_SETTING] = found["override"]
    # (a Vulkan driver that draws on the processor needs a second a frame with the checkers, and the addresses they need)
    more = ["--graphics", "software"] + ["--link-arg=" + word for word in found["link_args"]]
    more += ["--env=" + setting for setting in checks.run_settings(found, folder) + (drawing_threads() if threads else [])]
    return ["--play-arg=" + word for word in more]


def main():
    words, threads, program = sys.argv[1:], THREADS_SETTING in os.environ, RUNNER
    folder = WINDOWS_THREADS if threads else WINDOWS
    if words[0] == "--script":      # (port/menus asks for one game, as of port/winplay; the suite names a path first)
        program, words = WINPLAY, ["--env=" + setting for setting in drawing_threads()] + words
    elif "--windows" not in words:
        words += linux_words(words[0])
    elif "--relink" in words:
        return build_windows(folder, threads)
    else:
        words += ["--port-out", str(folder / "programs"), "--winplay-out", str(folder)]
        words += ["--winplay", str(Path(__file__).resolve())] if threads else []
    # (this process becomes the other program, so that the suite's signals reach it)
    os.execv(sys.executable, [sys.executable, str(program)] + words)


if __name__ == "__main__":
    sys.exit(main())
