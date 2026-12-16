#!/usr/bin/env python3
"""port/window/demo.py: one command that builds the whole game with the
port's link (port/link.py) and runs it in the port's window: the window at
the largest whole scale that fits the display, the keyboard and mouse
plugged in as a gamepad with the default map, the sound off unless --sound
asks for it. For a person at a real display. Run from the
worktree root, with Python 3 and clang, and your own copy of the game's
data files:

    python3 port/window/demo.py --data /path/to/copy

--data names the folder that holds the game's own `maps` folder (the run's
d: drive, HALO2_PORT_DRIVE_D; the variable itself works too). Closing the
window, or Ctrl+C in the terminal, ends the run. The window can be resized
by its edges and switched to full screen with F11 or Alt+Enter
(--fullscreen starts it so); the picture keeps its shape with black bars.
The first start compiles the game (some minutes); later starts reuse the
objects.

The ways out. The link runs in a session of its own, so the terminal's
Ctrl+C reaches this script alone: it hands the interrupt to the running
game (which ends as it does when the window is closed), and the link then
writes its report and deletes the run's fresh folder as after any run.
While the game is still being built, or at a second Ctrl+C, the link
itself is stopped. A hang-up or termination signal is treated the same.

What it sets for the run, and nothing else of the port's switches:

    HALO2_PORT_WINDOW=1, HALO2_PORT_WINDOW_SCALE=auto (the largest whole
        scale whose window fits the display's free room; --scale N for
        another),
        HALO2_PORT_WINDOW_FULLSCREEN=1 with --fullscreen
    HALO2_PORT_WINDOW_COUNTS=100 (a line of counts and of the window's own
        time every 100 frames, kept in the run's log; the menus present
        two to three frames a second, so a short run still gets a line)
    HALO2_PORT_GRAPHICS=vulkan (--graphics software for the software path)
    HALO2_PORT_DRIVE_D (--data)
    with --sound: HALO2_PORT_SOUND_OUTPUT (auto: the sound server, then the
        kernel's sound library, on Windows the system's wave output; or one
        of them by name) and HALO2_PORT_SOUND_QUEUE_MS (--sound-queue; by
        default the largest queue the tree's sound takes, at most 2000 ms:
        the game hands its sound over in bursts while its frames are slow,
        and a smaller queue loses most of it; port/sound/README.md, "Host
        outputs: timing"); its wave file switch taken out (the file would
        take the sound's place)
    without --sound: the sound's switches taken out, so the sound stays off
    a scripted gamepad and the frame file taken out of the environment:
        nothing presses buttons

A keyboard and mouse map of your own (HALO2_PORT_WINDOW_MAP or
HALO2_PORT_WINDOW_MAP_FILE, --map-file), the mouse's sensitivity
(HALO2_PORT_WINDOW_MOUSE, --mouse) and the picture's settings
(HALO2_PORT_WINDOW_FIT, HALO2_PORT_WINDOW_ASPECT,
HALO2_PORT_WINDOW_FULLSCREEN_KEY) pass through; without a map the default
one applies, which --controls prints. So do the sound's choice of library
and device (HALO2_PORT_SOUND_PULSE_LIBRARY, HALO2_PORT_SOUND_ALSA_LIBRARY,
HALO2_PORT_SOUND_ALSA_DEVICE, HALO2_PORT_SOUND_WINDOWS_LIBRARY), which
only count with --sound.

Never run it where the window must not appear: it opens a real window on
the display it finds. --driver dummy (or offscreen) is for a check with no
display: the window library then shows nothing anywhere, and the display's
variables are taken out of the run's environment.

Until the graphics device hands its frames to the window itself (one call
in port/graphics, asked of its lane: README.md, "Requests"), the build is
made in a scratch tree under build/port/window/demo-tree: links to the
game's source and a copy of port/ in which that one call is added to a
copy of the device's present. The tree's own files are not changed. Once
the call is in port/graphics, the build is made in the tree itself.
"""

import argparse
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "port" / "window"
TAG = "window-demo"

# the default map (window.c, port_window_default_map) for a person: what to
# press, the map's own pairs, and the gamepad's element they drive.
# test.py checks that these pairs are the default map's, all of them
CONTROLS = [
    ("W, A, S, D", ["-lefty:w", "-leftx:a", "+lefty:s", "+leftx:d"], "left stick (move)"),
    ("mouse", ["rightx:mousex", "righty:mousey"], "right stick (look)"),
    ("I, J, K, L", ["-righty:i", "-rightx:j", "+righty:k", "+rightx:l"], "right stick, by keys"),
    ("left mouse button", ["righttrigger:mouseleft"], "right trigger"),
    ("right mouse button", ["lefttrigger:mouseright"], "left trigger"),
    ("space, enter", ["a:space", "a:enter"], "A"),
    ("Q, backspace", ["b:q", "b:backspace"], "B"),
    ("E, R", ["x:e", "x:r"], "X"),
    ("1, mouse wheel", ["y:1", "y:wheelup", "y:wheeldown"], "Y"),
    ("G", ["rightshoulder:g"], "black"),
    ("F", ["leftshoulder:f"], "white"),
    ("left control, C", ["leftstick:lctrl", "leftstick:c"], "left stick pressed"),
    ("middle mouse button, Z", ["rightstick:mousemiddle", "rightstick:z"], "right stick pressed"),
    ("arrow keys", ["dpup:up", "dpdown:down", "dpleft:left", "dpright:right"], "the pad's four directions"),
    ("escape", ["start:escape"], "start"),
    ("tab", ["back:tab"], "back"),
]

# taken out of the run's environment: the sound's switches (the sound
# stays off unless --sound sets them again; its wave file always, since it
# would take the host output's place), a scripted gamepad (nothing else
# presses buttons), the frame file, and the window's own switches this
# script sets itself
REMOVED = ("HALO2_PORT_SOUND_WAV", "HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_SOUND_QUEUE_MS", "HALO2_PORT_GAMEPAD_SCRIPT",
           "HALO2_PORT_LINK_PAD", "HALO2_PORT_FRAME_FILE", "HALO2_PORT_FRAME_NUMBER", "HALO2_PORT_WINDOW",
           "HALO2_PORT_WINDOW_SCALE", "HALO2_PORT_WINDOW_DRIVER")
# the sound's host outputs (port/sound/output.c's table, and auto: the
# first of them that opens); pulse and alsa on Linux, windows in the
# Windows image
SOUND_OUTPUTS = ("auto", "pulse", "alsa", "windows")
# the sound's queue in milliseconds when the tree's own limits cannot be
# read (port/sound/host_output.c), and the most demo.py asks for by default
QUEUE_LIMITS = (10, 2000)
QUEUE_DEFAULT_MOST = 2000
# the window library's video drivers that show nothing anywhere
SILENT_DRIVERS = ("dummy", "offscreen")
DISPLAY_NAMES = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET")
# the window's own keys, after the gamepad's (they never reach the game)
WINDOW_KEYS = [
    ("F11, Alt+Enter", "full screen on and off (the window's own; drag the window's edges to resize it)"),
]

# the one call asked of the graphics lane (README.md, "Requests"), for the
# scratch tree's copy of port/graphics/graphics_target.c
CALL_BEFORE = "void port_target_present(void)\n"
CALL_AFTER = "\tport_frame_file(&target);\n"
CALL_HELPER = """#include "../window/window.h"

/* the window (port/window): the frame as the frame file has it; added to
   this scratch copy by port/window/demo.py */
static void port_window_frame(struct port_target const *target)
{
	static unsigned char *pixels;
	static size_t room;
	size_t bytes = (size_t)target->width * target->height * 4;
	if (!port_window_wanted())
		return;
	if (!port_vulkan_on())
	{
		port_window_present(target->bits, target->width, target->height, target->pitch, target->format);
		return;
	}
	if (bytes > room)
	{
		unsigned char *more = realloc(pixels, bytes);
		if (!more)
			return;
		pixels = more;
		room = bytes;
	}
	if (port_backend_read_back_buffer(pixels, (unsigned)room) == bytes)
		port_window_present(pixels, target->width, target->height, target->width * 4, target->format);
}

"""
CALL_LINE = "\tport_window_frame(&target);\n"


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


def sound_settings(output, queue, environment, limits):
    """the sound's settings for the run, or an error's text: off (output
    None) sets nothing; else the output named and the queue (--sound-queue,
    else the environment's HALO2_PORT_SOUND_QUEUE_MS, else the most the
    tree takes up to QUEUE_DEFAULT_MOST)"""
    if output is None:
        return {}
    if queue is None:
        queue = environment.get("HALO2_PORT_SOUND_QUEUE_MS") or str(min(limits[1], QUEUE_DEFAULT_MOST))
    if not queue.isdigit() or not limits[0] <= int(queue) <= limits[1]:
        return "the sound's queue (--sound-queue, or HALO2_PORT_SOUND_QUEUE_MS) is a whole number of milliseconds " \
               "from %d to %d (this tree's sound, port/sound/host_output.c), not %s" % (limits[0], limits[1], queue)
    return {"HALO2_PORT_SOUND_OUTPUT": output, "HALO2_PORT_SOUND_QUEUE_MS": str(int(queue))}


def run_lines(text):
    """the window's lines and the sound's in a run's log: the window's
    first four and last four, and every line of the sound's"""
    lines = text.splitlines()
    window = [line for line in lines if line.startswith("port window: ")]
    sound = [line for line in lines if line.startswith("sound: ")]
    return window[:4] + (["..."] if len(window) > 8 else []) + window[4:][-4:], sound


def run_logs(out, began):
    """the logs of this run in the link's output folder: the run's own
    (run.log) and, with the link's --windows, the Windows program's
    (windows/run.log); a log older than the run's start is an earlier
    run's and left out"""
    logs = [out / "run.log", out / "windows" / "run.log"]
    return [log for log in logs if log.is_file() and log.stat().st_mtime >= began]


def controls_table():
    rows = [(keys, element) for keys, _, element in CONTROLS] + WINDOW_KEYS
    width = max(len(keys) for keys, _ in rows)
    return ["%-*s  %s" % (width, keys, element) for keys, element in rows]


def device_hands_frames(root):
    """whether the graphics device in this tree calls the window itself"""
    return any("port_window_present" in p.read_text(errors="replace")
               for p in sorted((root / "port" / "graphics").glob("*.c")))


def with_window_call(text):
    """the device's present (graphics_target.c's text) with the window's
    helper put before port_target_present and its call after the frame
    file's; None when the text is not as expected"""
    present = text.find(CALL_BEFORE)
    call = text.find(CALL_AFTER, present) if present >= 0 else -1
    if present < 0 or call < 0:
        return None
    call += len(CALL_AFTER)
    return text[:present] + CALL_HELPER + text[present:call] + CALL_LINE + text[call:]


def scratch_tree():
    """build/port/window/demo-tree: links to the game's source, a copy of
    port/ (file times kept, so the link's --reuse still holds) and the one
    call added to the copy of the device's present. Returns the tree, or
    None with a message when the copy's text is not as expected."""
    tree = OUT / "demo-tree"
    (tree / "build").mkdir(parents=True, exist_ok=True)
    for name in ("src", "include", "config"):
        link = tree / name
        if not link.is_symlink():
            link.symlink_to(ROOT / name)
    if (tree / "port").exists():
        shutil.rmtree(tree / "port")
    shutil.copytree(ROOT / "port", tree / "port", ignore=shutil.ignore_patterns("__pycache__"))
    target = tree / "port" / "graphics" / "graphics_target.c"
    text = with_window_call(target.read_text())
    if text is None:
        return None
    target.write_text(text)
    return tree


def running_game(link_pid, out):
    """the game the link has started, among the link's descendants: the
    process whose program lies in the link's output folder (its process
    id), or None while the build still goes"""
    todo, seen = [link_pid], set()
    while todo:
        pid = todo.pop()
        if pid in seen:
            continue
        seen.add(pid)
        try:
            program = os.readlink("/proc/%d/exe" % pid)
        except OSError:
            program = ""
        if pid != link_pid and program.startswith(str(out) + os.sep):
            return pid
        try:
            for task in os.listdir("/proc/%d/task" % pid):
                with open("/proc/%d/task/%s/children" % (pid, task)) as f:
                    todo += [int(word) for word in f.read().split()]
        except (OSError, ValueError):
            pass
    return None


def run_link(command, tree, env, out):
    """runs the link in a session of its own and waits for it; an
    interrupt, hang-up or termination signal to this script goes to the
    running game as an interrupt (the link then ends its run as usual),
    and to the link's whole session while there is no game yet or when
    the signal comes again. Returns the link's exit status."""
    asked = []
    names = [signal.SIGINT, signal.SIGTERM] + ([signal.SIGHUP] if hasattr(signal, "SIGHUP") else [])
    before = dict((number, signal.signal(number, lambda number, frame: asked.append(number))) for number in names)
    link = subprocess.Popen(command, cwd=tree, env=env, start_new_session=True)
    handled = 0
    try:
        while True:
            try:
                return link.wait(timeout=0.2)
            except subprocess.TimeoutExpired:
                pass
            if len(asked) == handled:
                continue
            handled = len(asked)
            game = running_game(link.pid, out) if handled == 1 else None
            try:
                if game:
                    print("demo.py: ending the run (the interrupt goes to the game; the link then writes its report)")
                    sys.stdout.flush()
                    os.kill(game, signal.SIGINT)
                else:
                    print("demo.py: stopping the link" + (" (no game is running yet)" if handled == 1 else ""))
                    sys.stdout.flush()
                    os.killpg(link.pid, signal.SIGINT if handled == 1 else signal.SIGTERM)
            except OSError:
                pass
    finally:
        for number, handler in before.items():
            signal.signal(number, handler)


def main():
    ap = argparse.ArgumentParser(description="builds the whole game with the port's link and runs it in the port's "
                                             "window (the largest scale that fits the display, sound off, "
                                             "keyboard and mouse as a gamepad)")
    ap.add_argument("--data", metavar="DIR", help="the folder that holds the game's own maps folder (your copy of the "
                                                  "game's files); default: HALO2_PORT_DRIVE_D")
    ap.add_argument("--scale", default="auto", metavar="N",
                    help="the window is the frame's size times N, a whole number from 1 to 16 (default auto: the "
                         "largest that fits the display's free room)")
    ap.add_argument("--seconds", type=float, default=3600.0, help="the run is stopped after this long (default 3600)")
    ap.add_argument("--graphics", choices=("vulkan", "software"), default="vulkan",
                    help="the graphics device's drawing path (default vulkan, the faster one)")
    ap.add_argument("--mouse", type=float, default=None, metavar="S", help="the mouse's sensitivity (default 1)")
    ap.add_argument("--fullscreen", action="store_true", help="start in full screen (F11 or Alt+Enter switches)")
    ap.add_argument("--sound", nargs="?", const="auto", choices=SOUND_OUTPUTS, metavar="OUTPUT",
                    help="the game's sound through the host (default: off); OUTPUT is auto (the default: the sound "
                         "server, then the kernel's sound library; the system's wave output in the Windows image), "
                         "pulse, alsa or windows")
    ap.add_argument("--sound-queue", metavar="MS", help="with --sound, the sound's queue in milliseconds (default: "
                                                        "the largest the tree's sound takes, at most %d)" %
                                                        QUEUE_DEFAULT_MOST)
    ap.add_argument("--map-file", metavar="FILE", help="a keyboard and mouse map file (README.md, \"The map\")")
    ap.add_argument("--driver", metavar="NAME", help="the window library's video driver; dummy and offscreen show "
                                                     "nothing anywhere (a check with no display)")
    ap.add_argument("--root", metavar="DIR", help="the folder for the console's writable drives, kept after the run "
                                                  "(default: a fresh one that is deleted after the run)")
    ap.add_argument("--tag", default=TAG, help="the link's output folder under build/port (default %s)" % TAG)
    ap.add_argument("--controls", action="store_true", help="print the default controls and stop")
    ap.add_argument("--dry-run", action="store_true", help="print what would run, and its settings, and stop")
    ap.add_argument("link", nargs="*", metavar="LINK-OPTION", help="after --: more options for port/link.py")
    args = ap.parse_args()

    if args.controls:
        print("\n".join(controls_table()))
        return 0
    data = args.data or os.environ.get("HALO2_PORT_DRIVE_D")
    if not data or not os.path.isdir(os.path.join(data, "maps")):
        print("demo.py: --data (or HALO2_PORT_DRIVE_D) must name the folder that holds the game's maps folder",
              file=sys.stderr)
        return 2
    if args.scale != "auto" and not (args.scale.isdigit() and 1 <= int(args.scale) <= 16):
        print("demo.py: --scale is auto or a whole number from 1 to 16", file=sys.stderr)
        return 2
    if args.sound_queue is not None and args.sound is None:
        print("demo.py: --sound-queue goes with --sound (the sound is off without it)", file=sys.stderr)
        return 2
    in_tree = device_hands_frames(ROOT)
    sound = sound_settings(args.sound, args.sound_queue, os.environ, queue_limits(ROOT))
    if isinstance(sound, str):
        print("demo.py: " + sound, file=sys.stderr)
        return 2

    env = dict(os.environ)
    for name in REMOVED:
        env.pop(name, None)
    settings = {"HALO2_PORT_WINDOW": "1", "HALO2_PORT_WINDOW_SCALE": args.scale,
                "HALO2_PORT_DRIVE_D": os.path.abspath(data)}
    settings.setdefault("HALO2_PORT_WINDOW_COUNTS", env.get("HALO2_PORT_WINDOW_COUNTS", "100"))
    if args.graphics == "vulkan":
        settings["HALO2_PORT_GRAPHICS"] = "vulkan"
    else:
        env.pop("HALO2_PORT_GRAPHICS", None)
    if args.mouse is not None:
        settings["HALO2_PORT_WINDOW_MOUSE"] = "%g" % args.mouse
    if args.fullscreen:
        settings["HALO2_PORT_WINDOW_FULLSCREEN"] = "1"
    if args.map_file:
        settings["HALO2_PORT_WINDOW_MAP_FILE"] = os.path.abspath(args.map_file)
    settings.update(sound)
    removed = [name for name in REMOVED if name in os.environ and name not in settings]
    if args.driver:
        settings["HALO2_PORT_WINDOW_DRIVER"] = args.driver
        if args.driver in SILENT_DRIVERS:
            # a check with no display: the library's own variable names the
            # same driver and no display can be reached
            settings["SDL_VIDEODRIVER"] = args.driver
            for name in DISPLAY_NAMES:
                if env.pop(name, None) is not None:
                    removed.append(name)
    elif not any(env.get(name) for name in DISPLAY_NAMES):
        print("demo.py: no display in this environment (DISPLAY, WAYLAND_DISPLAY): the window could not open. Run it "
              "in a desktop session's terminal (or, for a check that shows nothing, with --driver dummy)",
              file=sys.stderr)
        return 2
    env.update(settings)

    command = [sys.executable, "port/link.py", "--compiler", "clang", "--tag", args.tag, "--reuse", "--port-opt", "3"]
    if args.root:
        command += ["--port-root", os.path.abspath(args.root), "--keep-run-files"]
    command += ["--run", "%g" % args.seconds] + args.link

    print("port window demo: the whole game in a window, %s" % (
        "built in this tree" if in_tree else
        "built in a scratch tree (build/port/window/demo-tree) whose copy of the graphics device hands its frames to "
        "the window: the tree's own device does not call the window yet"))
    for name in sorted(settings):
        print("  %s=%s" % (name, settings[name]))
    if removed:
        print("  taken out of the run's environment: " + ", ".join(sorted(removed)))
    print("  the sound: " + ("off (--sound turns it on)" if not sound else
                             "on, through the host's %s output, with a queue of %s ms" % (
                                 sound["HALO2_PORT_SOUND_OUTPUT"], sound["HALO2_PORT_SOUND_QUEUE_MS"])))
    print("  command: " + " ".join(command))
    print("the controls (the default map; closing the window or Ctrl+C here ends the run):")
    print("\n".join("  " + line for line in controls_table()))
    if args.dry_run:
        return 0

    tree = ROOT if in_tree else scratch_tree()
    if tree is None:
        print("demo.py: port/graphics/graphics_target.c is not as this script expects (no present call to add the "
              "window's call after); the window's call must be in port/graphics itself", file=sys.stderr)
        return 2
    sys.stdout.flush()
    began = time.time()
    status = run_link(command, tree, env, tree / "build" / "port" / args.tag)
    if status < 0:
        status = 128 - status       # the link ended by a signal: the shell's number for it
    for log in run_logs(tree / "build" / "port" / args.tag, began):
        window, said = run_lines(log.read_text(errors="replace"))
        print("the window's own lines in the run's log (%s):" % log)
        print("\n".join("  " + line for line in window) or "  none: the window did not open")
        if sound:
            # the output's choice or its failure, and its losses at the end
            # (a run stopped at its time limit prints no end-of-run line)
            print("the sound's lines in the run's log:")
            print("\n".join("  " + line for line in said) or "  none (the sound device was not made, or a host "
                                                              "output named on its own opened without a word)")
    return status


if __name__ == "__main__":
    sys.exit(main())
