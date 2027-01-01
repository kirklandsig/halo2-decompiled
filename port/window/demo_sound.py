"""port/window/demo_sound.py: choose the sound output and queue length for a demo.py run.
Read the queue limits and clock support from the sound source in the tree being run
(port/sound/docs/output.md, "From the mixer to the sound card")."""

import pathlib
import re

from demo_library import SILENT_DRIVERS

ROOT = pathlib.Path(__file__).resolve().parents[2]
# the ways to the speakers (port/sound/output.c): auto takes the first that opens, pulse and alsa are for Linux, windows
# is for the Windows program
SOUND_OUTPUTS = ("auto", "pulse", "alsa", "windows")
# the word for no sound. Unset would not do in a player's folder, whose start turns the sound on where nothing is set
SOUND_OFF = "off"
# Fallback queue limits in milliseconds and the cap on demo.py's default without a mixer clock.
QUEUE_LIMITS = (10, 2000)
QUEUE_DEFAULT_MOST = 2000
# The mixer clock runs independently of game frames (10 ms by default).
# Without it the queue must cover the longest frame, so demo.py uses a larger cap.
SOUND_CLOCK_SETTING = "HALO2_PORT_SOUND_TICK_MS"
QUEUE_DEFAULT_CLOCK = 1000
# port/sound/host_output.c has the name whole_game_queue_ms if its own default queue is measured for the whole game.
# demo.py then leaves an unspecified queue at that default.
# Read default_queue_ms separately to display that default.
WHOLE_GAME_QUEUE_RE = re.compile(r"\bwhole_game_queue_ms\b")
WHOLE_GAME_DEFAULT_RE = re.compile(r"\bdefault_queue_ms\s*=\s*(\d+)")


def read_host_output(root):
    """Read the tree's sound output source or return None if it cannot be read."""
    try:
        return (root / "port" / "sound" / "host_output.c").read_text(errors="replace")
    except OSError:
        return None


def queue_limits(root):
    """Return the minimum and maximum sound queue lengths in milliseconds.
    port/sound/host_output.c limits HALO2_PORT_SOUND_QUEUE_MS to this range.
    Return QUEUE_LIMITS if the file is unreadable, either limit is missing,
    or the minimum exceeds the maximum."""
    text = read_host_output(root)
    if text is None:
        return QUEUE_LIMITS
    least = re.search(r"\bleast_queue_ms\s*=\s*(\d+)", text)
    most = re.search(r"\bmost_queue_ms\s*=\s*(\d+)", text)
    if not least or not most or int(least.group(1)) > int(most.group(1)):
        return QUEUE_LIMITS
    return int(least.group(1)), int(most.group(1))


def output_default_queue(root):
    """Return the host output's own default queue in milliseconds if its source has the
    marker whole_game_queue_ms: that default is measured for the whole game.
    Return 0 if the marker is present but the number is unknown. Return
    None if the marker or source is missing and demo.py must choose."""
    text = read_host_output(root)
    if text is None or not WHOLE_GAME_QUEUE_RE.search(text):
        return None
    number = WHOLE_GAME_DEFAULT_RE.search(text)
    return int(number.group(1)) if number else 0


def sound_clock(root, environment):
    """Return True if demo.py expects the mixer to run on its own clock
    while a host output plays. Look for SOUND_CLOCK_SETTING in
    port/sound/mixer.c. Treat the clock as off if the environment value
    is exactly "0" after removing surrounding spaces.
    Return False if the source cannot be read."""
    try:
        text = (root / "port" / "sound" / "mixer.c").read_text(errors="replace")
    except OSError:
        return False
    return SOUND_CLOCK_SETTING in text and environment.get(SOUND_CLOCK_SETTING, "").strip() != "0"


def sound_asked(args, environment):
    """Return the requested output or None for silence.
    An explicit --sound takes priority. Otherwise --no-sound, --driver dummy
    and --driver offscreen silence the run. Use the environment's output
    ("off" for silence) or "auto", ignoring the local environment when
    preparing a Windows folder."""
    if args.sound or args.no_sound or args.driver in SILENT_DRIVERS:
        return args.sound
    wanted = "" if args.windows_folder is not None else environment.get("HALO2_PORT_SOUND_OUTPUT", "").strip()
    return None if wanted == SOUND_OFF else wanted or "auto"


def sound_settings(output, queue, environment, limits, clock=False, whole_game=None):
    """Return a settings dict, an empty dict for silence, or an error string.
    Use the explicit queue first, then HALO2_PORT_SOUND_QUEUE_MS.
    If neither is set, leave the queue unset when whole_game is available
    (including 0). Otherwise use the upper limit capped at QUEUE_DEFAULT_CLOCK
    with a mixer clock or QUEUE_DEFAULT_MOST without one."""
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
    """Describe the settings dict from sound_settings for the dry run.
    An empty dict means silence. An omitted queue uses the host's default."""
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
