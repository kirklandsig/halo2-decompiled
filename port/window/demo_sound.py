"""port/window/demo_sound.py: the sound of a run that demo.py starts: which of the host's outputs plays it, or none, and
how much of it waits there. What the tree's own sound says of itself is read from its source (port/sound/README.md,
"From the mixer to the sound card")."""

import pathlib
import re

from demo_library import SILENT_DRIVERS

ROOT = pathlib.Path(__file__).resolve().parents[2]
# the ways to the speakers (port/sound/output.c): the first that opens, two on Linux, one on Windows
SOUND_OUTPUTS = ("auto", "pulse", "alsa", "windows")
# the word for no sound. Unset would not do in a player's folder, whose start turns the sound on where nothing is set
SOUND_OFF = "off"
# milliseconds: the queue's least and most where the tree's own cannot be read, and the most that is asked for by itself
QUEUE_LIMITS = (10, 2000)
QUEUE_DEFAULT_MOST = 2000
# With a clock of its own (port/sound/mixer.c) the sound is made every 10 ms, however long the game's frames take, and
# this much outlasts what holds a busy PC up. Without it (the setting at 0, or an older tree) the game hands its sound
# over once a frame, and the queue has to outlast the longest frame
SOUND_CLOCK_SETTING = "HALO2_PORT_SOUND_TICK_MS"
QUEUE_DEFAULT_CLOCK = 1000
# where port/sound/host_output.c has the first name, its own default is measured for the whole game, and no queue is set
WHOLE_GAME_QUEUE_RE = re.compile(r"\bwhole_game_queue_ms\b")
WHOLE_GAME_DEFAULT_RE = re.compile(r"\bdefault_queue_ms\s*=\s*(\d+)")


def queue_limits(root):
    """the least and the most milliseconds the tree's sound takes for its
    queue (HALO2_PORT_SOUND_QUEUE_MS; port/sound/host_output.c clamps
    other values to them), or QUEUE_LIMITS when the file cannot be read"""
    try:
        text = (root / "port" / "sound" / "host_output.c").read_text(errors="replace")
    except OSError:
        return QUEUE_LIMITS
    least = re.search(r"\bleast_queue_ms\s*=\s*(\d+)", text)
    most = re.search(r"\bmost_queue_ms\s*=\s*(\d+)", text)
    if not least or not most or int(least.group(1)) > int(most.group(1)):
        return QUEUE_LIMITS
    return int(least.group(1)), int(most.group(1))


def output_default_queue(root):
    """the host output's own default queue where the tree's sound says it
    is measured for the whole game (WHOLE_GAME_QUEUE_RE in
    port/sound/host_output.c): its milliseconds (default_queue_ms), 0 when
    the name is there but the number cannot be read; None in a tree whose
    sound does not name it (demo.py then sets the queue itself)"""
    try:
        text = (root / "port" / "sound" / "host_output.c").read_text(errors="replace")
    except OSError:
        return None
    if not WHOLE_GAME_QUEUE_RE.search(text):
        return None
    number = WHOLE_GAME_DEFAULT_RE.search(text)
    return int(number.group(1)) if number else 0


def sound_clock(root, environment):
    """whether the tree's sound device renders on its own clock while a
    host output plays (port/sound/mixer.c reads SOUND_CLOCK_SETTING), and
    the environment does not turn it off (the setting at 0)"""
    try:
        text = (root / "port" / "sound" / "mixer.c").read_text(errors="replace")
    except OSError:
        return False
    return SOUND_CLOCK_SETTING in text and environment.get(SOUND_CLOCK_SETTING, "").strip() != "0"


def sound_asked(args, environment):
    """the sound's output for the run, or None for a silent one: --sound's;
    none with --no-sound, nor in a check that shows nothing; else the
    environment's own, but for a folder for another PC; else auto, since the
    console was never silent"""
    if args.sound or args.no_sound or args.driver in SILENT_DRIVERS:
        return args.sound
    wanted = "" if args.windows_folder is not None else environment.get("HALO2_PORT_SOUND_OUTPUT", "").strip()
    return None if wanted == SOUND_OFF else wanted or "auto"


def sound_settings(output, queue, environment, limits, clock=False, whole_game=None):
    """the sound's settings for the run, or an error's text: off (output
    None) sets nothing; else the output named and the queue (--sound-queue,
    else the environment's HALO2_PORT_SOUND_QUEUE_MS, else none where the
    tree's output has a default measured for the whole game (whole_game,
    output_default_queue's reading, not None), for every output and for
    the Windows image as for the Linux one, else the most the tree takes
    up to QUEUE_DEFAULT_CLOCK with the device's own clock, up to
    QUEUE_DEFAULT_MOST without it)"""
    if output is None:
        return {}
    if queue is None and not environment.get("HALO2_PORT_SOUND_QUEUE_MS") and whole_game is not None:
        return {"HALO2_PORT_SOUND_OUTPUT": output}
    if queue is None:
        queue = environment.get("HALO2_PORT_SOUND_QUEUE_MS") or \
            str(min(limits[1], QUEUE_DEFAULT_CLOCK if clock else QUEUE_DEFAULT_MOST))
    if not queue.isdigit() or not limits[0] <= int(queue) <= limits[1]:
        return "the sound's queue (--sound-queue, or HALO2_PORT_SOUND_QUEUE_MS) is a whole number of milliseconds " \
               "from %d to %d (this tree's sound, port/sound/host_output.c), not %s" % (limits[0], limits[1], queue)
    return {"HALO2_PORT_SOUND_OUTPUT": output, "HALO2_PORT_SOUND_QUEUE_MS": str(int(queue))}


def sound_said(args, sound):
    if not sound:
        return "off (%s)" % ("--no-sound" if args.no_sound else
                             "a run that shows nothing plays nothing; --sound turns it on" if args.driver in SILENT_DRIVERS
                             else "HALO2_PORT_SOUND_OUTPUT=%s" % SOUND_OFF)
    line = "on, through the host's %s output, with " % sound["HALO2_PORT_SOUND_OUTPUT"]
    if "HALO2_PORT_SOUND_QUEUE_MS" in sound:
        return line + "a queue of %s ms" % sound["HALO2_PORT_SOUND_QUEUE_MS"]
    whole_game = output_default_queue(ROOT)
    return line + "the output's own default queue (%s, measured for the whole game)" % (
        "%d ms" % whole_game if whole_game else "its number unread")
