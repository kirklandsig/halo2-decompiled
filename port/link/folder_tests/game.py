"""The game itself on PCs that each lack a library, and from the menu of another system."""

import os
import re
import shutil
import signal
import subprocess
import time
from pathlib import Path

from .common import made, maker
from .pc import LACKING, LIBRARY_FOLDER, PC
from .other import PLATFORMS, OtherPC, other_system

# what it is without: what it ends with (None: it plays on until it is ended), and the line it says on it
LACKS = {
    "nothing": (None, r"^graphics: Vulkan backend on"),
    "every 32-bit library": (127, r"This system has no 32-bit programs' C library"),
    "the C library's mathematics": (127, r"libm\.so\.6"),
    "the window library": (4, r"^port runtime: the game's window could not be opened.*libSDL2-2\.0\.so\.0"),
    "the window library's own needs": (4, r"^port runtime: the game's window could not be opened.*libX11\.so\.6"),
    "the graphics loader": (None, r"^graphics: Vulkan backend off"),
    "every graphics driver": (None, r"^graphics: Vulkan backend off"),
    # (silence where the card's library plays through the desktop's sound server, and its 32-bit part for that is not here)
    "the desktop's sound library": (None, r"^sound: auto output: (alsa|silence)"),
    "both sound libraries": (None, r"^sound: auto output: silence"),
    "the music's decoder": (None, r"music is silent"),
}
# where the window library is itself linked with a sound library (Debian, Ubuntu), a PC without that one has no window either
NO_SOUND_NO_WINDOW = (4, r"^port runtime: the game's window could not be opened.*lib(asound|pulse)\.so")
SOUND_LINKED = {"the desktop's sound library": "libpulse.so.0", "both sound libraries": "libasound.so.2"}
OTHERS = {"another system, " + desktop: desktop for desktop in PLATFORMS}
GAME_SECONDS = 45
FAULT = r"^.*(?:the game crashed|\(signal \d+\)|Segmentation fault|core dumped).*$"


def one_game(check, what, folder, data, xbe, seconds):
    status, line = LACKS.get(what, LACKS["nothing"])
    env, began = {"HALO2_PORT_WINDOW_DRIVER": "dummy", "LP_NUM_THREADS": "2"}, time.time()
    if what in OTHERS:
        # the copy is asked for, and the program keeps its log itself
        pc = OtherPC(OTHERS[what], what, folder, data, xbe)
        pc.run("sh", pc.FOLDER + "/play.sh", "--menu")
        p = pc.click(seconds, **env)
        ended, good = p.stdout.strip(), "status 0, it ended" in p.stdout and pc.text("asked").count("--file-selection") == 1
        text = pc.text(".local/share/halo2-port/log.txt")
    else:
        if SOUND_LINKED.get(what) in maker.linux_needs(Path(LIBRARY_FOLDER, "libSDL2-2.0.so.0").read_bytes())[0]:
            status, line = NO_SOUND_NO_WINDOW
        pc = PC(what, LACKING[what][0], folder, None, data, xbe)
        with open(pc.base / "said.txt", "wb") as said:
            game = subprocess.Popen(pc.command("timeout", "-s", "INT", str(seconds), "sh", pc.FOLDER + "/play.sh", pc.COPY, **env),
                                    stdin=subprocess.DEVNULL, stdout=said, stderr=subprocess.STDOUT)
            try:
                ended = game.wait(seconds + 60)
            except subprocess.TimeoutExpired:
                game.send_signal(signal.SIGKILL)
                ended = "none: it did not end at the interrupt"
        text = (pc.base / "said.txt").read_text(errors="replace")
        # A game expected to keep playing runs until timeout interrupts it and returns 124.
        good = ended == (124 if status is None else status)
    fault = re.search(FAULT, text, re.M)
    frames = re.findall(r"^port window: (\d+) frames shown", text, re.M)
    name = "the game, %s%s: %s (%.0f s, %s)" % ("" if what in OTHERS else "without ", what, "it plays on" if status is None else
                                                  "it ends with status %d" % status, time.time() - began, "%s frames" % frames[-1] if frames else "no count of frames")
    print("     " + name, flush=True)
    check(name, good and not fault and re.search(line, text, re.M), ended, fault.group(0) if fault else "no fault", text[-3000:])
    shutil.rmtree(pc.base / "own", ignore_errors=True)           # its cache and its saves: hundreds of megabytes


def check_game(check, program, data, xbe, only, seconds):
    # Each process gets its own game folder. Parallel runs need disjoint --only lists because PCs share case names.
    folder = made("folder-%d" % os.getpid(), Path(program).read_bytes())
    names = only or list(LACKS) + [name for name, desktop in OTHERS.items() if other_system(desktop)]
    for what in names:
        one_game(check, what, folder, data, xbe, seconds)
    shutil.rmtree(folder)
    maker.archive_name(folder, "linux").unlink()
    return "%d runs" % len(names)
