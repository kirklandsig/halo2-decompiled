"""Test how the graphics backend handles failures, long runs and delays in drawing.

Start with the four functions that test.py calls.
run_watch_test checks command order, device loss and recovery, and counters crossing 2^32.
run_room_test checks timing, texture storage and shortages of device memory.
run_frames_test checks skipped frames and visibility results.
run_behind_test checks the frames sent to a file or window while drawing falls behind.
"""

import concurrent.futures
import os
import pathlib
import re
import shutil
import signal
import subprocess
import time
from collections import namedtuple

import test_settings
from graphics_tools import (
    GRAPHICS, LINK, LINK_LIBS, OUT, ROOM_256, ROOT, RUNTIME_CC, SOFTWARE_VULKAN_DEVICE, WATCH_FILE,
    WINDOW_CLEARED, WINDOW_DRIVER, build_test, build_watch, checksum, frame_file_known, picture_rows, run,
    headless_fallback, run_built, run_test_program)
from shape_tests import LEVELS_DRAWN, LEVELS_OWN, LEVELS_SHAPES, LEVELS_TEST, OWN_PASSES, OWN_TEST, OWN_USUAL

# behind_test.cpp checks the frames handed off while one drawing thread falls behind on the headless device.
# One run saves every frame the writer can take, with no interval. The other uses a dummy window driver
# and saves BEHIND_WINDOW_FRAME. The saved size and checksum must match a frame from the second pass.
# That pass starts at BEHIND_FIRST. It queues the draws and presents at once without a lock.
# An incomplete copy can contain pixels from another frame. The program also checks that a present waits.
BEHIND_TEST = "behind_test.cpp"
BEHIND_FIRST = 5
BEHIND_WINDOW_FRAME = 5
BEHIND_CHECKS = 5

# what can go wrong with a card and its memory (watch_test.cpp), a run of the program for each, on Vulkan through a stand-in for the
# host's loader (host/vulkan_watch.c) that follows the order of the commands and can stand for other host devices.
# host/README.md explains the stand-in's settings, the WATCH_ names in quotes or before an equals sign in the tables below
WATCH_TEST = "watch_test.cpp"
WATCH_DRAWS_FROM = 0xffffff00    # the hours part's count of draws starts here
WATCH_BLANKS = 360               # the days part: the blanks before their count comes round (six seconds)
WATCH_LATE = ["-DPORT_VK_DRAWS_FROM=%du" % WATCH_DRAWS_FROM, "-DPORT_VK_GIVEN_FROM=0xffffffa0u",
              "-DPORT_BLANKS_FROM=%du" % (2 ** 32 - WATCH_BLANKS)]     # (the submissions' number, the blanks' count)
WATCH_IMAGES = 400               # allocation limit checked for the hours part, including the backend's own
WATCH_WORK = ((1, 120), (2, 120), (7, 120))    # the work part's seeds and operations
WATCH_ORDER = ((3, 400), (11, 400))            # two longer ones, for the order alone
# the work part again with less device memory than the backend took: parts of the most it had at once, in MB less or as
# a fraction
WATCH_ROOMS = (("less", 1.0), ("less", 3.0), ("part", 0.75), ("part", 0.4), ("part", 0.05))
# Each pair gives the simulated devices in their order and the name of the one that the backend must open.
WATCH_CARDS = (("software,integrated,discrete", "watch discrete"), ("software,integrated", "watch integrated"),
               ("software,other", "watch other"), ("integrated,discrete,discrete", "watch discrete"),
               ("software", "watch software"))
WATCH_FULL = (1.0, 8.0, 12.2, 12.7, 20.2, 20.7)     # the full part's room, in MB less than it takes at most
# the stop part's long waits: a lock, a command buffer from two submissions back, a new pipeline
WATCH_STOPS = (("lock", "vkWaitForFences:1200"), ("fence", "vkWaitForFences:1200"), ("make", "vkCreateGraphicsPipelines:1200"))
WATCH_LOST = (2, 5, 9)           # the submission the device is lost at
# Each case gives a name, arguments for the again test, watch settings and required log messages.
# The arguments give the expected losses, reopenings and final backend state (1 for on).
# The optional fourth argument gives milliseconds to sleep per frame while the device is lost
# or a replacement card is in use. The software device runs unless HALO2_PORT_VULKAN_DEVICE names another.
WATCH_AGAIN = (
    ("none", "0 0 1", {}, ()),
    ("early", "1 1 1", {"WATCH_LOST": "3"}, ("the processor's own graphics driver was lost", "the processor's own graphics driver is open again")),
    ("read", "1 1 1", {"WATCH_LOST": "9", "WATCH_LAZY": "1"}, ("driver is open again",)),
    ("late", "1 1 1", {"WATCH_LOST": "24", "WATCH_KINDS": "1"}, ("driver is open again",)),
    ("twice", "2 2 1", {"WATCH_LOST": "7,12", "WATCH_LAZY": "1"}, ("driver is open again",)),
    ("gone", "1 1 1 200", {"WATCH_LOST": "9", "WATCH_GONE": "2"}, ("cannot be opened yet", "at try 3")),
    ("five", "5 4 0", {"WATCH_LOST": "6,6,6,6,6"}, ("that was the 5th time",)),
    # These cases first report device loss while creating an object or starting or ending a command buffer.
    # WATCH_FAIL uses call:first:count:result. Calls start at 1. Starting at first, the watch returns
    # result for count calls. Here -4 means device loss. Other cases use -2 for exhausted device
    # memory and -3 for failed initialization.
    ("image", "1 1 1", {"WATCH_FAIL": "vkCreateImage:1:1:-4"}, ("driver is open again",)),
    ("made", "1 1 1", {"WATCH_FAIL": "vkCreateGraphicsPipelines:3:1:-4"}, ("driver is open again",)),
    ("begun", "1 1 1", {"WATCH_FAIL": "vkBeginCommandBuffer:6:1:-4"}, ("driver is open again",)),
    ("ended", "1 1 1", {"WATCH_FAIL": "vkEndCommandBuffer:5:1:-4"}, ("driver is open again",)),
    # (while the first clear with depth waits for the game's own passes to be made ahead.
    # This run enables the shape list so those passes can be made.)
    ("waited", "1 1 1", {"WATCH_FAIL": "vkCreateGraphicsPipelines:3:1:-4", "HALO2_PORT_SHAPES_WAIT": "1"},
     ("driver is open again",)),
    ("off", "1 0 0", {"WATCH_LOST": "9", "HALO2_PORT_VULKAN_AGAIN": "0"}, ("HALO2_PORT_VULKAN_AGAIN is 0",)))
# Test which card the backend chooses after a loss. One second of recovery time takes
# WATCH_SECOND milliseconds. After ten such seconds the backend may use another
# graphics card. It never switches to the software driver. It keeps checking for
# the original card while a replacement draws unless the original fails soon
# after its return or the backend marks it bad after a failed attempt to reopen it.
# WATCH_CARDS_BACK gives the delay in milliseconds and the cards then available.
# The last two tuples in each case list required and forbidden log messages.
WATCH_SECOND = 50
WATCH_SOON = (
    ("other", "1 1 1 20", {"WATCH_LOST": "9", "WATCH_CARDS": "software,discrete", "WATCH_CARDS_LOST": "software,integrated"},
     ("the graphics card was lost (watch discrete", "cannot be opened yet (only another graphics device is there)",
      "another graphics card draws (watch integrated)", "the first one is asked for every 15 seconds"), ("(watch software)",)),
    ("software", "1 1 1 20", {"WATCH_LOST": "9", "WATCH_CARDS": "software,discrete", "WATCH_CARDS_LOST": "software",
                              "WATCH_CARDS_BACK": "1100:software,discrete"},
     ("cannot be opened yet (only the processor's own graphics driver is there)", "the processor goes on drawing",
      "the graphics card is open again (watch discrete)"), ("(watch software)", "another graphics card draws")),
    ("back", "1 2 1 20", {"WATCH_LOST": "9", "WATCH_LAZY": "1", "WATCH_CARDS": "software,discrete",
                          "WATCH_CARDS_LOST": "software,integrated", "WATCH_CARDS_BACK": "1500:software,integrated,discrete"},
     ("another graphics card draws (watch integrated)", "the first graphics card is there again and draws (watch discrete)"),
     ("(watch software)",)),
    ("renamed", "1 1 1 20", {"WATCH_LOST": "9", "WATCH_CARDS": "software,discrete",
                             "WATCH_CARDS_LOST": "software,integrated,renamed"},
     ("the graphics card is open again (watch renamed)",), ("cannot be opened", "(watch integrated)")),
    ("second", "1 1 1 20", {"WATCH_LOST": "9", "WATCH_CARDS": "software,discrete", "WATCH_CARDS_LOST": "software,second"},
     ("another graphics card draws (watch second)",), ("(watch software)",)),
    ("short", "2 3 1 20", {"WATCH_LOST": "9,0,5", "WATCH_CARDS": "software,discrete",
                           "WATCH_CARDS_LOST": "software,integrated", "WATCH_CARDS_BACK": "1500:software,integrated,discrete"},
     ("another graphics card draws (watch integrated)", "the first graphics card is there again and draws (watch discrete)"),
     ("(watch software)", "open again (watch discrete)")),
    ("both", "2 2 1 20", {"WATCH_LOST": "9,12", "WATCH_CARDS": "software,discrete", "WATCH_CARDS_LOST": "software,integrated"},
     ("the graphics card was lost (watch integrated", "another graphics card draws (watch integrated)"), ("(watch software)",)))
# Test shutdown at three points while the backend tries to reopen a lost card.
# Each entry gives the run name, arguments for watch_test.cpp and watch settings.
# The unusable case refuses 100000 render pass calls starting at call 10 (after nine passes with depth support).
# At most eight attempts to reopen the card may fail in the first 6,000 milliseconds.
WATCH_ENDS = tuple(("soon-ends-%d" % ms, ["ends", ms], {"WATCH_LOST": "9", "WATCH_CARDS": "software,discrete",
                                                        "WATCH_CARDS_LOST": "software", "WATCH_SLOW": "vkCreateInstance:300"})
                   for ms in (60, 400, 900)) + (
    ("soon-unusable", ["unusable", 6000, 8], {"WATCH_LOST": "9", "WATCH_CARDS": "software,discrete",
                                              "WATCH_FAIL": "vkCreateRenderPass:10:100000:-3"}),)
# Run the short work case with Mesa's shader cache disabled to test shutdown
# while the driver may still be compiling.
WATCH_QUITS = 6
# levels_test.cpp's parts that want a slow or refusing host device
WATCH_THREADS = 8                # the most threads that make a level's shapes
WATCH_REFUSED = 6                # refused calls past one for each of the level's shapes
# In its loop, late_part pauses before each LOOK-th present, when the backend checks for unused pipelines.
FRAMES_PER_SEARCH = 16
LATE_SEARCH_INTERVALS = 3
WATCH_LEVELS = (
    ("late", ["late", 150], {"WATCH_SLOW": "vkCreateGraphicsPipelines:120", "HALO2_PORT_VULKAN_PIPELINES": "20,0"}),
    ("left", ["left", 2], {"WATCH_SLOW": "vkCreateGraphicsPipelines:120", "HALO2_PORT_LEVEL_SHAPES": "0.15"}),
    ("refused", ["refused"], {"WATCH_FAIL": "vkCreateGraphicsPipelines:3:%d:-2" % (LEVELS_SHAPES + WATCH_REFUSED), "HALO2_PORT_OWN_SHAPES": "0"}),
    # (the shaders themselves, after the shared vertex shader and the two shaders for solid-color fills)
    ("shaders", ["refused"], {"WATCH_FAIL": "vkCreateShaderModule:4:%d:-2" % (LEVELS_SHAPES + WATCH_REFUSED), "HALO2_PORT_OWN_SHAPES": "0"}),
    ("place", ["place"], {"WATCH_FAIL": "vkCreateGraphicsPipelines:3:1:-2", "HALO2_PORT_OWN_SHAPES": "0",
                          "HALO2_PORT_LEVEL_SHAPES": "0", "HALO2_PORT_VULKAN_PIPELINES": "1,0"}),
    ("ends", ["ends"], {"WATCH_SLOW": "vkCreateGraphicsPipelines:150", "WATCH_LOST": "12", "HALO2_PORT_VULKAN_AGAIN": "0",
                        "HALO2_PORT_LEVEL_SHAPES": "0.1"}),
    # (a level's open ones are made; of the draws' own, asked for after them, all but the first two are refused)
    ("stood", ["stood"], {"WATCH_FAIL": "vkCreateGraphicsPipelines:%d:1000:-2" % (3 + LEVELS_SHAPES)}))
# the program ends while it draws, so many milliseconds after its first level came: the backend's end waits for the
# drawing thread, so that no pipeline is being made and no command is out when the driver's own end comes
WATCH_AWAY = (150, 400, 700, 1100)
WATCH_AWAY_SLOW = {"WATCH_SLOW": "vkCreateGraphicsPipelines:60", "HALO2_PORT_LEVEL_SHAPES": "0.1"}
# levels_test.cpp with 28 places beyond a level's shapes, to be reused for 49 distinct requests
WATCH_PLACES = ["-DPORT_VK_LEVEL_ROOM=66", "-DPORT_VK_ASKED_ROOM=24", "-DPORT_VK_LEVEL_BESIDE=3", "-DPORT_VK_LEVEL_STAYED=1",
                "-DPORT_VK_LEVELS_SEEN=4"]
# The same program for a level that comes again after WATCH_BACK of its materials were drawn. WATCH_BACK_MOST sets
# the level's shape limit (HALO2_PORT_LEVEL_SHAPES_MOST). Some previously drawn shapes do not count toward it.
# WATCH_BACK_FEW is that limit in the runs that draw all of the materials
WATCH_BACK, WATCH_BACK_MOST, WATCH_BACK_FEW = 10, 32, 8
WATCH_BACK_KINDS = (("campaign", 0), ("shared", 1), ("menus", 2))
WATCH_BACK_LEVELS = 2            # the levels after the menus' first time: with one more a time all places are taken from the third on
# the backend when time passes and when the card's memory runs short (room_test.cpp), with a clock the program can move
# on: a run's part and the watch's settings. "small" has room for all but WATCH_SHORT of the megabytes "small-enough"
# took at most
ROOM_TEST = "room_test.cpp"
ROOM_HELP = ("host/watch_bridge.c", "host/test_clock.c")
ROOM_WINDOW = "-Wl,--wrap=port_window_wanted,--wrap=port_window_present"      # the calls to the window go to the test
ROOM_CARD = {"WATCH_CARDS": "discrete"}
ROOM_SLOW = dict(ROOM_CARD, WATCH_SLOW="vkCreateGraphicsPipelines:150", HALO2_PORT_LEVEL_SHAPES="0.02")
ROOM_KINDS = {"WATCH_KINDS": "1", "WATCH_IMAGES_ANY": "1"}
ROOM_BLOCKS = dict(ROOM_KINDS, HALO2_PORT_VULKAN_TEXTURE_BLOCKS="4")
ROOM_EMPTIED = dict(ROOM_CARD, HALO2_PORT_VULKAN_TEXTURE_ROOM="8", HALO2_PORT_VULKAN_TEXTURE_BLOCKS="4")
ROOM_HANGS = {"WATCH_HANG": "12", "HALO2_PORT_VULKAN_WAIT": "1"}
ROOM_PLAIN = {"HALO2_PORT_LEVEL_SHAPES": "0", "HALO2_PORT_OWN_SHAPES": "0"}       # no shape made ahead
ROOM_GOES = dict(ROOM_HANGS, HALO2_PORT_VULKAN_WAIT="3", WATCH_CARDS="discrete", **ROOM_PLAIN)
ROOM_ASKS = 200                  # the megabytes the device has while the window asks
WATCH_SHORT = 3
ROOM_TOLD = 700                  # delay per pipeline call in ms. The log gives the total time and shader count.
ROOM_RUNS = (("ahead", "ahead", ROOM_CARD), ("ahead-software", "ahead", {}),
             # (disable Mesa's shader cache so the driver may still be compiling at exit)
             ("ahead-compiling", "ahead", {"MESA_SHADER_CACHE_DISABLE": "true"}), ("twice", "twice", ROOM_CARD),
             ("twice-software", "twice", {}), ("small-enough", "small", ROOM_KINDS), ("small", "small", ROOM_KINDS),
             # (off for good: with another try at the card its memory goes back only at that try)
             ("off", "off", dict(ROOM_SLOW, HALO2_PORT_VULKAN_AGAIN="0")), ("exit", "exit", ROOM_SLOW),
             ("second", "second", {"WATCH_CARDS": "discrete,integrated", "WATCH_BROKEN": "discrete"}),
             ("submit", "submit", ROOM_CARD), ("submit-software", "submit", {}), ("image", "image", ROOM_CARD),
             ("again", "again", ROOM_CARD),
             # WATCH_HANG stops the device at the numbered vkQueueSubmit call, counting only calls with n > 0.
             # The first argument to hang gives the expected number of hangs.
             # The second is 1 if the backend must draw again by the end, 0 if it must be off at the end.
             # Later cases test memory without addresses, the window's request for memory,
             # the texture limit and storage for vertices on the card.
             ("hang", "hang 1 1", dict(ROOM_HANGS, WATCH_CARDS="discrete")),
             ("hang-twice", "hang 2 0", dict(ROOM_HANGS, WATCH_CARDS="discrete", WATCH_HANG="12,14")),
             ("hang-software", "hang 1 0", ROOM_HANGS),
             ("stuck", "stuck", dict(ROOM_HANGS, WATCH_CARDS="discrete", WATCH_HANG="45",
                                     WATCH_SLOW="vkCreateGraphicsPipelines:5000", HALO2_PORT_LEVEL_SHAPES="0.02")),
             ("slow", "slow", dict(ROOM_HANGS, WATCH_HANG_MS="2500")),
             ("leave", "leave", {"WATCH_SLOW": "vkCreateGraphicsPipelines:4000", "HALO2_PORT_LEVEL_SHAPES": "0"}),
             ("hollow-enough", "small 1", {}), ("hollow", "small 1", {"WATCH_HOLLOW": "1"}),
             ("asks", "asks %d" % ROOM_ASKS, {"WATCH_HOLLOW": "1", "WATCH_MB": str(ROOM_ASKS)}), ("asks-card", "asks", ROOM_CARD),
             ("bound", "bound", {"HALO2_PORT_VULKAN_TEXTURE_ROOM": "1024,8"}),
             ("between", "between", ROOM_CARD), ("between-software", "between", {}),
             ("between-little", "between 86", {"HALO2_PORT_VULKAN_PIPELINES": "86"}),
             ("between-all", "between", dict(ROOM_CARD, HALO2_PORT_VULKAN_PIPELINES="0")),
             ("corners", "corners 1", dict(ROOM_CARD, WATCH_KINDS="1", WATCH_SEEN="80")),
             ("corners-full", "corners 0", dict(ROOM_CARD, WATCH_KINDS="1", WATCH_SEEN="20")),
             ("corners-none", "corners 0", dict(ROOM_CARD, WATCH_KINDS="1")),
             ("parts", "parts 1", dict(ROOM_CARD, HALO2_PORT_VULKAN_RING_ROOM="8192")),
             ("parts-one", "parts 0", dict(ROOM_CARD, HALO2_PORT_VULKAN_RING_ROOM="8192", HALO2_PORT_VULKAN_RING_PARTS="0")),
             ("parts-software", "parts 0", {"HALO2_PORT_VULKAN_RING_ROOM": "8192"}),
             ("split", "split", dict(ROOM_CARD, HALO2_PORT_VULKAN_RING_ROOM="8192")),
             ("split-full", "split", dict(ROOM_CARD, HALO2_PORT_VULKAN_RING_ROOM="8192", HALO2_PORT_PLACES="0")),
             ("split-check", "split", dict(ROOM_CARD, HALO2_PORT_VULKAN_RING_ROOM="8192", HALO2_PORT_GRAPHICS_CHECK="1")),
             ("split-light", "split", dict(ROOM_CARD, HALO2_PORT_VULKAN_RING_ROOM="8192", HALO2_PORT_VULKAN_LIGHT="1",
                                           WATCH_JOINS="1")),
             ("many", "many 1", ROOM_CARD), ("many-software", "many 0", {}),
             ("pieces", "pieces", dict(ROOM_CARD, HALO2_PORT_VULKAN_RING_ROOM="3200000")),
             ("pieces-left-out", "pieces 2", dict(ROOM_CARD, HALO2_PORT_VULKAN_RING_ROOM="3200000", HALO2_PORT_DRAW_FRAMES="2")),
             # (textures that come and go in a room for a few of them: in blocks as a card has them, in blocks so small that
             # the larger ones have pieces of their own, and without)
             ("blocks", "blocks 1", dict(ROOM_CARD, HALO2_PORT_VULKAN_TEXTURE_ROOM="40,8")),
             ("blocks-little", "blocks 1", dict(ROOM_CARD, HALO2_PORT_VULKAN_TEXTURE_ROOM="40,8", HALO2_PORT_VULKAN_TEXTURE_BLOCKS="1")),
             ("blocks-off", "blocks 0", dict(ROOM_CARD, HALO2_PORT_VULKAN_TEXTURE_ROOM="40,8", HALO2_PORT_VULKAN_TEXTURE_BLOCKS="0")),
             ("blocks-enough", "small", ROOM_BLOCKS), ("blocks-short", "small", ROOM_BLOCKS),
             ("emptied-enough", "emptied", ROOM_EMPTIED), ("emptied", "emptied", ROOM_EMPTIED),
             ("addresses", "addresses", ROOM_CARD),
             ("addresses-few", "addresses few", dict(ROOM_CARD, HALO2_PORT_VULKAN_ADDRESSES="4000")),
             ("told", "told", dict(ROOM_CARD, WATCH_SLOW="vkCreateGraphicsPipelines:%d" % ROOM_TOLD, HALO2_PORT_LEVEL_SHAPES="0",
                                   HALO2_PORT_OWN_SHAPES="0")),
             ("told-off", "told", dict(ROOM_CARD, WATCH_SLOW="vkCreateGraphicsPipelines:%d" % ROOM_TOLD,
                                       HALO2_PORT_LEVEL_SHAPES="0", HALO2_PORT_OWN_SHAPES="0", HALO2_PORT_SLOW_FRAMES="0")),
             ("nothing", "nothing", ROOM_PLAIN),
             # (it hangs at a submission that a framebuffer or a texture let go is waited for)
             ("goes-framebuffer", "goes 0", ROOM_GOES),
             ("goes-texture", "goes 1", dict(ROOM_GOES, HALO2_PORT_VULKAN_TEXTURE_ROOM="8")),
             ("coverage", "coverage", ROOM_CARD),
             ("coverage-light", "coverage", dict(ROOM_CARD, HALO2_PORT_VULKAN_LIGHT="1", WATCH_JOINS="1")),
             ("refused", "refused", {}), ("showing", "showing", {}), ("showing-ends", "showing ends", {}),
             ("showing-borrowed", "showing", {"HALO2_PORT_SECOND_THREAD": "1"}),
             ("showing-borrowed-ends", "showing ends", {"HALO2_PORT_SECOND_THREAD": "1"}),
             ("beside", "beside", {}))
# The device begins its second drawing thread only where it has a second processor (port_second_ready).
if len(os.sched_getaffinity(0)) < 2:
    ROOM_RUNS = tuple(run for run in ROOM_RUNS if "HALO2_PORT_SECOND_THREAD" not in run[2])
# the runs that have room for all but WATCH_SHORT of the megabytes another took, and must draw that one's picture
ROOM_SMALL = (("small", "small-enough"), ("hollow", "hollow-enough"), ("blocks-short", "blocks-enough"),
              ("emptied", "emptied-enough"))
WATCH_STOPPED = 3.0              # the seconds the slept part's program is stopped for
WATCH_AT_ONCE = 4
# other tests' programs, run under the watch too (their own checks pass and it reports nothing)
WATCH_PROGRAMS = ("frame_test.cpp", "draw_test.cpp", "pixel_test.cpp", "merge_test.cpp", "stipple_test.cpp", "frames_test.cpp",
                  "outside_test.cpp", "water_test.cpp")

# frames_test.cpp checks skipped frames and visibility results returned without waiting.
# Run its parts on the headless device, on Vulkan and on Vulkan with the software comparison enabled.
# On both paths, normally draw one frame in FRAMES_EVERY for the file, numbered frame and window tests.
# The writer takes every drawn frame it can. The last file must match the size and checksum of a drawn
# frame after the first. FRAMES_NUMBER is four presents after frame 6, so the numbered test draws
# frames 9 and 10 too. FRAMES_WINDOW is a normally drawn frame.
FRAMES_TEST = "frames_test.cpp"
FRAMES_EVERY = 5
FRAMES_NUMBER = 10
FRAMES_WINDOW = 11
FRAMES_CHECKS = 29
FRAMES_HEAVY = 7        # for the behind run: one frame in seven is drawn and keeps the host busy while six pass (HEAVY_EVERY)
FRAMES_AT_ONCE = 3      # runs side by side
FRAMES_RUNS = (("headless", ("parts", "file", "number", "window")),
               ("vulkan", ("parts", "file", "behind", "number", "window")),
               ("vulkan-check", ("parts",)))
FrameRun = namedtuple("FrameRun", "backend kind mode frame_file env")


def watch_environment(folder, name, watch):
    """Clear the previous log and return a clean environment and log path. None runs headless."""
    env = {n: v for n, v in test_settings.fresh().items() if not n.startswith("WATCH_")}
    env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0")
    kept = folder / ("%s.log" % name)
    kept.unlink(missing_ok=True)
    if watch is not None:
        env.update(HALO2_PORT_GRAPHICS="vulkan", WATCH_LOG=str(kept), **watch)
        env.setdefault("LP_NUM_THREADS", "2")
        env["LD_LIBRARY_PATH"] = str(folder) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
        if "WATCH_CARDS" not in watch:
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
    return env, kept


def read_watch_log(path):
    """Read the faults, peak MB, allocations and failed calls written by vulkan_watch.c's write_log."""
    lines = path.read_text(errors="replace").splitlines() if path.exists() else []
    faults = [line for line in lines if line.startswith("REPORT ")]
    total = next((line for line in lines if line.startswith("TOTAL ")), "")
    # The room tests can use the peak even if the program stopped while writing the rest of the line.
    peak = re.search(r"\((\d+) MB\)", total)
    counts = re.search(r"made (\d+), failed calls (\d+)", total)
    most = float(peak[1]) if peak else 0.0
    if not peak or not counts:
        return faults, most, None
    return faults, most, (int(counts[1]), int(counts[2]))


def build_room_test(objs, log):
    """Build the backend with the test clock and link it with the window stubs. Return None on failure."""
    clock = str(OUT / "room_test_vulkan.o")
    help_objs = [str(OUT / (pathlib.Path(name).stem + ".o")) for name in ROOM_HELP]
    backend = str((GRAPHICS / "graphics_vulkan.c").relative_to(ROOT))
    jobs = [["-DPORT_VK_CLOCK=port_test_clock", "-c", backend, "-o", clock]]
    jobs.extend(["-c", str((GRAPHICS / name).relative_to(ROOT)), "-o", obj] for name, obj in zip(ROOM_HELP, help_objs))
    with concurrent.futures.ThreadPoolExecutor(len(jobs)) as pool:
        made = list(pool.map(lambda job: run(RUNTIME_CC + job, log), jobs))
    if any(p.returncode for p in made):
        return None
    parts = [clock if pathlib.Path(o).name == "graphics_vulkan.o" else o for o in objs]
    return build_test(ROOM_TEST, [ROOM_WINDOW] + help_objs + parts, log)


def run_room_jobs(folder, exe, log):
    """Run ordinary cases, then short waits, then cases limited by earlier peaks. Return None without Vulkan."""
    def one(job, room=None):
        name, part, watch = job
        env, kept = watch_environment(folder, name, watch)
        if room is not None:
            env["WATCH_MB"] = "%.1f" % room
        result = run_built(exe, log, env, name, words=part.split())
        faults, most, _ = read_watch_log(kept)
        return dict(result, faults=faults, most=most)

    # The driver compiles as it draws. Let it cache the code before testing short waits.
    got = {}
    limited = dict(ROOM_SMALL)
    by_name = {job[0]: job for job in ROOM_RUNS}
    for short in (False, True):
        jobs = [job for job in ROOM_RUNS if job[0] not in limited and ("HALO2_PORT_VULKAN_WAIT" in job[2]) == short]
        with concurrent.futures.ThreadPoolExecutor(WATCH_AT_ONCE) as pool:
            got.update(zip([job[0] for job in jobs], pool.map(one, jobs)))
    # Without Vulkan the picture still matches but the recovery check must fail.
    submit = got["submit"]
    if headless_fallback(submit) or (submit["status"] == 1 and "backend headless" in submit["output"].splitlines()
                                     and "done 1" in submit["output"].splitlines() and
                                     "FAIL submit the backend draws again after one refusal for want of memory" in submit["output"]):
        return None
    for name, enough in ROOM_SMALL:
        got[name] = one(by_name[name], got[enough]["most"] - WATCH_SHORT)
    return got


def check_room_runs(got, wrong):
    """Count passes and report failed checks, watch faults and incomplete runs in test order."""
    good = 0
    for name, _, _ in ROOM_RUNS:
        result = got[name]
        checks = [check for group in result["checks"].values() for check in group]
        good += sum(1 for state, _ in checks if state == "PASS")
        wrong += ["%s: %s" % (name, what) for state, what in checks if state != "PASS"]
        wrong += ["%s: %s" % (name, line) for line in result["faults"]]
        if result["status"] != 0 or not result["done"] or (name != "exit" and not checks):
            wrong.append("%s: ended with %s after %d checks" % (name, result["status"], len(checks)))
    return good


def check_room_diagnostics(got, wrong):
    """Check the cause and final summary of slow frames, the address warning and the quiet setting."""
    if "after the first hang, excluding hangs" not in got["hang-twice"]["output"]:
        wrong.append("hang-twice: the draw count must cover all non-hanging frames after the first hang")
    told = [line[len("stderr: "):] for line in got["told"]["output"].splitlines()
            if line.startswith("stderr: graphics: ") and "slow frame" in line]
    named = re.compile(r"graphics: a slow frame, \d+:\d\d into the run: \d{3,} ms, those before it \d+\. (\d+) ms the card's driver "
                       r"made (\d+) shaders? that nothing had drawn with before")
    if not any(m and int(m.group(1)) >= ROOM_TOLD * int(m.group(2)) for m in map(named.match, told)):
        wrong.append("told: no line names the shader: %s" % (told or "none at all"))
    if not told or not re.match(r"graphics: slow frames in this run: \d+ of \d+, the longest \d+ ms, .*\d+ ms shaders", told[-1]):
        wrong.append("told: no line sums the slow frames up at the end: %s" % (told[-1:] or "none at all"))
    if "short of addresses" not in got["addresses-few"]["output"]:
        wrong.append("addresses-few: the log does not say why the shapes were not made")
    if "slow frame" in got["told-off"]["output"]:
        wrong.append("told-off: a line about a slow frame, and none was asked for")


def picture_hashes(lines):
    """Keep the picture hashes in drawing order, including repeated pictures."""
    return [line for line in lines if line.startswith("hash ")]


def check_room_pictures(got, wrong):
    """Each pair of runs must print the same nonempty sequence of picture hashes."""
    for names in ROOM_SMALL + (("corners", "corners-none"), ("corners-full", "corners-none"), ("parts", "parts-one"),
                               ("parts", "parts-software"), ("many", "many-software"), ("blocks", "blocks-off"),
                               ("blocks-little", "blocks-off"), ("addresses-few", "addresses")):
        pictures = [picture_hashes(got[name]["output"].splitlines()) for name in names]
        if not pictures[0] or pictures[0] != pictures[1]:
            wrong.append("%s: another picture than %s: %s" % (names + (pictures,)))


def run_room_test(objs, log, report):
    """Check timing and memory shortages under the watch. Return 0 on success or without Vulkan."""
    folder = build_watch("room", log, report)
    if folder is None:
        return 1
    exe = build_room_test(objs, log)
    if exe is None:
        report.append("%s: did not build" % ROOM_TEST)
        return 1
    got = run_room_jobs(folder, exe, log)
    if got is None:
        report.append("time and too little memory (%s): NOT RUN: no Vulkan here" % ROOM_TEST)
        return 0
    wrong = []
    good = check_room_runs(got, wrong)
    check_room_diagnostics(got, wrong)
    check_room_pictures(got, wrong)
    report.append("time and too little memory (%s, %s): %d runs, %d checks pass, %d wrong" % (
        ROOM_TEST, WATCH_FILE, len(got), good, len(wrong)))
    report.extend("  FAIL room: %s" % line for line in wrong)
    return 1 if wrong else 0


def build_watch_programs(objs, log):
    """Build the tests and return a dictionary of executable paths by name.
    Return None if any build fails.

    WATCH_PROGRAMS and the two programs that draw levels use their source file names.
    "watch" is the ordinary build of watch_test.cpp.
    "late" starts the backend and device counters near the 32-bit limit.
    "soon" shortens the recovery delays for tests in which cards come and go.
    "places" builds levels_test.cpp with room for fewer shapes.
    """
    names = (WATCH_TEST,) + WATCH_PROGRAMS + (LEVELS_TEST, OWN_TEST)
    with concurrent.futures.ThreadPoolExecutor(WATCH_AT_ONCE) as pool:
        programs = dict(zip(names, pool.map(lambda test: build_test(test, objs, log), names)))
    if None in programs.values():
        return None

    def build_other(job):
        """a test's program with some of the port's files built with settings of their own"""
        name, sources, flags, test = job
        out = OUT / ("%s-%s" % (pathlib.Path(test).stem, name))
        other = dict((source + ".o", "%s_%s.o" % (out, source)) for source in sources)
        made = [run(RUNTIME_CC + flags + ["-c", str((GRAPHICS / (source + ".c")).relative_to(ROOT)), "-o", other[source + ".o"]],
                    log) for source in sources]
        made.append(run(LINK + [str(OUT / (pathlib.Path(test).stem + ".o"))] +
                        [other.get(pathlib.Path(o).name, o) for o in objs] + LINK_LIBS + ["-o", str(out)], log))
        return None if any(p.returncode != 0 for p in made) else out
    others = (("late", ("graphics_vulkan", "graphics_device"), WATCH_LATE, WATCH_TEST),
              ("soon", ("graphics_vulkan",), ["-DPORT_VK_AGAIN_SECOND=%d" % WATCH_SECOND], WATCH_TEST),
              ("places", ("graphics_vulkan",), WATCH_PLACES, LEVELS_TEST))
    with concurrent.futures.ThreadPoolExecutor(len(others)) as pool:
        programs.update(zip([job[0] for job in others], pool.map(build_other, others)))
    programs["watch"] = programs.pop(WATCH_TEST)
    return None if None in programs.values() else programs


def run_watched(folder, programs, job):
    """Run one test and return its exit status, output lines, watch faults and totals.

    The job gives the run name, command arguments and watch settings. None selects the headless device.
    The run name identifies the output files. If the first argument names a built program, run it
    with the remaining arguments. Otherwise pass all arguments to the watch program. Use the late
    build for hours and days and the soon build for other runs whose names start with soon-.
    """
    name, words, watch = job
    env, kept = watch_environment(folder, name, watch)
    if words[0] in programs:
        command = [programs[words[0]]] + words[1:]
    else:
        command = [programs["late" if words[0] in ("hours", "days") else "soon" if name.startswith("soon-") else "watch"]] + words
    if words[0] == "slept":
        # stopped once it says it is ready, for some seconds
        output = ""
        with subprocess.Popen([str(w) for w in command], cwd=ROOT, stdout=subprocess.PIPE, text=True, env=env) as p:
            for line in p.stdout:
                output += line
                if line.startswith("ready"):
                    time.sleep(0.3)
                    p.send_signal(signal.SIGSTOP)
                    time.sleep(WATCH_STOPPED)
                    p.send_signal(signal.SIGCONT)
        status = p.returncode
    else:
        output, errors, status = run_test_program(command, env)
        output += "".join("stderr: " + line + "\n" for line in errors.splitlines())
    (folder / ("%s.out" % name)).write_text(output)
    faults, most, counts = read_watch_log(kept)
    # Only complete totals count toward the watch's allocation and failure checks.
    if counts is None:
        most, counts = 0.0, (0, 0)
    made, failed = counts
    return dict(status=status, lines=output.splitlines(), faults=faults, most=most, made=made, failed=failed)


def watch_jobs(listed, waited, lost):
    """Return the runs whose settings are known before any test runs.
    Each entry gives the run name, command arguments and watch settings.
    Three runs set separate paths for shapes. "own" uses the file listed,
    "again-waited" uses waited and "listed-lost" uses lost.
    """
    jobs = [("inside", ["inside"], {}), ("carry", ["carry"], {}), ("two", ["two"], {}), ("hours", ["hours"], dict(ROOM_256)),
            ("days", ["days", WATCH_BLANKS], {}), ("days-headless", ["days", WATCH_BLANKS], None),
            ("kill", ["kill"], {}), ("kill-headless", ["kill"], None), ("full", ["full"], {}), ("room", ["room"], {}),
            ("room-300", ["room"], {"HALO2_PORT_VULKAN_TEXTURE_ROOM": "300"}), ("room-256", ["room"], dict(ROOM_256))]
    # a driver with one lock: report a view made while it draws
    jobs += [("fresh-headless", ["fresh"], None), ("fresh", ["fresh"], {"WATCH_LOCK": "1"})]
    jobs += [("stop-headless", ["stop", "marks"], None)]
    jobs += [("stop-%s" % what, ["stop", what], {"WATCH_SLOW": slow}) for what, slow in WATCH_STOPS]
    jobs += [("card-%d" % i, ["card"], {"WATCH_CARDS": cards}) for i, (cards, _) in enumerate(WATCH_CARDS)]
    jobs += [("lost-%d" % n, ["lost"], {"WATCH_LAZY": "1", "WATCH_FAIL": "vkQueueSubmit:%d:100000:-4" % n})
             for n in WATCH_LOST]
    jobs += [("again-headless", ["again"], None), ("slept", ["slept"], None)]
    jobs += [("again-%s" % name, ["again"] + words.split(),
              dict(watch, HALO2_PORT_SHAPES=str(waited)) if name == "waited" else dict(watch))
             for name, words, watch, _ in WATCH_AGAIN]
    jobs += [("soon-%s" % name, ["again"] + words.split(), dict(watch)) for name, words, watch, _, _ in WATCH_SOON]
    jobs += [(name, words, dict(watch)) for name, words, watch in WATCH_ENDS]
    jobs += [("soon-quits-%d" % i, ["work", 12, 12], {"MESA_SHADER_CACHE_DISABLE": "1"}) for i in range(WATCH_QUITS)]
    for seed, count in WATCH_WORK:
        jobs += [("work-%d-headless" % seed, ["work", seed, count], None), ("work-%d" % seed, ["work", seed, count], {}),
                 # (and the textures in blocks of a megabyte, so that places are taken, left and taken again)
                 ("work-%d-kinds" % seed, ["work", seed, count], {"WATCH_KINDS": "1", "WATCH_LAZY": "1",
                                                                  "HALO2_PORT_VULKAN_TEXTURE_BLOCKS": "1"})]
    jobs += [("work-%d" % seed, ["work", seed, count], {}) for seed, count in WATCH_ORDER]
    jobs += [(test, [test], dict(ROOM_256)) for test in WATCH_PROGRAMS]
    # with a volume of more layers than the host device takes
    jobs += [("layers", ["merge_test.cpp"], dict(ROOM_256, WATCH_LAYERS="4"))]
    # pipelines given back as soon as they may be, on a host device whose finished work shows late
    jobs += [("levels", [LEVELS_TEST, "levels", 2], {"WATCH_LAZY": "1", "HALO2_PORT_VULKAN_PIPELINES": "40,0"})]
    # pipelines so slow that a shape a draw asked for comes long after it; a level left early, pipelines
    # refused, and a device lost for good while a level's are being made
    jobs += [("levels-%s" % name, [LEVELS_TEST] + words, dict(watch, HALO2_PORT_VULKAN_OPEN_SHAPES="0"))     # (as on a card)
             for name, words, watch in WATCH_LEVELS]
    jobs += [("levels-away-%d" % after, [LEVELS_TEST, "away", after], dict(WATCH_AWAY_SLOW)) for after in WATCH_AWAY]
    jobs += [("levels-asked", ["places", "asked"], {"HALO2_PORT_VULKAN_OPEN_SHAPES": "0"})]
    jobs += [("levels-back-%s" % name, ["places", "back", kind, WATCH_BACK],
              {"HALO2_PORT_VULKAN_PIPELINES": "1,0", "HALO2_PORT_LEVEL_SHAPES_MOST": str(WATCH_BACK_MOST)})
             for name, kind in WATCH_BACK_KINDS]
    jobs += [("levels-menus", ["places", "menus", WATCH_BACK_LEVELS, WATCH_BACK],
              {"HALO2_PORT_VULKAN_PIPELINES": "1,0", "HALO2_PORT_LEVEL_SHAPES_MOST": str(WATCH_BACK_MOST)})]
    # (and with all of its materials drawn, more than its list may have)
    jobs += [("levels-back-%s-whole" % name, ["places", "back", kind, 100],
              {"HALO2_PORT_VULKAN_PIPELINES": "1,0", "HALO2_PORT_LEVEL_SHAPES_MOST": str(WATCH_BACK_FEW)})
             for name, kind in WATCH_BACK_KINDS]
    # the pipelines of the game's own passes, given back when unused and made again when a level comes
    jobs += [("own", [OWN_TEST, 1], {"WATCH_LAZY": "1", "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES,
                                     "HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_SHAPES": str(listed)})]
    # the driver says that the card is lost while the first clear with depth waits for the whole list: the wait ends
    jobs += [("listed-lost", [LEVELS_TEST, "part", 1],
              {"WATCH_FAIL": "vkCreateGraphicsPipelines:5:1:-4", "HALO2_PORT_SHAPES_WAIT": "1", "HALO2_PORT_OWN_SHAPES": "1",
               "HALO2_PORT_SHAPES": str(lost)})]
    # A 1.5 second wait with 120 ms added per pipeline. Even eight threads have time for only about 100
    # during the wait. Enable the list for the game's own passes without giving it a folder to write to.
    order = {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": "0",
             "HALO2_PORT_SHAPES": str(OUT / "no-folder" / "order.shapes")}
    jobs += [("levels-order", [LEVELS_TEST, "order"],
              dict(order, WATCH_SLOW="vkCreateGraphicsPipelines:120", HALO2_PORT_LEVEL_SHAPES="1.5"))]
    # Wait for all the game's own passes, including those used only in the menus.
    jobs += [("levels-order-ready", [LEVELS_TEST, "order"],
              dict(order, HALO2_PORT_SHAPES_WAIT="1", HALO2_PORT_LEVEL_SHAPES="60"))]
    return jobs


def watch_jobs_with_less(got):
    """the runs with less of the card's memory than the first ones took at most"""
    jobs = [("work-%d-room-%d" % (seed, i), ["work", seed, count],
             {"WATCH_MB": "%.1f" % (got["work-%d" % seed]["most"] - by if kind == "less" else got["work-%d" % seed]["most"] * by)})
            for seed, count in WATCH_WORK for i, (kind, by) in enumerate(WATCH_ROOMS)]
    # the full part with room for less than it takes at most: the backend goes on, its textures let go
    return jobs + [("full-%d" % i, ["full"], {"WATCH_MB": "%.1f" % (got["full"]["most"] - by)}) for i, by in enumerate(WATCH_FULL)]


def check_watch_room(got, check):
    """memory and the choice of a card: how many allocations, the room asked for, what too little of it does"""
    check(got["hours"]["made"] <= WATCH_IMAGES, "hours: %d allocations, over %d: textures made again" % (
        got["hours"]["made"], WATCH_IMAGES))
    for name, rooms in (("room", 1024), ("room-300", 300), ("room-256", 256)):
        check(any(line.startswith("note room for %d textures" % rooms) for line in got[name]["lines"]),
              "%s: not room for %d textures" % (name, rooms))
    check(any("a texture has more layers" in line for line in got["layers"]["lines"]), "layers: no texture had more than the device takes")
    for i, (cards, want) in enumerate(WATCH_CARDS):
        name = next((line for line in got["card-%d" % i]["lines"] if line.startswith("backend ")), "none")
        check(want in name, "of the devices %s: %s" % (cards, name))
    for i in range(len(WATCH_FULL)):
        result = got["full-%d" % i]
        check(result["failed"] > 0, "full-%d: nothing was refused" % i)
        check(not any("Vulkan backend off" in line for line in result["lines"]), "full-%d: the backend went off" % i)


def check_watch_levels(got, check):
    """levels whose pipelines come late, are refused, or are cut short: the lines levels_test.cpp prints"""
    def numbers(name, word):
        return [[int(n) for n in line.split()[1:]] for line in got["levels-" + name]["lines"] if line.startswith(word + " ")]
    # The late line gives the loop count, the number of entries that first use
    # a fallback pipeline, the number still using one at the end, the number of
    # build attempts at draws, and the number of pipelines released without a draw.
    # Allow as many unused releases as there are shapes the level never draws.
    late = numbers("late", "late")
    pauses = numbers("late", "pause")
    # One loading present and three drawn frames precede the loop.
    check(late and pauses == [[n] for n in range(FRAMES_PER_SEARCH, late[0][0] + 5, FRAMES_PER_SEARCH)],
          "levels-late: pauses before the wrong presents: %s" % pauses)
    check(late and late[0][0] > LATE_SEARCH_INTERVALS * FRAMES_PER_SEARCH and late[0][1] >= LEVELS_DRAWN and
          late[0][2] == late[0][3] == 0 and late[0][4] <= LEVELS_SHAPES - LEVELS_DRAWN,
          "levels-late: a shape made at its draw, or given back before it, or never made: %s" % late)
    # The searches of a repeated frame and the entries whose hashes did not match. That is about two for
    # each search, as a pipeline given back meanwhile is looked for in the whole table. Without the hints, the places where
    # keys were last found (PORT_VK_HINTS in vulkan/shaders.h), it is some 27. The limit of 8 lies between the two.
    searches = numbers("late", "searches")
    check(searches and searches[0][0] >= LEVELS_DRAWN and searches[0][1] < 8 * searches[0][0],
          "levels-late: draws go through the tables for a pipeline found before: %s" % searches)
    # The left line gives the last level's list size, the pipelines ready in time for the two levels
    # before it, and the pipelines released without a draw.
    left = numbers("left", "left")
    check(left and left[0][1] < 2 * left[0][0] - 2 * WATCH_THREADS and left[0][2] <= left[0][1] + 2 * WATCH_THREADS,
          "levels-left: more made of levels that were left than what was in hand: %s" % left)
    # Count both groups when the wait ends. If the level is short, allow the usual passes
    # and one more per possible worker.
    order = numbers("order", "order")
    ready = numbers("order-ready", "order")
    check(ready == [[LEVELS_SHAPES, OWN_PASSES]], "levels-order-ready: counts after all builds finished: %s" % ready)
    check(order and (order[0][0] >= LEVELS_SHAPES or order[0][1] <= OWN_USUAL + WATCH_THREADS),
          "levels-order: the game's less usual passes made before a level's shapes: %s" % order)
    # (the draws of a frame that the host device drew, before and after)
    for name in ("refused", "shaders", "place"):
        there = numbers(name, "refused")
        check(there and there[0][0] < there[0][1] == LEVELS_DRAWN, "levels-%s: what was refused once is not made: %s" % (name, there))
    # (the fewest draws of a frame that the host device drew, and the pipelines it refused)
    stood = numbers("stood", "stood")
    check(stood and stood[0][0] == LEVELS_DRAWN and stood[0][1] > 0,
          "levels-stood: a draw whose own pipeline was refused is not drawn with the open one: %s" % stood)
    # (the level's list size, entries that used a fallback, build attempts at draws)
    asked = numbers("asked", "asked")
    check(asked == [[LEVELS_SHAPES, LEVELS_OWN, 0]], "levels-asked: places on the list not used again: %s" % asked)

    # back_part prints two list sizes, then counts build attempts at draws for three groups of materials.
    first_list, return_list, same_materials, other_level, remaining = range(5)
    back = {name: numbers("back-" + name, "back") for name, _ in WATCH_BACK_KINDS}
    check(all(back.values()) and all(rows[0][first_list] == WATCH_BACK_MOST and
                                     rows[0][same_materials] == rows[0][other_level] == 0 for rows in back.values()),
          "levels-back: a level that came again made what was drawn before at its draws: %s" % back)
    whole = {name: numbers("back-%s-whole" % name, "back") for name, _ in WATCH_BACK_KINDS}
    check(all(whole.values()) and all(rows[0][first_list] == WATCH_BACK_FEW and rows[0][return_list] > WATCH_BACK_FEW
                                      and rows[0][same_materials] == 0 for rows in whole.values()),
          "levels-back: what was drawn past the end of a level's list made at its draws when it came again: %s" % whole)
    check(all(back.values()) and all(back[name][0][return_list] >= WATCH_BACK_MOST and
                                     back[name][0][remaining] <= LEVELS_SHAPES - WATCH_BACK_MOST
                                     for name in ("campaign", "shared")),
          "levels-back: a level gone on with at a later place has not its whole list: %s" % back)
    # (with the pipeline limit set to one, one of those may still be held)
    check(all(back.values()) and WATCH_BACK + 2 <= back["menus"][0][return_list] <= WATCH_BACK + 3,
          "levels-back: more made for the menus come again than what they drew and three beside it: %s" % back["menus"])
    # The menus start at the list limit, then keep a shorter list even as more levels come than have places.
    menus = numbers("menus", "menus")
    check(menus and menus[0][0] == WATCH_BACK_MOST and len(menus[0]) == 5 and max(menus[0][1:]) <= WATCH_BACK + 3,
          "levels-menus: the menus' short list lost after many levels: %s" % menus)
    # The threads line gives the number of threads when the level arrives and 0.6 seconds later.
    # The ends line gives whether the backend is on, the level's list size, and the number of
    # shapes made at two times after the loss.
    threads, ends = numbers("ends", "threads"), numbers("ends", "ends")
    check(threads and threads[0][1] < threads[0][0], "levels-ends: the level's threads are still there: %s" % threads)
    check(ends and ends[0][0] == 0 and ends[0][2] == ends[0][3] < ends[0][1],
          "levels-ends: shapes made after the device was lost for good: %s" % ends)


def check_watch_lost(got, check):
    """cards lost: the calls that failed, and what the log says, and does not say, of what came after"""
    for n in WATCH_LOST:
        check(got["lost-%d" % n]["failed"] > 0, "lost-%d: no call failed" % n)
    for name, _, _, said in WATCH_AGAIN:
        for line in said:
            check(any(line in l for l in got["again-%s" % name]["lines"]), "again-%s: the log does not say: %s" % (name, line))
    for name, _, _, said, never in WATCH_SOON:
        log_lines = [l for l in got["soon-%s" % name]["lines"] if l.startswith("stderr: graphics: ")]
        for line in said:
            check(any(line in l for l in log_lines), "soon-%s: the log does not say: %s" % (name, line))
        for line in never:
            check(not any(line in l for l in log_lines), "soon-%s: the log says: %s" % (name, line))


def check_watch_work(got, check):
    """Compare each random run's hash lines with the headless run for the same seed.
    Skip seeds that have no headless run. Return the number of runs with reduced
    memory in which the watch reports at least one failed call.
    """
    refused = 0
    for name, result in got.items():
        if not name.startswith("work-") or name.endswith("headless"):
            continue
        seed = name.split("-")[1]
        if "work-%s-headless" % seed not in got:
            continue
        want, have = picture_hashes(got["work-%s-headless" % seed]["lines"]), picture_hashes(result["lines"])
        at = next((i for i, (a, b) in enumerate(zip(want, have)) if a != b), min(len(want), len(have)))
        check(want and want == have, "%s: %d lines read, %d in the headless run, the first other: %s" % (
            name, len(have), len(want), have[at] if at < len(have) else "none"))
        refused += "-room-" in name and result["failed"] > 0
    return refused


def run_watch_test(objs, log, report):
    """watch_test.cpp, a run for each trouble, and other programs, through the stand-in for the host's Vulkan loader;
    returns 0 when the backend comes through every one of them, or without Vulkan"""
    folder = build_watch("watch", log, report)
    if folder is None:
        return 1
    programs = build_watch_programs(objs, log)
    if programs is None:
        report.append("%s: did not build" % WATCH_TEST)
        return 1

    def runs(jobs):
        with concurrent.futures.ThreadPoolExecutor(WATCH_AT_ONCE) as pool:
            return dict(zip([job[0] for job in jobs], pool.map(lambda job: run_watched(folder, programs, job), jobs)))

    listed = tuple(OUT / ("watch-%s.shapes" % name) for name in ("own", "waited", "lost"))

    def remove_watch_shapes():
        """Clear the three shape files shared by successive runs of this suite."""
        for path in listed:
            path.unlink(missing_ok=True)

    remove_watch_shapes()
    got = runs(watch_jobs(*listed))
    remove_watch_shapes()
    inside = got["inside"]
    if inside["status"] == 0 and "backend headless" in inside["lines"] and "done 0" in inside["lines"]:
        report.append("the backend in trouble (%s): NOT RUN: no Vulkan here" % WATCH_TEST)
        return 0
    if not any(line.startswith("backend vulkan") for line in inside["lines"]):
        report.append("FAIL inside: no backend reported (exit %s)" % inside["status"])
        return 1
    got.update(runs(watch_jobs_with_less(got)))
    wrong = []

    def check(good, what):
        if not good:
            wrong.append(what)
    # the parts' own checks, the runs that went wrong by themselves, and what the watch found
    for name, result in got.items():
        wrong.extend("%s: %s" % (name, line) for line in result["lines"] if line.startswith("FAIL "))
        check(result["status"] == 0, "%s: ended with %s" % (name, result["status"]))
        wrong.extend("%s: %s" % (name, line) for line in result["faults"])
    check(got["listed-lost"]["failed"] > 0 and any("is open again" in line for line in got["listed-lost"]["lines"]),
          "listed-lost: the card was not lost while the list was waited for, or did not come back")
    check_watch_room(got, check)
    check_watch_levels(got, check)
    check_watch_lost(got, check)
    refused = check_watch_work(got, check)
    # As many of the runs with less memory as there are seeds may finish without a refused call.
    check(refused >= len(WATCH_WORK) * (len(WATCH_ROOMS) - 1), "only %d of the runs with little memory were refused any" % refused)
    report.append("the backend in trouble (%s, %s): %d runs, %d checks pass, %d wrong; the most memory "
                  "at once %.0f MB, %d runs with less of it refused some and gave the same picture" % (
                      WATCH_TEST, WATCH_FILE, len(got), sum(line.startswith("PASS ") for r in got.values() for line in r["lines"]),
                      len(wrong), max(r["most"] for r in got.values()), refused))
    report.extend("  FAIL watch: %s" % line for line in wrong[:40])
    return 1 if wrong else 0


# Remove both the previous picture and its notes before a run.
def remove_frame_files(frame_file):
    for path in (frame_file, pathlib.Path(str(frame_file) + ".txt")):
        if path.exists():
            path.unlink()


# Save every frame the writer can take without waiting between files.
def prepare_frame_file(env, frame_file):
    env["HALO2_PORT_FRAME_FILE"] = str(frame_file)
    env["HALO2_PORT_FRAME_FILE_SECONDS"] = "0"


# Give the dummy window a private runtime folder and ask for the frame handed to it.
def prepare_frame_window(env, folder, frame_file, number):
    runtime_dir = OUT / "window-runtime" / folder
    if runtime_dir.exists():
        shutil.rmtree(runtime_dir)
    runtime_dir.mkdir(parents=True, mode=0o700)
    for name in WINDOW_CLEARED:
        env.pop(name, None)
    env.update(HALO2_PORT_WINDOW="1", HALO2_PORT_WINDOW_DRIVER=WINDOW_DRIVER, SDL_VIDEODRIVER=WINDOW_DRIVER,
               XDG_RUNTIME_DIR=str(runtime_dir), HALO2_PORT_GAMEPADS="0",
               HALO2_PORT_WINDOW_FRAME_FILE=str(frame_file), HALO2_PORT_FRAME_NUMBER=str(number))


# Prepare one run's settings and remove its old picture and notes.
def prepare_frame_run(clean, backend, kind):
    mode = "%s-%s" % (backend, kind)
    env = dict(clean)
    if backend != "headless":
        env["HALO2_PORT_GRAPHICS"] = "vulkan"
        env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
    if backend == "vulkan-check":
        env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
    frame_file = OUT / ("frames_test-%s.bmp" % mode)
    remove_frame_files(frame_file)
    if kind != "parts":
        env["HALO2_PORT_DRAW_FRAMES"] = str(FRAMES_HEAVY if kind == "behind" else FRAMES_EVERY)
    if kind in ("file", "behind", "number"):
        prepare_frame_file(env, frame_file)
    if kind == "number":
        env["HALO2_PORT_FRAME_NUMBER"] = str(FRAMES_NUMBER)
    if kind == "window":
        prepare_frame_window(env, "frames_test-" + mode, frame_file, FRAMES_WINDOW)
    return FrameRun(backend, kind, mode, frame_file, env)


# The dummy driver may be unavailable even when the drawing backend started.
def window_unavailable(lines):
    return any(line.startswith("stderr: port window") and "no window" in line for line in lines)


# Report a skip if the requested backend or window was unavailable.
def skip_unavailable_frame_run(run, lines, title, report):
    name = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
    if run.backend != "headless" and not name.startswith("vulkan"):
        report.append("%s (%s, %s): NOT RUN: no Vulkan here" % (title, FRAMES_TEST, run.mode))
        return True
    if run.kind == "window" and window_unavailable(lines):
        report.append("%s (%s, %s): NOT RUN: no window here" % (title, FRAMES_TEST, run.mode))
        return True
    return False


# Return the frame checks, the number that pass and whether the run succeeds.
# Success requires a clean exit, a completion message and exactly the expected checks, all passing.
# A numbered frame has a check of its own.
def check_all_frame_tests_passed(run, result):
    checks = result["checks"].get("frames", [])
    good = sum(1 for state, _ in checks if state == "PASS")
    wanted = FRAMES_CHECKS if run.kind == "parts" else 2 if "HALO2_PORT_FRAME_NUMBER" in run.env else 1
    fine = good == len(checks) == wanted and result["status"] == 0 and result["done"]
    return checks, good, fine


# Return the pass flag and a summary of frame and visibility counts.
# Only vulkan-check adds a requirement to the incoming flag. It must compare at least
# 30 frames with the software path and find no differences.
def check_vulkan_frames_match_software(backend, lines, fine):
    said = "; ".join([next((line for line in lines if line.startswith("frames: ")), "no count")] +
                     [line for line in lines if line.startswith("visibility reads: ")])
    compared = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines
                     if line.startswith("frames checked ")), [0, 0])
    if backend == "vulkan-check":
        said += "; frames compared %d, different %d" % tuple(compared)
        fine = fine and compared[0] >= 30 and compared[1] == 0
    return fine, said


# Check that the file matches its notes and a drawn frame after the first.
def check_file_is_later_drawn_frame(run, picture, frames):
    held, number, how = frame_file_known(run.frame_file, picture, frames, {})
    held = held and number > 1 and number % (FRAMES_HEAVY if run.kind == "behind" else FRAMES_EVERY) == 1
    return held, number, how


# Index each frame's width, height and checksum by its number.
def parse_frame_lines(lines):
    frames = {}
    for line in lines:
        match = re.fullmatch(r"frame (\d+) (\d+) (\d+) ([0-9a-f]{8})", line)
        if match:
            frames[int(match[1])] = (int(match[2]), int(match[3]), int(match[4], 16))
    return frames


# Check the size and checksum of the frame requested by number or handed to the window.
def check_picture_matches_requested_frame(number, picture, frames):
    return (picture is not None and number in frames and frames[number][:2] == picture[:2] and
            frames[number][2] == checksum(picture[2]))


# Compare the saved picture with the program's frame lines and describe the result.
def check_saved_frame(run, lines, fine):
    frames = parse_frame_lines(lines)
    picture = picture_rows(run.frame_file)
    if run.kind in ("file", "behind"):
        held, number, how = check_file_is_later_drawn_frame(run, picture, frames)
    else:
        number = int(run.env["HALO2_PORT_FRAME_NUMBER"])
        held = check_picture_matches_requested_frame(number, picture, frames)
        how = ""
    fine = fine and held
    if held:
        # Both paths compare dimensions and a checksum. Neither reads a second copy of the pixels.
        said = "%s matches drawn frame %d in size and checksum" % (
            "the file" if run.kind != "window" else "the window picture", number)
    elif how.startswith("FAILS"):
        said = how
    else:
        said = "FAILS (frame %d, %s)" % (number, "no file" if picture is None else "%08x" % checksum(picture[2]))
    return fine, said


# Report one run's checks and remove its picture after comparison.
def report_frame_run(run, result, title, report):
    lines = result["output"].splitlines()
    if result["status"] == 0 and result["done"] and skip_unavailable_frame_run(run, lines, title, report):
        return 0
    checks, good, fine = check_all_frame_tests_passed(run, result)
    if run.kind == "parts":
        fine, said = check_vulkan_frames_match_software(run.backend, lines, fine)
    else:
        fine, said = check_saved_frame(run, lines, fine)
    report.append("%s (%s, %s): %d checks pass, %d fail; %s" % (
        title, FRAMES_TEST, run.mode, good, len(checks) - good, said))
    for state, what in checks:
        if state != "PASS":
            report.append("  FAIL frames: %s" % what)
    if not fine:
        if result["status"] != 0 or not result["done"]:
            report.append("%s (%s): stopped early or failed (exit %s)" % (FRAMES_TEST, run.mode, result["status"]))
        elif run.kind == "parts" and len(checks) != FRAMES_CHECKS:
            report.append("%s (%s): %d checks, not the %d it has" % (FRAMES_TEST, run.mode, len(checks), FRAMES_CHECKS))
    if run.frame_file.exists():
        run.frame_file.unlink()   # (its frame is compared; the game's pictures are not in it)
    return 0 if fine else 1


def run_frames_test(objs, log, report):
    """Run the ten frames_test.cpp cases and report them in order. Return 0 if all checks and pictures match,
    skipping runs without the Vulkan backend or window they need."""
    status = 0
    clean = test_settings.fresh()
    clean["HALO2_PORT_RASTER_THREADS"] = "4"
    title = "frames left out"
    exe = build_test(FRAMES_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % FRAMES_TEST)
        return 1
    runs = [prepare_frame_run(clean, backend, kind) for backend, kinds in FRAMES_RUNS for kind in kinds]
    with concurrent.futures.ThreadPoolExecutor(FRAMES_AT_ONCE) as pool:
        results = list(pool.map(lambda run: run_built(exe, log, run.env, run.mode), runs))
    for run, result in zip(runs, results):
        if report_frame_run(run, result, title, report):
            status = 1
    return status


def run_behind_test(objs, log, report):
    """Run behind_test.cpp once for the frame file and once for the window.
    Return 0 if the checks pass and each saved picture matches the expected frame's size and checksum.
    Skip the window run if no window is available. See BEHIND_TEST above for the
    frame each picture must match and behind_test.cpp for its three passes.
    """
    file_picture = OUT / "behind_test-file.bmp"
    remove_frame_files(file_picture)
    exe = build_test(BEHIND_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % BEHIND_TEST)
        return 1
    status = 0
    for mode, frame_file in (("file", file_picture), ("window", OUT / "behind_test-window.bmp")):
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "1"
        if mode == "file":
            prepare_frame_file(env, frame_file)
        else:
            remove_frame_files(frame_file)
            prepare_frame_window(env, "behind_test", frame_file, BEHIND_WINDOW_FRAME)
        result = run_built(exe, log, env, mode)
        lines = result["output"].splitlines()
        if mode == "window" and result["status"] == 0 and result["done"] and window_unavailable(lines):
            report.append("frames handed on while the drawing is behind (%s, window): NOT RUN: no window here" %
                          BEHIND_TEST)
            continue
        frames = parse_frame_lines(lines)
        picture = picture_rows(frame_file)
        if mode == "file":
            held, number, how = frame_file_known(frame_file, picture, frames, {})
            held = held and number >= BEHIND_FIRST
        else:
            number = BEHIND_WINDOW_FRAME
            held = check_picture_matches_requested_frame(number, picture, frames)
            how = "" if held else "FAILS (%s)" % ("no file" if picture is None else "%08x, its frame line %08x" % (
                checksum(picture[2]), frames.get(number, (0, 0, 0))[2]))
        checks = result["checks"].get("behind", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        waited = "; ".join([line for line in lines if re.match(r"^(behind \d|locks behind: )", line)] or ["no count"])
        fine = held and good == len(checks) == BEHIND_CHECKS and result["status"] == 0 and result["done"]
        report.append("frames handed on while the drawing is behind (%s, %s): %s; %d checks pass, %d fail (%s)" % (
            BEHIND_TEST, "the frame file" if mode == "file" else "the window",
            "size and checksum match frame %d" % number if held else
            how if how.startswith("FAILS") else "FAILS (frame %d, before the second pass)" % number,
            good, len(checks) - good, waited))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL behind: %s" % what)
        if not fine:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s (%s): stopped early or failed (exit %s)" % (BEHIND_TEST, mode, result["status"]))
        if frame_file.exists():
            frame_file.unlink()   # (its frame is compared; the game's pictures are not in it)
    return status
