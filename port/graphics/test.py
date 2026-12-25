#!/usr/bin/env python3
"""port/graphics/test.py: builds the port's headless graphics device (the
graphics calls under port/graphics/), builds its test program the way the
game's objects are built (clang for the Microsoft ABI in ELF objects, the
platform layer's <xtl.h>), links them, runs the test, and counts the calls
whose checks all pass.

Run from the worktree root, with Python 3 and clang (no Wine):

    python3 port/graphics/test.py                # build, screen, test
    python3 port/graphics/test.py --compat DIR   # with another compiler layer

With a compiler layer that compiles the game's C headers (--compat), it
also runs game_graphics_test.cpp: the game's own texture, palette and
push buffer code (two src/ files) linked with the device.

Since round 358 it also runs host/program_test.c, the vertex stage on
random vertex programs, four vertices at once and one at a time, each
compared with the words' interpreter bit for bit.

It also runs record_test.cpp, the push recorder's checks (what the game
writes into the push buffer itself, recorded when HALO2_PORT_PUSH_RECORD
names a file), and frame_test.cpp, the frame's pixels (the clear within
the viewport, the game's own writes into the back buffer, the frame
presented), draw_test.cpp, the first geometry (immediate primitives
through the game's own built-in vertex program, drawn by the software
rasteriser and by the Vulkan pipeline) and pixel_test.cpp, the pixel
stage (textures, the game's pixel program words, the alpha test, the
blend, the cull mode, drawn as the game draws its loading text): once on the headless device and once with the Vulkan drawing
backend on (HALO2_PORT_GRAPHICS=vulkan, on the host's software Vulkan
device unless HALO2_PORT_VULKAN_DEVICE names another; a third run adds
the backend's own check, HALO2_PORT_GRAPHICS_CHECK, and a fourth the
check with the host device's blend, HALO2_PORT_VULKAN_HOST_BLEND, as a
host without ordered reads of its colour attachment has it), each run writing
one frame to a file; the files must be byte-identical and hold the
frame the test computed itself (draw_test.cpp also prints a checksum of
a frame of triangles with corners anywhere, which must be the same in
every run: the headless device is the Vulkan pipeline's reference). A host with no Vulkan device gets a line
saying the second run was not made (--require-vulkan makes that a
failure). Since round 350 the device hands each presented frame to the
port's window (port/window, off unless HALO2_PORT_WINDOW is 1): every
run above has no window switch, and each frame test says the window was
off, showed no frame and loaded nothing; two more runs of each (headless
and Vulkan) turn the window on, on the window library's dummy video
driver with no display in the environment, so nothing reaches a screen,
and check it showed every presented frame and that the frame file is
still the same bytes. water_test.cpp draws the game's water (round 376)
on both paths and with the check. levels_test.cpp draws levels one after
another, their shapes made from their materials before the first frame
(round 377). own_test.cpp draws with each of the game's own passes, those no
material names (round 378). watch_test.cpp runs the backend through
a stand-in for the host's Vulkan loader that watches it and can lose the
graphics card under it, and one of its runs is stopped for some seconds
from here, as a PC that sleeps stops it. And it runs two screens: every name the device defines for the game is
one the game's source uses, and each one's symbol is the one a game object
compiled with the platform headers references (name, calling convention,
argument bytes). Output goes to build/port/graphics/ (objects, the
program, its output, summary.txt).
"""

import argparse
import concurrent.futures
import importlib.util
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
GRAPHICS = ROOT / "port" / "graphics"
OUT = ROOT / "build" / "port" / "graphics"
sys.path.append(str(ROOT / "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
# the one setting of the caller's these tests take: the host device they run on
KEPT_SETTINGS = ("HALO2_PORT_VULKAN_DEVICE",)

TESTS = ["device_test.cpp"]

# the push recorder's test (graphics_record.c, on with
# HALO2_PORT_PUSH_RECORD): its checks are the recorder's, not a call's
RECORD_TESTS = ["record_test.cpp"]

# round 358: host C tests of the device's own parts, one folder down (so
# port/link.py, which links every C file one level under port/, never
# takes them into the game), built with the device's command and linked
# with its objects: host/program_test.c runs random vertex programs (every
# operation, NaNs and infinities among the values) four vertices at once
# and one at a time with the vertex plan's check on, which compares every
# vertex with the words' interpreter bit for bit. Round 359: host/lod_test.c
# runs the Vulkan backend's levels of detail on the flat stages alone
# (port_vulkan_flat_lods) on random triangles against the old way
# (port_pixel_lods on every stage). Lane 7's round 348: host/limits_test.c
# runs the device at its limits (the end of the memory, no room, textures
# released while set, no thread, notes from four threads). Each test's
# checks are of its kind
# (the second word of its PASS and FAIL lines), its counts on the line
# that starts with its counts' words, and its line of the report has its
# title
HOST_TESTS = ["host/program_test.c", "host/lod_test.c", "host/wide_test.c",
              "host/stream_test.c", "host/limits_test.c"]
HOST_TEST_LINES = {"host/program_test.c": ("program", "random programs ", "vertex stage on random programs"),
                   "host/lod_test.c": ("lod", "random triangles ",
                                       "levels of detail on the flat stages alone on random triangles"),
                   "host/wide_test.c": ("wide", "random records ",
                                        "triangles' records in one pass on random triangles"),
                   "host/stream_test.c": ("stream", "random streams ",
                                          "vertex streams read into the vertex stage's rows on random attributes"),
                   "host/limits_test.c": ("limits", "limits checked ", "the device at its limits")}

# the frame's pixels (graphics_target.c and the Vulkan drawing backend,
# graphics_vulkan.c): run on the headless device and with the backend on.
# Each run writes the frame with this number (the fourth the test
# presents: every byte value in every channel, and the game's pixels)
FRAME_TESTS = ["frame_test.cpp", "draw_test.cpp", "pixel_test.cpp"]

# round 370: the frames handed on while the drawing threads are behind
# (behind_test.cpp), on the headless device with one drawing thread: once
# with the frame file's frames (every one the writer can take: no interval)
# and once with the window on (its driver that shows nothing) and the
# window's frame BEHIND_WINDOW_FRAME written. The file left must be a frame
# of the test's second pass (from BEHIND_FIRST on: drawn with no lock, each
# present at once after the draws are queued), byte for byte: a copy
# handed on before it is whole holds another frame's pixels. The test's own
# checks say that a present did wait
BEHIND_TEST = "behind_test.cpp"
BEHIND_FIRST = 5
BEHIND_WINDOW_FRAME = 5

# round 370: the triangles left out because they lie outside the draw's
# rectangle (outside_test.cpp): on the headless device, on the backend, and
# there with the backend's check, whose memory's twin of each draw is made
# with every triangle (a presented frame that differs is said so)
OUTSIDE_TEST = "outside_test.cpp"
OUTSIDE_MODES = ("headless", "vulkan", "vulkan-check")

# round 373: the stipple pattern's holes (stipple_test.cpp), on the
# headless device, on the backend and there with its check. While
# graphics_raster.c draws the holes too (lane 2's part), the headless run
# says so and the run with the check waits for it
STIPPLE_TEST = "stipple_test.cpp"
STIPPLE_MODES = ("headless", "vulkan", "vulkan-check")
STIPPLE_CHECKS = {"headless": 5, "vulkan": 6, "vulkan-check": 5}   # a draw with no pixel stage: the backend's run alone
STIPPLE_FRAMES = 60     # presented in the run with the check, at least

# passes that ask for an equal depth (depth_test.cpp): on the headless
# device; on the backend with the 24-bit depth and with the floating-point
# one; and on each of those with the shaders' divisions made as a card with
# no divider makes them, in every program or in one of two. Every run must
# leave no pixel undrawn by its equal pass, and the same depth words as the
# headless run where the mode's divisions leave them the same (DEPTH_SAME)
DEPTH_TEST = "depth_test.cpp"
DEPTH_FLOAT = {"HALO2_PORT_VULKAN_DEPTH_FLOAT": "1"}
DEPTH_MODES = (("headless", None), ("vulkan", {}), ("vulkan-float", DEPTH_FLOAT),
               ("vulkan-reciprocal", {"HALO2_PORT_VULKAN_DIVISION": "reciprocal"}),
               ("vulkan-float-reciprocal", dict(DEPTH_FLOAT, HALO2_PORT_VULKAN_DIVISION="reciprocal")),
               ("vulkan-some", {"HALO2_PORT_VULKAN_DIVISION": "reciprocal-some"}),
               ("vulkan-float-some", dict(DEPTH_FLOAT, HALO2_PORT_VULKAN_DIVISION="reciprocal-some")),
               ("vulkan-float-check", dict(DEPTH_FLOAT, HALO2_PORT_GRAPHICS_CHECK="1")))
# the software path's loops: each band drawn a pixel at a time and eight (or four) side by side, and compared
DEPTH_SOFT_MODES = (("headless-eight", "check"), ("headless-four", "check4"))
DEPTH_CHECKS = 6
DEPTH_FRAMES = 10       # presented in the run with the check

# round 376: the game's water (water_test.cpp): texture mode 6 and the
# textures of pairs of bytes, on the headless device, on the backend and
# there with its check; every path makes the same pictures. A software path
# that does not read the mode (lane 2's part) is reported and no failure
WATER_TEST = "water_test.cpp"
WATER_MODES = ("headless", "vulkan", "vulkan-check")
WATER_CHECKS = 6
# the backend under the graphics loader's checking layer (run_layer_test), which comes for 64-bit programs alone: some
# of the tests above built for 64 bits, where the console's 32-bit words keep their size and the memory the tests ask
# for stays below 4 GB, so that the game's 32-bit addresses hold. (name, test, its words, the run's settings)
LAYER_START = "host/layer_start.c"
LAYER_TARGET = ["--target=x86_64-linux-gnu", "-O1", "-g", "-w", "-fno-pic"]
LAYER_CC = ["clang", "-std=c99"] + LAYER_TARGET
LAYER_CXX = ["clang++", "-std=gnu++11", "-fms-extensions", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
             "-fshort-wchar", "-fno-builtin", "-DGAME_BUILD=1"] + LAYER_TARGET
LAYER_WORDS = {"DWORD": "unsigned int", "LONG": "int", "HRESULT": "int"}
# what the game's own C++ names are here
LAYER_NAMES = {"_ZN3D3D18MakeRequestedSpaceEjj": "?MakeRequestedSpace@D3D@@YGPCKKK@Z",
               "_ZN3D3D7CDevice17m_PushSegmentSizeE": "?m_PushSegmentSize@CDevice@D3D@@2KA",
               "_ZN3D3D8SetFenceEj": "?SetFence@D3D@@YGKK@Z"}
# the tests name some of the C library's calls themselves, with 32-bit sizes, so its own headers stay out
LAYER_STRING = """#pragma once
extern "C" void *memcpy(void *to, const void *from, unsigned long size) throw();
extern "C" void free(void *block) throw();
"""
LAYER_STRING_MORE = LAYER_STRING + 'extern "C" int memcmp(const void *a, const void *b, unsigned long size) throw();\n'
LAYER_RUNS = (("pixels", "pixel_test.cpp", [], {}),
              ("pixels-checked", "pixel_test.cpp", [], {"HALO2_PORT_GRAPHICS_CHECK": "1"}),
              ("pixels-host-blend", "pixel_test.cpp", [], {"HALO2_PORT_VULKAN_HOST_BLEND": "1"}),
              ("water", "water_test.cpp", [], {}),
              ("merge", "merge_test.cpp", [], {"HALO2_PORT_VULKAN_TEXTURE_ROOM": "256"}),
              ("levels", "levels_test.cpp", ["levels", 2], {"HALO2_PORT_VULKAN_OPEN_SHAPES": "0",
                                                            "HALO2_PORT_VULKAN_PIPELINES": "96,0"}))
LAYER_MESSAGE = re.compile(r"^((?:VUID|SYNC|UNASSIGNED)-[\w-]+)", re.M)
LAYER_AT_ONCE = 3
WATER_FRAMES = 14       # the rule's, the six random ones, four with a texture that was drawn into, three with shared memory
WATER_PICTURES = 9      # (the four have one picture, the three one sum and the shared memory's)
# textures seen at a slant, read several times along it (spread_test.cpp):
# the software path, the same with one read, the backend, and the backend
# with its check: as it is, with the levels' numbers settled in the shaders,
# with all of a stage's numbers from the uniform buffer, and with the exact
# quotients a card gets
SPREAD_TEST = "spread_test.cpp"
SPREAD_MODES = {"headless": {}, "one-read": {"HALO2_PORT_PIXEL_SPREAD": "0"}, "vulkan": {}, "vulkan-check": {},
                "vulkan-check-settled": {"HALO2_PORT_VULKAN_OPEN_SHAPES": "0"},
                "vulkan-check-uniform": {"HALO2_PORT_VULKAN_FIXED_STATE": "0"},
                "vulkan-check-card": {"HALO2_PORT_VULKAN_DIVISION": "card"},
                "vulkan-check-one-read": {"HALO2_PORT_PIXEL_SPREAD": "0"}}
# the test's part that holds each pixel to the mean of its reads worked out in the test (the word "mean"), and the frames
# drawn after it
SPREAD_MEAN = {"headless-mean": {}, "vulkan-check-mean": {}}
SPREAD_FRAMES, SPREAD_FEW = 6, 2
SPREAD_FEWER = {"vulkan-check-card": 2, "vulkan-check-uniform": 3}     # the driver takes longest for these shaders

# random colour programs, blends and alpha tests (combine_test.cpp): the
# backend's bytes have to be the software path's for every pixel
COMBINE_TEST = "combine_test.cpp"
COMBINE_MODES = {"headless": {}, "vulkan": {}, "vulkan-check": {"HALO2_PORT_GRAPHICS_CHECK": "1"}}
COMBINE_FRAMES = 8

# the least card the interface's specification allows (host/vulkan_watch.c's
# WATCH_LEAST), alone and with its queues in families: the tests whose
# pictures must stay the headless device's there
LEAST_TESTS = ("draw_test.cpp", "pixel_test.cpp", "twosided_test.cpp", "water_test.cpp")
LEAST_TOLD = {"least": "card counts 0 computes 1", "families": "card counts 0 computes 1", "draws": "card counts 0 computes 0"}
LEAST_BLENDS = ("pixel_test.cpp", "10")      # the frame of every blend
LEAST_CARDS = {"least": {"WATCH_LEAST": "1"}, "families": {"WATCH_LEAST": "1", "WATCH_FAMILIES": "draws,both"},
               "draws": {"WATCH_LEAST": "1", "WATCH_FAMILIES": "draws"}}
# a real card's driver open without its card, for its shaders' compiler and
# what it promises (host/vulkan_watch.c's WATCH_NODRAW): the driver's file, the
# setting that opens it so, the generations of cards, and the tests whose
# shapes it makes (their pictures are nothing: only the making is looked at)
CARDLESS_DRIVER = ("radeon_icd*.json", "RADV_FORCE_FAMILY", ("polaris10", "vega10", "navi10", "navi21", "navi31", "gfx1201"))
CARDLESS_FOLDERS = ("/usr/share/vulkan/icd.d", "/etc/vulkan/icd.d", "/usr/local/share/vulkan/icd.d")
CARDLESS_TESTS = {"pixel_test.cpp": 100, "draw_test.cpp": 5, "water_test.cpp": 200}    # shapes at least

# what hangs on a quotient of the pixel stage (division_test.cpp): places on the lines between texels, levels half-way
# between two, a shadow at its own depth. The backend as it is, with the exact quotients a card gets, and as a card that
# multiplies by the reciprocal; settled shapes, open ones, and the numbers from the uniform buffer
DIVISION_TEST = "division_test.cpp"
DIVISION_KINDS = 14
DIVISION_MODES = {"headless": None, "vulkan": {}, "vulkan-card": {"HALO2_PORT_VULKAN_DIVISION": "card"},
                  "vulkan-reciprocal": {"HALO2_PORT_VULKAN_DIVISION": "reciprocal"},
                  "vulkan-reciprocal-settled": {"HALO2_PORT_VULKAN_DIVISION": "reciprocal", "HALO2_PORT_VULKAN_OPEN_SHAPES": "0"},
                  "vulkan-reciprocal-uniform": {"HALO2_PORT_VULKAN_DIVISION": "reciprocal", "HALO2_PORT_VULKAN_FIXED_STATE": "0"},
                  "vulkan-reciprocal-check": {"HALO2_PORT_VULKAN_DIVISION": "reciprocal", "HALO2_PORT_GRAPHICS_CHECK": "1"}}

# three made-up cards that answer as the usual ones of the three big makers do (host/vulkan_watch.c's WATCH_CARD), and
# one whose first kind of memory the processor sees is not coherent (WATCH_STALE): the same tests, the same pictures
MADE_CARDS = {"green": {"WATCH_CARD": "green"}, "red": {"WATCH_CARD": "red"}, "blue": {"WATCH_CARD": "blue"},
              "stale": {"WATCH_CARD": "blue", "WATCH_STALE": "1"}}
MADE_TESTS = ("draw_test.cpp", "pixel_test.cpp", "twosided_test.cpp", "water_test.cpp")
MADE_BLENDS = ("pixel_test.cpp", "10")       # the frame of every blend: a card with no ordered read blends by itself
MADE_DEVICE = "watch"                        # each of them is called "watch" and its colour
# (the driver behind these compiles when it first draws, which counts as the card's silence: they may be silent as long
# as the processor's own may. And that driver divides exactly, which no card promises: they divide by the reciprocal)
MADE_CARD = {"HALO2_PORT_VULKAN_WAIT": "120", "HALO2_PORT_VULKAN_DIVISION": "reciprocal"}
# what a player is told, and what draws, when the drawing cannot start as asked (TOLD_TEST behind the stand-in): the
# stand-in's and the port's settings, parts of the lines the log must have, and whether a card draws in the end.
# "empty": the loader's file is there and is no library, as on a PC with no Vulkan at all. (A card lost while it
# draws is WATCH_AGAIN's.)
TOLD_TEST = "draw_test.cpp"
TOLD_RUNS = (
    ("no loader", {"empty": "1"}, ("Vulkan backend off, the processor draws from here on, which is slow: the host "
      "has no Vulkan loader", "Install the graphics card's current driver"), 0),
    ("no driver", {"WATCH_FAIL": "vkCreateInstance:1:9:-9"},
     ("Vulkan backend off, the processor draws from here on, which is slow: no Vulkan instance: the loader found no driver it can use: the "
      "graphics card's driver is missing, too old for Vulkan, or has no part for 32-bit programs (the loader's result -9)",),
     0),
    ("no device", {"WATCH_FAIL": "vkEnumeratePhysicalDevices:1:9:0"},
     ("Vulkan backend off, the processor draws from here on, which is slow: the host has no Vulkan device",), 0),
    ("a driver that does not start", {"WATCH_FAIL": "vkCreateDevice:1:9:-3"},
     ("Vulkan backend off, the processor draws from here on, which is slow: the Vulkan device could not be opened: the driver could not "
      "start; if it comes again after a restart of the PC, install it anew (the loader's result -3)",), 0),
    ("two cards", {"WATCH_CARDS": "integrated,discrete"},
     ("graphics: 2 Vulkan devices: watch integrated (a card in the processor), watch discrete (a card of its own); "
      "taken: watch discrete (HALO2_PORT_VULKAN_DEVICE with a part of a name takes another)",
      "Vulkan backend on (watch discrete)"), 1),
    ("two cards and the other chosen", {"WATCH_CARDS": "integrated,discrete", "HALO2_PORT_VULKAN_DEVICE": "integrated"},
     ("taken: watch integrated, the first that HALO2_PORT_VULKAN_DEVICE names", "Vulkan backend on (watch integrated)"), 1),
    ("two cards and a name neither has", {"WATCH_CARDS": "integrated,discrete", "HALO2_PORT_VULKAN_DEVICE": "nvidia"},
     ("graphics: 2 Vulkan devices: watch integrated (a card in the processor), watch discrete (a card of its own); none "
      "has the name HALO2_PORT_VULKAN_DEVICE asks for (nvidia): write a part of one of these names there",
      "Vulkan backend off, the processor draws from here on, which is slow: no Vulkan device has the name "
      "HALO2_PORT_VULKAN_DEVICE asks for. Take that setting out, and the game chooses a card"),
     0),
    ("two cards and the first cannot be opened", {"WATCH_CARDS": "integrated,discrete", "WATCH_BROKEN": "discrete"},
     ("taken: watch discrete", "watch discrete cannot be used", "the next graphics card is tried",
      "Vulkan backend on (watch integrated)"), 1))
# the rules of the interface's specification that the stand-in holds, each broken once by host/rules_test.c: the
# rule's name, the card the stand-in plays for it, and what the stand-in must report (None: nothing at all; a
# number: what the call in question must give back, a card's refusal)
RULES_TEST = "host/rules_test.c"
RULES = (
    [("clean", card, None) for card in ({}, {"WATCH_CARD": "green"}, {"WATCH_CARD": "red"}, {"WATCH_CARD": "blue"},
                                        {"WATCH_LEAST": "1"}, {"WATCH_CARD": "green", "WATCH_STALE": "1"})] +
    [("stale_kept", {"WATCH_STALE": "1"}, None), ("stale_kept", {"WATCH_STALE": "1", "WATCH_CARD": "red"}, None),
     ("buffer_gone", {}, "a copy: a buffer that is gone"), ("image_gone", {}, "a barrier: an image that is gone"),
     ("memory_gone", {}, "a buffer used whose memory is gone"), ("no_memory", {}, "a buffer used that lies in no memory"),
     ("view_of_gone", {}, "a view made of an image that is gone"), ("fence_gone", {}, "a wait: a fence that is gone"),
     ("map_twice", {}, "memory mapped that is mapped already"), ("map_past", {}, "memory mapped past its end"),
     ("unmap_unmapped", {}, "memory unmapped that is not mapped"), ("put_twice", {}, "a buffer put into memory twice"),
     ("put_unasked", {}, "a buffer put into memory before its requirements were asked"),
     ("put_askew", {}, "a buffer at a place in its memory that its alignment does not allow"),
     ("put_short", {}, "a buffer that does not fit in its memory"),
     ("kind_wrong", {"WATCH_CARD": "green"}, "an image in a kind of memory its requirements do not allow"),
     ("one_piece", {"WATCH_CARD": "green"}, "an image and a buffer in one piece of memory"),
     ("stale_unflushed", {"WATCH_STALE": "1"}, "what the processor wrote there was not flushed"),
     ("stale_unseen", {"WATCH_STALE": "1"}, "the processor never asked to see what was written"),
     ("read_unwritten", {}, "a copy out of an image that nothing was written to"),
     ("content_given_up", {}, "whose content a change of layout gave up"),
     ("part_alone", {}, "a barrier of one part alone of a depth and stencil image"),
     ("both_parts", {}, "a copy of both parts of a depth and stencil image at once"),
     ("part_of_levels", {}, "a barrier of a part of an image"),
     ("access_of_no_stage", {}, "a barrier's source names an access its stages never make"),
     ("layout_not_made_for", {}, "a barrier to layout 5 of an image that was not made for it"),
     ("layout_of_its_own", {}, "a new image in a layout of its own"),
     ("copy_not_made_for", {}, "a copy from a buffer or into an image that was not made for it"),
     ("copy_wrong_layout", {}, "a copy into an image in a layout that is not for it"),
     ("format_missing", {"WATCH_CARD": "red"}, "an image of a format this card has not (129)"),
     ("format_missing", {"WATCH_CARD": "red"}, -11),
     ("format_use", {}, "an image for a use its format has not on this card"),
     ("slant", {}, "a sampler that reads along a slant, a feature the device was not opened with"),
     ("samplers", {"WATCH_CARD": "green"}, "more samplers at once than this card makes (4000)"),
     ("exact_count", {}, "an exact count of pixels, a feature the device was not opened with"),
     ("query_past", {}, "a query past its pool's count"),
     ("capability", {}, "a shader's capability, a feature the device was not opened with"),
     ("group", {"WATCH_LEAST": "1"}, "a compute shader's group of more invocations than this card runs (256)"),
     ("joined", {}, "a shader's sum, product or quotient that a card may join with another (instruction 129, stage 5)"),
     ("own_step", {}, None),
     ("sets", {"WATCH_LEAST": "1"}, "a pipeline layout of more sets than this card binds (5)"),
     ("pushed", {"WATCH_CARD": "red"}, "a pipeline layout of more bytes of push constants than this card takes (132)"),
     ("unbound", {}, "a dispatch with no pipeline bound"),
     ("empty_place", {}, "a set bound with a texture's place empty"),
     ("corners", {"WATCH_LEAST": "1"}, "a pipeline reads its corners past what this card takes (17 buffers of 16"),
     ("stale_askew", {"WATCH_STALE": "1"}, "memory flushed from a place or for a size that is no multiple of 256 bytes"),
     ("pool_sets", {}, "a set asked of a pool that has no room for one more (made for 1)"), ("pool_sets", {}, -1000069000),
     ("pool_room", {}, "a set asked of a pool that has no room for its descriptors (made for 1 of that type)"),
     ("pool_room", {}, -1000069000), ("pool_kept", {}, None), ("pool_kept", {}, 0),
     ("pass_keeps_nothing", {}, "a pass keeps what an image in no layout holds"),
     ("pass_access", {}, "a pass's order with what is before names an access its stages never make"),
     ("not_ended", {}, "a command buffer given that was not ended"), ("not_ended", {}, -3),
     ("not_begun", {}, "a command buffer ended that was not begun"),
     ("given_twice", {"WATCH_LAZY": "1"}, "a command buffer given while its last commands are out"),
     ("left_open", {}, "the program ends with its device open"),
     ("end_late", {"WATCH_FAIL": "vkCreateGraphicsPipelines:1:1:-2"},
      "vkDestroyDevice in an exit-time function, after the library's own data is gone"),
     ("end_in_time", {"WATCH_FAIL": "vkCreateGraphicsPipelines:1:1:-2"}, None),
     ("feature_refused", {"WATCH_CARD": "blue"}, -8), ("extension_refused", {"WATCH_CARD": "green"}, -7)])

# round 373: the list of shapes kept from run to run (graphics_shapes.c),
# one more host C test: its file whole, cut off, damaged and of another
# kind, and random runs against a model
HOST_TESTS.append("host/shapes_test.c")
HOST_TEST_LINES["host/shapes_test.c"] = ("shapes", "random runs ", "the shapes kept from run to run")
# the bytes a texture's image is filled with (graphics_pixel.c)
HOST_TESTS.append("host/decode_test.c")
HOST_TEST_LINES["host/decode_test.c"] = ("decode", "random textures ", "a texture's texels as bytes")
# the driver's finished code in the port's own folder (graphics_code.c)
HOST_TESTS.append("host/code_test.c")
HOST_TEST_LINES["host/code_test.c"] = ("code", "code tries ", "the driver's code kept from run to run")

# a depth word's fraction in a depth buffer for every one of the 24-bit
# words, and the inverse and the root the shaders make in exact steps
# (graphics.h, PORT_DEPTH_STEP; graphics_shader.c, port_inverse_ids and
# port_root_ids)
HOST_TESTS.append("host/fraction_test.c")
HOST_TEST_LINES["host/fraction_test.c"] = ("fraction", "fraction words ", "a depth word's fraction, the exact inverse and root")
# the log's lines about slow frames (graphics_slow.c)
HOST_TESTS.append("host/slow_test.c")
HOST_TEST_LINES["host/slow_test.c"] = ("slow", "slow frames' lines", "the lines for slow frames")

# round 371: draws next to each other with the same state made as one
# (merge_test.cpp), on the backend and there with its check
MERGE_TEST = "merge_test.cpp"
MERGE_MODES = ("vulkan", "vulkan-check")

# two a scene, four on the textures let go, one on the texel reads (round
# 372), one on small triangles (round 373)
MERGE_CHECKS = 12
# and with the check once more with the textures as images of four floats
# (round 372's other runs have images of fours)
MERGE_MODES += ("vulkan-check-floats",)

# round 374: the faults lane 1's review found in the backend (watch_test.cpp),
# a run of the program for each, on Vulkan through a stand-in for the host's
# loader (host/vulkan_watch.c) that follows the order of the commands and can
# stand for other host devices
WATCH_TEST = "watch_test.cpp"
WATCH_FILE = "host/vulkan_watch.c"
WATCH_CC = ["clang", "--target=i686-linux-gnu", "-std=gnu99", "-O1", "-g", "-mstackrealign", "-msse2", "-mfpmath=sse",
            "-Wall", "-Wextra", "-Wno-unused-parameter", "-shared", "-fPIC"]
WATCH_DRAWS_FROM = 0xffffff00    # the hours part's count of draws starts here
WATCH_BLANKS = 360               # the days part: the blanks before their count comes round (six seconds)
WATCH_LATE = ["-DPORT_VK_DRAWS_FROM=%du" % WATCH_DRAWS_FROM, "-DPORT_VK_GIVEN_FROM=0xffffffa0u",
              "-DPORT_BLANKS_FROM=%du" % (2 ** 32 - WATCH_BLANKS)]     # (round 377: the submissions' number, the blanks' count)
WATCH_IMAGES = 400               # the most allocations the hours part makes: its 296 textures and the backend's own
WATCH_WORK = ((1, 120), (2, 120), (7, 120))    # the work part's seeds and operations
WATCH_ORDER = ((3, 400), (11, 400))            # two longer ones, for the order alone
# the work part again with less device memory than the backend took: parts
# of the most it had at once, in MB less or as a fraction
WATCH_ROOMS = (("less", 1.0), ("less", 3.0), ("part", 0.75), ("part", 0.4), ("part", 0.05))
WATCH_CARDS = (("software,integrated,discrete", "watch discrete"), ("software,integrated", "watch integrated"),
               ("software,other", "watch other"), ("integrated,discrete,discrete", "watch discrete"),
               ("software", "watch software"))
WATCH_FULL = (1.0, 8.0, 12.2, 12.7, 20.2, 20.7)     # the full part's room, in MB less than its textures and targets take
# round 375: the stop part's waits that take long: a lock's, a present's two submissions back, a new pipeline's
WATCH_STOPS = (("lock", "vkWaitForFences:1200"), ("fence", "vkWaitForFences:1200"), ("make", "vkCreateGraphicsPipelines:1200"))
WATCH_LOST = (2, 5, 9)           # the submission the device is lost at
# round 376: devices lost and opened again (the again part): its words (how many are lost, opened again, whether the
# backend is on at the end, a rest a frame while there is none) and the watch's settings; the lines the log must have.
# (The device here is the software one, and the log says so: round 379)
WATCH_AGAIN = (
    ("none", "0 0 1", {}, ()),
    ("early", "1 1 1", {"WATCH_LOST": "3"}, ("the processor's own graphics driver was lost", "the processor's own graphics driver is open again")),
    ("read", "1 1 1", {"WATCH_LOST": "9", "WATCH_LAZY": "1"}, ("driver is open again",)),
    ("late", "1 1 1", {"WATCH_LOST": "24", "WATCH_KINDS": "1"}, ("driver is open again",)),
    ("twice", "2 2 1", {"WATCH_LOST": "7,12", "WATCH_LAZY": "1"}, ("driver is open again",)),
    ("gone", "1 1 1 200", {"WATCH_LOST": "9", "WATCH_GONE": "2"}, ("cannot be opened yet", "at try 3")),
    ("five", "5 4 0", {"WATCH_LOST": "6,6,6,6,6"}, ("that was the 5th time",)),
    # first said by a call that makes something, not by a submission
    ("image", "1 1 1", {"WATCH_FAIL": "vkCreateImage:1:1:-4"}, ("driver is open again",)),
    ("made", "1 1 1", {"WATCH_FAIL": "vkCreateGraphicsPipelines:3:1:-4"}, ("driver is open again",)),
    ("begun", "1 1 1", {"WATCH_FAIL": "vkBeginCommandBuffer:6:1:-4"}, ("driver is open again",)),
    ("ended", "1 1 1", {"WATCH_FAIL": "vkEndCommandBuffer:5:1:-4"}, ("driver is open again",)),
    ("off", "1 0 0", {"WATCH_LOST": "9", "HALO2_PORT_VULKAN_AGAIN": "0"}, ("HALO2_PORT_VULKAN_AGAIN is 0",)))
# round 379: which card is taken after a loss, with a backend whose seconds are WATCH_SECOND milliseconds: another one
# after ten of them, never the software one; the first again when it is back (the milliseconds in WATCH_CARDS_BACK), and
# not when it is lost once more at once. The lines the log must have, and those it must not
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
# (name, watch_test.cpp's words, the stand-in's settings) for the program's end while a lost card is asked for, at
# three moments, and for a card that opens and cannot be used (its render passes refused)
WATCH_ENDS = tuple(("soon-ends-%d" % ms, ["ends", ms], {"WATCH_LOST": "9", "WATCH_CARDS": "software,discrete",
                                                        "WATCH_CARDS_LOST": "software", "WATCH_SLOW": "vkCreateInstance:300"})
                   for ms in (60, 400, 900)) + (
    ("soon-unusable", ["unusable", 6000, 8], {"WATCH_LOST": "9", "WATCH_CARDS": "software,discrete",
                                              "WATCH_FAIL": "vkCreateRenderPass:4:100000:-3"}),)
# the program's end in the frame the driver first compiles a shader of a kind (a kept shader hides it, so none is
# kept): without the backend's end before the exit-time functions, about three runs of four crash or never end
WATCH_QUITS = 6
# round 379: levels_test.cpp's parts that want a slow or refusing host device (lane 1's review, its round 280)
WATCH_THREADS = 8                # the most threads that make a level's shapes
LEVELS_SHAPES = 59               # the ways of a level's 24 materials
WATCH_REFUSED = 6
WATCH_LEVELS = (
    ("late", ["late", 150], {"WATCH_SLOW": "vkCreateGraphicsPipelines:120", "HALO2_PORT_VULKAN_PIPELINES": "20,0"}),
    ("left", ["left", 2], {"WATCH_SLOW": "vkCreateGraphicsPipelines:120", "HALO2_PORT_LEVEL_SHAPES": "0.15"}),
    ("refused", ["refused"], {"WATCH_FAIL": "vkCreateGraphicsPipelines:3:%d:-2" % (LEVELS_SHAPES + WATCH_REFUSED), "HALO2_PORT_OWN_SHAPES": "0"}),
    ("place", ["place"], {"WATCH_FAIL": "vkCreateGraphicsPipelines:3:1:-2", "HALO2_PORT_OWN_SHAPES": "0",
                          "HALO2_PORT_LEVEL_SHAPES": "0", "HALO2_PORT_VULKAN_PIPELINES": "1,0"}),
    ("ends", ["ends"], {"WATCH_SLOW": "vkCreateGraphicsPipelines:150", "WATCH_LOST": "12", "HALO2_PORT_VULKAN_AGAIN": "0",
                        "HALO2_PORT_LEVEL_SHAPES": "0.1"}),
    # (the backend's own two and a level's open ones are made; of the draws' own, asked for after them, none is)
    ("stood", ["stood"], {"WATCH_FAIL": "vkCreateGraphicsPipelines:%d:1000:-2" % (3 + LEVELS_SHAPES)}))
# the program ends while it draws, so many milliseconds after its first level came: the backend's end waits for the
# drawing thread, so that no pipeline is being made and no command is out when the driver's own end comes
WATCH_AWAY = (150, 400, 700, 1100)
WATCH_AWAY_SLOW = {"WATCH_SLOW": "vkCreateGraphicsPipelines:60", "HALO2_PORT_LEVEL_SHAPES": "0.1"}
# levels_test.cpp built with places for a level's shapes and 30 more, which its draws ask for one after another
WATCH_PLACES = ["-DPORT_VK_LEVEL_ROOM=66", "-DPORT_VK_ASKED_ROOM=24", "-DPORT_VK_LEVEL_BESIDE=3", "-DPORT_VK_LEVEL_STAYED=1",
                "-DPORT_VK_LEVELS_SEEN=4"]
# the same program for a level that comes again after WATCH_BACK of its materials were drawn: the most of its shapes made
WATCH_BACK, WATCH_BACK_MOST, WATCH_BACK_FEW = 10, 32, 8
WATCH_BACK_KINDS = (("campaign", 0), ("shared", 1), ("menus", 2))
WATCH_BACK_LEVELS = 2            # the levels after the menus' first time: with one more a time all places are taken from the third on
# the driver's code kept (graphics_code.c): how long the stand-in's driver
# compiles a pipeline, the head of an object's bytes, and a file's most in
# the build that holds few codes
CODE_FILE = "driver-code.bin"
CODE_FOLDER = "driver-code"
CODE_MS = 40
CODE_HEAD = 32
CODE_MOST = CODE_HEAD + 12 * 256
# round 379: the backend when time passes and when the card's memory runs short (room_test.cpp, lane 15's reading of
# the backend, its round 254), with a clock the program can move on: a run's part and the watch's settings. "small" has
# room for all but WATCH_SHORT of the megabytes "small-enough" took at most
ROOM_TEST = "room_test.cpp"
ROOM_HELP = "host/watch_ask.c"
ROOM_CARD = {"WATCH_CARDS": "discrete"}
ROOM_SLOW = dict(ROOM_CARD, WATCH_SLOW="vkCreateGraphicsPipelines:150", HALO2_PORT_LEVEL_SHAPES="0.02")
ROOM_KINDS = {"WATCH_KINDS": "1", "WATCH_IMAGES_ANY": "1"}
ROOM_BLOCKS = dict(ROOM_KINDS, HALO2_PORT_VULKAN_TEXTURE_BLOCKS="4")
ROOM_HANGS = {"WATCH_HANG": "12", "HALO2_PORT_VULKAN_WAIT": "1"}
ROOM_ASKS = 200                  # the megabytes the device has while the window asks
WATCH_SHORT = 3
ROOM_TOLD = 700                  # the milliseconds a shader takes in a run whose log has to name it
ROOM_RUNS = (("ahead", "ahead", ROOM_CARD), ("ahead-software", "ahead", {}),
             # (the driver keeps no code: the program ends while it still compiles what was drawn last)
             ("ahead-compiling", "ahead", {"MESA_SHADER_CACHE_DISABLE": "true"}), ("twice", "twice", ROOM_CARD),
             ("twice-software", "twice", {}), ("small-enough", "small", ROOM_KINDS), ("small", "small", ROOM_KINDS),
             ("off", "off", ROOM_SLOW), ("exit", "exit", ROOM_SLOW),
             ("second", "second", {"WATCH_CARDS": "discrete,integrated", "WATCH_BROKEN": "discrete"}),
             ("submit", "submit", ROOM_CARD), ("submit-software", "submit", {}), ("image", "image", ROOM_CARD),
             ("again", "again", ROOM_CARD),
             # round 380: a device that never answers (the watch's HANG: from its n-th submission), the pieces of memory
             # with no addresses, the window's question, the textures' bound, the corners in the card's memory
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
             ("corners", "corners 1", dict(ROOM_CARD, WATCH_KINDS="1", WATCH_SEEN="80")),
             ("corners-full", "corners 0", dict(ROOM_CARD, WATCH_KINDS="1", WATCH_SEEN="20")),
             ("corners-none", "corners 0", dict(ROOM_CARD, WATCH_KINDS="1")),
             ("parts", "parts 1", dict(ROOM_CARD, HALO2_PORT_VULKAN_RING_ROOM="8192")),
             ("parts-one", "parts 0", dict(ROOM_CARD, HALO2_PORT_VULKAN_RING_ROOM="8192", HALO2_PORT_VULKAN_RING_PARTS="0")),
             ("parts-software", "parts 0", {"HALO2_PORT_VULKAN_RING_ROOM": "8192"}),
             # (textures that come and go in a room for a few of them: in blocks as a card has them, in blocks so small that
             # the larger ones have pieces of their own, and without)
             ("blocks", "blocks 1", dict(ROOM_CARD, HALO2_PORT_VULKAN_TEXTURE_ROOM="40,8")),
             ("blocks-little", "blocks 1", dict(ROOM_CARD, HALO2_PORT_VULKAN_TEXTURE_ROOM="40,8", HALO2_PORT_VULKAN_TEXTURE_BLOCKS="1")),
             ("blocks-off", "blocks 0", dict(ROOM_CARD, HALO2_PORT_VULKAN_TEXTURE_ROOM="40,8", HALO2_PORT_VULKAN_TEXTURE_BLOCKS="0")),
             ("blocks-enough", "small", ROOM_BLOCKS), ("blocks-short", "small", ROOM_BLOCKS),
             ("addresses", "addresses", ROOM_CARD),
             ("addresses-few", "addresses few", dict(ROOM_CARD, HALO2_PORT_VULKAN_ADDRESSES="4000")),
             ("told", "told", dict(ROOM_CARD, WATCH_SLOW="vkCreateGraphicsPipelines:%d" % ROOM_TOLD, HALO2_PORT_LEVEL_SHAPES="0",
                                   HALO2_PORT_OWN_SHAPES="0")),
             ("told-off", "told", dict(ROOM_CARD, WATCH_SLOW="vkCreateGraphicsPipelines:%d" % ROOM_TOLD,
                                       HALO2_PORT_LEVEL_SHAPES="0", HALO2_PORT_OWN_SHAPES="0", HALO2_PORT_SLOW_FRAMES="0")))
# the runs that have room for all but WATCH_SHORT of the megabytes another took, and must draw that one's picture
ROOM_SMALL = (("small", "small-enough"), ("hollow", "hollow-enough"), ("blocks-short", "blocks-enough"))
WATCH_STOPPED = 3.0              # the seconds the slept part's program is stopped for
WATCH_AT_ONCE = 4
# other tests' programs, run under the watch too (their own checks pass and it reports nothing)
WATCH_PROGRAMS = ("frame_test.cpp", "draw_test.cpp", "pixel_test.cpp", "merge_test.cpp", "stipple_test.cpp", "frames_test.cpp",
                  "outside_test.cpp", "water_test.cpp")
# the backend with room for 256 textures (1,024 without it), for the checks of
# what happens once the room is full
ROOM_256 = {"HALO2_PORT_VULKAN_TEXTURE_ROOM": "256"}

# lane 2's round 260: the eleven faults lane 1's review found in the software
# drawing (faults_test.cpp), a run of the program for each part, a few side
# by side: on the headless device with eight drawing threads, and on the
# backend the parts that say something of it (room, wrap and half are the
# software queue's)
FAULTS_TEST = "faults_test.cpp"
FAULTS_PARTS = {"headless": ["filter", "kill", "caster", "room", "wrap", "half", "sliver", "zcut", "blue", "range", "sum",
                             "self", "bias", "nowhere", "busy", "tint", "strips"],
                "vulkan": ["filter", "kill", "caster", "sliver", "zcut", "blue", "range", "sum", "self", "bias", "nowhere",
                           "busy", "tint", "strips"]}

# round 371: the frames left out and the visibility tests answered without
# a wait (frames_test.cpp): its parts on the headless device, on the backend
# and there with the check; then plain frames with one in FRAMES_EVERY drawn,
# for the frame file (every drawn frame the writer can take: the file left
# must be a drawn one after the first, byte for byte), for the numbered
# frame (FRAMES_NUMBER, one that would be left out) and for the window's
# frame (FRAMES_WINDOW, a drawn one), on both
FRAMES_TEST = "frames_test.cpp"
FRAMES_EVERY = 5
FRAMES_NUMBER = 9
FRAMES_WINDOW = 11
FRAMES_CHECKS = 29
FRAMES_HEAVY = 7        # one in so many drawn, each far more than the host does in the presents between (frames_test.cpp)
FRAMES_AT_ONCE = 3      # runs side by side

# the game's built-in vertex program, which draw_test.cpp runs: its words
# are read from the game's source (the array vertex_shader_get_program hands out
# when a shader has no program of its own) into a header in OUT
GAME_PROGRAM = ("src/render_device.cpp", "g_vertex_shader_builtin_code")
FRAME_FILE_NUMBER = 4
FRAME_RUNS_AT_ONCE = 3  # runs of a frame test side by side (round 372)
# the host's software Vulkan device, by a part of its name
SOFTWARE_VULKAN_DEVICE = "llvmpipe"

# tests that run the game's own graphics code on the device: the test and
# the game sources it links (they need the compiler layer's C headers, so
# they are skipped, and said so, when the layer cannot compile them)
GAME_TESTS = {"game_graphics_test.cpp": ["src/texture_creation.cpp", "src/push_buffer_reserve.cpp"]}

# the device: host code for the host's own 32-bit ABI, built as
# port/runtime is (-mstackrealign: the game's code keeps the stack 4-byte
# aligned, the host's may assume 16 bytes), its floats in SSE registers
# (the software rasteriser rounds in single precision, as the drawing
# backend's device does; the game itself is built for SSE2). A literal
# list: the port's link reads it (port/link.py, folder_c_command).
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-g",
              "-mstackrealign", "-msse2", "-mfpmath=sse", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-Wall", "-Wextra", "-Wno-unused-parameter",
              # (every program with these files is linked with -no-pie: a register more for the code, 1.4 to 1.8% less of it run)
              "-fno-pic", "-Iport/platform"]

# the runtime's files the device calls: the block of memory seen at two
# addresses (port/runtime/host_memory.h; graphics_memory.c maps the video
# memory with it) and the error word that file sets. They are built with
# the runtime's own command (port/runtime/test.py's RUNTIME_CC, read as
# port/link.py reads a folder's) and linked into every test program, as
# the whole game's link has them; they are no part of the name screens
RUNTIME_FILES = ["port/runtime/memory.c", "port/runtime/code_memory.c", "port/runtime/places_linux.c",
                 "port/runtime/errors.c"]

# round 350: the window (port/window), which the device hands each
# presented frame (graphics_target.c, port_window_frame). Its C files,
# built with the window's own command (the RUNTIME_CC list in
# port/window/test.py, read as port/link.py reads a folder's), and the
# runtime's other files (the gamepad the window plugs in, and what that
# calls), built with the runtime's, go into one archive linked after the
# device, so each test program takes only the files its calls need
WINDOW = ROOT / "port" / "window"
# the window's runs (run_frame_tests): the library's video driver that
# shows nothing, and no display anywhere in the environment, so no window
# can reach a screen; every other run has no window switch at all
WINDOW_DRIVER = "dummy"
WINDOW_CLEARED = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER")
WINDOW_MODES = ("headless-window", "vulkan-window")
# round 351: the frame file off the frame's path (graphics_target.c): runs
# of frame_test.cpp (which prints every presented frame's checksum) with no
# frame number and no interval between two files, so every frame the
# writer's thread can take is written: the file left at the end must be the
# frame its notes name, byte for byte, and a later frame than the first
# round 369: the headless one takes its frames from copies made in the
# software path's queue (its notes must say so), and a third run has the
# queued frames' check (HALO2_PORT_FRAME_FILE_QUEUE=check: after each
# queued copy the device waits and compares it with the target's memory):
# every queued frame compared, none different
EVERY_CHECK_MODE = "headless-every-check"
EVERY_MODES = ("headless-every", "vulkan-every", EVERY_CHECK_MODE)
# round 351: the backend's rings in parts, one for each command buffer
# (HALO2_PORT_VULKAN_RING_PARTS=1; off without it): a run of each frame
# test on Vulkan with the parts on and the corners' part made as small as
# the backend takes (HALO2_PORT_VULKAN_RING_ROOM: room for seven
# triangles), so the part is used up every few triangles and the commands
# go on to the host device without a wait, the other buffer and its part
# taking the next ones. Every check of the test must pass and the frame
# file must be the headless device's, byte for byte; the notes count the
# turns
TURNS_MODE = "vulkan-turns"
TURNS_ROOM = 8192
# round 352: the vertex stage (graphics_program.c, graphics_draw.c) run the
# way before round 352 (HALO2_PORT_VERTEX_PLAN=0: the words' interpreter;
# HALO2_PORT_VERTEX_REUSE=0: every vertex of a draw through indices run)
# and with the vertex plan's check (both ways at every vertex, compared bit
# for bit, and every reused vertex run again and compared), in the frame
# tests that draw: their frames must be the headless device's byte for
# byte, the check must count vertices compared and none different
VERTEX_MODES = ("headless-vertex-words", "headless-vertex-check")
# round 358: the words' run also reads every vertex's attributes at the
# vertex as before round 358 (HALO2_PORT_STREAM_PLAN=0) and does the
# four-lane scalar steps lane by lane (HALO2_PORT_VERTEX_WIDE=0, unused
# with the words); the check's run also reads them both ways at every
# vertex (HALO2_PORT_STREAM_PLAN=check), the registers compared bit for
# bit. draw_test.cpp prints the four-lane runs' scalar steps (on all lanes
# at once, lane by lane) and the stream plan's draws, checked vertices and
# differences: the headless run must have planned draws and wide steps
# and no lane steps, the words' run none of them, the check's run the
# same draws and steps as the headless run, every vertex it read checked,
# none different
# round 368: draw_test.cpp once more with the stream rows' check
# (HALO2_PORT_STREAM_ROWS=check: each block's attributes read straight into
# the vertex stage's rows, as in the headless run, and every register of
# every vertex read at the vertex too and compared bit for bit). Its
# "stream rows" line gives the blocks, the vertices compared and those that
# differed: the headless run must read some blocks so, the words' and the
# vertex plan's check's runs none, this run as many as the headless run
# with every vertex of theirs compared, none different
STREAM_ROWS_CHECK_MODE = "headless-stream-rows-check"
# round 368: and once with the vertex code's check (HALO2_PORT_VERTEX_CODE=
# check: each block run by its program's own machine code, as in the
# headless run, and by the loops over the program's plan, every part a
# vertex's result reads compared bit for bit). Its "vertex code" line gives
# the blocks run so, the programs written, found again and refused, the
# blocks compared and different: the headless run must run some blocks so
# and refuse no program, the words' run none, this run compare as many as
# the headless run has, none different
CODE_CHECK_MODE = "headless-vertex-code-check"
# round 369: pixel_test.cpp once more on the headless device with the
# device's waits as before lane 2's rounds 250 and 254 and this round's use
# of them (HALO2_PORT_RASTER_CLEAR=0, HALO2_PORT_RASTER_VISIBILITY=0,
# HALO2_PORT_FRAME_FILE_QUEUE=0): every software clear, each copy of a
# swizzled target into rows and back, and each visibility test's draw comes
# after a wait for every queued draw, on the device's thread. Its frames,
# depth words and frame file must be the headless run's, where those steps
# go into the software path's queue; its "queued copies" line must say
# none, and its tests must end with their counts whole. Round 370: a lock's
# and a vertex block's busy test's wait is for every queued draw too
# (HALO2_PORT_RESOURCE_WAITS=0): its "resource waits" line must say none
WAITS_MODE = "headless-waits"
# round 369: and once with the queued swizzled copies' check
# (HALO2_PORT_SWIZZLED_QUEUE=check: after each copy into rows and each copy
# back made in the queue the device waits and compares it with its own).
# Its "queued copies" line must say none different, and its frames must be
# the headless run's. Round 370: the same run has the check of the waits for
# one resource's memory (HALO2_PORT_RESOURCE_WAITS=check: after each, a wait
# for every queued draw, that memory read before and after it): its
# "resource waits" line must say as many as the headless run's, each
# compared, none different
SWIZZLED_CHECK_MODE = "headless-swizzled-check"
# round 369: and once with the copies into rows in the queue and the copies
# back the device's own (HALO2_PORT_SWIZZLED_QUEUE=open), which is what the
# device does when the queue takes a copy into rows and then not the copy
# back: it waits for the draws on the queue's rows and copies them back
# itself. As many copies into rows queued as in the headless run, and its
# frames
SWIZZLED_OPEN_MODE = "headless-swizzled-open"
# round 372 (lane 2's request of its round 256): and once with every band of
# a queued draw kept back DELAY_US microseconds (HALO2_PORT_RASTER_DELAY,
# graphics_raster.c), so that whoever reads a frame, a texture or a count
# without waiting for the draws it needs reads it before they are done: its
# frames, depth words and frame file must be the headless run's
DELAY_MODE = "headless-delay"
DELAY_US = 300
# round 352: the frame file's notes alone (HALO2_PORT_FRAME_NOTES=1), every
# frame (no interval), in frame_test.cpp: no picture written, the notes of
# the last frame presented left, no temporary file
NOTES_MODE = "headless-notes"
# round 352: the Vulkan backend with the textures' bytes hashed at each draw
# as before round 352 (HALO2_PORT_VULKAN_TEXTURE_COMPARE=0) in place of the
# compare with each texture's kept copy, in pixel_test.cpp (whose textures
# are many, and one is written again between two draws of a frame): its
# frames must be the headless device's byte for byte
HASH_MODE = "vulkan-hash"
# round 355: the Vulkan backend without the early depth test
# (HALO2_PORT_VULKAN_DEPTH_READ=0), in pixel_test.cpp (whose depth draws
# test less, less or equal and greater): its frames and depth words must
# be the headless device's byte for byte, as the runs with the test on;
# the test counts the shapes with the early test at its end (frame 6's
# draws on w, less or equal and equal, among them): some in the runs on
# Vulkan with it, none without
EARLY_OFF_MODE = "vulkan-no-early-depth"
# the Vulkan backend on the floating-point depth buffer, which the software
# driver has beside the 24-bit one it is given otherwise, in pixel_test.cpp:
# the depths read as colours, the shadow maps and the depths carried under
# another target are then made from floats, by the compute shader's other
# half. Its frames and depth words must be the headless device's
FLOAT_DEPTH_MODE = "vulkan-float-depth"
# round 357 (lane 2's request 7 of its round 242): the textures' bytes are
# compared with their kept copies once in each of the memory's epochs
# (graphics.h's port_memory_epoch), not at every draw. This run of
# pixel_test.cpp on Vulkan has the epoch's check
# (HALO2_PORT_VULKAN_TEXTURE_EPOCH=check): every draw compares, as before,
# and the compares the epoch would leave out are counted with those that
# found a change, which must be none. Its frames must be the headless
# device's byte for byte, and the plain Vulkan run must leave some
# compares out (the test prints the counts at its end)
EPOCH_CHECK_MODE = "vulkan-epoch-check"
# round 359 (lane 2's request 4 of its round 244): the backend can work out
# a triangle's level of detail on the stages that stay flat alone (the
# stages worked out at each pixel take -1 with no logarithm;
# HALO2_PORT_VULKAN_FLAT_LODS=1; the old way, every stage, stays the
# default). This run of pixel_test.cpp on Vulkan has its check
# (HALO2_PORT_VULKAN_FLAT_LODS=check): every triangle worked out both
# ways, the record's levels and the count past level 0 compared, none
# different, with some stages worked out at each pixel among them; its
# frames must be the headless device's byte for byte, and the plain Vulkan
# run (the default) must work out none so
FLAT_LODS_CHECK_MODE = "vulkan-flat-lods-check"
# round 359: the pixel stage's shaders take a float to a whole number in
# whole-number steps on the float's bits, not by the host device's
# conversion (HALO2_PORT_VULKAN_WHOLE_BITS). This run of pixel_test.cpp on
# Vulkan converts as before (the switch at 0); its frames, drawn checksums
# and depth words must be the headless device's, as the plain run's (the
# new steps) must
WHOLE_OFF_MODE = "vulkan-whole-convert"
# round 360: the backend makes a texture's image of bytes where each of its
# channels is a whole number over its divisor (255, 63, 31 or 15), and the
# shaders divide each channel as the software path does
# (HALO2_PORT_VULKAN_TEXTURE_BYTES=1; off by default where the processor
# draws, as on llvmpipe they cost more than four floats). This run of pixel_test.cpp on Vulkan makes
# them (the switch at 1); its frames, drawn checksums and depth words must
# be the headless device's, as the plain run's must; it must make images
# of bytes, none made again of floats, and the plain run none of bytes
BYTES_MODE = "vulkan-texture-bytes"
# round 360: on llvmpipe the pixel stage's shaders read the triangle's flat
# numbers (its place in the corners' buffer among them) from their
# subgroup's first lane (HALO2_PORT_VULKAN_FIRST_LANE). This run of
# pixel_test.cpp on Vulkan reads each lane's own, as before (the switch at
# 0); its frames, drawn checksums and depth words must be the headless
# device's, as the plain run's must, and the plain run on llvmpipe must
# read the first lane's
LANES_MODE = "vulkan-own-lanes"
# round 372: pixel_test.cpp once more on Vulkan with each stage's filters,
# address modes and image kind read from the uniform buffer at the pixel, as
# before round 372 (HALO2_PORT_VULKAN_FIXED_STATE=0), where the shaders
# otherwise hold them as constants: its frames must be the plain Vulkan
# run's, byte for byte
STATE_READ_MODE = "vulkan-state-read"
# round 372: and once with the textures' images of four floats, each of a
# filtered read's four texels fetched (HALO2_PORT_VULKAN_TEXTURE_FOURS=0),
# where the plain run has images of fours, whose texels hold the four and
# are fetched once
FOURS_OFF_MODE = "vulkan-four-floats"
# round 362: a resource's busy test marks the tested texture's or
# surface's own memory alone (HALO2_PORT_VULKAN_BUSY_OWN), so the other
# textures' compares stay left out in the epoch. This run of
# pixel_test.cpp on Vulkan moves the whole epoch at every busy test, as
# before (the switch at 0); its frames, drawn checksums and depth words
# must be the headless device's, as the plain run's must; and one more
# marks the geometry's vertex words' first page alone where a header of
# type 0 is tested (the switch at 2), with the same rule. pixel_test.cpp's
# "busy own" line gives the compares left out, the compares, the kept
# textures marked, the busy tests of a texture on its own memory, of type
# 0 and of any other kind on the whole epoch, and of type 0 on its first
# page, of its busy tests' draws: the plain run must leave out the other
# texture's second compare and mark the tested one, the run at 0 leave out
# none and mark none, the run at 2 leave out the other's second and third
# compares, and the headless runs mark nothing
BUSY_WHOLE_MODE = "vulkan-busy-whole"
BUSY_PAGE_MODE = "vulkan-busy-page"
# round 362: with HALO2_PORT_VULKAN_PRESENT_EPOCH=0 a present leaves the
# memory's epoch where it is; round 363 makes that the default (the game
# writes a texture's memory only after a wait: graphics_target.c,
# port_present_epoch), and the switch at 1 moves the epoch at
# every present, as before. This run of pixel_test.cpp on Vulkan sets it
# to 1; its frames, drawn checksums and depth words must be the headless
# device's, as the plain run's must, and it must have more epochs than the
# plain run (one a present more) and leave out no more of the textures'
# compares (the test's frames write their textures through locks, so the
# same number)
PRESENT_MOVE_MODE = "vulkan-present-moves"
# round 364: the texture table's entry for a texture is found through a
# hint where the table was searched for it before
# (HALO2_PORT_VULKAN_TEXTURE_HINT). This run of pixel_test.cpp on Vulkan
# sets the hint's check (the search made too wherever the hint names an
# entry, and the two compared); its frames, drawn checksums and depth
# words must be the headless device's, as the plain run's must. The
# "texture hints" line gives the entries found through the hint, the
# searches, the hints compared and those different: the plain run must
# find some through the hint and compare none, the check compare every
# one it found that way, none different
HINT_CHECK_MODE = "vulkan-hint-check"
# round 365: the pixel stage's descriptor sets are kept, one for each
# uniform slot, and written again when the slot is used again
# (HALO2_PORT_VULKAN_SETS_KEPT), where a set was made at every draw and
# the pool reset when its commands were done. This run of pixel_test.cpp
# on Vulkan sets the switch to 0 (as before); its frames, drawn checksums
# and depth words must be the headless device's, as the plain run's must.
# The "descriptor sets" line gives the sets made, the kept sets taken
# again and the pools' resets: the plain run must take some again and
# reset none, the run with the switch at 0 take none again and reset some.
# The same run sets HALO2_PORT_VULKAN_STATE_KEPT=0 too (every state command
# recorded at every draw, as before): its "state commands" line (recorded,
# left out as already recorded) must leave none out, the plain run's some.
# Since round 371 HALO2_PORT_VULKAN_MERGE=0 too (each draw its own command)
SETS_PER_DRAW_MODE = "vulkan-sets-per-draw"
# round 367: the record of a draw makes a triangle's planes of the
# coordinates over w for the stages the shaders read them on alone
# (HALO2_PORT_VULKAN_RECORD_PLANES; graphics_vulkan.c's
# port_vk_record_planes_made), where lane 2's call makes all four stages'.
# This run of pixel_test.cpp on Vulkan has its check (the switch at
# check): every triangle's planes made both ways, the stages, the needs,
# the plane of 1/w and each stage made compared bit for bit, none
# different, the record taking lane 2's numbers; its frames must be the
# headless device's byte for byte, as the plain run's (the new way) must.
# The "record planes" line gives the triangles made the new way, the
# stages made and left out, those handed to lane 2's call, and with the
# check those compared and different: the plain run must make some and
# leave some stages out
RECORD_PLANES_CHECK_MODE = "vulkan-record-planes-check"
# round 368: a triangle weighed through 1/w has its corners and its record
# written in one pass from the SSE registers (HALO2_PORT_VULKAN_RECORD_WIDE;
# graphics_vulkan.c's port_vk_record_wide). This run of pixel_test.cpp on
# Vulkan has its check (the switch at check): each such triangle written
# both ways, every float a shader reads and the answer past level 0
# compared bit for bit, none different, the buffer holding the old way's;
# its frames must be the headless device's byte for byte, as the plain
# run's (the wide form) must. The "record wide" line gives the triangles
# written wide, one number at a time, compared and different: the plain
# run must write some wide, the check compare as many
RECORD_WIDE_CHECK_MODE = "vulkan-record-wide-check"
# round 373: a draw no cut touches goes to the backend as its vertices and
# its triangles' places among them (graphics_target.c's
# port_target_draw_places), and is never written out as triangles. This
# run of the frame tests on Vulkan has its check (HALO2_PORT_PLACES at
# check): every such draw's places held against its triangles written out,
# byte for byte, none different. The "places" line gives both runs'
# counts: the plain run must draw some so
PLACES_CHECK_MODE = "vulkan-places-check"
# round 356 (lane 8's request of its round 331): the frame file without a
# number holds whatever frame the once-a-second write last landed on, so
# under load it can be any frame. It is now checked as the frame its notes
# name (the notes and the picture are written together, one frame's), by
# that frame's line or its "drawn" line, with the notes' size (a frame
# such as pixel_test.cpp's fifth has a drawn line and no frame line). This
# run writes, by number, the first frame of each test known only by its
# drawn line (draw_test.cpp's and pixel_test.cpp's fifth), and puts it
# through the same check, so that path is tested on every run, not only
# when the timing lands on it; tests with no such frame have no such run
DRAWN_MODE = "headless-drawn"

# a game object: the port's clang command, taken from port/probe.py's own
# command() (the msvc-elf target, gnu++11, the fastcall default, the whole
# game's build, the probe's include path with --compat's layer), as
# port/library/test.py and port/link.py take it, so its flags cannot drift
# from the probe's; object code at -O1 in place of the syntax check
GAME_STD = "gnu++11"
GAME_OPT = "-O1"

LINK = ["clang", "--target=i686-linux-gnu", "-no-pie"]
# the device starts a thread (the vertical blank), loads the host's
# Vulkan loader by name when the drawing backend is asked for, and its
# vertex stage and rasteriser use the C library's float functions (the
# whole game's link, through the C++ driver, has that library already)
LINK_LIBS = ["-lpthread", "-ldl", "-lm"]

# the C++ names the device defines (the game declares their scopes itself),
# with the readable name the checks use and the expression a game object
# uses to reference each
CPP_NAMES = {
    "?MakeRequestedSpace@D3D@@YGPCKKK@Z": ("D3D::MakeRequestedSpace", "(void *)&D3D::MakeRequestedSpace"),
    "?SetFence@D3D@@YGKK@Z": ("D3D::SetFence", "(void *)&D3D::SetFence"),
    "?LazySetStateVB@CDevice@D3D@@QAEXK@Z": ("D3D::CDevice::LazySetStateVB", None),
    "?BlockOnResource@D3D@@YGXPAUD3DResource@@@Z": ("D3D::BlockOnResource", "(void *)&D3D::BlockOnResource"),
    "?FindSurfaceWithinTexture@PixelJar@D3D@@YGXPAUD3DPixelContainer@@KIPAPAEPAK222@Z":
        ("D3D::PixelJar::FindSurfaceWithinTexture", "(void *)&D3D::PixelJar::FindSurfaceWithinTexture"),
    "?m_PushSegmentSize@CDevice@D3D@@2KA": ("D3D::CDevice::m_PushSegmentSize", "(void *)&D3D::CDevice::m_PushSegmentSize"),
}

# the device's data the game reads and writes by its C name
DATA_NAMES = ["D3D__pDevice", "D3D__RenderState", "D3D__TextureState", "D3D__DirtyFlags",
              "D3DSIMPLERENDERSTATEENCODE"]

# lane 7's run order (port/link.py --run 30 --run-through, this round's
# scratch runs with each call noting its first use): the calls the game
# reaches, in that order. The first 23 are the start-up, up to where the
# run stops (the voice start-up, after the sound start-up fails); the
# rest are from a diagnostic run that got past the sound start-up into
# the frames.
RUN_ORDER = ["Direct3D_CreateDevice", "D3DDevice_Swap", "D3DDevice_Release", "Direct3D_SetPushBufferSize",
             "D3DDevice_CreatePalette2", "D3DPalette_Lock2", "D3DPalette_Unlock", "D3DDevice_SetPalette",
             "D3DDevice_SetShaderConstantMode", "D3DDevice_SetRenderState", "D3DDevice_SetTextureStageState",
             "D3DDevice_GetBackBuffer", "D3DDevice_GetDepthStencilSurface", "D3DDevice_CreateTexture2",
             "D3DTexture_GetSurfaceLevel2", "D3DResource_Register", "D3DTexture_LockRect",
             "D3DTexture_UnlockRect", "D3DVolumeTexture_LockBox", "D3DVolumeTexture_UnlockBox",
             "D3DCubeTexture_LockRect", "D3DCubeTexture_UnlockRect", "D3DDevice_SetVerticalBlankCallback",
             "D3DResource_Release", "D3DDevice_SetDepthClipPlanes", "D3DDevice_SetVertexShaderConstant",
             "D3DDevice_SetRenderTarget", "D3DDevice_SetViewport", "D3DDevice_Clear",
             "D3DDevice_SetVertexData4f", "D3DDevice_SetIndices", "D3DDevice_SetPixelShader",
             "D3DDevice_SetBackBufferScale", "D3DDevice_SetFlickerFilter", "D3DDevice_SetSoftDisplayFilter"]

COMPAT = "port/compat"


def run(cmd, log, **kw):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", **kw)
    log.append("$ " + " ".join(str(c) for c in cmd) + "\n" + p.stdout + p.stderr)
    return p


def game_cxx():
    """The probe's command for a game object without its file: port/probe.py
    loaded and its command() asked, with the settings port/link.py gives it
    for the port's compiler, -fsyntax-only replaced by -O1. When the
    compiler layer has no string.h yet (a seed copy named by --compat), an
    empty stand-in under build/ comes last on the include path, as
    build/port/shim does for headers no lane has written: <xtl.h> includes
    it, and the tests use nothing from it."""
    global _GAME_CXX
    if _GAME_CXX is None:
        sys.dont_write_bytecode = True
        spec = importlib.util.spec_from_file_location("port_probe", ROOT / "port" / "probe.py")
        probe = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(probe)
        settings = argparse.Namespace(compiler="clang", cc="fastcall", std=GAME_STD, target="msvc-elf",
                                      compat=COMPAT, platform="port/platform", host_dirs=[],
                                      game_build=True)
        cmd = probe.command(settings, "-", OUT)
        _GAME_CXX = [c for c in cmd[:-1] if c != "-fsyntax-only"] + [GAME_OPT]
        if not (ROOT / COMPAT / "string.h").exists():
            stand_in = OUT / "stand-in"
            stand_in.mkdir(parents=True, exist_ok=True)
            (stand_in / "string.h").write_text("/* empty stand-in: the compiler layer has no string.h yet */\n")
            _GAME_CXX += ["-I" + str(stand_in.relative_to(ROOT))]
    return list(_GAME_CXX)


_GAME_CXX = None


def nm_tool():
    for tool in ("llvm-nm", "llvm-nm-18", "nm"):
        if shutil.which(tool):
            return tool
    sys.exit("test.py: no nm tool found")


def symbols(obj, defined):
    p = subprocess.run([nm_tool(), obj], capture_output=True, text=True)
    out = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if defined and len(parts) == 3 and parts[1] in "TDBR":
            out.append(parts[2])
        elif not defined and len(parts) == 2 and parts[0] == "U":
            out.append(parts[1])
    return out


def build_device(log):
    objdir = OUT / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    objs, ok = [], True
    for src in sorted(GRAPHICS.glob("*.c")):
        obj = objdir / (src.stem + ".o")
        p = run(RUNTIME_CC + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        if p.returncode != 0 or p.stderr.strip():
            print("device: %s: %s" % (src.name, "failed" if p.returncode else "warnings"))
            print(p.stderr.strip()[-3000:])
            ok = ok and p.returncode == 0 and not p.stderr.strip()
        objs.append(str(obj))
    return ok, objs


def run_windows_compile(log, report):
    """the device's files as the Windows build compiles them (the probe's command, the runtime's stand-in headers): a call
    those headers do not declare shows here, not at the next Windows link; returns 0 when all compile"""
    spec = importlib.util.spec_from_file_location("port_probe", ROOT / "port" / "probe.py")
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
    folder = OUT / "windows"
    folder.mkdir(parents=True, exist_ok=True)
    cc = list(probe.WINDOWS_PORT_CC) + ["-I" + probe.WINDOWS_HOST_HEADERS]
    sources = sorted(GRAPHICS.glob("*.c"))
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = list(pool.map(lambda src: run(cc + ["-c", str(src.relative_to(ROOT)), "-o", str(folder / (src.stem + ".obj"))],
                                            log), sources))
    wrong = [(src, p) for src, p in zip(sources, got) if p.returncode != 0]
    report.append("compiled for Windows: %d of %d files" % (len(sources) - len(wrong), len(sources)))
    for src, p in wrong:
        report.append("  FAIL windows: %s: %s" % (src.name, next(iter(p.stderr.strip().splitlines()), "no message")))
    return 1 if wrong else 0


def runtime_cc():
    """the command the runtime's own files are built with: the RUNTIME_CC
    list in port/runtime/test.py (a literal), or the device's command
    without its float options when that file has none"""
    import ast
    path = ROOT / "port" / "runtime" / "test.py"
    try:
        for node in ast.parse(path.read_text()).body:
            if isinstance(node, ast.Assign) and any(isinstance(target, ast.Name) and target.id == "RUNTIME_CC"
                                                    for target in node.targets):
                return list(ast.literal_eval(node.value))
    except (OSError, SyntaxError, ValueError):
        pass
    return [c for c in RUNTIME_CC if c not in ("-msse2", "-mfpmath=sse")]


def build_runtime_files(log):
    """the runtime's files the device calls, as objects; None when one
    does not build"""
    objdir = OUT / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    cc, objs = runtime_cc(), []
    for name in RUNTIME_FILES:
        obj = objdir / ("runtime_" + pathlib.Path(name).stem + ".o")
        p = run(cc + ["-c", name, "-o", str(obj)], log)
        if p.returncode != 0:
            print("runtime: %s failed" % name)
            print(p.stderr.strip()[-3000:])
            return None
        objs.append(str(obj))
    return objs


def folder_cc(test_py, fallback):
    """the RUNTIME_CC list (a literal) in a port folder's test.py, or the
    fallback when it has none"""
    import ast
    try:
        for node in ast.parse(test_py.read_text()).body:
            if isinstance(node, ast.Assign) and any(isinstance(target, ast.Name) and target.id == "RUNTIME_CC"
                                                    for target in node.targets):
                return list(ast.literal_eval(node.value))
    except (OSError, SyntaxError, ValueError):
        pass
    return list(fallback)


def build_window_archive(log):
    """round 350: the window's C files and the runtime's other files as one
    archive (the device calls the window at every presented frame); None
    when one does not build or no archive tool is there"""
    objdir = OUT / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    archiver = next((tool for tool in ("llvm-ar", "llvm-ar-18", "ar") if shutil.which(tool)), None)
    if archiver is None:
        print("window: no archive tool found")
        return None
    rt_cc = runtime_cc()
    window_cc = folder_cc(WINDOW / "test.py", rt_cc)
    jobs = [(rt_cc, src, "runtime_") for src in sorted((ROOT / "port" / "runtime").glob("*.c"))
            if "_test" not in src.name and str(src.relative_to(ROOT)) not in RUNTIME_FILES]
    jobs += [(window_cc, src, "window_") for src in sorted(WINDOW.glob("*.c")) if "_test" not in src.name]
    if not any(prefix == "window_" for _, _, prefix in jobs):
        print("window: no port/window C files")
        return None
    objs = []
    for cc, src, prefix in jobs:
        obj = objdir / (prefix + src.stem + ".o")
        p = run(cc + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        if p.returncode != 0:
            print("window: %s failed" % src.relative_to(ROOT))
            print(p.stderr.strip()[-3000:])
            return None
        objs.append(str(obj))
    archive = objdir / "window_and_runtime.a"
    if archive.exists():
        archive.unlink()
    p = run([archiver, "rcs", str(archive)] + objs, log)
    if p.returncode != 0:
        print("window: the archive was not made")
        print(p.stderr.strip()[-3000:])
        return None
    return str(archive)


def readable(symbol):
    """the name a check uses for an exported symbol, or None for host code"""
    m = re.match(r"^_([A-Za-z0-9_]+)@(\d+)$", symbol)
    if m:
        return m.group(1)
    if symbol in CPP_NAMES:
        return CPP_NAMES[symbol][0]
    if symbol in DATA_NAMES:
        return symbol
    return None


def game_source_words():
    words = set()
    for base in ("src", "include"):
        for path in (ROOT / base).rglob("*"):
            if path.suffix in (".c", ".cpp", ".h", ".hpp", ".inl") and path.is_file():
                words.update(re.findall(r"[A-Za-z_][A-Za-z0-9_]*", path.read_text(errors="replace")))
    return words


def screen_exports(objs, log):
    """every name the device exports is one the game's source uses, and each
    export's symbol is the one a game object built with the platform headers
    references"""
    exports = {}
    for obj in objs:
        for s in symbols(obj, True):
            name = readable(s)
            if name:
                exports[name] = s
    words = game_source_words()
    unused = sorted(n for n in exports if n.split("::")[-1] not in words)
    refs = OUT / "symbol_check.cpp"
    lines = ['/* generated by port/graphics/test.py: references every name the device defines,',
             '   through the declarations a game file sees */',
             '#include "../../../port/graphics/test.h"',
             'void symbol_check_member(D3D::CDevice *device) { device->LazySetStateVB(0); }',
             'void *symbol_check_table[] = {']
    for name, s in sorted(exports.items()):
        if s in CPP_NAMES:
            expression = CPP_NAMES[s][1]
            if expression:
                lines.append('\t%s,' % expression)
        else:
            lines.append('\t(void *)&%s,' % name)
    lines += ['};', '']
    refs.write_text("\n".join(lines))
    obj = OUT / "symbol_check.o"
    p = run(game_cxx() + ["-c", str(refs), "-o", str(obj)], log)
    if p.returncode != 0:
        print("symbol check: the reference file did not compile")
        print(p.stderr.strip()[-3000:])
        return exports, unused, sorted(exports)
    referenced = set(symbols(str(obj), False))
    mismatched = sorted(n for n, s in exports.items() if s not in referenced)
    return exports, unused, mismatched


def build_game_sources(sources, log):
    """compiles the game sources a game test links; returns their objects,
    or the first error when the compiler layer cannot compile one"""
    objdir = OUT / "game"
    objdir.mkdir(parents=True, exist_ok=True)
    objs = []
    for source in sources:
        obj = objdir / (pathlib.Path(source).stem + ".o")
        p = run(game_cxx() + ["-c", source, "-o", str(obj)], log)
        if p.returncode != 0:
            first = next((line for line in p.stderr.splitlines() if "error:" in line), p.stderr.strip()[:200])
            return None, "%s: %s" % (source, first.strip())
        objs.append(str(obj))
    return objs, None


def write_game_program():
    """OUT/game_program.h: the words of the game's built-in vertex program
    as the game's source has them; False when they are not found"""
    path, name = GAME_PROGRAM
    text = (ROOT / path).read_text(errors="replace")
    m = re.search(r"\b%s\[(\d+)\]\s*=\s*\{([^}]*)\}" % re.escape(name), text)
    if not m:
        return False
    words = re.findall(r"0x[0-9a-fA-F]+", m.group(2))
    if len(words) != int(m.group(1)):
        return False
    rows = ["\t" + ", ".join(words[i:i + 5]) + "," for i in range(0, len(words), 5)]
    (OUT / "game_program.h").write_text(
        "/* written by port/graphics/test.py: the game's built-in vertex program (%s in %s) */\n"
        "static DWORD const game_program[%d] = {\n%s\n};\n" % (name, path, len(words), "\n".join(rows)))
    return True


def run_test(test, objs, log, env=None, tag=None):
    """builds, links and runs one test program; env and tag give a run its
    own environment and its own output file"""
    exe = build_test(test, objs, log)
    return exe and run_built(exe, log, env, tag)


def build_test(test, objs, log):
    """builds and links one test program: its path, or None"""
    src = GRAPHICS / test
    obj = OUT / (src.stem + ".o")
    exe = OUT / src.stem
    p = run(game_cxx() + ["-I", str(OUT), "-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
    if p.returncode != 0:
        print("%s: the test did not compile" % test)
        print(p.stderr.strip()[-3000:])
        return None
    p = run(LINK + [str(obj)] + objs + LINK_LIBS + ["-o", str(exe)], log)
    if p.returncode != 0:
        print("%s: the test did not link" % test)
        print(p.stderr.strip()[-3000:])
        return None
    return exe


# every run on the Vulkan backend that asks nothing else of the stand-in for the host's loader goes through it all the
# same (run_built), so that the rules of the specification it holds are held in the whole suite: the folder main()
# built it in, the runs so far and what it reported in them
WATCHED = {"folder": None, "runs": 0, "faults": [], "lock": threading.Lock()}


def run_built(exe, log, env=None, tag=None, shapes="0", words=()):
    """runs a test program build_test made, with these words after its name. shapes: the file of the shapes kept from
    run to run (round 373), by default none, so that a test reads and writes no list of the user's"""
    env = dict(os.environ if env is None else env, HALO2_PORT_SHAPES=str(shapes))
    kept = None
    if WATCHED["folder"] and env.get("HALO2_PORT_GRAPHICS") == "vulkan" and "WATCH_LOG" not in env:
        with WATCHED["lock"]:
            WATCHED["runs"] += 1
            kept = WATCHED["folder"] / ("%s-%d.log" % (exe.name, WATCHED["runs"]))
        kept.unlink(missing_ok=True)
        env["WATCH_LOG"] = str(kept)
        env["LD_LIBRARY_PATH"] = str(WATCHED["folder"]) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
    try:
        p = run([str(exe)] + [str(word) for word in words], log, timeout=300, env=env)
        output, status = p.stdout, p.returncode
        if p.stderr.strip():
            output += "".join("stderr: " + line + "\n" for line in p.stderr.splitlines())
    except subprocess.TimeoutExpired as e:
        output = e.stdout.decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        status = "timeout"
    if kept is not None:
        found = kept.read_text(errors="replace").splitlines() if kept.exists() else []
        faults = sorted(set(line for line in found if line.startswith("REPORT ")))
        with WATCHED["lock"]:
            WATCHED["faults"] += ["%s%s: %s" % (exe.name, " (%s)" % tag if tag else "", line) for line in faults]
    (OUT / (exe.name + ("-" + tag if tag else "") + ".out")).write_text(output)
    calls = {}
    for line in output.splitlines():
        m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
        if m:
            calls.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
    return {"calls": calls, "status": status, "done": "\ndone " in "\n" + output, "output": output}


def run_host_test(test, objs, log, tag=""):
    """round 358: builds, links and runs one host C test (HOST_TESTS); tag names another build of the device's"""
    src = GRAPHICS / test
    obj = OUT / (src.stem + tag + ".o")
    exe = OUT / (src.stem + tag)
    p = run(RUNTIME_CC + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
    if p.returncode != 0 or p.stderr.strip():
        print("%s: the test did not compile cleanly" % test)
        print(p.stderr.strip()[-3000:])
        return None
    p = run(LINK + [str(obj)] + objs + LINK_LIBS + ["-o", str(exe)], log)
    if p.returncode != 0:
        print("%s: the test did not link" % test)
        print(p.stderr.strip()[-3000:])
        return None
    env = dict(os.environ)
    for name in ("HALO2_PORT_VERTEX_PLAN", "HALO2_PORT_VERTEX_FOUR", "HALO2_PORT_VERTEX_WIDE", "HALO2_PORT_GRAPHICS",
                 "HALO2_PORT_VERTEX_ROWS", "HALO2_PORT_VERTEX_BLOCK", "HALO2_PORT_STREAM_ROWS",
                 "HALO2_PORT_VERTEX_CODE", "HALO2_PORT_VERTEX_INDEXED",
                 "HALO2_PORT_VULKAN_FLAT_LODS", "HALO2_PORT_VULKAN_WHOLE_BITS",
                 "HALO2_PORT_VULKAN_TEXTURE_BYTES", "HALO2_PORT_VULKAN_FIRST_LANE", "HALO2_PORT_VULKAN_FIXED_STATE", "HALO2_PORT_VULKAN_TEXTURE_FOURS", "HALO2_PORT_VULKAN_BUSY_OWN",
                 "HALO2_PORT_VULKAN_PRESENT_EPOCH", "HALO2_PORT_VULKAN_TEXTURE_HINT",
                 "HALO2_PORT_VULKAN_RECORD_PLANES", "HALO2_PORT_VULKAN_RECORD_WIDE", "HALO2_PORT_VULKAN_TEXTURE_ROOM"):
        env.pop(name, None)
    env["HALO2_PORT_SHAPES"] = "0"
    env["SHAPES_TEST_FILE"] = str(OUT / ("shapes-host%s.bin" % tag))
    env["CODE_TEST_FOLDER"] = str(OUT / ("code-host%s" % tag))
    try:
        p = run([str(exe)], log, timeout=300, env=env)
        output, status = p.stdout, p.returncode
    except subprocess.TimeoutExpired as e:
        output = e.stdout.decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        status = "timeout"
    (OUT / (src.stem + tag + ".out")).write_text(output)
    calls = {}
    for line in output.splitlines():
        m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
        if m:
            calls.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
    return {"calls": calls, "status": status, "done": "\ndone " in "\n" + output, "output": output}



# round 378 (lane 7's round 353): the device built so that a number turned
# into a whole one that cannot hold it, or an address past the end of the
# address space, stops the program
STOPS_CC = ["-fsanitize=float-cast-overflow,pointer-overflow", "-fsanitize-trap=all"]


def run_stops_tests(objs, log, report):
    """round 378: the host C tests on a build of the device that stops at such a number or address. Returns 0 when every
    one of them passes"""
    objdir = OUT / "obj-stops"
    objdir.mkdir(parents=True, exist_ok=True)

    def one(src):
        obj = objdir / (src.stem + ".o")
        p = run(RUNTIME_CC + STOPS_CC + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        return str(obj) if p.returncode == 0 else None
    sources = sorted(GRAPHICS.glob("*.c"))
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        built = list(pool.map(one, sources))
    if None in built:
        report.append("the host C tests on a build that stops at a bad number: did not build")
        return 1
    device = set(src.stem + ".o" for src in sources)
    built += [o for o in objs if pathlib.Path(o).name not in device]
    with concurrent.futures.ThreadPoolExecutor(len(HOST_TESTS)) as pool:
        got = list(pool.map(lambda test: run_host_test(test, built, log, "-stops"), HOST_TESTS))
    wrong = []
    for test, result in zip(HOST_TESTS, got):
        if result is None:
            wrong.append("%s: did not build" % test)
            continue
        wrong.extend("%s: %s" % (test, what) for checks in result["calls"].values() for state, what in checks if state != "PASS")
        if result["status"] != 0 or not result["done"]:
            wrong.append("%s: stopped early or failed (exit %s)" % (test, result["status"]))
    report.append("the host C tests on a build that stops at a number no whole one holds and at an address past the end: %d "
                  "tests, %d wrong" % (len(HOST_TESTS), len(wrong)))
    for line in wrong[:20]:
        report.append("  FAIL stops: %s" % line)
    return 1 if wrong else 0


def picture_rows(path):
    """the pixels of a frame file (a 32-bit bitmap picture, bottom row
    first) as (width, height, bytes from the top row down), or None"""
    try:
        data = path.read_bytes()
    except OSError:
        return None
    if len(data) < 54 or data[:2] != b"BM" or int.from_bytes(data[28:30], "little") != 32:
        return None
    start = int.from_bytes(data[10:14], "little")
    width = int.from_bytes(data[18:22], "little")
    height = int.from_bytes(data[22:26], "little")
    if len(data) != start + width * height * 4:
        return None
    rows = [data[start + y * width * 4:start + (y + 1) * width * 4] for y in range(height)]
    return width, height, b"".join(reversed(rows))


def checksum(data):
    """frame_test.cpp's checksum of a frame's bytes"""
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


def drawn_lines(output):
    """a test's "drawn N <checksum>" lines: {N: checksum}, the checksum of
    what the backend held right before frame N was presented"""
    found = {}
    for line in output.splitlines():
        m = re.match(r"^drawn (\d+) ([0-9a-f]{8})$", line)
        if m:
            found[int(m.group(1))] = int(m.group(2), 16)
    return found


def only_drawn(frames, drawn):
    """the frames the test knows only by their drawn line (none, or another
    checksum, on their frame line), lowest first"""
    return sorted(n for n, value in drawn.items() if n not in frames or frames[n][2] != value)


def frame_file_known(frame_file, picture, frames, drawn):
    """round 356 (lane 8's request of its round 331): whether a frame file
    holds, byte for byte, the frame its notes name (the notes beside it
    and the picture are written together, one frame's): by that frame's
    line (size and checksum), or by its drawn line (checksum) with the
    notes' size. Returns (held, number, how)"""
    notes = pathlib.Path(str(frame_file) + ".txt")
    lines = notes.read_text().splitlines() if notes.exists() else []
    number = next((int(line.split("\t")[1]) for line in lines if line.startswith("frame\t")), 0)
    size = next((tuple(int(x) for x in line.split("\t")[1].split(" x ")) for line in lines
                 if line.startswith("size\t")), None)
    if picture is None or not number or size is None or picture[:2] != size:
        return False, number, "FAILS (frame %d in the notes, size %r, picture %r)" % (
            number, size, picture[:2] if picture else None)
    value = checksum(picture[2])
    if number in frames and frames[number][:2] == size and frames[number][2] == value:
        return True, number, "its frame line"
    if number in drawn and drawn[number] == value:
        return True, number, "its drawn line"
    line = frames.get(number)
    return False, number, "FAILS (frame %d: %d x %d %08x; its frame line %s, its drawn line %s)" % (
        number, picture[0], picture[1], value, "%d x %d %08x" % line if line else "none",
        "%08x" % drawn[number] if number in drawn else "none")


def frame_file_presented(picture, frames, drawn):
    """round 356: the frames of the test a picture is, byte for byte, by
    their frame line (size and checksum) or their drawn line (checksum,
    with the size every frame line of the test gives), lowest first"""
    if picture is None:
        return []
    sizes = set(shape[:2] for shape in frames.values())
    value = checksum(picture[2])
    return sorted(n for n in set(frames) | set(drawn)
                  if (n in frames and frames[n][:2] == picture[:2] and frames[n][2] == value) or
                  (n in drawn and drawn[n] == value and sizes == {picture[:2]}))


def run_frame_tests(objs, log, report, require_vulkan):
    """frame_test.cpp on the headless device and with the Vulkan backend
    on; returns 0 when every check passes, both frame files hold the frame
    the test computed and the two files are the same bytes"""
    status = 0
    unwaited = []
    turns = []
    if not write_game_program():
        report.append("draw: the game's built-in vertex program was not found in %s" % GAME_PROGRAM[0])
        return 1
    for test in FRAME_TESTS:
        stem = pathlib.Path(test).stem
        files = {}
        drawn = {}
        apart = {}
        depth_words = {}
        window_off = []
        window_left_out = 0
        early = {}
        epochs = {}
        flat_lods = {}
        hints = {}
        sets = {}
        states = {}
        record_planes = {}
        record_wides = {}
        places = {}
        # round 369
        queued_copies = {}
        # round 370
        resource_waits = {}
        visibility_out = {}
        stream_rows = {}
        codes = {}
        texture_bytes = {}
        texture_fours = {}
        first_lanes = {}
        busy_own = {}
        fours = {}
        wides = {}
        plans = {}
        # round 356: the frames the headless run knows only by their drawn
        # line (DRAWN_MODE writes the first of them)
        by_drawn = []
        modes = ("headless", "headless-one-thread", "vulkan", "vulkan-check", "vulkan-host-blend", "headless-newest",
                 DRAWN_MODE, "vulkan-refused", TURNS_MODE) + WINDOW_MODES + EVERY_MODES + VERTEX_MODES + (
                     NOTES_MODE, HASH_MODE, EARLY_OFF_MODE, FLOAT_DEPTH_MODE, EPOCH_CHECK_MODE, FLAT_LODS_CHECK_MODE,
                     WHOLE_OFF_MODE, BYTES_MODE, LANES_MODE, STATE_READ_MODE, FOURS_OFF_MODE, BUSY_WHOLE_MODE, BUSY_PAGE_MODE,
                     PRESENT_MOVE_MODE, HINT_CHECK_MODE, SETS_PER_DRAW_MODE, RECORD_PLANES_CHECK_MODE,
                     RECORD_WIDE_CHECK_MODE, PLACES_CHECK_MODE, STREAM_ROWS_CHECK_MODE, CODE_CHECK_MODE, WAITS_MODE,
                     SWIZZLED_CHECK_MODE, SWIZZLED_OPEN_MODE, DELAY_MODE)

        def prepared(mode):
            """a run's settings: its mode, its three files and its
            environment, or None where this test has no such run"""
            if (mode in EVERY_MODES or mode == NOTES_MODE) and stem != "frame_test":
                return None
            if mode == DRAWN_MODE and not by_drawn:
                return None
            if mode in (HASH_MODE, EARLY_OFF_MODE, FLOAT_DEPTH_MODE, EPOCH_CHECK_MODE, FLAT_LODS_CHECK_MODE, WHOLE_OFF_MODE,
                        BYTES_MODE, LANES_MODE, STATE_READ_MODE, FOURS_OFF_MODE, BUSY_WHOLE_MODE, BUSY_PAGE_MODE, PRESENT_MOVE_MODE,
                        HINT_CHECK_MODE, SETS_PER_DRAW_MODE, RECORD_PLANES_CHECK_MODE,
                        RECORD_WIDE_CHECK_MODE, PLACES_CHECK_MODE, WAITS_MODE, SWIZZLED_CHECK_MODE, SWIZZLED_OPEN_MODE,
                        DELAY_MODE) and stem != "pixel_test":
                return None
            if mode in VERTEX_MODES and stem == "frame_test":
                return None
            if mode in (STREAM_ROWS_CHECK_MODE, CODE_CHECK_MODE) and stem != "draw_test":
                return None
            frame_file = OUT / ("%s-%s.bmp" % (stem, mode))
            if frame_file.exists():
                frame_file.unlink()
            env = dict(os.environ, HALO2_PORT_FRAME_FILE=str(frame_file))
            env.pop("HALO2_PORT_WINDOW_FRAME_FILE", None)
            if mode in WINDOW_MODES:
                # round 350: the window's runs write no frame file (its read
                # back would wait for the host device at that frame) but the
                # frame the window was handed with that number, which must
                # be the test's own frame and the headless file's bytes; on
                # Vulkan the window gets each frame a present late, from the
                # copy the present's commands made
                env.pop("HALO2_PORT_FRAME_FILE")
            for name in ("HALO2_PORT_GRAPHICS", "HALO2_PORT_GRAPHICS_CHECK", "HALO2_PORT_FRAME_NUMBER",
                         "HALO2_PORT_VULKAN_HOST_BLEND", "HALO2_PORT_VULKAN_HOST_WEIGHING",
                         "HALO2_PORT_FRAME_FILE_SECONDS", "HALO2_PORT_FRAME_FILE_THREAD",
                         "HALO2_PORT_VULKAN_IMAGE_COPIES", "HALO2_PORT_VULKAN_PRESENT_WAIT",
                         "HALO2_PORT_VULKAN_RING_PARTS", "HALO2_PORT_VULKAN_RING_ROOM",
                         "HALO2_PORT_FRAME_NOTES", "HALO2_PORT_VERTEX_PLAN", "HALO2_PORT_VERTEX_REUSE", "HALO2_PORT_VERTEX_FOUR",
                         "HALO2_PORT_VULKAN_WIDE_INTEGERS", "HALO2_PORT_VULKAN_DEPTH_COLOUR",
                         "HALO2_PORT_VULKAN_TEXTURE_COMPARE", "HALO2_PORT_VULKAN_DEPTH_READ",
                         "HALO2_PORT_VULKAN_DEPTH_FLOAT", "HALO2_PORT_VULKAN_DIVISION",
                         "HALO2_PORT_VULKAN_TEXTURE_EPOCH", "HALO2_PORT_STREAM_PLAN", "HALO2_PORT_STREAM_ROWS",
                         "HALO2_PORT_VERTEX_CODE", "HALO2_PORT_VERTEX_WIDE", "HALO2_PORT_VERTEX_INDEXED",
                         "HALO2_PORT_RASTER_CLEAR", "HALO2_PORT_RASTER_VISIBILITY", "HALO2_PORT_RASTER_DELAY",
                         "HALO2_PORT_FRAME_FILE_QUEUE",
                         "HALO2_PORT_SWIZZLED_QUEUE", "HALO2_PORT_RESOURCE_WAITS", "HALO2_PORT_OUTSIDE",
                         "HALO2_PORT_DRAW_FRAMES", "HALO2_PORT_VISIBILITY_WAIT", "HALO2_PORT_VULKAN_MERGE",
                         "HALO2_PORT_VULKAN_FLAT_LODS", "HALO2_PORT_VULKAN_WHOLE_BITS",
                 "HALO2_PORT_VULKAN_TEXTURE_BYTES", "HALO2_PORT_VULKAN_FIRST_LANE", "HALO2_PORT_VULKAN_FIXED_STATE", "HALO2_PORT_VULKAN_TEXTURE_FOURS", "HALO2_PORT_VULKAN_BUSY_OWN",
                 "HALO2_PORT_VULKAN_PRESENT_EPOCH", "HALO2_PORT_VULKAN_TEXTURE_HINT",
                 "HALO2_PORT_VULKAN_RECORD_PLANES", "HALO2_PORT_VULKAN_RECORD_WIDE", "HALO2_PORT_VULKAN_TEXTURE_ROOM"):
                env.pop(name, None)
            # round 350: no window in any run but the window's own, whatever
            # the caller's environment holds
            for name in [n for n in env if n.startswith("HALO2_PORT_WINDOW")]:
                env.pop(name)
            if mode in WINDOW_MODES:
                # the window on, on the library's driver that shows nothing,
                # with no display to reach and an empty runtime folder; the
                # runtime's gamepad backends read no device
                runtime_dir = OUT / "window-runtime" / ("%s-%s" % (stem, mode))
                if runtime_dir.exists():
                    shutil.rmtree(runtime_dir)
                runtime_dir.mkdir(parents=True, mode=0o700)
                for name in WINDOW_CLEARED:
                    env.pop(name, None)
                env.update(HALO2_PORT_WINDOW="1", HALO2_PORT_WINDOW_DRIVER=WINDOW_DRIVER, SDL_VIDEODRIVER=WINDOW_DRIVER,
                           XDG_RUNTIME_DIR=str(runtime_dir), HALO2_PORT_GAMEPADS="0",
                           HALO2_PORT_WINDOW_FRAME_FILE=str(frame_file))
                assert env["HALO2_PORT_WINDOW_DRIVER"] in ("dummy", "offscreen") and \
                    not any(name in env for name in ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET"))
            # the software rasteriser's drawing threads: four (shared draws
            # whatever the host's processors), or the drawing thread alone,
            # whose frame must be the same bytes
            env["HALO2_PORT_RASTER_THREADS"] = "1" if mode == "headless-one-thread" else "4"
            if mode != "headless-newest" and mode not in EVERY_MODES and mode != NOTES_MODE:
                env["HALO2_PORT_FRAME_NUMBER"] = str(by_drawn[0] if mode == DRAWN_MODE else FRAME_FILE_NUMBER)
            if mode in EVERY_MODES or mode == NOTES_MODE:
                env["HALO2_PORT_FRAME_FILE_SECONDS"] = "0"
            if mode == NOTES_MODE:
                env["HALO2_PORT_FRAME_NOTES"] = "1"
                for leftover in (frame_file, pathlib.Path(str(frame_file) + ".txt")):
                    if leftover.exists():
                        leftover.unlink()
            if mode == "headless-vertex-words":
                env["HALO2_PORT_VERTEX_PLAN"] = "0"
                env["HALO2_PORT_VERTEX_REUSE"] = "0"
                env["HALO2_PORT_STREAM_PLAN"] = "0"
                env["HALO2_PORT_VERTEX_WIDE"] = "0"
            if mode == "headless-vertex-check":
                env["HALO2_PORT_VERTEX_PLAN"] = "check"
                env["HALO2_PORT_STREAM_PLAN"] = "check"
            if mode == STREAM_ROWS_CHECK_MODE:
                env["HALO2_PORT_STREAM_ROWS"] = "check"
            if mode == CODE_CHECK_MODE:
                env["HALO2_PORT_VERTEX_CODE"] = "check"
            if mode == WAITS_MODE:
                env["HALO2_PORT_RASTER_CLEAR"] = "0"
                env["HALO2_PORT_RASTER_VISIBILITY"] = "0"
                env["HALO2_PORT_FRAME_FILE_QUEUE"] = "0"
                env["HALO2_PORT_RESOURCE_WAITS"] = "0"
                env["HALO2_PORT_OUTSIDE"] = "0"
            if mode == DELAY_MODE:
                env["HALO2_PORT_RASTER_DELAY"] = str(DELAY_US)
            if mode == SWIZZLED_CHECK_MODE:
                env["HALO2_PORT_SWIZZLED_QUEUE"] = "check"
                env["HALO2_PORT_RESOURCE_WAITS"] = "check"
            if mode == SWIZZLED_OPEN_MODE:
                env["HALO2_PORT_SWIZZLED_QUEUE"] = "open"
            if mode == EVERY_CHECK_MODE:
                env["HALO2_PORT_FRAME_FILE_QUEUE"] = "check"
            if mode == HASH_MODE:
                env["HALO2_PORT_VULKAN_TEXTURE_COMPARE"] = "0"
            if mode == EARLY_OFF_MODE:
                env["HALO2_PORT_VULKAN_DEPTH_READ"] = "0"
            if mode == FLOAT_DEPTH_MODE:
                env["HALO2_PORT_VULKAN_DEPTH_FLOAT"] = "1"
            if mode == EPOCH_CHECK_MODE:
                env["HALO2_PORT_VULKAN_TEXTURE_EPOCH"] = "check"
            if mode == FLAT_LODS_CHECK_MODE:
                env["HALO2_PORT_VULKAN_FLAT_LODS"] = "check"
            if mode == WHOLE_OFF_MODE:
                env["HALO2_PORT_VULKAN_WHOLE_BITS"] = "0"
            if mode == BYTES_MODE:
                env["HALO2_PORT_VULKAN_TEXTURE_BYTES"] = "1"
            if mode == STATE_READ_MODE:
                env["HALO2_PORT_VULKAN_FIXED_STATE"] = "0"
            if mode == FOURS_OFF_MODE:
                env["HALO2_PORT_VULKAN_TEXTURE_FOURS"] = "0"
            if mode == LANES_MODE:
                env["HALO2_PORT_VULKAN_FIRST_LANE"] = "0"
            if mode == BUSY_WHOLE_MODE:
                env["HALO2_PORT_VULKAN_BUSY_OWN"] = "0"
            if mode == BUSY_PAGE_MODE:
                env["HALO2_PORT_VULKAN_BUSY_OWN"] = "2"
            if mode == PRESENT_MOVE_MODE:
                env["HALO2_PORT_VULKAN_PRESENT_EPOCH"] = "1"
            if mode == HINT_CHECK_MODE:
                env["HALO2_PORT_VULKAN_TEXTURE_HINT"] = "check"
            if mode == RECORD_PLANES_CHECK_MODE:
                env["HALO2_PORT_VULKAN_RECORD_PLANES"] = "check"
            if mode == RECORD_WIDE_CHECK_MODE:
                env["HALO2_PORT_VULKAN_RECORD_WIDE"] = "check"
            if mode == PLACES_CHECK_MODE:
                env["HALO2_PORT_PLACES"] = "check"
            if mode == SETS_PER_DRAW_MODE:
                env["HALO2_PORT_VULKAN_SETS_KEPT"] = "0"
                env["HALO2_PORT_VULKAN_STATE_KEPT"] = "0"
                env["HALO2_PORT_VULKAN_MERGE"] = "0"
            if mode == TURNS_MODE:
                env["HALO2_PORT_VULKAN_RING_PARTS"] = "1"
                env["HALO2_PORT_VULKAN_RING_ROOM"] = str(TURNS_ROOM)
            if mode.startswith("vulkan"):
                env["HALO2_PORT_GRAPHICS"] = "vulkan"
                env.setdefault("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
            if mode in ("vulkan-check", "vulkan-host-blend"):
                # the image and the headless device's memory side by side,
                # compared at every presented frame
                env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
            if mode == "vulkan-host-blend":
                # a host device without ordered reads of its colour
                # attachment (the rasterization order attachment access
                # extension): the shaders leave the blend to the host
                # device's blend unit, which rounds in its own steps; the
                # checks allow that (a step or a few apart, where blended)
                env["HALO2_PORT_VULKAN_HOST_BLEND"] = "1"
            if mode == "vulkan-refused":
                # the switch on and no host device to be had: one note, and
                # the headless device's own paths go on
                env["HALO2_PORT_VULKAN_DEVICE"] = "no such device"
            # the visibility tests' log (HALO2_PORT_VISIBILITY_LOG): a line
            # for each test ended and each result read
            visibility_log = OUT / ("%s-%s-visibility.txt" % (stem, mode))
            if visibility_log.exists():
                visibility_log.unlink()
            if stem == "pixel_test":
                env["HALO2_PORT_VISIBILITY_LOG"] = str(visibility_log)
            # round 349: where each frame's time went (graphics_time.c), a
            # row per presented frame, on the headless device and on Vulkan
            times_file = OUT / ("%s-%s-times.tsv" % (stem, mode))
            if times_file.exists():
                times_file.unlink()
            env.pop("HALO2_PORT_GRAPHICS_TIMES", None)
            if mode in ("headless", "vulkan") + WINDOW_MODES:
                env["HALO2_PORT_GRAPHICS_TIMES"] = str(times_file)
            return mode, frame_file, visibility_log, times_file, env

        # round 372: the program is built once, and the runs go
        # FRAME_RUNS_AT_ONCE side by side (each writes files of its own name);
        # the headless one first and alone, as what it drew decides whether
        # DRAWN_MODE has a run. They are looked at in the modes' order
        exe = build_test(test, objs, log)
        if exe is None:
            report.append("%s: did not build" % test)
            return 1

        def finished():
            """each run and its result, in order"""
            first = prepared(modes[0])
            yield first, run_built(exe, log, first[4], first[0])
            rest = [settings for settings in map(prepared, modes[1:]) if settings]
            with concurrent.futures.ThreadPoolExecutor(FRAME_RUNS_AT_ONCE) as pool:
                yield from zip(rest, pool.map(lambda settings: run_built(exe, log, settings[4], settings[0]), rest))

        for (mode, frame_file, visibility_log, times_file, _), result in finished():
            backend = next((line[8:] for line in result["output"].splitlines() if line.startswith("backend ")), "?")
            # round 350: the window's state at the end of the run ("window
            # <state> <frames shown> <width> <height> <scale> <library
            # loaded>", test.h)
            window = next(([int(x) for x in line.split()[1:7]] for line in result["output"].splitlines()
                           if re.match(r"^window \d+ \d+ \d+ \d+ \d+ -?\d+$", line)), None)
            said = [line[8:] for line in result["output"].splitlines() if line.startswith("stderr: port window")]
            # round 365: the device's calls of the window's answer, made
            # and left out ("window answers <made> <left out>", test.h)
            answers = next(([int(x) for x in line.split()[2:4]] for line in result["output"].splitlines()
                            if re.match(r"^window answers \d+ \d+$", line)), None)
            if mode not in WINDOW_MODES:
                # off: no frame shown, nothing said (the library is loaded only
                # when a window is asked for); round 365: and the window's
                # answer never called from the draws (left out at each one)
                window_off.append((mode, window is not None and window[0] == 0 and window[1] == 0 and window[5] == 0
                                   and not said and answers is not None and answers[0] == 0))
                window_left_out += answers[1] if answers is not None else 0
            else:
                try:
                    presented = max(len(times_file.read_text().splitlines()) - 1, 0)
                except OSError:
                    presented = 0
                if window is not None and window[0] == 2:
                    report.append("window (%s, %s): NOT RUN: no window here (%s)" % (
                        test, mode, said[0] if said else "no note"))
                else:
                    # a frame behind the present on both paths (the last
                    # one or two not shown when the test ends): the software
                    # path's frame is copied in the queue's order and shown
                    # at the next present
                    low = presented - (1 if mode == "headless-window" else 2)
                    # round 365: and the window's answer called from the
                    # draws, never left out
                    fine = window is not None and window[0] == 1 and presented > 0 and \
                        low <= window[1] <= presented and window[5] == 1 and \
                        len([line for line in said if " x " in line and "video driver %s" % WINDOW_DRIVER in line]) == 1 \
                        and answers is not None and answers[0] > 0 and answers[1] == 0
                    report.append("window (%s, %s): %s" % (
                        test, "headless" if mode == "headless-window" else backend,
                        "shown %d of %d presented frames%s, the window %d x %d at the end, on the library's %s "
                        "driver (no display); its answer called %d times from the draws" % (
                            window[1], presented, "" if window[1] == presented else " (a frame behind the present)",
                            window[2], window[3], WINDOW_DRIVER, answers[0]) if fine else
                        "FAILS (state %r, %d presented, said %r, answers %r)" % (window, presented, said[:3], answers)))
                    if not fine:
                        status = 1
            if mode in ("headless", "vulkan") and (mode == "headless" or backend.startswith("vulkan")):
                fine, what = frame_times_fine(times_file, mode, result)
                # round 349: the copies back to memory, by what asked for
                # them, add up to all of them
                notes = pathlib.Path(str(frame_file) + ".txt")
                lines = notes.read_text().splitlines() if notes.exists() else []
                total = [line.split("\t")[1] for line in lines
                         if line.startswith("copies of the backend's image to the memory\t")]
                by = [line.split("\t")[1] for line in lines if line.startswith("of them, by what asked: a lock,")]
                summed = bool(total) and bool(by) and int(total[0]) == sum(int(x) for x in by[0].split(", "))
                what += "; copies back to memory by what asked: %s" % (
                    "%s, adding up to %s" % (by[0], total[0]) if summed else "FAILS (%r, %r)" % (total, by))
                report.append("frame times (%s, %s): %s" % (test, mode, what))
                if not fine or not summed:
                    status = 1
            if mode in ("headless", "vulkan", "vulkan-check") and (mode == "headless" or backend.startswith("vulkan")):
                # round 350: on Vulkan the present gives the frame's commands
                # to the host device without a wait (the frame written to the
                # file is read back, with a wait, at frame 4; a test that
                # reads its frame back before each present leaves nothing to
                # give then, so the count is summed over the frame tests);
                # with the check every present waits; none on the headless
                # device
                notes = pathlib.Path(str(frame_file) + ".txt")
                lines = notes.read_text().splitlines() if notes.exists() else []
                given = [[int(x) for x in line.split("\t")[1].split(", ")] for line in lines
                         if line.startswith("presents whose commands went to the host device without a wait")]
                if mode == "vulkan":
                    fine = bool(given)
                    if fine:
                        unwaited.append(given[0][0])
                else:
                    fine = bool(given) and given[0] == [0, 0, 0]
                report.append("presents without a wait (%s, %s): %s" % (
                    test, mode, "%d up to the frame file's frame %d, %d command buffers waited for before recording "
                    "into them again" % (given[0][0], FRAME_FILE_NUMBER, given[0][1]) if fine else
                    "FAILS (%r)" % given))
                if not fine:
                    status = 1
                # round 354 (lane 2's request of its round 239): the device
                # waits for the software path's queued draws at the top of
                # every present (one a frame up to the frame file's frame,
                # whose notes are taken at its present) and before the
                # frame file and the locks (more in all)
                waits = next(([int(x) for x in line.split("\t")[1].split(", ")] for line in lines
                              if line.startswith("waits for the software path's queued draws")), None)
                number = next((int(line.split("\t")[1]) for line in lines if line.startswith("frame\t")), 0)
                fine = waits is not None and number == FRAME_FILE_NUMBER and waits[1] == 0 and waits[0] > 0
                report.append("software path's waits (%s, %s): %s" % (
                    test, mode, "%d at the tops of the %d presents up to the frame file's frame %d (the present is "
                    "taken in the queue's order), %d in all" % (
                        waits[1], number, FRAME_FILE_NUMBER, waits[0]) if fine else
                    "FAILS (%r, frame %d)" % (waits, number)))
                if not fine:
                    status = 1
            if stem == "pixel_test" and mode in ("headless", "vulkan", "vulkan-check", WAITS_MODE) and \
                    (mode in ("headless", WAITS_MODE) or backend.startswith("vulkan")):
                # pixel_test.cpp's two tests: ended, then read in the other
                # order, 2,800 and 60,800 pixels, none waiting for a query
                rows = [line.split("\t") for line in visibility_log.read_text().splitlines()[1:]] \
                    if visibility_log.exists() else []
                ends = [row for row in rows if row[0] == "end"]
                reads = [(int(row[2]), int(row[4]), int(row[6])) for row in rows if row[0] == "read"]
                fine = len(ends) == 2 and reads == [(23, 2800, 0), (13, 60800, 0)]
                # round 369: the tests that ended with a count still to come
                # (the headless device's draws left in the software path's
                # queue; the backend's queries not read yet)
                out = sum(1 for row in ends if len(row) > 6 and row[6] != "0")
                visibility_out[mode] = out if fine else None
                report.append("visibility log (%s, %s): %s" % (test, mode,
                    "2 tests ended (%d of them with a count still to come), read as 2,800 and 60,800 pixels" % out
                    if fine else "FAILS (%r)" % rows))
                if not fine:
                    status = 1
            if mode == "vulkan-refused":
                checks = result["calls"].get("frame", []) + result["calls"].get("depth", []) + \
                    result["calls"].get("draw", []) + result["calls"].get("pixel", [])
                good = sum(1 for state, _ in checks if state == "PASS")
                noted = sum(1 for line in result["output"].splitlines() if line.startswith("stderr: graphics: Vulkan backend off"))
                fine = backend == "headless" and checks and good == len(checks) and noted == 1 and \
                    result["status"] == 0 and result["done"]
                report.append("frame (%s, the switch on and no Vulkan device to be had): %s" % (
                    test, "one note and the headless device goes on, %d checks pass" % good if fine else
                    "FAILS (backend %s, %d of %d checks, %d notes)" % (backend, good, len(checks), noted)))
                if not fine:
                    status = 1
                continue
            if mode.startswith("vulkan") and not backend.startswith("vulkan"):
                note = next((line for line in result["output"].splitlines() if line.startswith("stderr: graphics:")), "")
                if result["status"] != 0 or not result["done"]:
                    # no backend line because the test stopped (its own
                    # output lost with it), not because the host has no
                    # Vulkan device: a failure
                    report.append("frame (%s, %s): FAILS: stopped early or failed (exit %s; %s)" % (
                        test, mode, result["status"], note[8:] or "no note"))
                    status = 1
                    continue
                report.append("frame (%s): NOT RUN on the Vulkan backend: this host gave none (%s)" % (
                    test, note[8:] or "no note"))
                if require_vulkan:
                    status = 1
                continue
            # the frame's colour ("frame"), its depth and stencil buffer
            # ("depth"), the draws ("draw") and the pixel stage ("pixel")
            checks = result["calls"].get("frame", []) + result["calls"].get("depth", []) + \
                result["calls"].get("draw", []) + result["calls"].get("pixel", [])
            depth_checks = result["calls"].get("depth", [])
            drawn[mode] = [line for line in result["output"].splitlines() if line.startswith("drawn ")]
            # round 346: the checksums of depth words the test prints
            # (pixel_test.cpp's light passes): the same in every way
            depth_words[mode] = [line for line in result["output"].splitlines() if line.startswith("depth words ")]
            apart[mode] = [line for line in result["output"].splitlines() if line.startswith("apart ")]
            good = sum(1 for state, _ in checks if state == "PASS")
            frames = {}
            for line in result["output"].splitlines():
                m = re.match(r"^frame (\d+) (\d+) (\d+) ([0-9a-f]{8})$", line)
                if m:
                    frames[int(m.group(1))] = (int(m.group(2)), int(m.group(3)), int(m.group(4), 16))
            picture = picture_rows(frame_file)
            if mode == NOTES_MODE:
                # round 352: the notes alone, the last frame's, no picture
                notes = pathlib.Path(str(frame_file) + ".txt")
                lines = notes.read_text().splitlines() if notes.exists() else []
                number = next((int(line.split("\t")[1]) for line in lines if line.startswith("frame\t")), 0)
                written = next((int(line.split("\t")[1]) for line in lines if line.startswith("frame files written\t")), 0)
                alone = any(line.startswith("frame pictures\tnone") for line in lines)
                left = [p.name for p in (pathlib.Path(str(frame_file) + ".tmp"), pathlib.Path(str(notes) + ".tmp"))
                        if p.exists()]
                fine = alone and not frame_file.exists() and number == len(frames) and written == len(frames) and \
                    number > 1 and not left and result["status"] == 0 and result["done"]
                report.append("frame notes alone (%s, headless): %s" % (
                    test, "no picture written, the notes left are the last frame's (%d of %d presented, %d notes "
                    "written, one a frame)" % (number, len(frames), written) if fine else
                    "FAILS (frame %d of %d, written %d, picture %s, alone %s, left %r, exit %s)" % (
                        number, len(frames), written, frame_file.exists(), alone, left, result["status"])))
                if not fine:
                    status = 1
                continue
            if mode in VERTEX_MODES or mode == "headless":
                # round 352: the vertex stage's counts in the frame's notes
                notes = pathlib.Path(str(frame_file) + ".txt")
                lines = notes.read_text().splitlines() if notes.exists() else []
                reuse = next(([int(x) for x in line.split("\t")[1].split(", ")] for line in lines
                              if line.startswith("vertices of draws through indices taken from")), None)
                plan = next(([int(x) for x in line.split("\t")[1].split(", ")] for line in lines
                             if line.startswith("vertices run by the decoded program and by the words'")), None)
                if mode == "headless":
                    fine = reuse is not None and plan == [0, 0] and reuse[1:] == [0, 0]
                    what = "%d vertices of draws through indices taken from the draw's own earlier run, up to the " \
                        "frame file's frame %d" % (reuse[0], FRAME_FILE_NUMBER) if fine else "FAILS (%r, %r)" % (reuse, plan)
                elif mode == "headless-vertex-words":
                    fine = reuse == [0, 0, 0] and plan == [0, 0]
                    what = "the words' interpreter, every vertex run (none reused)" if fine else \
                        "FAILS (%r, %r)" % (reuse, plan)
                else:
                    fine = reuse is not None and plan is not None and plan[0] > 0 and plan[1] == 0 and \
                        reuse[1] == reuse[0] and reuse[2] == 0
                    what = "%d vertices run both ways and compared bit for bit, %d different; %d reused vertices run " \
                        "again and compared, %d different" % (plan[0], plan[1], reuse[1], reuse[2]) if fine else \
                        "FAILS (%r, %r)" % (reuse, plan)
                report.append("vertex stage (%s, %s): %s" % (test, mode, what))
                if not fine:
                    status = 1
            if mode == "headless":
                # round 356: the frames known only by their drawn line
                by_drawn = only_drawn(frames, drawn_lines(result["output"]))
            if mode == "headless-newest":
                # without a frame number the first frame is written, then
                # the newest at most once a second: one of the test's frames.
                # Round 353 (lane 2's request): a frame the test has no copy
                # of (draw_test.cpp's frame 5: its "frame 5" line is the
                # test's own copy, not the picture) is known by its "drawn N"
                # line, the checksum of what the backend held right before
                # that frame was presented. Round 356 (lane 8's request of its
                # round 331, the line failing under load): the file is
                # checked as the frame its notes name, by that frame's line
                # or its drawn line, with the notes' size (pixel_test.cpp's
                # frame 5 has a drawn line and no frame line, so round 353's
                # rule, which took the size from the frame line, failed it)
                shown = drawn_lines(result["output"])
                held, number, how = frame_file_known(frame_file, picture, frames, shown)
                said = "holds frame %d of %d presented (the frame its notes name), byte for byte, by %s" % (
                    number, max(list(frames) + list(shown) + [0]), how)
                if not held:
                    # the writer puts the picture in place, then the notes;
                    # at exit it is given at most 5 s to finish
                    # (port_frame_writer_finish), so on a very loaded host the
                    # notes can be the frame before the picture's: then any
                    # frame the test presented
                    other = frame_file_presented(picture, frames, shown)
                    if other:
                        held = True
                        said = "holds frame %d of %d presented, byte for byte, the notes beside it frame %d's (the " \
                            "writer still had the picture's notes at exit)" % (
                                other[0], max(list(frames) + list(shown) + [0]), number)
                report.append("frame file without a number (%s, headless): %s" % (test, said if held else how))
                if not held:
                    status = 1
                continue
            if mode == DRAWN_MODE:
                # round 356: the first frame known only by its drawn line,
                # written by number and put through the check above, as if
                # the once-a-second write had landed on it
                held, number, how = frame_file_known(frame_file, picture, frames, drawn_lines(result["output"]))
                fine = held and number == by_drawn[0] and how == "its drawn line" and result["status"] == 0 and \
                    result["done"]
                report.append("frame file at a frame known only by its drawn line (%s, headless): %s" % (
                    test, "frame %d, the first of the frames it knows only by their drawn line (%s), passes the "
                    "check of the frame file without a number, by its drawn line and its notes' size" % (
                        number, ", ".join(str(n) for n in by_drawn))
                    if fine else "FAILS (frame %d of %r: %s, exit %s)" % (number, by_drawn, how, result["status"])))
                if not fine:
                    status = 1
                continue
            if mode in EVERY_MODES:
                # round 351: the file left at the end is the frame its notes
                # name (on Vulkan the pixels come a present later than the
                # notes were built), a later frame than the first (which the
                # presenting thread writes), with no temporary file left
                notes = pathlib.Path(str(frame_file) + ".txt")
                lines = notes.read_text().splitlines() if notes.exists() else []
                number = next((int(line.split("\t")[1]) for line in lines if line.startswith("frame\t")), 0)
                written = next((int(line.split("\t")[1]) for line in lines if line.startswith("frame files written\t")), 0)
                shape = frames.get(number)
                left = [p.name for p in (pathlib.Path(str(frame_file) + ".tmp"), pathlib.Path(str(notes) + ".tmp"))
                        if p.exists()]
                held = picture is not None and shape is not None and picture[:2] == shape[:2] and \
                    checksum(picture[2]) == shape[2]
                fine = held and number >= 2 and written >= 2 and not left and result["status"] == 0 and result["done"]
                # round 369: the headless runs' frames come from copies made
                # in the software path's queue (the notes' line of the
                # queue's steps: swizzled copies queued, frames queued, the
                # copies' check's two counts, the frames' check's two); with
                # the frames' check each one is compared with the memory
                # after a wait, none different
                queue_line = next((line.split("\t")[-1].split(", ") for line in lines
                                   if line.startswith("copies of a swizzled target into rows made in the software")), [])
                queue_counts = [int(x) for x in queue_line] if len(queue_line) == 6 and \
                    all(x.isdigit() for x in queue_line) else None
                queue_said = ""
                if mode == "headless-every":
                    fine = fine and queue_counts is not None and queue_counts[1] >= 1 and queue_counts[4] == 0
                    queue_said = ", %s of them copied in the software path's queue" % (
                        queue_counts[1] if queue_counts else "?")
                if mode == EVERY_CHECK_MODE:
                    fine = fine and queue_counts is not None and queue_counts[1] >= 1 and \
                        queue_counts[4] == queue_counts[1] and queue_counts[5] == 0
                    queue_said = ", %s of them copied in the software path's queue and each compared with the " \
                        "memory after a wait, none different" % (queue_counts[1] if queue_counts else "?")
                report.append("frame file off the frame's path (%s, %s): %s" % (
                    test, backend, "the file left is frame %d of %d presented, byte for byte, with that frame's notes "
                    "(%d files written, all but the first by the writer's thread%s)" % (
                        number, len(frames), written,
                        ", their pixels from the copies the presents' own commands made" if mode == "vulkan-every"
                        else queue_said)
                    if fine else "FAILS (frame %d, held %s, written %d, left %r, exit %s, the queue's steps %r)" % (
                        number, held, written, left, result["status"], queue_counts)))
                if not fine:
                    status = 1
                # round 363 (lane 12's request of its round 290): the writer's
                # thread (these runs write through it; the others write their
                # numbered frame on the presenting thread and start none)
                # took the runtime's alternate signal stack first
                # (port_host_fault_stack)
                stacks = [line.split()[2] for line in result["output"].splitlines()
                          if line.startswith("thread stacks ")]
                fine = stacks == ["1"]
                report.append("fault stack (%s, %s): %s" % (test, backend, "the frame file's writer thread ran with the "
                              "runtime's alternate signal stack" if fine else "FAILS (%r)" % stacks))
                if not fine:
                    status = 1
                continue
            wanted = frames.get(FRAME_FILE_NUMBER)
            held = picture is not None and wanted is not None and picture[:2] == wanted[:2] and \
                checksum(picture[2]) == wanted[2]
            if mode == TURNS_MODE:
                # round 351: how often a ring's part was used up, up to the
                # frame file's frame (summed over the frame tests below)
                notes = pathlib.Path(str(frame_file) + ".txt")
                lines = notes.read_text().splitlines() if notes.exists() else []
                turned = [int(line.split("\t")[1]) for line in lines
                          if line.startswith("times a ring's part was used up")]
                turns.append(turned[0] if turned else -1)
                report.append("rings in parts (%s): %s" % (test, "a part used up %d times up to the frame file's "
                              "frame %d, the commands going on without a wait each time" % (
                                  turned[0], FRAME_FILE_NUMBER) if turned else "FAILS (no count in the notes)"))
                if not turned:
                    status = 1
            report.append("frame (%s, %s): %d checks pass (%d of them the depth buffer's, %d the draws', "
                          "%d the pixel stage's), %d fail; frame file: frame %d %s" % (
                test, backend + (", one drawing thread" if mode == "headless-one-thread" else "") +
                (", the host device's blend (as on a host without ordered attachment reads)"
                 if mode == "vulkan-host-blend" else "") +
                (", the window on (the library's %s driver)" % WINDOW_DRIVER if mode in WINDOW_MODES else "") +
                (", a ring's part used up every few triangles" if mode == TURNS_MODE else "") +
                (", the textures' hash at each draw (as before round 352)" if mode == HASH_MODE else "") +
                (", without the early depth test (as before round 355)" if mode == EARLY_OFF_MODE else "") +
                (", on the floating-point depth buffer" if mode == FLOAT_DEPTH_MODE else "") +
                (", the textures compared at every draw with the epoch's check" if mode == EPOCH_CHECK_MODE else "") +
                (", the levels of detail worked out both ways and compared" if mode == FLAT_LODS_CHECK_MODE else "") +
                (", the shaders' whole numbers by the host device's conversion (as before round 359)"
                 if mode == WHOLE_OFF_MODE else "") +
                (", the textures' images of bytes" if mode == BYTES_MODE else "") +
                (", the triangle's flat numbers from each lane (as before round 360)" if mode == LANES_MODE else "") +
                (", the texel reads' state from the uniform buffer (as before round 372)" if mode == STATE_READ_MODE
                 else "") +
                (", the textures' images of four floats" if mode == FOURS_OFF_MODE else "") +
                (", every busy test moving the whole memory's epoch (as before round 362)"
                 if mode == BUSY_WHOLE_MODE else "") +
                (", the vertex words' busy tests on their first page" if mode == BUSY_PAGE_MODE else "") +
                (", the presents moving the memory's epoch (as before round 363)" if mode == PRESENT_MOVE_MODE else "") +
                (", the texture table's hint checked against its search" if mode == HINT_CHECK_MODE else "") +
                (", a descriptor set made and every state command recorded at every draw (as before round 365)" if mode == SETS_PER_DRAW_MODE
                 else "") +
                (", the record's planes made both ways and compared" if mode == RECORD_PLANES_CHECK_MODE else "") +
                (", each triangle's record written both ways and compared" if mode == RECORD_WIDE_CHECK_MODE else "") +
                (", each draw's places compared with its triangles written out" if mode == PLACES_CHECK_MODE else "") +
                (", the streams read into the rows and at the vertex and compared" if mode == STREAM_ROWS_CHECK_MODE
                 else "") +
                (", the vertex programs' code and the loops compared" if mode == CODE_CHECK_MODE else "") +
                (", every clear, swizzled copy and visibility test's draw after a wait (as before lane 2's queued "
                 "ones)" if mode == WAITS_MODE else "") +
                (", every band of a queued draw kept back %d us" % DELAY_US if mode == DELAY_MODE else "") +
                (", the swizzled copies made in the queue compared with the device's own"
                 if mode == SWIZZLED_CHECK_MODE else "") +
                (", the swizzled copies into rows in the queue and the copies back the device's own"
                 if mode == SWIZZLED_OPEN_MODE else "") +
                (", the vertex stage as before round 352" if mode == "headless-vertex-words" else "") +
                (", the vertex plan's check" if mode == "headless-vertex-check" else ""),
                good, sum(1 for state, _ in depth_checks if state == "PASS"),
                sum(1 for state, _ in result["calls"].get("draw", []) if state == "PASS"),
                sum(1 for state, _ in result["calls"].get("pixel", []) if state == "PASS"), len(checks) - good,
                FRAME_FILE_NUMBER,
                "(%d x %d) holds the test's own frame byte for byte%s" % (picture[:2] + (
                    " (the frame the window got)" if mode in WINDOW_MODES else "",)) if held else "FAILS"))
            for state, what in checks:
                if state != "PASS":
                    report.append("  FAIL frame (%s): %s" % (mode, what))
            if good != len(checks) or not checks or not held or result["status"] != 0 or not result["done"]:
                status = 1
                if result["status"] != 0 or not result["done"]:
                    report.append("%s (%s): stopped early or failed (exit %s)" % (test, mode, result["status"]))
            if frame_file.exists():
                files[mode] = frame_file
            if mode == FLOAT_DEPTH_MODE and backend.startswith("vulkan") and \
                    "depth buffer: 32-bit float depth" not in result["output"]:
                report.append("  FAIL %s, %s: not on the floating-point depth buffer" % (test, mode))
                status = 1
            if mode in ("vulkan", "vulkan-check", EARLY_OFF_MODE) and stem == "pixel_test" and \
                    backend.startswith("vulkan"):
                # round 355: the shapes with the early depth test, as the test
                # counted them at its end
                counted = [line.split()[3] for line in result["output"].splitlines()
                           if line.startswith("early depth shapes ")]
                early[mode] = int(counted[0]) if counted and counted[0].isdigit() else -1
            if stem == "draw_test" and mode in ("headless", STREAM_ROWS_CHECK_MODE) + VERTEX_MODES:
                # round 368: the blocks whose attributes were read straight
                # into the vertex stage's rows, compared, different
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("stream rows ")]
                stream_rows[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 3 and \
                    all(x.isdigit() for x in counted[0]) else None
            if stem == "draw_test" and mode in ("headless", CODE_CHECK_MODE) + VERTEX_MODES:
                # round 368: the blocks run by their program's own code,
                # programs written, found again, refused, compared, different
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("vertex code ")]
                codes[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 6 and \
                    all(x.isdigit() for x in counted[0]) else None
            if stem == "draw_test" and mode in ("headless",) + VERTEX_MODES:
                # round 357: the vertices run four at once, as the test
                # counted them at its end
                counted = [line.split()[4:] for line in result["output"].splitlines()
                           if line.startswith("vertices four at once ")]
                fours[mode] = [int(x) for x in counted[0]] if counted and all(x.isdigit() for x in counted[0]) \
                    else None
                # round 358: the scalar steps on all lanes at once and lane
                # by lane, and the stream plan's draws, checks, differences
                for key, store in (("scalar steps wide ", wides), ("stream plan ", plans)):
                    counted = [line[len(key):].split() for line in result["output"].splitlines()
                               if line.startswith(key)]
                    store[mode] = [int(x) for x in counted[0]] if counted and counted[0] and \
                        all(x.isdigit() for x in counted[0]) else None
            if mode in ("vulkan", EPOCH_CHECK_MODE, PRESENT_MOVE_MODE) and stem == "pixel_test" and \
                    backend.startswith("vulkan"):
                # round 357: the textures' compares the memory's epoch left
                # out (plain run), or would leave out and of them changed
                # (the check)
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("texture epochs ")]
                epochs[mode] = [int(x) for x in counted[0]] if counted and all(x.isdigit() for x in counted[0]) \
                    else None
            if mode in ("vulkan", HINT_CHECK_MODE) and stem == "pixel_test" and backend.startswith("vulkan"):
                # round 364: the texture table's hint: found through it,
                # searched, with the check compared and different
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("texture hints ")]
                hints[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 4 and \
                    all(x.isdigit() for x in counted[0]) else None
            if mode in ("vulkan", RECORD_PLANES_CHECK_MODE) and stem == "pixel_test" and backend.startswith("vulkan"):
                # round 367: the record's planes for the stages read alone:
                # made, stages made, left out, handed to lane 2's call, with
                # the check compared and different
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("record planes ")]
                record_planes[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 6 and \
                    all(x.isdigit() for x in counted[0]) else None
            if mode in ("headless", "headless-one-thread", "vulkan", WAITS_MODE, SWIZZLED_CHECK_MODE,
                        SWIZZLED_OPEN_MODE) and stem == "pixel_test":
                # round 369: the swizzled targets' copies into rows that went
                # into the software path's queue, and the frames for the
                # file copied there
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("queued copies ")]
                queued_copies[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 4 and \
                    all(x.isdigit() for x in counted[0]) else None
                # round 370: the waits for one resource's memory alone, with
                # the check compared and different
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("resource waits ")]
                resource_waits[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 3 and \
                    all(x.isdigit() for x in counted[0]) else None
            if mode in ("vulkan", RECORD_WIDE_CHECK_MODE) and stem == "pixel_test" and backend.startswith("vulkan"):
                # round 368: the triangles' records written wide, one
                # number at a time, with the check compared and different
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("record wide ")]
                record_wides[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 4 and \
                    all(x.isdigit() for x in counted[0]) else None
            if mode in ("vulkan", PLACES_CHECK_MODE) and stem == "pixel_test" and backend.startswith("vulkan"):
                # round 373: the draws made from their triangles' places,
                # their triangles, handed back; with the check the draws
                # compared and different
                counted = [line.split()[1:] for line in result["output"].splitlines() if line.startswith("places ")]
                places[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 5 and \
                    all(x.isdigit() for x in counted[0]) else None
            if mode in ("vulkan", SETS_PER_DRAW_MODE) and stem == "pixel_test" and backend.startswith("vulkan"):
                # round 365: the descriptor sets made, kept sets taken
                # again, pools reset
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("descriptor sets ")]
                sets[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 3 and \
                    all(x.isdigit() for x in counted[0]) else None
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("state commands ")]
                states[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 2 and \
                    all(x.isdigit() for x in counted[0]) else None
            if mode in ("vulkan", LANES_MODE) and stem == "pixel_test" and backend.startswith("vulkan"):
                # round 360: the first lane's flat numbers (plain run on
                # llvmpipe) and each lane's own (the switch at 0)
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("first lane ")]
                first_lanes[mode] = (int(counted[0][0]) if counted and counted[0] and counted[0][0].isdigit() else None,
                                     backend,
                                     # round 361: the subgroup's lanes where the first lane is read (0 where not)
                                     int(counted[0][1]) if counted and len(counted[0]) > 1 and counted[0][1].isdigit()
                                     else None)
            if stem == "pixel_test":
                # round 362: the busy tests' draws: compares left out,
                # compares, kept textures marked, busy tests of a texture on
                # its own memory, of type 0 and of any other kind on the
                # whole epoch, of type 0 on its first page
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("busy own ")]
                busy_own[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 7 and \
                    all(x.isdigit() for x in counted[0]) else None
            if mode in ("vulkan", FOURS_OFF_MODE, STATE_READ_MODE) and stem == "pixel_test" and \
                    backend.startswith("vulkan"):
                # round 372: the images of fours made and filled
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("texture fours ")]
                texture_fours[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 2 and \
                    all(x.isdigit() for x in counted[0]) else None
            if mode in ("vulkan", BYTES_MODE) and stem == "pixel_test" and backend.startswith("vulkan"):
                # round 360: the textures' images of four floats (plain run)
                # and of bytes (the switch at 1)
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("texture bytes ")]
                texture_bytes[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 4 and \
                    all(x.isdigit() for x in counted[0]) else None
            if mode in ("vulkan", FLAT_LODS_CHECK_MODE) and stem == "pixel_test" and backend.startswith("vulkan"):
                # round 359: the triangles' levels of detail on the flat
                # stages alone (plain run), and compared with the old way
                # (the check)
                counted = [line.split()[2:] for line in result["output"].splitlines()
                           if line.startswith("flat lods ")]
                flat_lods[mode] = [int(x) for x in counted[0]] if counted and len(counted[0]) == 5 and \
                    all(x.isdigit() for x in counted[0]) else None
        if fours:
            # round 357: the stream draws' vertices four at once with the
            # decoded program and its check, none with the words
            plain, words, checked = fours.get("headless"), fours.get(VERTEX_MODES[0]), fours.get(VERTEX_MODES[1])
            # (the plain run takes the vertices given one at a time in fours
            # too, HALO2_PORT_VERTEX_HELD, which the check does not)
            fine = plain is not None and words == [0, 0] and checked is not None and plain[1] >= checked[1] > 0
            report.append("vertices four at once (%s): %s" % (test, (
                "%d vertices in %d runs (%d with the vertex plan's check, which compared each with the words' "
                "interpreter); none with the words' interpreter" % (plain[1], plain[0], checked[1])) if fine else
                "FAILS (%r)" % fours))
            if not fine:
                status = 1
        if wides or plans:
            # round 358: the scalar steps on all lanes at once, the reads
            # worked out once a draw; neither with the words, both with the
            # check, which read every vertex both ways and found none
            # different
            plain, words, checked = wides.get("headless"), wides.get(VERTEX_MODES[0]), wides.get(VERTEX_MODES[1])
            fine = plain is not None and len(plain) == 2 and plain[0] > 0 and plain[1] == 0 and \
                words == [0, 0] and checked is not None and plain[0] >= checked[0] > 0 and checked[1] == 0
            report.append("scalar steps on four lanes at once (%s): %s" % (test, (
                "%d steps on all lanes at once, none lane by lane (%d with the vertex plan's check, which "
                "compared each vertex with the words' interpreter); none with the words' interpreter" % (
                    plain[0], checked[0]))
                if fine else "FAILS (%r)" % wides))
            if not fine:
                status = 1
            plain, words, checked = plans.get("headless"), plans.get(VERTEX_MODES[0]), plans.get(VERTEX_MODES[1])
            four = fours.get(VERTEX_MODES[1])
            fine = plain is not None and len(plain) == 3 and plain[0] > 0 and plain[1:] == [0, 0] and \
                words == [0, 0, 0] and checked is not None and len(checked) == 3 and checked[0] == plain[0] and \
                four is not None and checked[1] >= four[1] and checked[2] == 0
            report.append("stream reads worked out once a draw (%s): %s" % (test, (
                "%d draws; with the stream plan's check %d vertices read both ways, none different; none with "
                "the reads at every vertex" % (plain[0], checked[1])) if fine else "FAILS (%r)" % plans))
            if not fine:
                status = 1
        if stream_rows:
            # round 368: some blocks read into the rows, none with the words
            # or the vertex plan's check; with the rows' check as many, every
            # vertex run four at once compared, none different
            plain, words, planned = (stream_rows.get(mode) for mode in ("headless",) + VERTEX_MODES)
            checked, four = stream_rows.get(STREAM_ROWS_CHECK_MODE), fours.get(VERTEX_MODES[1])
            fine = plain is not None and plain[0] > 0 and plain[1:] == [0, 0] and words == planned == [0, 0, 0] and \
                checked is not None and four is not None and checked == [plain[0], four[1], 0]
            report.append("streams read into the vertex stage's rows (%s): %s" % (test, (
                "%d blocks; with the check %d vertices also read at the vertex, none different; none with the words' "
                "interpreter or the vertex plan's check" % (plain[0], checked[1])) if fine else
                "FAILS (%r)" % stream_rows))
            if not fine:
                status = 1
        if codes:
            # round 368: some blocks run by their program's own code, none
            # refused, none with the words; with its check as many, each
            # also run by the loops, none different
            plain, words, checked = codes.get("headless"), codes.get(VERTEX_MODES[0]), codes.get(CODE_CHECK_MODE)
            fine = plain is not None and plain[0] > 0 and plain[1] > 0 and plain[3:] == [0, 0, 0] and \
                words == [0] * 6 and checked is not None and checked[0] == plain[0] and checked[3:] == [0, plain[0], 0]
            report.append("vertex programs as machine code (%s): %s" % (test, (
                "%d blocks, %d programs written, none refused; with the check every block also run by the loops over "
                "the plan, none different; none with the words' interpreter" % (plain[0], plain[1])) if fine else
                "FAILS (%r)" % codes))
            if not fine:
                status = 1
        if epochs:
            # round 357: some compares left out on Vulkan; with the check,
            # none left out, some it would leave out, none of them changed
            plain, checked = epochs.get("vulkan"), epochs.get(EPOCH_CHECK_MODE)
            # round 362: with the presents leaving the epoch, fewer epochs
            # and as many left out at least; round 363: that is the plain
            # run now, and the run with the presents moving it (as before)
            # has more epochs and no more left out
            moves = epochs.get(PRESENT_MOVE_MODE)
            fine = plain is not None and checked is not None and plain[0] > 0 and checked[0] == 0 and \
                checked[1] > 0 and checked[2] == 0 and moves is not None and plain[0] >= moves[0] and \
                moves[3] > plain[3]
            report.append("textures compared once an epoch (%s): %s" % (test, (
                "%d compares left out on Vulkan, the presents leaving the epoch; with the check every draw "
                "compared, %d of them in an epoch the texture was already compared or filled in, none with a "
                "change (epochs: %d and %d); with HALO2_PORT_VULKAN_PRESENT_EPOCH=1 (as before round 363) %d left "
                "out in %d epochs" % (
                    plain[0], checked[1], plain[3], checked[3], moves[0], moves[3])) if fine else
                "FAILS (%r)" % epochs))
            if not fine:
                status = 1
        if hints:
            # round 364: the plain run finds textures through the hint and
            # compares none; the check compares every one it found that way
            # with the search's answer, none different
            plain, checked = hints.get("vulkan"), hints.get(HINT_CHECK_MODE)
            fine = plain is not None and checked is not None and plain[0] > 0 and plain[2] == 0 and \
                plain[3] == 0 and checked[0] > 0 and checked[2] == checked[0] and checked[3] == 0
            report.append("texture table's hint (%s): %s" % (test, (
                "%d textures found through the hint on Vulkan, %d searches; with the check %d hints compared "
                "with the search, none different" % (plain[0], plain[1], checked[2])) if fine else
                "FAILS (%r)" % hints))
            if not fine:
                status = 1
        if record_planes:
            # round 367: the plain run makes planes for the stages read
            # alone and leaves some stages out; the check compares every
            # triangle with planes, none different
            plain, checked = record_planes.get("vulkan"), record_planes.get(RECORD_PLANES_CHECK_MODE)
            fine = plain is not None and checked is not None and plain[0] > 0 and plain[2] > 0 and \
                plain[4] == 0 and checked[4] > 0 and checked[4] >= checked[0] and checked[5] == 0
            report.append("record planes (%s): %s" % (test, (
                "on Vulkan %d triangles' planes made for the stages read alone, %d stages made, %d left out, %d "
                "handed to lane 2's call; with the check %d triangles compared with lane 2's call, none different" % (
                    plain[0], plain[1], plain[2], plain[3], checked[4])) if fine else "FAILS (%r)" % record_planes))
            if not fine:
                status = 1
        if queued_copies:
            # round 369: with every step after a wait (WAITS_MODE) nothing
            # is queued and both tests end with their counts whole; the
            # backend queues none of the swizzled copies (it draws on its
            # own image). The headless run's counts are told, not judged:
            # how much lane 2's queue takes is its own choice, and whatever
            # it leaves the device does after a wait, as WAITS_MODE does
            # everything (the frames compared above)
            plain, one, waits, vulkan, checked, opened = (queued_copies.get(mode) for mode in (
                "headless", "headless-one-thread", WAITS_MODE, "vulkan", SWIZZLED_CHECK_MODE, SWIZZLED_OPEN_MODE))
            # the check compares each queued copy into rows and each queued
            # copy back: as many as the headless run queues, and their
            # copies back, none different
            fine = plain is not None and waits is not None and waits == [0, 0, 0, 0] and \
                visibility_out.get(WAITS_MODE, 0) in (0, None) and (vulkan is None or vulkan[0] == 0) and \
                plain[2] == 0 and checked is not None and checked[0] == plain[0] and \
                checked[0] <= checked[2] <= 2 * checked[0] and checked[3] == 0 and \
                opened is not None and opened[0] == plain[0] and plain[0] > 0
            report.append("steps in the software path's queue (%s): %s" % (test, (
                "on the headless device %d copies of a swizzled target into rows queued (%s with one drawing thread) "
                "and %d of the 2 visibility tests ended with their draw's count still to come; with every step after "
                "a wait none queued and both tests whole at their ends; on Vulkan no swizzled copy queued; with the "
                "copies' check %d copies into rows and back compared with the device's own, none different; with "
                "the copies back the device's own %d copies into rows queued" % (
                    plain[0], one[0] if one else "?", visibility_out.get("headless") or 0, checked[2], opened[0]))
                if fine else "FAILS (%r, %r)" % (queued_copies, visibility_out)))
            if not fine:
                status = 1
        if resource_waits:
            plain, waits, checked = (resource_waits.get(mode) for mode in ("headless", WAITS_MODE, SWIZZLED_CHECK_MODE))
            fine = plain is not None and plain[0] > 0 and plain[1:] == [0, 0] and waits == [0, 0, 0] and \
                checked == [plain[0], plain[0], 0]
            report.append("waits for one resource's memory (%s): %s" % (test, (
                "%d locks and busy tests of the headless run waited for their own memory's queued draws alone; none "
                "with the switch at 0; with the check each compared after a wait for every queued draw, none "
                "different" % plain[0]) if fine else "FAILS (%r)" % resource_waits))
            if not fine:
                status = 1
        if record_wides:
            # round 368: the plain run writes some triangles' records wide;
            # the check writes every triangle the old way too and compares
            # as many as the plain run wrote wide, none different
            plain, checked = record_wides.get("vulkan"), record_wides.get(RECORD_WIDE_CHECK_MODE)
            fine = plain is not None and checked is not None and plain[0] > 0 and plain[2] == 0 and \
                checked[0] == 0 and checked[2] == plain[0] and checked[1] == plain[0] + plain[1] and checked[3] == 0
            report.append("record in one pass (%s): %s" % (test, (
                "on Vulkan %d triangles' corners and records written from the SSE registers, %d one number at a time; "
                "with the check %d compared with the old way, none different" % (
                    plain[0], plain[1], checked[2])) if fine else "FAILS (%r)" % record_wides))
            if not fine:
                status = 1
        if places:
            # round 373: the plain run makes draws from their triangles'
            # places; the check makes none so, and compares each such
            # draw's places with its triangles, none different
            plain, checked = places.get("vulkan"), places.get(PLACES_CHECK_MODE)
            fine = plain is not None and checked is not None and plain[0] > 0 and plain[1] >= plain[0] and \
                plain[3] == 0 and checked[0] == 0 and checked[3] > 0 and checked[4] == 0
            report.append("draws by places (%s): %s" % (test, (
                "on Vulkan %d draws of %d triangles made from their vertices' numbers, %d handed back; with the check "
                "%d draws compared with their triangles written out, none different" % (
                    plain[0], plain[1], plain[2], checked[3])) if fine else "FAILS (%r)" % places))
            if not fine:
                status = 1
        if sets:
            # round 365: the plain run takes kept sets again and resets no
            # pool; with the switch at 0 a set is made at every draw (none
            # taken again) and the pools are reset
            plain, per_draw = sets.get("vulkan"), sets.get(SETS_PER_DRAW_MODE)
            fine = plain is not None and per_draw is not None and plain[0] > 0 and plain[1] > 0 and \
                plain[2] == 0 and per_draw[0] > plain[0] and per_draw[1] == 0 and per_draw[2] > 0
            report.append("descriptor sets (%s): %s" % (test, (
                "on Vulkan %d made and %d kept ones taken again, no pool reset; with HALO2_PORT_VULKAN_SETS_KEPT=0 "
                "%d made (one a draw), none taken again, %d pool resets" % (
                    plain[0], plain[1], per_draw[0], per_draw[2])) if fine else "FAILS (%r)" % sets))
            if not fine:
                status = 1
        if states:
            # round 365: the plain run leaves out state commands the
            # command buffer held already; with the switch at 0 every one
            # is recorded
            plain, per_draw = states.get("vulkan"), states.get(SETS_PER_DRAW_MODE)
            fine = plain is not None and per_draw is not None and plain[0] > 0 and plain[1] > 0 and \
                per_draw[1] == 0 and per_draw[0] == plain[0] + plain[1]
            report.append("state commands (%s): %s" % (test, (
                "on Vulkan %d recorded and %d left out as already recorded; with HALO2_PORT_VULKAN_STATE_KEPT=0 all "
                "%d recorded" % (plain[0], plain[1], per_draw[0])) if fine else "FAILS (%r)" % states))
            if not fine:
                status = 1
        if flat_lods:
            # round 359: the plain run (the default, the old way) works out
            # none on the flat stages alone; the check works out every
            # triangle both ways, some stages worked out at each pixel among
            # them, none different
            plain, checked = flat_lods.get("vulkan"), flat_lods.get(FLAT_LODS_CHECK_MODE)
            fine = plain is not None and checked is not None and plain == [0, 0, 0, 0, 0] and checked[0] > 0 and \
                checked[1] > 0 and checked[3] == checked[0] and checked[4] == 0
            report.append("levels of detail on the flat stages alone (%s): %s" % (test, (
                "none on Vulkan by default (the old way); with the check %d triangles worked out both ways, %d stages "
                "worked out at each pixel among them (%d still with the logarithm for the count past level 0), "
                "none different" % (checked[0], checked[1], checked[2])) if fine else "FAILS (%r)" % flat_lods))
            if not fine:
                status = 1
        if texture_bytes:
            # round 360: with the switch at 1 the run makes images of bytes
            # and fills them, none made again of four floats; the plain run
            # none of bytes
            floats, made = texture_bytes.get("vulkan"), texture_bytes.get(BYTES_MODE)
            fine = made is not None and floats is not None and made[0] > 0 and made[2] >= made[0] and \
                made[3] == 0 and floats[0] == 0 and floats[2] == 0 and floats[3] == 0 and floats[1] > 0
            report.append("textures' images of bytes (%s): %s" % (test, (
                "with HALO2_PORT_VULKAN_TEXTURE_BYTES=1 %d images of bytes on Vulkan (%d of four floats: volumes and "
                "depth textures), filled %d times, none made again of four floats; plain none of bytes, %d of four "
                "floats" % (made[0], made[1], made[2], floats[1])) if fine else "FAILS (%r)" % texture_bytes))
            if not fine:
                status = 1
        if texture_fours:
            # round 372: the plain run makes images of fours and fills them;
            # with the switch at 0, or the state read from the uniform
            # buffer, none
            made = texture_fours.get("vulkan")
            fine = bool(made) and made[0] > 0 and made[1] >= made[0] and \
                texture_fours.get(FOURS_OFF_MODE) == [0, 0] and texture_fours.get(STATE_READ_MODE) == [0, 0]
            report.append("textures' images of fours (%s): %s" % (test, (
                "%d made on Vulkan, filled %d times; none with HALO2_PORT_VULKAN_TEXTURE_FOURS=0 or "
                "HALO2_PORT_VULKAN_FIXED_STATE=0" % tuple(made)) if fine else "FAILS (%r)" % texture_fours))
            if not fine:
                status = 1
        if first_lanes:
            # round 360: on llvmpipe the plain run reads the first lane's
            # flat numbers; with the switch at 0 none does
            (plain, named, lanes) = first_lanes.get("vulkan", (None, "", None))
            (own, _, own_lanes) = first_lanes.get(LANES_MODE, (None, "", None))
            # round 361: the subgroup's lanes told where the first lane is
            # read (more than one: else the read would gain nothing), 0
            # where it is not
            fine = own == 0 and own_lanes == 0 and plain is not None and \
                (plain == 1 or SOFTWARE_VULKAN_DEVICE not in named) and \
                (lanes is not None and lanes > 1 if plain == 1 else lanes == 0)
            report.append("the triangle's flat numbers from the first lane (%s): %s" % (test, (
                "%s on Vulkan (%s); with HALO2_PORT_VULKAN_FIRST_LANE=0 from each lane" % (
                    "read from the subgroup's first lane (%d lanes)" % lanes if plain else "from each lane", named))
                if fine else "FAILS (%r)" % first_lanes))
            if not fine:
                status = 1
        if busy_own:
            # round 362: the plain run on Vulkan leaves out the other
            # texture's second compare after the tested one's busy test and
            # marks the tested one's kept copy, and the type 0 test moves
            # the whole epoch; with the switch at 0 every busy test moves the
            # whole epoch (nothing left out, nothing marked); at 2 the type
            # 0 test marks its first page alone, so the other's third
            # compare is left out too; the headless device marks nothing (it
            # keeps no copies); every other run is the plain run's way
            plain, whole, page = (busy_own.get(m) for m in ("vulkan", BUSY_WHOLE_MODE, BUSY_PAGE_MODE))
            fine = plain is not None and whole is not None and page is not None and \
                plain[0] == 1 and plain[2] >= 1 and plain[3:] == [1, 1, 0, 0] and \
                whole[0] == 0 and whole[2] == 0 and whole[3:] == [0, 0, 2, 0] and \
                page[0] == 2 and page[2] >= 2 and page[3:] == [1, 0, 0, 1] and \
                all(counts is not None and counts[3:] == [1, 1, 0, 0] and (mode.startswith("vulkan") or counts[2] == 0)
                    for mode, counts in busy_own.items() if mode not in (BUSY_WHOLE_MODE, BUSY_PAGE_MODE))
            report.append("a busy test on the tested texture's own memory (%s): %s" % (test, (
                "on Vulkan the other texture's next compare left out and %d kept texture%s marked (%d compares); "
                "with HALO2_PORT_VULKAN_BUSY_OWN=0 none left out, none marked, both busy tests on the whole epoch "
                "(%d compares); at 2 the vertex words' test on its first page, two left out (%d compares); the "
                "headless device marks none (%d runs)" % (
                    plain[2], "" if plain[2] == 1 else "s", plain[1], whole[1], page[1],
                    sum(1 for mode in busy_own if not mode.startswith("vulkan"))))
                if fine else "FAILS (%r)" % busy_own))
            if not fine:
                status = 1
        if early:
            # round 355: the early depth test on in the runs on Vulkan, off
            # with its switch at 0 (the frames compared above and below)
            fine = all(count > 0 for mode, count in early.items() if mode != EARLY_OFF_MODE) and \
                early.get(EARLY_OFF_MODE, 0) == 0 and len(early) == 3
            report.append("early depth test (%s): %s" % (test, "%d shapes test the depth early on Vulkan, %d with "
                          "the check, %d with HALO2_PORT_VULKAN_DEPTH_READ=0" % (
                              early.get("vulkan", -1), early.get("vulkan-check", -1), early.get(EARLY_OFF_MODE, -1))
                          if fine else "FAILS (%r)" % early))
            if not fine:
                status = 1
        # round 350: the window off in every run without the switch
        off_fine = bool(window_off) and all(fine for _, fine in window_off)
        report.append("window (%s): %s" % (test, "off in the %d runs without the switch: no frame shown, nothing "
                                           "said, the library not loaded, the window's answer left out at the "
                                           "draws (%d times)" % (len(window_off), window_left_out) if off_fine else
                                           "FAILS off in %s" % ", ".join(m for m, fine in window_off if not fine)))
        if not off_fine:
            status = 1
        if len(files) > 1:
            a = files["headless"].read_bytes()
            same = all(path.read_bytes() == a for path in files.values())
            report.append("frame files (%s): the headless device's and %s are %s (%d bytes)" % (
                test, run_names([mode for mode in files if mode != "headless"]),
                "byte-identical" if same else "DIFFERENT", len(a)))
            if not same:
                status = 1
        if "headless" in files and "headless-one-thread" in files:
            # the frame's notes (its counts) with four drawing threads and
            # with one: the same lines but the threads' own
            def counted(path):
                notes = pathlib.Path(str(path) + ".txt")
                # (round 349: and not the times, which differ from run to run)
                return [line for line in notes.read_text().splitlines()
                        if not line.startswith("draws shared between the drawing threads") and
                        not line.startswith("time:") and
                        # (how many frames came late goes by the load too)
                        not line.startswith("frames in which the device's calls took longer than the vertical blanks") and
                        # (how long the program was held back goes by the machine's load)
                        "the blanks held back" not in line] if notes.exists() else None
            threaded, alone = counted(files["headless"]), counted(files["headless-one-thread"])
            agree = threaded is not None and threaded == alone
            report.append("frame notes (%s): with four drawing threads and with one, %s" % (
                test, "the same counts (%d lines)" % len(threaded) if agree else "DIFFERENT counts"))
            if not agree:
                status = 1
        if any(depth_words.values()):
            first = depth_words.get("headless", [])
            same = bool(first) and all(lines == first for lines in depth_words.values())
            report.append("depth words (%s): %s in %s: %s" % (
                test, "the same" if same else "DIFFERENT", ", ".join(depth_words),
                "; ".join(line[12:] for line in first) if same else "; ".join(
                    "%s: %s" % (mode, " ".join(line[12:] for line in lines)) for mode, lines in depth_words.items())))
            if not same:
                status = 1
        if any(drawn.values()):
            # the frames with no copy of their own: the same in every run
            first = drawn.get("headless", [])
            others = [mode for mode in drawn if mode in ("vulkan", "vulkan-check", TURNS_MODE, HASH_MODE, EARLY_OFF_MODE,
                                                          EPOCH_CHECK_MODE, FLAT_LODS_CHECK_MODE, WHOLE_OFF_MODE,
                                                          BYTES_MODE, LANES_MODE, STATE_READ_MODE, FOURS_OFF_MODE, BUSY_WHOLE_MODE,
                                                          BUSY_PAGE_MODE, PRESENT_MOVE_MODE, HINT_CHECK_MODE,
                                                          SETS_PER_DRAW_MODE, RECORD_PLANES_CHECK_MODE,
                                                          RECORD_WIDE_CHECK_MODE, PLACES_CHECK_MODE, STREAM_ROWS_CHECK_MODE,
                                                          CODE_CHECK_MODE, WAITS_MODE, SWIZZLED_CHECK_MODE,
                                                          SWIZZLED_OPEN_MODE, DELAY_MODE) +
                      WINDOW_MODES + VERTEX_MODES and mode in files]
            same = bool(first) and all(drawn[mode] == first for mode in others)
            # equal checksums are the whole frame byte for byte; else the run
            # with the check has counted the pixels apart (its own checks)
            report.append("drawn frames (%s): the headless device's checksum%s %s %s: %s%s" % (
                test, "s" if len(first) > 1 else "",
                ("equal" if same else "differ from") if len(first) > 1 else ("equals" if same else "differs from"),
                run_names(others) or "no other run's",
                "; ".join(line[6:] for line in first) or "none printed",
                "" if same else " (pixels apart, with the check: %s)" % "; ".join(
                    line[6:] for line in apart.get("vulkan-check", [])) or "?"))
            if not first:
                status = 1
            # round 361: a run whose switch changes only how a path works
            # its pixels (each claimed the same, bit for bit) must draw its
            # own path's plain frames exactly: each Vulkan run but the
            # check's the plain Vulkan run's, each headless run the headless
            # device's. Before, a difference was told and passed, so a
            # fault seen only by such a run (the textures' images of bytes
            # with a wrong divisor, unchecked) went through
            plain = drawn.get("vulkan")
            strays = [mode for mode in others if mode != "vulkan-check" and
                      drawn[mode] != (plain if mode.startswith("vulkan") and plain is not None else first)]
            if strays:
                report.append("drawn frames (%s): FAIL, not the plain run of their own path: %s" % (
                    test, "; ".join("%s: %s" % (mode, ", ".join(line[6:] for line in drawn[mode]) or "none printed")
                                    for mode in strays)))
                status = 1
            if "vulkan-host-blend" in files and drawn.get("vulkan-host-blend"):
                # the host device's blend: what its checks allowed, in pixels
                report.append("drawn frames (%s), the host device's blend (as on a host without ordered attachment "
                              "reads): %s %s" % (
                    test, "the same checksums" if drawn["vulkan-host-blend"] == first else "pixels apart, with the check:",
                    "" if drawn["vulkan-host-blend"] == first else
                    "; ".join(line[6:] for line in apart.get("vulkan-host-blend", [])) or "?"))
            if "headless-one-thread" in files:
                one = drawn.get("headless-one-thread", [])
                report.append("drawn frames (%s): with one drawing thread the headless device's checksum%s %s" % (
                    test, "s" if len(first) > 1 else "", ("are" if len(first) > 1 else "is") + " the same" if one == first
                    else "DIFFER: %s" % (
                        "; ".join(line[6:] for line in one) or "none printed")))
                if one != first:
                    status = 1
    if unwaited:
        # round 350: some present gave its commands without a wait
        report.append("presents without a wait (the frame tests on Vulkan): %d in all%s" % (
            sum(unwaited), "" if sum(unwaited) else " FAILS"))
        if not sum(unwaited):
            status = 1
    if turns:
        # round 351: the rings' parts were used up in the runs made for it
        fine = all(count >= 0 for count in turns) and sum(turns) > 0
        report.append("rings in parts (the frame tests on Vulkan, a part's room %d bytes): used up %d times in all%s" % (
            TURNS_ROOM, sum(count for count in turns if count > 0), "" if fine else " FAILS"))
        if not fine:
            status = 1
    return status


def run_outside_test(objs, log, report):
    """outside_test.cpp in each of OUTSIDE_MODES; returns 0 when its checks pass (and with the backend's check
    every presented frame was compared and none differed)"""
    status = 0
    for mode in OUTSIDE_MODES:
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if mode != "headless":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        if mode == "vulkan-check":
            env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
        result = run_test(OUTSIDE_TEST, objs, log, env=env, tag=mode)
        if result is None:
            report.append("%s: did not build" % OUTSIDE_TEST)
            return 1
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if mode != "headless" and not backend.startswith("vulkan"):
            report.append("triangles outside the draw's rectangle (%s, %s): NOT RUN: no Vulkan here" % (OUTSIDE_TEST, mode))
            continue
        checks = result["calls"].get("outside", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        counts = [re.match(r"^outside \d: (\d+) triangles left out, (\d+) draws", line) for line in lines]
        counts = [(int(m.group(1)), int(m.group(2))) for m in counts if m]
        compared = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines
                         if line.startswith("frames checked ")), [0, 0])
        held = compared[1] == 0 and (compared[0] >= 6 if mode == "vulkan-check" else True)
        fine = good == len(checks) == 6 and held and result["status"] == 0 and result["done"]
        report.append("triangles outside the draw's rectangle left out (%s, %s): %d triangles and %d whole draws; %d checks "
                      "pass, %d fail%s" % (OUTSIDE_TEST, mode, sum(c[0] for c in counts), sum(c[1] for c in counts), good,
                                           len(checks) - good, "; frames compared %d, different %d" % tuple(compared)
                                           if mode == "vulkan-check" else ""))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL outside: %s" % what)
        if not fine:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (OUTSIDE_TEST, result["status"]))
            elif len(checks) != 6:
                report.append("%s: %d checks, not the 6 it has" % (OUTSIDE_TEST, len(checks)))
    return status


# round 373: the shapes kept from run to run: the test that draws with the
# most of them, and the fewest pipelines its draws need
SHAPES_TEST = "pixel_test.cpp"
SHAPES_AT_LEAST = 60

# round 377: levels one after another (levels_test.cpp): the shapes of each
# made from its materials before its first frame, and the pipelines not
# used for long given back
# round 379, from lane 13's reading of the folder (its round 264): the colours of a triangle's back
# (twosided_test.cpp), by each of the vertex stage's ways and on the backend; and the gamma ramp the game sends, in
# the frame file and in the window's frame (gamma_test.cpp)
SIDES_TEST = "twosided_test.cpp"
SIDES_CHECKS = 26
SIDES_MODES = {"headless": {}, "the program's words": {"HALO2_PORT_VERTEX_PLAN": "0"}, "one vertex at a time": {"HALO2_PORT_VERTEX_FOUR": "0"},
               "no made code": {"HALO2_PORT_VERTEX_CODE": "0"}, "no rows": {"HALO2_PORT_VERTEX_ROWS": "0"},
               "the made code's check": {"HALO2_PORT_VERTEX_CODE": "check"}, "the plan's check": {"HALO2_PORT_VERTEX_PLAN": "check"},
               "vulkan": {"HALO2_PORT_GRAPHICS": "vulkan"},
               "vulkan-check": {"HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_GRAPHICS_CHECK": "1"}}
GAMMA_TEST = "gamma_test.cpp"
GAMMA_FRAMES = (1, 2, 3, 64)
LEVELS_TEST = "levels_test.cpp"
LEVELS = 7
LEVELS_DRAWN = 28       # the ways of a level's 24 materials that it draws (of LEVELS_SHAPES, above)
LEVELS_OWN = 49         # the shapes its draws come to: with a small bitmap, one level alone, and with the whole one
LEVELS_ROOM = 96        # pipelines kept, less than two levels have
LEVELS_PLACES = 24      # a list cut short: fewer than a level's shapes,
LEVELS_FEW = 8          # and than those its first frame draws with
LEVELS_AGAIN, LEVELS_KEPT = 10, 20     # materials drawn before their level comes again, and the room then
LEVELS_SETTLED = 3      # from this many levels on the memory stays
LEVELS_GROWN = 100      # MB: less than one level's pipelines take
LEVELS_RUNS = (("damage", ["damage", 4000], None), ("headless", ["levels", LEVELS], None),
               ("ahead", ["levels", LEVELS], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}),
               ("short", ["levels", 4], {"HALO2_PORT_LEVEL_SHAPES": "0.02", "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}),
               ("off", ["levels", LEVELS], {"HALO2_PORT_LEVEL_SHAPES": "0", "HALO2_PORT_VULKAN_PIPELINES": "0"}),
               ("young", ["levels", 2], {"HALO2_PORT_VULKAN_PIPELINES": "%d,600" % LEVELS_ROOM}),
               ("quiet", ["quiet"], {"HALO2_PORT_VULKAN_PIPELINES": "1,0"}),
               ("trails-headless", ["trails"], None), ("trails", ["trails"], {"HALO2_PORT_OWN_SHAPES": "0"}),
               ("few", ["few"], {"HALO2_PORT_VULKAN_PIPELINES": "20,0"}),
               # (less room than a level's shapes, some of which it drew before: just now, or longer ago than a use counts)
               ("kept", ["kept", LEVELS_AGAIN, LEVELS_KEPT, 1], {"HALO2_PORT_VULKAN_PIPELINES": "%d,1" % LEVELS_KEPT,
                                                                 "HALO2_PORT_OWN_SHAPES": "0"}),
               ("stayed", ["kept", LEVELS_AGAIN, LEVELS_KEPT, 40], {"HALO2_PORT_VULKAN_PIPELINES": "%d,1" % LEVELS_KEPT,
                                                                    "HALO2_PORT_OWN_SHAPES": "0"}),
               # round 380: open shapes alone, as where the processor draws
               ("open", ["levels", LEVELS], {"HALO2_PORT_VULKAN_OPEN_SHAPES": "1",
                                             "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}))

# round 378: the game's own passes (own_test.cpp): the shapes no material
# names made before their draws, on a computer's first start and later
OWN_TEST = "own_test.cpp"
OWN_PASSES = 137        # all of them, and those drawn on more maps than one
OWN_USUAL = 38
# (a room as large as the list: own_test.cpp's presents fill it with other pipelines, and what no draw uses goes at once)
OWN_RUNS = (("headless", 1, None), ("first", 0, {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_USUAL}),
            ("every", 1, {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES, "HALO2_PORT_OWN_SHAPES": "2"}),
            ("seed", "1 few", {"HALO2_PORT_OWN_SHAPES": "2"}), ("off", 1, {"HALO2_PORT_OWN_SHAPES": "0"}),
            # (a level's shapes not wanted: these have a setting of their own)
            ("alone", 1, {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_LEVEL_SHAPES": "0"}),
            ("check", 1, {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_GRAPHICS_CHECK": "1"}))
OWN_ROOM = 173          # room for all of them, and for some of the file's OWN_FILED
OWN_FILED = 147


def run_depth_test(objs, log, report):
    """depth_test.cpp in each of DEPTH_MODES and DEPTH_SOFT_MODES; returns 0 when every run's checks pass, the runs
    asked to draw on the floating-point depth did, every run left the headless run's counts and depth words, and the
    software path's loops made the same bands"""
    status = 0
    first = None
    for mode, settings, loops in [m + (None,) for m in DEPTH_MODES] + [(m, None, how) for m, how in DEPTH_SOFT_MODES]:
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if loops:
            env["HALO2_PORT_PIXEL_WIDE"] = loops
        if settings is not None:
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
            env.update(settings)
        result = run_test(DEPTH_TEST, objs, log, env=env, tag=mode)
        if result is None:
            report.append("%s: did not build" % DEPTH_TEST)
            return 1
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if settings is not None and not backend.startswith("vulkan"):
            report.append("equal-depth passes (%s, %s): NOT RUN: no Vulkan here" % (DEPTH_TEST, mode))
            continue
        checks = result["calls"].get("depth", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        told = [line[len("depth "):] for line in lines if line.startswith("depth ")]
        if first is None:
            first = told
        compared = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines
                         if line.startswith("frames checked ")), [0, 0])
        on_float = any("32-bit float depth" in line for line in lines)
        wrong = []
        if good != len(checks) or len(checks) != DEPTH_CHECKS:
            wrong.append("%d of %d checks pass" % (good, DEPTH_CHECKS))
        if told != first:
            wrong.append("not the headless run's counts and depth words")
        if settings is not None and on_float != ("HALO2_PORT_VULKAN_DEPTH_FLOAT" in settings):
            wrong.append("not on the depth format asked for")
        if settings and "HALO2_PORT_GRAPHICS_CHECK" in settings and not (compared[0] >= DEPTH_FRAMES and compared[1] == 0):
            wrong.append("frames compared %d, different %d" % tuple(compared))
        if loops:
            bands = re.findall(r"raster wide check: at the end, (\d+) bands drawn both ways, (\d+) different", result["output"])
            if not bands or int(bands[-1][0]) == 0 or int(bands[-1][1]) != 0:
                wrong.append("bands drawn both ways and different: %s" % (bands[-1:] or "none counted"))
        if result["status"] != 0 or not result["done"]:
            wrong.append("stopped early or failed (exit %s)" % result["status"])
        report.append("equal-depth passes (%s, %s): %d checks pass, %d fail%s" % (
            DEPTH_TEST, mode, good, len(checks) - good, "; FAIL " + "; ".join(wrong) if wrong else ""))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL depth: %s" % what)
        if wrong:
            status = 1
            for line in told:
                report.append("    " + line)
    return status


def run_stipple_test(objs, log, report):
    """stipple_test.cpp in each of STIPPLE_MODES; returns 0 when its checks pass (and with the backend's check
    every presented frame was compared and none differed)"""
    status = 0
    for mode in STIPPLE_MODES:
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if mode != "headless":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        if mode == "vulkan-check":
            env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
        result = run_test(STIPPLE_TEST, objs, log, env=env, tag=mode)
        if result is None:
            report.append("%s: did not build" % STIPPLE_TEST)
            return 1
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if mode != "headless" and not backend.startswith("vulkan"):
            report.append("the stipple's holes (%s, %s): NOT RUN: no Vulkan here" % (STIPPLE_TEST, mode))
            continue
        checks = result["calls"].get("stipple", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        compared = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines
                         if line.startswith("frames checked ")), [0, 0])
        held = compared[1] == 0 and (compared[0] >= STIPPLE_FRAMES if mode == "vulkan-check" else True)
        report.append("the stipple's holes (%s, %s): %d checks pass, %d fail; %s%s" % (
            STIPPLE_TEST, mode, good, len(checks) - good,
            next((line[len("stipple "):] for line in lines if line.startswith("stipple ")), "no scene"),
            "; frames compared %d, different %d" % tuple(compared) if mode == "vulkan-check" else ""))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL stipple: %s" % what)
        if not (good == len(checks) == STIPPLE_CHECKS[mode] and held and result["status"] == 0 and result["done"]):
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (STIPPLE_TEST, result["status"]))
            elif len(checks) != STIPPLE_CHECKS[mode]:
                report.append("%s: %d checks, not the %d it has" % (STIPPLE_TEST, len(checks), STIPPLE_CHECKS[mode]))
    return status


def run_sides_test(objs, log, report):
    """round 379: twosided_test.cpp in each of SIDES_MODES and gamma_test.cpp's frames on both paths; returns 0 when
    every check passes and every picture has the ramp"""
    sides, gamma = (build_test(test, objs, log) for test in (SIDES_TEST, GAMMA_TEST))
    if sides is None or gamma is None:
        report.append("%s: did not build" % (SIDES_TEST if sides is None else GAMMA_TEST))
        return 1

    def settings(more):
        env = dict((n, v) for n, v in test_settings.fresh().items() if n not in WINDOW_CLEARED)
        env.update(HALO2_PORT_RASTER_THREADS="2", **more)
        env.setdefault("LP_NUM_THREADS", "2")
        if more.get("HALO2_PORT_GRAPHICS"):
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        return env

    def side(mode):
        return run_built(sides, log, settings(SIDES_MODES[mode]), "".join(c if c.isalnum() else "-" for c in mode))

    def picture(job):
        graphics, frame = job
        folder = OUT / "gamma" / ("%s-%d" % (graphics or "headless", frame))
        folder.mkdir(parents=True, exist_ok=True)
        folder.chmod(0o700)
        files = {"frame file": folder / "frame.bmp", "window": folder / "window.bmp"}
        env = settings({"HALO2_PORT_GRAPHICS": graphics} if graphics else {})
        env.update(HALO2_PORT_FRAME_FILE=str(files["frame file"]), HALO2_PORT_FRAME_NUMBER=str(frame), HALO2_PORT_WINDOW="1",
                   HALO2_PORT_WINDOW_DRIVER=WINDOW_DRIVER, SDL_VIDEODRIVER=WINDOW_DRIVER, XDG_RUNTIME_DIR=str(folder),
                   HALO2_PORT_GAMEPADS="0", HALO2_PORT_WINDOW_FRAME_FILE=str(files["window"]))
        result = run_built(gamma, log, env, "%s-%d" % (graphics or "headless", frame))
        wanted = next((line.split()[2:] for line in result["output"].splitlines() if line.startswith("shown %d " % frame)), None)
        wrong = [] if result["status"] == 0 and wanted else ["ended with %s, %s" % (result["status"], wanted)]
        for name, path in files.items():
            got = picture_rows(path)
            # (each of the four bands, 160 pixels wide, in the middle of its hundredth row)
            seen = got and [bytes(reversed(got[2][(100 * got[0] + band * 160 + 80) * 4:][:3])).hex() for band in range(4)]
            if seen != wanted:
                wrong.append("the %s has %s, not %s" % (name, seen, wanted))
            for made in (path, path.with_name(path.name + ".txt")):
                made.unlink(missing_ok=True)
        return wrong
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(SIDES_MODES, pool.map(side, SIDES_MODES)))
        vulkan = "\nbackend vulkan" in "\n" + got["vulkan"]["output"]
        jobs = [(graphics, frame) for graphics in ("", "vulkan")[:1 + vulkan] for frame in GAMMA_FRAMES]
        pictures = dict(zip(jobs, pool.map(picture, jobs)))
    wrong, good = [], 0
    for mode, result in got.items():
        if mode.startswith("vulkan") and not vulkan:
            continue
        checks = result["calls"].get("twosided", [])
        passed = sum(1 for state, _ in checks if state == "PASS")
        good += passed
        if passed != SIDES_CHECKS or result["status"] != 0:
            wrong.append("%s: %d of %d checks pass, ended with %s%s" % (mode, passed, SIDES_CHECKS, result["status"], "".join(
                "; " + what for state, what in checks[:3] if state != "PASS")))
    wrong += ["the ramp, %s, frame %d: %s" % (graphics or "headless", frame, line) for (graphics, frame), lines in pictures.items()
              for line in lines]
    report.append("a triangle's back and the gamma ramp (%s, %s): %d checks pass in %d modes, %d pictures, %d wrong%s" % (
        SIDES_TEST, GAMMA_TEST, good, len(got), 2 * len(pictures), len(wrong), "" if vulkan else "; no Vulkan here"))
    report.extend("  FAIL sides: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_spread_test(objs, log, report):
    """spread_test.cpp in each of SPREAD_MODES; returns 0 when no frame of a run with the check differed and every run
    makes the headless device's pictures, or those of one read where it asks for one"""
    status, pictures = 0, {}
    exe = build_test(SPREAD_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % SPREAD_TEST)
        return 1

    def one(mode):
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if mode.startswith("vulkan"):
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        if mode.startswith("vulkan-check"):
            env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
        env.update(modes[mode])
        return run_built(exe, log, env=env, tag=mode, words=["mean" if mode in SPREAD_MEAN else frames_of(mode)])

    def frames_of(mode):
        return SPREAD_FEW if mode in SPREAD_MEAN else SPREAD_FEWER.get(mode, SPREAD_FRAMES)
    modes = dict(SPREAD_MODES, **SPREAD_MEAN)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = list(pool.map(one, modes))
    for mode, result in zip(modes, results):
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        # (a run stopped at the time limit has said nothing, not that there is no Vulkan)
        if result["status"] == "timeout":
            report.append("  FAIL spread (%s): stopped at the time limit" % mode)
            pictures[mode], status = [], 1
            continue
        if mode.startswith("vulkan") and not backend.startswith("vulkan"):
            report.append("reads along the slant (%s, %s): NOT RUN: no Vulkan here" % (SPREAD_TEST, mode))
            continue
        pictures[mode] = [line.split()[2] for line in lines if re.match(r"spread \d+ [0-9a-f]{8}$", line)]
        counts = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines if line.startswith("frames checked ")),
                      [0, 0, 0])
        frames = frames_of(mode)
        if not (len(pictures[mode]) == frames and result["status"] == 0 and result["done"]):
            status = 1
            report.append("  FAIL spread (%s): %d pictures, exit %s" % (mode, len(pictures[mode]), result["status"]))
        if mode.startswith("vulkan-check") and (counts[0] < frames or counts[1] or not counts[2]):
            status = 1
            report.append("  FAIL spread (%s): frames compared %d, different %d, draws on the backend %d" % (
                mode, counts[0], counts[1], counts[2]))
        if pictures[mode] != pictures["one-read" if "one-read" in mode else "headless"][:frames]:
            status = 1
            report.append("  FAIL spread (%s): not the software path's pictures" % mode)
        for state, what in [check for calls in result["calls"].values() for check in calls]:
            if state != "PASS":
                status = 1
                report.append("  FAIL spread (%s): %s" % (mode, what))
    # (a tree whose graphics_pixel.c has no such reads draws the two alike)
    several = sum(a != b for a, b in zip(pictures["headless"], pictures["one-read"]))
    report.append("reads along the slant (%s): %d runs, %d pictures, %s; %s" % (
        SPREAD_TEST, len(results), sum(len(made) for made in pictures.values()), "the same on both paths" if not status else "NOT the same on both paths",
        "%d of them others than with one read" % several if several else "the software path takes one read here, and so does the "
        "backend"))
    if several not in (0, SPREAD_FRAMES):
        status = 1
    return status


def run_combine_test(objs, log, report):
    """combine_test.cpp in each of COMBINE_MODES; returns 0 when every run makes the headless device's pictures and the
    check finds no pixel apart"""
    status, pictures = 0, {}
    exe = build_test(COMBINE_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % COMBINE_TEST)
        return 1

    def one(mode):
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if mode != "headless":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        env.update(COMBINE_MODES[mode])
        return run_built(exe, log, env=env, tag=mode)
    with concurrent.futures.ThreadPoolExecutor(len(COMBINE_MODES)) as pool:
        results = list(pool.map(one, COMBINE_MODES))
    for mode, result in zip(COMBINE_MODES, results):
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if result["status"] == "timeout":
            report.append("  FAIL combine (%s): stopped at the time limit" % mode)
            pictures[mode], status = [], 1
            continue
        if mode != "headless" and not backend.startswith("vulkan"):
            report.append("random colour programs (%s, %s): NOT RUN: no Vulkan here" % (COMBINE_TEST, mode))
            continue
        pictures[mode] = [line.split()[2] for line in lines if re.match(r"combine \d+ [0-9a-f]{8}$", line)]
        counts = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines if line.startswith("frames checked ")),
                      [0, 0, 0, 0])
        wrong = []
        if not (len(pictures[mode]) == COMBINE_FRAMES and result["status"] == 0 and result["done"]):
            wrong.append("%d pictures, exit %s" % (len(pictures[mode]), result["status"]))
        if mode != "headless" and (counts[2] < COMBINE_FRAMES or counts[3]):
            wrong.append("draws on the backend %d, left to the software path %d" % (counts[2], counts[3]))
        wrong += [line for line in result["output"].splitlines() if line.startswith("stderr: graphics: check: frame ")]
        others = [str(i) for i, (a, b) in enumerate(zip(pictures[mode], pictures["headless"])) if a != b]
        if others:
            wrong.append("not the software path's picture: frames %s" % ", ".join(others))
        status |= bool(wrong)
        report.extend("  FAIL combine (%s): %s" % (mode, what) for what in wrong)
    report.append("random colour programs (%s): %d runs, %d pictures, %s" % (
        COMBINE_TEST, len(results), sum(len(made) for made in pictures.values()),
        "the same on both paths" if not status else "NOT the same on both paths"))
    return status


def run_cardless_test(objs, log, report):
    """CARDLESS_TESTS on a real card's driver that is open without its card, as each of its generations; returns 0 when the
    driver makes every shape, takes every call and the program ends by itself, or when there is no such driver here"""
    pattern, setting, cards = CARDLESS_DRIVER
    file = next((found for place in CARDLESS_FOLDERS for found in sorted(pathlib.Path(place).glob(pattern))), None)
    folder = build_watch("cardless", log, report)
    built = {test: build_test(test, objs, log) for test in CARDLESS_TESTS}
    if folder is None or None in built.values():
        report.append("a card's driver without its card: did not build")
        return 1

    def one(job):
        test, card = job
        kept = folder / ("%s-%s.log" % (test.split(".")[0], card))
        kept.unlink(missing_ok=True)
        env = test_settings.fresh()
        env.update({"HALO2_PORT_RASTER_THREADS": "2", "HALO2_PORT_LEVEL_SHAPES": "0", "HALO2_PORT_SHAPES": "0",
                    "HALO2_PORT_GRAPHICS": "vulkan", "WATCH_NODRAW": "1",
                    "WATCH_LOG": str(kept), "VK_ICD_FILENAMES": str(file), setting: card, "MESA_SHADER_CACHE_DISABLE": "1",
                    "LD_LIBRARY_PATH": str(folder) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")})
        env.pop("HALO2_PORT_VULKAN_DEVICE", None)
        result = run_built(built[test], log, env, "cardless-" + card)
        return dict(result, told=kept.read_text(errors="replace").splitlines() if kept.exists() else [])
    jobs = [(test, card) for card in cards for test in CARDLESS_TESTS] if file else []
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(jobs, pool.map(one, jobs)))
    if not any("\nbackend vulkan" in "\n" + result["output"] for result in got.values()):
        report.append("a card's driver without its card: NOT RUN: none here opens so")
        return 0
    wrong, shapes, longest = [], 0, 0.0
    for (test, card), result in got.items():
        made = next((re.match(r"DRIVER made (\d+) pipelines, [\d.]+ ms each, ([\d.]+)", line) for line in result["told"]
                     if line.startswith("DRIVER ")), None)
        wrong += ["%s, %s: %s" % (test, card, line) for line in result["told"] if line.startswith("REPORT ")]
        if not result["done"]:
            wrong.append("%s, %s: ended with %s before its end" % (test, card, result["status"]))
        if made is None or int(made.group(1)) < CARDLESS_TESTS[test]:
            wrong.append("%s, %s: the driver made %s shapes" % (test, card, made.group(1) if made else "no"))
        else:
            shapes, longest = shapes + int(made.group(1)), max(longest, float(made.group(2)))
    report.append("a card's driver without its card (%s as %d cards): %d runs, %d shapes made, the longest in %.0f ms, %d wrong" % (
        file.name, len(cards), len(got), shapes, longest, len(wrong)))
    report.extend("  FAIL card's driver: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_least_test(objs, log, report):
    """LEAST_TESTS on each of LEAST_CARDS and on the headless device; returns 0 when every check passes, the pictures are
    the same and the backend asked nothing of a card that the specification does not promise"""
    folder = build_watch("least", log, report)
    built = {test: build_test(test, objs, log) for test in LEAST_TESTS}
    if folder is None or None in built.values():
        report.append("the least card: did not build: %s" % ", ".join(t for t, exe in built.items() if exe is None))
        return 1

    def one(job):
        test, card = job
        env = test_settings.fresh()
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_LEVEL_SHAPES="0")
        env.setdefault("LP_NUM_THREADS", "2")
        kept = folder / ("%s-%s.log" % (test.split(".")[0], card))
        kept.unlink(missing_ok=True)
        if card != "headless":
            env.update(LEAST_CARDS[card], HALO2_PORT_GRAPHICS="vulkan", WATCH_LOG=str(kept),
                       HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE),
                       LD_LIBRARY_PATH=str(folder) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else ""))
        result = run_built(built[test], log, env, "least-" + card)
        found = kept.read_text(errors="replace").splitlines() if kept.exists() else []
        return dict(result, faults=sorted(set(line for line in found if line.startswith("REPORT "))))
    jobs = [(test, card) for test in LEAST_TESTS for card in ["headless"] + list(LEAST_CARDS)]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(jobs, pool.map(one, jobs)))
    wrong, good, pictures = [], 0, {}
    for (test, card), result in got.items():
        lines = result["output"].splitlines()
        backend = next((line for line in lines if line.startswith("backend vulkan")), None)
        if card != "headless" and backend is None:
            report.append("the least card (%s): NOT RUN: no Vulkan here" % test)
            return 0
        checks = [check for calls in result["calls"].values() for check in calls]
        good += sum(1 for state, _ in checks if state == "PASS")
        wrong += ["%s, %s: %s" % (test, card, what) for state, what in checks if state != "PASS"]
        wrong += ["%s, %s: %s" % (test, card, line) for line in result["faults"]]
        if result["status"] != 0 or not result["done"] or not checks:
            wrong.append("%s, %s: ended with %s after %d checks" % (test, card, result["status"], len(checks)))
        if test == "pixel_test.cpp" and card != "headless" and LEAST_TOLD[card] not in lines:
            wrong.append("%s, %s: not the queue or the counts this card has" % (test, card))
        pictures[test, card] = [line for line in lines if re.match(r"(frame|water|picture) \d+ .*[0-9a-f]{8}$", line)]
        # (a card with no ordered read of the target blends by itself, in
        # steps of its own: pixel_test.cpp holds that frame to the software
        # path's within them, with the check)
        both = [[line for line in pictures[test, c] if (test, line.split()[1]) != LEAST_BLENDS] for c in (card, "headless")]
        if both[0] != both[1]:
            wrong.append("%s, %s: not the headless device's pictures" % (test, card))
    if not all(pictures[test, "headless"] for test in LEAST_TESTS if test != "twosided_test.cpp"):
        wrong.append("a test named no picture")
    report.append("the least card the specification allows: %d runs, %d checks pass, %d pictures compared, %d wrong" % (
        len(got), good, sum(len(p) for (_, card), p in pictures.items() if card != "headless"), len(wrong)))
    report.extend("  FAIL least card: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_division_test(objs, log, report):
    """division_test.cpp in each of DIVISION_MODES; returns 0 when every run makes the software path's picture of every
    kind of read, all of them drawn by the backend"""
    exe = build_test(DIVISION_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % DIVISION_TEST)
        return 1

    def one(mode):
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if DIVISION_MODES[mode] is not None:
            env.update(DIVISION_MODES[mode], HALO2_PORT_GRAPHICS="vulkan",
                       HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE))
        return run_built(exe, log, env=env, tag=mode)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = dict(zip(DIVISION_MODES, pool.map(one, DIVISION_MODES)))
    first, wrong, ran = None, [], 0
    for mode, result in results.items():
        backend = next((line[len("backend "):] for line in result["output"].splitlines() if line.startswith("backend ")), "none")
        if DIVISION_MODES[mode] is not None and not backend.startswith("vulkan"):
            report.append("what hangs on a quotient (%s, %s): NOT RUN: no Vulkan here" % (DIVISION_TEST, mode))
            continue
        ran += 1
        pictures = dict(re.findall(r"^division (\S+) ([0-9a-f]{8})$", result["output"], re.M))
        counts = re.search(r"^frames checked (\d+), different (\d+), draws on the backend (\d+), not drawn (\d+)$",
                           result["output"], re.M)
        checked, different, drawn, undrawn = [int(n) for n in counts.groups()] if counts else (0, 0, 0, -1)
        first = first or pictures
        if len(pictures) != DIVISION_KINDS or result["status"] != 0 or not result["done"] or undrawn:
            wrong.append("%s: %d pictures, draws not made %d, exit %s" % (mode, len(pictures), undrawn, result["status"]))
        wrong += ["%s: another picture of the reads \"%s\"" % (mode, kind) for kind in first if pictures.get(kind) != first[kind]]
        if DIVISION_MODES[mode] is not None and not drawn:
            wrong.append("%s: nothing drawn by the backend" % mode)
        if "HALO2_PORT_GRAPHICS_CHECK" in (DIVISION_MODES[mode] or {}) and (checked < DIVISION_KINDS or different):
            wrong.append("%s: frames compared %d, different %d" % (mode, checked, different))
    report.append("what hangs on a quotient (%s): %d runs, %d kinds of read each, %d wrong" % (
        DIVISION_TEST, ran, DIVISION_KINDS, len(wrong)))
    report.extend("  FAIL division: %s" % line for line in wrong[:20])
    return 1 if wrong else 0


def run_water_test(objs, log, report):
    """water_test.cpp in each of WATER_MODES, at the same time; returns 0 when its checks pass, the three make the same
    pictures and no frame of the run with the check differed"""
    status, pictures = 0, {}
    exe = build_test(WATER_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % WATER_TEST)
        return 1

    def one(mode):
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if mode != "headless":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        if mode == "vulkan-check":
            env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
        return run_built(exe, log, env=env, tag=mode)
    with concurrent.futures.ThreadPoolExecutor(len(WATER_MODES)) as pool:
        results = list(pool.map(one, WATER_MODES))
    for mode, result in zip(WATER_MODES, results):
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if mode != "headless" and not backend.startswith("vulkan"):
            report.append("the water (%s, %s): NOT RUN: no Vulkan here" % (WATER_TEST, mode))
            continue
        checks = result["calls"].get("water", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        pictures[mode] = [line.split()[2] for line in lines if re.match(r"water \d+ [0-9a-f]{8}$", line)]
        compared = next(([int(n) for n in re.findall(r"\d+", line)][:2] for line in lines
                         if line.startswith("frames checked ")), [0, 0])
        held = compared == [WATER_FRAMES, 0] if mode == "vulkan-check" else True
        same = len(set(pictures[mode])) == WATER_PICTURES and pictures[mode] == pictures.get("headless")
        # (a picture brought back from the card is a wait for all its work: none for a texture that was drawn into)
        brought = next((int(line.split()[-1]) for line in lines if line.startswith("brought back ")), -1)
        held = held and (brought == 0 or mode == "vulkan-check")
        report.append("the water (%s, %s): %d checks pass, %d fail; %d pictures%s, %d brought back%s" % (
            WATER_TEST, mode, good, len(checks) - good, len(pictures[mode]), "" if mode == "headless" else
            ", the headless device's" if same else ", NOT the headless device's", brought,
            "; frames compared %d, different %d" % tuple(compared) if mode == "vulkan-check" else ""))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL water: %s" % what)
        if not (good == len(checks) == WATER_CHECKS and held and same and result["status"] == 0 and result["done"]):
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (WATER_TEST, result["status"]))
    return status


def build_layer_tests(log):
    """the device and the tests of LAYER_RUNS built for 64 bits, under OUT/layer; returns {test: program}, or None with
    what did not build"""
    folder = OUT / "layer"
    platform, objdir = folder / "platform", folder / "obj"
    for made in (platform, objdir):
        shutil.rmtree(made, ignore_errors=True)
        made.mkdir(parents=True)
    for header in sorted((ROOT / "port" / "platform").glob("*.h")):
        text = header.read_text()
        if header.name == "system_types.h":
            for name, kind in LAYER_WORDS.items():
                text, count = re.subn(r"(?m)^typedef (?:unsigned )?long %s;" % name, "typedef %s %s;" % (kind, name), text)
                if count != 1:
                    return None, "port/platform/system_types.h has no %s as this test knows it" % name
        (platform / header.name).write_text(text)
    for words, text in (("words", LAYER_STRING), ("more", LAYER_STRING_MORE)):
        (folder / words).mkdir(exist_ok=True)
        (folder / words / "string.h").write_text(text)
        (folder / words / "stdlib.h").write_text("#pragma once\n")
    sources = [src for where in (GRAPHICS, ROOT / "port" / "runtime", WINDOW) for src in sorted(where.glob("*.c"))
               if "_test" not in src.name] + [GRAPHICS / LAYER_START]

    def one(src):
        obj = objdir / ("%s_%s.o" % (src.parent.name, src.stem))
        p = run(LAYER_CC + ["-I" + str(platform), "-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        return obj if p.returncode == 0 else None
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        objs = list(pool.map(one, sources))
    if None in objs:
        return None, "%s did not compile for 64 bits" % sources[objs.index(None)].relative_to(ROOT)
    # the device's names are the console's (_Name@16): the 64-bit compiler writes the game's calls without that
    names = dict(LAYER_NAMES)
    for obj in objs:
        for name in symbols(obj, True):
            plain = re.match(r"^[_@](\w+)@\d+$", name)
            if plain:
                names[plain.group(1)] = name
    (folder / "names.txt").write_text("".join("%s %s\n" % pair for pair in sorted(names.items())))
    rename = next((tool for tool in ("llvm-objcopy", "llvm-objcopy-18", "objcopy") if shutil.which(tool)), None)
    if rename is None:
        return None, "no tool here that renames an object's symbols"

    def program(test):
        stem = pathlib.Path(test).stem
        obj, exe = folder / (stem + ".o"), folder / stem
        for words in ("words", "more"):
            p = run(LAYER_CXX + ["-I" + str(d) for d in (folder / words, platform, GRAPHICS, OUT)] +
                    ["-c", str((GRAPHICS / test).relative_to(ROOT)), "-o", str(obj)], log)
            if p.returncode == 0:
                break
        if p.returncode == 0:
            p = run([rename, "--redefine-syms=" + str(folder / "names.txt"), str(obj)], log)
        if p.returncode == 0:
            p = run(["clang", LAYER_TARGET[0], "-no-pie", str(obj)] + [str(o) for o in objs] +
                    ["-lpthread", "-ldl", "-lm", "-o", str(exe)], log)
        return exe if p.returncode == 0 else None
    tests = sorted({test for _, test, _, _ in LAYER_RUNS})
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        programs = dict(zip(tests, pool.map(program, tests)))
    missing = [test for test, exe in programs.items() if exe is None]
    return (None, "%s did not build for 64 bits" % ", ".join(missing)) if missing else (programs, "")


def run_layer_test(objs, log, report):
    """the backend's drawing under the graphics loader's checking layer, in 64-bit programs of this folder's tests
    (LAYER_RUNS): returns 0 when the layer reports nothing, or is not on this computer, and the tests pass"""
    probe = OUT / "layer-probe"
    if run(LAYER_CC + ["-x", "c", "-", "-o", str(probe)], log, input="#include <stdio.h>\nint main(void) { return 0; }\n").returncode:
        report.append("the checking layer: NOT RUN: this computer builds no 64-bit programs")
        return 0
    programs, why = build_layer_tests(log)
    if programs is None:
        report.append("the checking layer: %s" % why)
        return 1
    clean = test_settings.fresh()
    # the 32-bit code writers stay out, and so do the driver's and the shapes' stores of other runs
    clean.update(MALLOC_ARENA_MAX="1", MALLOC_MMAP_MAX_="0", HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_RASTER_THREADS="2",
                 HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE),
                 HALO2_PORT_VERTEX_CODE="0", HALO2_PORT_PIXEL_CODE="0", HALO2_PORT_DRIVER_CODE="0",
                 VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation", VK_KHRONOS_VALIDATION_VALIDATE_SYNC="1",
                 VK_LAYER_ENABLES="VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT")
    clean.setdefault("LP_NUM_THREADS", "2")
    # one call wrong on purpose: a layer that is there says so
    wrong = run_built(programs["water_test.cpp"], log, dict(clean, PORT_LAYER_WRONG="1"), "layer-wrong")
    if not LAYER_MESSAGE.search(wrong["output"]):
        report.append("the checking layer: NOT RUN: no layer here that reports a wrong call")
        return 0

    def one(job):
        name, test, words, settings = job
        return run_built(programs[test], log, dict(clean, **settings), "layer-" + name, words=words)
    with concurrent.futures.ThreadPoolExecutor(LAYER_AT_ONCE) as pool:
        results = list(pool.map(one, LAYER_RUNS))
    status, checks_pass, told = 0, 0, []
    for (name, test, _, _), result in zip(LAYER_RUNS, results):
        messages = LAYER_MESSAGE.findall(result["output"])
        states = [state for checks in result["calls"].values() for state, _ in checks]
        checks_pass += states.count("PASS")
        backend = re.search(r"^backend vulkan", result["output"], re.M)
        if messages or "FAIL" in states or not states or result["status"] != 0 or not result["done"] or not backend:
            status = 1
            told.append("  FAIL layer %s (%s): %d messages%s; %d checks fail; exit %s%s" % (
                name, test, len(messages), " (%s)" % ", ".join(sorted(set(messages))[:6]) if messages else "",
                states.count("FAIL"), result["status"], "" if backend else "; not on the backend"))
    report.append("the checking layer over the backend's calls (%s, 64 bits): %d runs, %d checks pass, %d runs with something to "
                  "say; the wrong call made on purpose is reported" % (
                      ", ".join(sorted({test for _, test, _, _ in LAYER_RUNS})), len(LAYER_RUNS), checks_pass, len(told)))
    report.extend(told)
    return status


def build_watch(name, log, report):
    """the stand-in for the host's Vulkan loader, in a folder of its own; None when it does not build"""
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    p = run(WATCH_CC + ["-o", str(folder / "libvulkan.so.1"), str((GRAPHICS / WATCH_FILE).relative_to(ROOT)), "-ldl",
                        "-lpthread"], log)
    if p.returncode != 0 or p.stderr.strip():
        report.append("%s: did not build: %s" % (WATCH_FILE, p.stderr.strip()[-1500:]))
        return None
    return folder


def run_made_test(objs, log, report):
    """MADE_TESTS on each of MADE_CARDS and on the headless device; returns 0 when every check passes, the pictures are
    the same and the backend asked nothing of a card that the card does not promise"""
    title = "three made-up cards of the big makers, and one with memory that is not coherent"
    folder = build_watch("made", log, report)
    built = {test: build_test(test, objs, log) for test in MADE_TESTS}
    if folder is None or None in built.values():
        report.append("%s: did not build: %s" % (title, ", ".join(t for t, exe in built.items() if exe is None)))
        return 1

    def one(job):
        test, card = job
        env = test_settings.fresh()
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_LEVEL_SHAPES="0")
        env.setdefault("LP_NUM_THREADS", "2")
        kept = folder / ("%s-%s.log" % (test.split(".")[0], card))
        kept.unlink(missing_ok=True)
        if card != "headless":
            env.update(MADE_CARDS[card], **MADE_CARD)
            env.update(HALO2_PORT_GRAPHICS="vulkan", WATCH_LOG=str(kept), HALO2_PORT_VULKAN_DEVICE=MADE_DEVICE,
                       LD_LIBRARY_PATH=str(folder) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else ""))
        result = run_built(built[test], log, env, "made-" + card)
        found = kept.read_text(errors="replace").splitlines() if kept.exists() else []
        return dict(result, faults=sorted(set(line for line in found if line.startswith("REPORT "))))
    jobs = [(test, card) for test in MADE_TESTS for card in ["headless"] + list(MADE_CARDS)]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(jobs, pool.map(one, jobs)))
    wrong, good, pictures = [], 0, {}
    for (test, card), result in got.items():
        lines = result["output"].splitlines()
        backend = next((line for line in lines if line.startswith("backend vulkan")), None)
        if card != "headless" and backend is None:
            report.append("%s (%s): NOT RUN: no Vulkan here" % (title, test))
            return 0
        if card != "headless" and MADE_DEVICE not in backend:
            wrong.append("%s, %s: drawn by %s, not by the card" % (test, card, backend))
        checks = [check for calls in result["calls"].values() for check in calls]
        good += sum(1 for state, _ in checks if state == "PASS")
        wrong += ["%s, %s: %s" % (test, card, what) for state, what in checks if state != "PASS"]
        wrong += ["%s, %s: %s" % (test, card, line) for line in result["faults"]]
        if result["status"] != 0 or not result["done"] or not checks:
            wrong.append("%s, %s: ended with %s after %d checks" % (test, card, result["status"], len(checks)))
        pictures[test, card] = [line for line in lines if re.match(r"(frame|water|picture) \d+ .*[0-9a-f]{8}$", line)]
        # (a card with no ordered read of the target blends by itself, in
        # steps of its own: pixel_test.cpp holds that frame to the software
        # path's within them, with the check)
        both = [[line for line in pictures[test, c] if (test, line.split()[1]) != MADE_BLENDS] for c in (card, "headless")]
        if both[0] != both[1]:
            wrong.append("%s, %s: not the headless device's pictures" % (test, card))
    if not all(pictures[test, "headless"] for test in MADE_TESTS if test != "twosided_test.cpp"):
        wrong.append("a test named no picture")
    report.append("%s: %d runs, %d checks pass, %d pictures compared, %d wrong" % (
        title, len(got), good, sum(len(p) for (_, card), p in pictures.items() if card != "headless"), len(wrong)))
    report.extend("  FAIL made card: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_told_test(objs, log, report):
    """TOLD_TEST in each of TOLD_RUNS; returns 0 when the log has each run's lines, the test's own checks pass and
    what draws in the end is what the table says (the processor wherever no card can)"""
    folder = build_watch("told", log, report)
    exe = build_test(TOLD_TEST, objs, log)
    if folder is None or exe is None:
        report.append("what a player is told (%s): did not build" % TOLD_TEST)
        return 1
    empty = OUT / "told-empty"
    empty.mkdir(parents=True, exist_ok=True)
    (empty / "libvulkan.so.1").write_bytes(b"")

    def one(job):
        name, settings = job[:2]
        env = test_settings.fresh()
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_GRAPHICS="vulkan")
        env.setdefault("LP_NUM_THREADS", "2")
        first = empty if "empty" in settings else folder
        kept = folder / (name.replace(" ", "-") + ".log")
        kept.unlink(missing_ok=True)
        env["LD_LIBRARY_PATH"] = str(first) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
        env["WATCH_LOG"] = str(kept)
        env.update((key, value) for key, value in settings.items() if key != "empty")
        result = run_built(exe, log, env, "told-" + name.replace(" ", "-"))
        found = kept.read_text(errors="replace").splitlines() if kept.exists() else []
        return dict(result, faults=sorted(set(line for line in found if line.startswith("REPORT "))))
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = list(pool.map(one, TOLD_RUNS))
    if not any("\nbackend vulkan" in "\n" + result["output"] for result in got):
        report.append("what a player is told (%s): NOT RUN: no Vulkan here" % TOLD_TEST)
        return 0
    wrong, good = [], 0
    for (name, _, told, draws), result in zip(TOLD_RUNS, got):
        lines = result["output"].splitlines()
        said = [line[len("stderr: "):] for line in lines if line.startswith("stderr: ")]
        checks = [check for calls in result["calls"].values() for check in calls]
        good += sum(1 for state, _ in checks if state == "PASS")
        wrong += ["%s: %s" % (name, what) for state, what in checks if state != "PASS"]
        if result["status"] != 0 or not result["done"] or not checks:
            wrong.append("%s: ended with %s after %d checks" % (name, result["status"], len(checks)))
        wrong += ["%s: the log has no line with '%s'" % (name, part) for part in told
                  if not any(part in line for line in said)]
        wrong += ["%s: %s" % (name, line) for line in result["faults"]]
        if not any(line.startswith("backend vulkan" if draws else "backend headless") for line in lines):
            wrong.append("%s: %s" % (name, "no card drew" if draws else "the processor did not draw instead"))
    report.append("what a player is told when the drawing cannot start as asked (%s): %d runs, %d lines of the log "
                  "held, %d checks pass, %d wrong" % (TOLD_TEST, len(got), sum(len(run[2]) for run in TOLD_RUNS), good,
                                                     len(wrong)))
    report.extend("  FAIL told: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_rules_test(log, report):
    """RULES_TEST breaks each of RULES once under the stand-in for the host's loader; returns 0 when the stand-in
    reports every one of them as the table has it, and nothing where every rule is kept"""
    folder = build_watch("rules", log, report)
    src = GRAPHICS / RULES_TEST
    exe = OUT / src.stem
    if folder is None:
        return 1
    obj = OUT / (src.stem + ".o")
    p = run(RUNTIME_CC + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
    if p.returncode == 0 and not p.stderr.strip():
        p = run(LINK + [str(obj), "-ldl", "-o", str(exe)], log)
    if p.returncode != 0 or p.stderr.strip():
        report.append("%s: did not build cleanly: %s" % (RULES_TEST, p.stderr.strip()[-1500:]))
        return 1
    runs = sorted(set((rule, tuple(sorted(card.items()))) for rule, card, _ in RULES))

    def one(job):
        rule, card = job
        env = test_settings.fresh()
        env.setdefault("LP_NUM_THREADS", "2")
        kept = folder / ("%s-%s.log" % (rule, "-".join(value for _, value in card) or "plain"))
        kept.unlink(missing_ok=True)
        env.update(dict(card), WATCH_LOG=str(kept),
                   LD_LIBRARY_PATH=str(folder) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else ""))
        try:
            p = run([str(exe), rule], log, timeout=300, env=env)
            output, state = p.stdout, p.returncode
        except subprocess.TimeoutExpired:
            output, state = "", "timeout"
        found = kept.read_text(errors="replace").splitlines() if kept.exists() else []
        return {"output": output, "status": state, "faults": [line for line in found if line.startswith("REPORT ")]}
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(runs, pool.map(one, runs)))
    if any("could not: no Vulkan loader" in result["output"] or "could not: no instance" in result["output"] or
           "could not: no card" in result["output"] for result in got.values()):
        report.append("the rules the stand-in holds (%s): NOT RUN: no Vulkan here" % RULES_TEST)
        return 0
    wrong = []
    for rule, card, told in RULES:
        key = (rule, tuple(sorted(card.items())))
        result, where = got[key], "%s%s" % (rule, " (%s)" % ", ".join("%s=%s" % pair for pair in key[1]) if card else "")
        lines = result["output"].splitlines()
        if result["status"] != 0 or "done " + rule not in lines or any(line.startswith("FAIL ") for line in lines):
            wrong.append("%s: ended with %s: %s" % (where, result["status"], " / ".join(lines)[-300:]))
        elif told is None:
            wrong += ["%s: every rule kept, and reported: %s" % (where, line) for line in result["faults"]]
        elif isinstance(told, int):
            if "result %d" % told not in lines:
                wrong.append("%s: the card did not refuse with %d: %s" % (where, told, " / ".join(lines)[-300:]))
        elif not any(told in line for line in result["faults"]):
            wrong.append("%s: not reported as '%s'" % (where, told))
    report.append("the rules the stand-in holds, each broken once (%s, host/vulkan_watch.c): %d runs, %d rules and "
                  "refusals told, %d runs that keep every rule and are reported for nothing, %d wrong" % (
                      RULES_TEST, len(got), sum(1 for _, _, told in RULES if told is not None),
                      sum(1 for _, _, told in RULES if told is None), len(wrong)))
    report.extend("  FAIL rules: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_room_test(objs, log, report):
    """round 379: room_test.cpp in each of ROOM_RUNS through the stand-in for the host's loader; returns 0 when every
    part passes, the stand-in found nothing wrong, and with too little room the picture is the same"""
    folder = build_watch("room", log, report)
    if folder is None:
        return 1
    clock, asked = str(OUT / "room_test_vulkan.o"), str(OUT / "room_test_ask.o")
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        made = list(pool.map(lambda job: run(RUNTIME_CC + job, log).returncode == 0, (
            ["-DPORT_VK_CLOCK=port_test_clock", "-c", str((GRAPHICS / "graphics_vulkan.c").relative_to(ROOT)), "-o", clock],
            ["-c", str((GRAPHICS / ROOM_HELP).relative_to(ROOT)), "-o", asked])))
    # (the backend that asks the program's clock in the place of the other)
    parts = [clock if pathlib.Path(o).name == "graphics_vulkan.o" else o for o in objs]
    exe = build_test(ROOM_TEST, [asked] + parts, log) if all(made) else None
    if exe is None:
        report.append("%s: did not build" % ROOM_TEST)
        return 1

    def one(job, room=None):
        name, part, watch = job
        env = dict((n, v) for n, v in test_settings.fresh().items() if not n.startswith("WATCH_"))
        kept = folder / ("%s.log" % name)
        kept.unlink(missing_ok=True)
        env.update(HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0", WATCH_LOG=str(kept), **watch)
        env.setdefault("LP_NUM_THREADS", "2")
        env["LD_LIBRARY_PATH"] = str(folder) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
        if room is not None:
            env["WATCH_MB"] = "%.1f" % room
        if "WATCH_CARDS" not in watch:
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        result = run_built(exe, log, env, name, words=part.split())
        found = kept.read_text(errors="replace").splitlines() if kept.exists() else []
        most = next((float(m.group(1)) for m in (re.search(r"\((\d+) MB\)", line) for line in found) if m), 0.0)
        return dict(result, faults=[line for line in found if line.startswith("REPORT ")], most=most)
    # (those that wait a second for the card come last: the driver behind it compiles as it draws, and the others have
    # drawn the same by then, so that its code is there)
    got = {}
    for short in (False, True):
        with concurrent.futures.ThreadPoolExecutor(WATCH_AT_ONCE) as pool:
            jobs = [job for job in ROOM_RUNS if job[0] not in dict(ROOM_SMALL) and ("HALO2_PORT_VULKAN_WAIT" in job[2]) == short]
            got.update(zip([job[0] for job in jobs], pool.map(one, jobs)))
    if "\nbackend vulkan" not in "\n" + got["submit"]["output"]:
        report.append("time and too little memory (%s): NOT RUN: no Vulkan here" % ROOM_TEST)
        return 0
    for name, enough in ROOM_SMALL:
        got[name] = one(next(job for job in ROOM_RUNS if job[0] == name), got[enough]["most"] - WATCH_SHORT)
    wrong, good = [], 0
    for name, _, _ in ROOM_RUNS:
        result = got[name]
        checks = [check for calls in result["calls"].values() for check in calls]
        good += sum(1 for state, _ in checks if state == "PASS")
        wrong += ["%s: %s" % (name, what) for state, what in checks if state != "PASS"]
        wrong += ["%s: %s" % (name, line) for line in result["faults"]]
        if result["status"] != 0 or not result["done"] or (name != "exit" and not checks):
            wrong.append("%s: ended with %s after %d checks" % (name, result["status"], len(checks)))
    # the frame of the new material: named in the log with its cause, the longest first, and summed up at the end; or not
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
    for names in ROOM_SMALL + (("corners", "corners-none"), ("corners-full", "corners-none"), ("parts", "parts-one"),
                               ("parts", "parts-software"), ("blocks", "blocks-off"), ("blocks-little", "blocks-off"),
                               ("addresses-few", "addresses")):
        pictures = [[line for line in got[name]["output"].splitlines() if line.startswith("hash ")] for name in names]
        if not pictures[0] or pictures[0] != pictures[1]:
            wrong.append("%s: another picture than %s: %s" % (names + (pictures,)))
    report.append("time and too little memory (%s, %s): %d runs, %d checks pass, %d wrong" % (
        ROOM_TEST, WATCH_FILE, len(got), good, len(wrong)))
    report.extend("  FAIL room: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_code_test(objs, log, report):
    """the driver's finished code kept from one start to the next (graphics_code.c, graphics_vulkan.c): levels_test.cpp
    and watch_test.cpp on a stand-in for a driver that compiles and keeps its code in the interface's object, and on the
    driver that draws on the processor, which keeps a folder of its own. Each chain of runs has a root of its own.
    Returns 0 when each second start finds what the first compiled and draws the same, and what is damaged, foreign, too
    much or not wanted costs nothing but the compiling"""
    folder = build_watch("code", log, report)
    if folder is None:
        return 1
    # (a build that writes soon after a pipeline, and one whose file holds few codes)
    def build(job):
        name, test, flags, files = job
        for n in files:
            if run(RUNTIME_CC + flags + ["-c", str((GRAPHICS / (n + ".c")).relative_to(ROOT)), "-o",
                                         str(OUT / ("%s_%s.o" % (name, n)))], log).returncode:
                return None
        parts = [str(OUT / ("%s_%s" % (name, pathlib.Path(o).name))) if pathlib.Path(o).stem in files else str(o) for o in objs]
        exe = OUT / name
        p = run(LINK + [str(OUT / (test + ".o"))] + parts + LINK_LIBS + ["-o", str(exe)], log)
        return exe if p.returncode == 0 else None
    if any(build_test(test + ".cpp", objs, log) is None for test in ("levels_test", "watch_test")):
        report.append("the driver's code kept: did not build")
        return 1
    both = ["graphics_vulkan", "graphics_code"]
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        plain, soon, few = pool.map(build, (("code_plain", "levels_test", [], []),
                                            ("code_soon", "levels_test", ["-DPORT_VK_CODE_REST=100"], both),
                                            ("code_few", "levels_test", ["-DPORT_CODE_BYTES=%du" % CODE_MOST], both)))
        again = build(("code_again", "watch_test", ["-DPORT_VK_CODE_REST=100"], both))
    if not (plain and soon and few and again):
        report.append("the driver's code kept: did not build")
        return 1

    wrong, runs = [], []

    def go(root, name, exe=plain, words=("levels", 2), watch=True, until=None, **more):
        """one run: its picture lines, the watch's faults, and compiled, found, bytes given, times asked"""
        env = dict((n, v) for n, v in os.environ.items() if not n.startswith(("HALO2_PORT_", "WATCH_", "MESA_", "XDG_")))
        env.update(HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0", HALO2_PORT_ROOT=str(root))
        env.setdefault("LP_NUM_THREADS", "2")
        # (the store of the host's own driver, where the port names none)
        env["XDG_CACHE_HOME"] = str(folder / "store")
        kept = folder / ("%s.log" % name)
        kept.unlink(missing_ok=True)
        if watch:
            env.update(WATCH_LOG=str(kept), WATCH_CODE=str(CODE_MS), MESA_SHADER_CACHE_MAX_SIZE="1G")
            env["LD_LIBRARY_PATH"] = str(folder) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
        env.update(more)
        if "WATCH_CARDS" not in more:
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        began, status = time.monotonic(), None
        with open(folder / ("%s.out" % name), "w+", errors="replace") as out, \
                subprocess.Popen([str(exe)] + [str(w) for w in words], cwd=ROOT, stdout=out, stderr=subprocess.STDOUT, env=env) as p:
            while p.poll() is None and time.monotonic() - began < 240:
                if until is not None and until.exists():
                    p.kill()
                    status = "killed"
                    break
                time.sleep(0.005)
            if p.poll() is None:
                p.kill()
                status = status or "timeout"
            status = status or p.wait()
            out.seek(0)
            lines = out.read().splitlines()
        took = time.monotonic() - began
        found = kept.read_text(errors="replace").splitlines() if kept.exists() else []
        code = next(([int(n) for n in re.findall(r"\d+", line)] for line in found if line.startswith("CODE ")), [0, 0, 0, 0])
        if status != 0 and until is None:
            wrong.append("%s: ended with %s" % (name, status))
        wrong.extend("%s: %s" % (name, line) for line in found if line.startswith("REPORT "))
        wrong.extend("%s: %s" % (name, line) for line in lines if line.startswith("FAIL"))
        runs.append(name)
        return {"hashes": [line for line in lines if line.startswith("hash ")], "code": code, "took": took, "lines": lines,
                "status": status}

    def root(name, make=True):
        path = folder / ("root-" + name)
        shutil.rmtree(path, ignore_errors=True)
        if make:
            path.mkdir(parents=True)
        return path

    def check(good, what):
        if not good:
            wrong.append(what)

    def first_of(name, got):
        check(got["code"][0] > 0 and got["code"][2] == 0, "%s: a first start that compiled nothing or was given code: %s" % (
            name, got["code"]))

    def second_of(name, got, first):
        """nothing compiled, and the picture the same"""
        check(got["code"][0] == 0 and got["code"][1] >= first["code"][0] and got["code"][2] > CODE_HEAD,
              "%s: a second start that compiled what the first had: %s after %s" % (name, got["code"], first["code"]))
        check(got["hashes"] and got["hashes"] == first["hashes"], "%s: another picture" % name)

    def turns():
        """first and second starts in turns: the time each took"""
        times, home = ([], []), root("turns")
        for turn in range(3):
            (home / CODE_FILE).unlink(missing_ok=True)
            first = go(home, "first-%d" % turn)
            second = go(home, "second-%d" % turn)
            first_of("turns", first)
            second_of("turns", second, first)
            times[0].append(first["took"])
            times[1].append(second["took"])
        check(sorted(os.listdir(home)) == [CODE_FILE], "turns: left in the port's folder: %s" % os.listdir(home))
        return first["code"][0], times

    def off():
        home = root("off")
        got = [go(home, "off-%d" % n, HALO2_PORT_DRIVER_CODE="0") for n in range(2)]
        check(all(g["code"][0] > 0 and not g["code"][2] and not g["code"][3] for g in got) and not os.listdir(home),
              "off: code kept all the same: %s, %s" % ([g["code"] for g in got], os.listdir(home)))
        nowhere = root("nowhere", make=False)
        got = go(nowhere, "nowhere")
        check(got["code"][0] > 0 and not nowhere.exists(), "nowhere: a folder made for the code")

    def damaged():
        home = root("damaged")
        first = go(home, "whole")
        kept = (home / CODE_FILE).read_bytes() if (home / CODE_FILE).exists() else b""
        check(kept, "damaged: no file after the first start")
        if not kept:
            return
        half = len(kept) // 2
        for name, bytes_ in (("turned", kept[:half] + bytes([kept[half] ^ 1]) + kept[half + 1:]), ("cut", kept[:half]),
                             ("other", b"something else"), ("empty", b"")):
            (home / CODE_FILE).write_bytes(bytes_)
            got = go(home, "damaged-" + name)
            first_of("damaged-" + name, got)
            check(got["hashes"] == first["hashes"], "damaged-%s: another picture" % name)
            check(not any("code" in line for line in got["lines"] if line.startswith("graphics:")), "damaged-%s: a word to "
                  "the player: %s" % (name, [line for line in got["lines"] if line.startswith("graphics:")]))
        second_of("damaged", go(home, "mended"), first)

    def cards():
        home = root("cards")
        first = go(home, "card", WATCH_CARDS="discrete")
        first_of("cards", first)
        other = go(home, "card-other", WATCH_CARDS="second")
        first_of("cards, another one", other)
        second_of("cards", go(home, "card-again", WATCH_CARDS="second"), other)

    def killed():
        """stopped by force once its code was written: what is there is whole"""
        home = root("killed")
        got = go(home, "killed", soon, until=home / CODE_FILE)
        check(got["status"] == "killed", "killed: no code written while the program ran")
        got = go(home, "killed-next")
        check(got["code"][1] > 0 and got["code"][2] > CODE_HEAD, "killed: nothing of it found: %s" % got["code"])

    def most():
        home = root("most")
        for turn, name in enumerate(("most-first", "most-second", "most-third")):
            got = go(home, name, few)
            size = (home / CODE_FILE).stat().st_size if (home / CODE_FILE).exists() else 0
            check(size <= CODE_MOST + 100, "%s: a file of %d bytes" % (name, size))
            check((got["code"][2] > 0) == (turn == 1) and (size > 0) == (turn != 1), "%s: not begun anew when it was too much: "
                  "%s, %d bytes" % (name, got["code"], size))

    def slow():
        """the driver takes long over its bytes: the program's end waits for them, no frame does"""
        home = root("slow")
        first_of("slow", go(home, "slow", WATCH_SLOW="vkGetPipelineCacheData:1500"))
        check((home / CODE_FILE).exists(), "slow: nothing written")

    def lost():
        # (the last: the device stops answering while the driver is asked for its bytes, and that thread stays with it. It is
        # a first start, as nothing is asked of a driver that compiled nothing. Each rests a frame while there is no device:
        # without that the frames can be over before the card is asked for again)
        for name, words, setting in (("lost", "1 1 1 50", {"WATCH_LOST": "6"}),
                                     ("hangs", "1 1 1 50", {"WATCH_HANG": "6", "HALO2_PORT_VULKAN_WAIT": "3"}),
                                     ("hangs-asked", "1 0 0 50", {"WATCH_HANG": "6", "HALO2_PORT_VULKAN_WAIT": "3",
                                                                  "WATCH_SLOW": "vkGetPipelineCacheData:60000"})):
            home, asked = root(name), name == "hangs-asked"
            if not asked:
                go(home, name + "-before", again, ("again",), WATCH_CARDS="discrete")
                check((home / CODE_FILE).exists(), "%s: no code written before" % name)
            got = go(home, name, again, ["again"] + words.split(), WATCH_CARDS="discrete", **setting)
            check(got["code"][0] > 0 and got["took"] < 40 if asked else got["code"][2] > CODE_HEAD, "%s: %s, %.0f s" % (
                  name, "nothing compiled, or the driver waited for" if asked else "no code given to the first device",
                  got["took"]))
            # (the log says it when a thread was in the driver, so when the driver was asked)
            check(any("keeps a thread of the port" in line for line in got["lines"]) == asked,
                  "%s: the log on a thread left in the driver: %s" % (name, got["lines"][:6]))

    def store():
        """the driver on the processor: its own folder in the port's"""
        home, place = root("store"), root("store") / CODE_FOLDER
        files = lambda: sorted(p for p in place.rglob("*") if p.is_file() and p.name != "index")   # noqa: E731
        first = go(home, "store-first", watch=False)
        if "backend vulkan" not in "\n".join(first["lines"]):
            return False
        there = files()
        check(there, "store: the driver put nothing into the folder")
        second = go(home, "store-second", watch=False)
        check(files() == there and second["hashes"] == first["hashes"], "store: a second start compiled again (%d files, then "
              "%d), or drew another picture" % (len(there), len(files())))
        for k, path in enumerate(there):
            bytes_ = path.read_bytes()
            path.write_bytes(bytes_[:len(bytes_) // 2] if k % 3 == 0 else b"x" * len(bytes_) if k % 3 == 1 else
                             bytes_[:-9] + b"damaged!!")
        got = go(home, "store-damaged", watch=False)
        check(got["hashes"] == first["hashes"], "store: another picture from a damaged folder")
        for name, words in (("off", {"HALO2_PORT_DRIVER_CODE": "0"}), ("own", {"MESA_SHADER_CACHE_DIR": str(folder / "mine")})):
            away = root("store-" + name)
            go(away, "store-" + name, watch=False, **words)
            check(not (away / CODE_FOLDER).exists(), "store: a folder made with the word %s" % words)
        check((folder / "mine").exists(), "store: the player's own folder was not used")
        return len(there)
    with concurrent.futures.ThreadPoolExecutor(5) as pool:
        others = [pool.submit(chain) for chain in (store, off, damaged, cards, killed, most, slow, lost)]
        for other in others:
            other.result()
    kept = others[0].result()
    if kept is False:
        report.append("the driver's code kept: NOT RUN: no Vulkan here")
        return 0
    # (alone: the times are compared)
    codes, times = turns()
    report.append("the driver's code kept from start to start (levels_test.cpp, watch_test.cpp, %s): %d runs, %d wrong; a driver "
                  "that takes %d ms a pipeline compiled %d at a first start and none at the second: %s s, then %s; the driver on "
                  "the processor kept %d files" % (WATCH_FILE, len(runs), len(wrong), CODE_MS, codes,
                                                   ", ".join("%.1f" % t for t in times[0]), ", ".join("%.1f" % t for t in times[1]),
                                                   kept))
    report.extend("  FAIL code: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_watch_test(objs, log, report):
    """round 374: watch_test.cpp, a run for each fault lane 1's review found in the backend, through the stand-in for
    the host's Vulkan loader; returns 0 when every one of them stays mended"""
    folder = build_watch("watch", log, report)
    if folder is None:
        return 1
    exe = build_test(WATCH_TEST, objs, log)
    # the hours and days parts' program: the backend and the device with their counts near the end of 32 bits
    late_exe, soon_exe = OUT / "watch_test_late", OUT / "watch_test_soon"

    def build_other(job):
        # a test's program with some of the port's files built with settings of their own
        out, names, flags, test = job
        other = dict((name + ".o", "%s_%s.o" % (out, name)) for name in names)
        made = [run(RUNTIME_CC + flags + ["-c", str((GRAPHICS / (name + ".c")).relative_to(ROOT)), "-o", other[name + ".o"]], log)
                for name in names]
        if any(p.returncode != 0 for p in made):
            return False
        return run(LINK + [str(OUT / test)] + [other.get(pathlib.Path(o).name, o) for o in objs] + LINK_LIBS +
                   ["-o", str(out)], log).returncode == 0
    # (the soon runs' program: the seconds after a loss short, for the cards that come and go)
    with concurrent.futures.ThreadPoolExecutor(WATCH_AT_ONCE) as pool:
        names = WATCH_PROGRAMS + (LEVELS_TEST, OWN_TEST)
        programs = dict(zip(names, pool.map(lambda test: build_test(test, objs, log), names)))
    if None in programs.values():
        return 1
    programs["places"] = OUT / "levels_test-places"
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        others = exe is not None and all(pool.map(build_other, (
            (late_exe, ("graphics_vulkan", "graphics_device"), WATCH_LATE, "watch_test.o"),
            (soon_exe, ("graphics_vulkan",), ["-DPORT_VK_AGAIN_SECOND=%d" % WATCH_SECOND], "watch_test.o"),
            (programs["places"], ("graphics_vulkan",), WATCH_PLACES, "levels_test.o"))))
    if not others:
        report.append("%s: did not build" % WATCH_TEST)
        return 1

    def one(job):
        """(name, words, None for the headless device or the watch's settings) -> status, output lines, the watch's
        faults, its totals"""
        name, words, watch = job
        env = dict((n, v) for n, v in test_settings.fresh().items() if not n.startswith("WATCH_"))
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0")
        kept = folder / ("%s.log" % name)
        if kept.exists():
            kept.unlink()
        if watch is not None:
            env.update(HALO2_PORT_GRAPHICS="vulkan", WATCH_LOG=str(kept), **watch)
            env.setdefault("LP_NUM_THREADS", "2")
            env["LD_LIBRARY_PATH"] = str(folder) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
            if "WATCH_CARDS" not in watch:
                env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        try:
            if words[0] in programs:
                command = [programs[words[0]]] + words[1:]
            else:
                command = [late_exe if words[0] in ("hours", "days") else soon_exe if name.startswith("soon-") else exe] + words
            if words[0] == "slept":
                # round 376: stopped once it says it is ready, for some seconds
                with subprocess.Popen([str(w) for w in command], cwd=ROOT, stdout=subprocess.PIPE, text=True, env=env) as p:
                    first = []
                    for line in p.stdout:
                        first.append(line)
                        if line.startswith("ready"):
                            time.sleep(0.3)
                            p.send_signal(signal.SIGSTOP)
                            time.sleep(WATCH_STOPPED)
                            p.send_signal(signal.SIGCONT)
                p = subprocess.CompletedProcess(command, p.returncode, "".join(first), "")
            else:
                p = subprocess.run([str(w) for w in command], cwd=ROOT, capture_output=True, text=True, errors="replace",
                                   timeout=300, env=env)
            output, status = p.stdout + "".join("stderr: " + line + "\n" for line in p.stderr.splitlines()), p.returncode
        except subprocess.TimeoutExpired as e:
            output = e.stdout.decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
            status = "timeout"
        (folder / ("%s.out" % name)).write_text(output)
        lines = kept.read_text(errors="replace").splitlines() if kept.exists() else []
        total = next((line for line in lines if line.startswith("TOTAL ")), "")
        numbers = [float(n) for n in re.findall(r"[0-9.]+", total)]
        return {"status": status, "lines": output.splitlines(), "faults": [l for l in lines if l.startswith("REPORT ")],
                "most": numbers[3] if len(numbers) > 5 else 0.0, "made": int(numbers[4]) if len(numbers) > 5 else 0,
                "failed": int(numbers[5]) if len(numbers) > 5 else 0}

    def runs(jobs):
        with concurrent.futures.ThreadPoolExecutor(WATCH_AT_ONCE) as pool:
            return dict(zip([job[0] for job in jobs], pool.map(one, jobs)))

    def hashes(result):
        return [line for line in result["lines"] if line.startswith("hash ")]

    jobs = [("inside", ["inside"], {}), ("carry", ["carry"], {}), ("two", ["two"], {}), ("hours", ["hours"], dict(ROOM_256)),
            ("days", ["days", WATCH_BLANKS], {}), ("days-headless", ["days", WATCH_BLANKS], None),
            ("kill", ["kill"], {}), ("kill-headless", ["kill"], None), ("full", ["full"], {}), ("room", ["room"], {}),
            ("room-256", ["room"], dict(ROOM_256))]
    jobs += [("stop-headless", ["stop", "marks"], None)]
    jobs += [("stop-%s" % what, ["stop", what], {"WATCH_SLOW": slow}) for what, slow in WATCH_STOPS]
    jobs += [("card-%d" % i, ["card"], {"WATCH_CARDS": cards}) for i, (cards, _) in enumerate(WATCH_CARDS)]
    jobs += [("lost-%d" % n, ["lost"], {"WATCH_LAZY": "1", "WATCH_FAIL": "vkQueueSubmit:%d:100000:-4" % n})
             for n in WATCH_LOST]
    jobs += [("again-headless", ["again"], None), ("slept", ["slept"], None)]
    jobs += [("again-%s" % name, ["again"] + words.split(), dict(watch)) for name, words, watch, _ in WATCH_AGAIN]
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
    # round 380: with a volume of more layers than the host device takes
    jobs += [("layers", ["merge_test.cpp"], dict(ROOM_256, WATCH_LAYERS="4"))]
    # round 377: pipelines given back as soon as they may be, on a host device whose finished work shows late
    jobs += [("levels", [LEVELS_TEST, "levels", 2], {"WATCH_LAZY": "1", "HALO2_PORT_VULKAN_PIPELINES": "40,0"})]
    # round 379: pipelines so slow that a shape a draw asked for comes long after it; a level left early, pipelines
    # refused, and a device lost for good while a level's are being made
    jobs += [("levels-%s" % name, [LEVELS_TEST] + words, dict(watch, HALO2_PORT_VULKAN_OPEN_SHAPES="0"))     # (as on a card: round 380)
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
    # round 378: and made again when a level comes
    listed = OUT / "watch-own.shapes"
    listed.unlink(missing_ok=True)
    jobs += [("own", [OWN_TEST, 1], {"WATCH_LAZY": "1", "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES,
                                     "HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_SHAPES": str(listed)})]
    got = runs(jobs)
    listed.unlink(missing_ok=True)
    if not any(line.startswith("backend vulkan") for line in got["inside"]["lines"]):
        report.append("the backend's faults of lane 1's review (%s): NOT RUN: no Vulkan here" % WATCH_TEST)
        return 0
    small = []
    for seed, count in WATCH_WORK:
        most = got["work-%d" % seed]["most"]
        for i, (kind, by) in enumerate(WATCH_ROOMS):
            small.append(("work-%d-room-%d" % (seed, i), ["work", seed, count],
                          {"WATCH_MB": "%.1f" % (most - by if kind == "less" else most * by)}))
    # the full part with room for less than it takes at most: the backend goes on, its textures let go
    small += [("full-%d" % i, ["full"], {"WATCH_MB": "%.1f" % (got["full"]["most"] - by)}) for i, by in enumerate(WATCH_FULL)]
    got.update(runs(small))
    wrong = []

    def check(good, what):
        if not good:
            wrong.append(what)
        return good

    # the runs that went wrong by themselves; the parts' own checks
    checks = 0
    for name, result in got.items():
        for line in result["lines"]:
            if line.startswith("PASS "):
                checks += 1
            if line.startswith("FAIL "):
                wrong.append("%s: %s" % (name, line))
        check(result["status"] == 0, "%s: ended with %s" % (name, result["status"]))
        # what the watch found
        for line in result["faults"]:
            wrong.append("%s: %s" % (name, line))
    check(got["hours"]["made"] <= WATCH_IMAGES, "hours: %d allocations, over %d: textures made again" % (
        got["hours"]["made"], WATCH_IMAGES))
    for name, rooms in (("room", 1024), ("room-256", 256)):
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
    def numbers(name, word):
        return [[int(n) for n in line.split()[1:]] for line in got["levels-" + name]["lines"] if line.startswith(word + " ")]
    # (frames, drawn with an open one at first, of them at the end, made at a draw, given back undrawn: the level's
    # that it does not draw)
    late = numbers("late", "late")
    check(late and late[0][0] > 3 * 16 and late[0][1] >= LEVELS_DRAWN and late[0][2] == late[0][3] == 0 and
          late[0][4] <= LEVELS_SHAPES - LEVELS_DRAWN,
          "levels-late: a shape made at its draw, or given back before it, or never made: %s" % late)
    left = numbers("left", "left")
    check(left and left[0][1] < 2 * left[0][0] - 2 * WATCH_THREADS and left[0][2] <= left[0][1] + 2 * WATCH_THREADS,
          "levels-left: more made of levels that were left than what was in hand: %s" % left)
    # (the draws of a frame that the host device drew, before and after)
    for name in ("refused", "place"):
        there = numbers(name, "refused")
        check(there and there[0][0] < there[0][1] == LEVELS_DRAWN, "levels-%s: what was refused once is not made: %s" % (name, there))
    # (the fewest draws of a frame that the host device drew, and the pipelines it refused)
    stood = numbers("stood", "stood")
    check(stood and stood[0][0] == LEVELS_DRAWN and stood[0][1] > 0,
          "levels-stood: a draw whose own pipeline was refused is not drawn with the open one: %s" % stood)
    # (the level's shapes, the draws' own asked for beside the game, made at a draw)
    asked = numbers("asked", "asked")
    check(asked == [[LEVELS_SHAPES, LEVELS_OWN, 0]], "levels-asked: places on the list not used again: %s" % asked)
    # (put on the list when it first came and when it came again, made at the draws of the same materials, of those another
    # level drew, and of the rest:
    # a level has its whole list again, the menus what they drew and three beside it)
    back = dict((name, numbers("back-" + name, "back")) for name, _ in WATCH_BACK_KINDS)
    check(all(back.values()) and all(b[0][0] == WATCH_BACK_MOST and b[0][2] == b[0][3] == 0 for b in back.values()),
          "levels-back: a level that came again made what was drawn before at its draws: %s" % back)
    whole = dict((name, numbers("back-%s-whole" % name, "back")) for name, _ in WATCH_BACK_KINDS)
    check(all(whole.values()) and all(b[0][0] == WATCH_BACK_FEW and b[0][1] > WATCH_BACK_FEW and b[0][2] == 0 for b in whole.values()),
          "levels-back: what was drawn past the end of a level's list made at its draws when it came again: %s" % whole)
    check(all(back.values()) and all(back[name][0][1] >= WATCH_BACK_MOST and back[name][0][4] <= LEVELS_SHAPES - WATCH_BACK_MOST
                                     for name in ("campaign", "shared")),
          "levels-back: a level gone on with at a later place has not its whole list: %s" % back)
    # (one pipeline is always kept, and may be one of those)
    check(all(back.values()) and WATCH_BACK + 2 <= back["menus"][0][1] <= WATCH_BACK + 3,
          "levels-back: more made for the menus come again than what they drew and three beside it: %s" % back["menus"])
    # (each time the menus come: the whole list first, and never again, though more levels came than have places)
    menus = numbers("menus", "menus")
    check(menus and menus[0][0] == WATCH_BACK_MOST and len(menus[0]) == 5 and max(menus[0][1:]) <= WATCH_BACK + 3,
          "levels-menus: the menus' short list lost after many levels: %s" % menus)
    threads, ends = numbers("ends", "threads"), numbers("ends", "ends")
    check(threads and threads[0][1] < threads[0][0], "levels-ends: the level's threads are still there: %s" % threads)
    check(ends and ends[0][0] == 0 and ends[0][2] == ends[0][3] < ends[0][1],
          "levels-ends: shapes made after the device was lost for good: %s" % ends)
    refused = 0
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
    for name, result in got.items():
        if not name.startswith("work-") or name.endswith("headless"):
            continue
        seed = name.split("-")[1]
        if "work-%s-headless" % seed not in got:
            continue
        want, have = hashes(got["work-%s-headless" % seed]), hashes(result)
        at = next((i for i, (a, b) in enumerate(zip(want, have)) if a != b), min(len(want), len(have)))
        check(want and want == have, "%s: %d lines read, %d in the headless run, the first other: %s" % (
            name, len(have), len(want), have[at] if at < len(have) else "none"))
        refused += "-room-" in name and result["failed"] > 0
    check(refused >= len(WATCH_WORK) * (len(WATCH_ROOMS) - 1), "only %d of the runs with little memory were refused any" % refused)
    report.append("the backend's faults of lane 1's review (%s, %s): %d runs, %d checks pass, %d wrong; the most memory "
                  "at once %.0f MB, %d runs with less of it refused some and gave the same picture" % (
                      WATCH_TEST, WATCH_FILE, len(got), checks, len(wrong), max(r["most"] for r in got.values()), refused))
    for line in wrong[:40]:
        report.append("  FAIL watch: %s" % line)
    return 1 if wrong else 0


def run_shapes_test(objs, log, report):
    """round 373: SHAPES_TEST on Vulkan with the shapes kept from run to run (graphics_shapes.c): once with no list
    yet, then twice at once on the list that run left, one waiting for the whole list before its first draw and one
    drawing while it is made. Every run's checks pass and its drawn frames are the first's; the first run's draws
    make every pipeline, one more than the others' draws need, which comes first, so that no shape has the same
    number in the others; the waiting run's draws make none and take all but that one; the other's take, or make,
    each"""
    exe = build_test(SHAPES_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % SHAPES_TEST)
        return 1
    lists = dict((tag, OUT / ("shapes-%s.bin" % tag)) for tag in ("first", "waits", "draws"))
    for path in lists.values():
        if path.exists():
            path.unlink()
    clean = test_settings.fresh()
    clean.update(HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_RASTER_THREADS="4",
                 HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE),
                 # (round 377: the whole list made, none of it given back: more shapes than the software device keeps)
                 HALO2_PORT_VULKAN_PIPELINES="0",
                 # (round 378: nor the game's own passes, one of which has a shape of this test's)
                 HALO2_PORT_OWN_SHAPES="0")

    def kept(tag):
        env = dict(clean, **{"first": {"PIXEL_TEST_SHAPE_FIRST": "1"}, "waits": {"HALO2_PORT_SHAPES_WAIT": "1"},
                             "draws": {}}[tag])
        result = run_built(exe, log, env, "vulkan-shapes-" + tag, lists[tag])
        lines = result["output"].splitlines()
        counts = next(([int(n) for n in line.split()[1:]] for line in lines if line.startswith("shapes ")), [0] * 5)
        checks = [state for checks in result["calls"].values() for state, _ in checks]
        fine = result["status"] == 0 and result["done"] and checks and all(state == "PASS" for state in checks)
        return {"counts": counts, "fine": fine, "drawn": [line for line in lines if line.startswith("drawn ")],
                "vulkan": any(line.startswith("backend vulkan") for line in lines), "checks": len(checks)}

    runs = {"first": kept("first")}
    if not runs["first"]["vulkan"]:
        report.append("the shapes kept from run to run (%s): NOT RUN: no Vulkan here" % SHAPES_TEST)
        return 0
    if not lists["first"].exists():
        report.append("the shapes kept from run to run (%s): the first run left no list" % SHAPES_TEST)
        return 1
    for tag in ("waits", "draws"):
        shutil.copy(lists["first"], lists[tag])
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        runs.update(zip(("waits", "draws"), pool.map(kept, ("waits", "draws"))))
    first, waits, draws = (runs[tag]["counts"] for tag in ("first", "waits", "draws"))
    good = all(r["fine"] and r["drawn"] and r["drawn"] == runs["first"]["drawn"] for r in runs.values()) and \
        first[:4] == [0, 0, 0, 0] and first[4] >= SHAPES_AT_LEAST and waits == [first[4]] * 2 + [first[4] - 1, 0, 0] and \
        draws[0] == first[4] and draws[2] + draws[4] == first[4] - 1
    report.append("the shapes kept from run to run (%s, vulkan): %s: the first run made %d at its draws; on its list, "
                  "waited for: %d made ahead, %d taken, %d made at a draw; drawing at once: %d taken (%d waited for), %d "
                  "made at a draw; every run's %d checks and %d drawn frames %s" % (
                      SHAPES_TEST, "passes" if good else "FAILS", first[4], waits[1], waits[2], waits[4], draws[2],
                      draws[3], draws[4], runs["first"]["checks"], len(runs["first"]["drawn"]),
                      "the same" if all(r["fine"] and r["drawn"] == runs["first"]["drawn"] for r in runs.values())
                      else "NOT the same or not all passing"))
    for path in lists.values():
        if path.exists():
            path.unlink()
    return 0 if good else 1


def run_levels_test(objs, log, report):
    """round 377: levels_test.cpp in each of LEVELS_RUNS, at the same time: levels one after another with materials of
    their own. Returns 0 when every run draws the same pictures; when the shapes made ahead are all a level's draws
    want; when the pipelines not used for long go, and the program's memory then stays level from the third level on;
    and when a level's tables can be damaged anywhere without harm"""
    exe = build_test(LEVELS_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % LEVELS_TEST)
        return 1

    def one(job):
        tag, words, settings = job
        env = test_settings.fresh()
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0")
        env.setdefault("LP_NUM_THREADS", "2")
        if settings is not None:
            env.update(HALO2_PORT_VULKAN_OPEN_SHAPES="0")        # (as on a card: round 380)
            env.update(settings, HALO2_PORT_GRAPHICS="vulkan",
                       HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE))
        try:
            p = subprocess.run([str(exe)] + [str(w) for w in words], cwd=ROOT, capture_output=True, text=True,
                               errors="replace", timeout=300, env=env)
            output, status = p.stdout, p.returncode
        except subprocess.TimeoutExpired:
            output, status = "", "timeout"
        (OUT / ("levels-%s.out" % tag)).write_text(output)
        lines = output.splitlines()

        def numbers(word):
            return [[int(n) for n in line.split()[2:]] for line in lines if line.startswith(word + " ")]
        return {"status": status, "lines": lines, "level": numbers("level"), "kept": numbers("kept"),
                "memory": [n[0] for n in numbers("memory")], "hash": [line for line in lines if line.startswith("hash ")]}
    # (round 378: a second start: the first level's shapes come from the list of a run with it alone, are given back
    # while the others are there, and are wanted once more at the end)
    kept, other_kind, got = OUT / "levels.shapes", OUT / "levels-settled.shapes", {}
    kept.unlink(missing_ok=True)

    def second():
        first = one(("listing", ["levels", 1], {"HALO2_PORT_SHAPES": str(kept), "HALO2_PORT_OWN_SHAPES": "0"}))
        # (round 380: and read by a start that makes the open shapes alone: none of the list's is one of its draws')
        if kept.exists():
            shutil.copy(kept, other_kind)
        got["settled"] = one(("settled", ["levels", 1], {"HALO2_PORT_SHAPES": str(other_kind), "HALO2_PORT_OWN_SHAPES": "0",
                                                         "HALO2_PORT_VULKAN_OPEN_SHAPES": "1", "HALO2_PORT_SHAPES_WAIT": "1"}))
        return first, one(("listed", ["levels", LEVELS], {"HALO2_PORT_SHAPES": str(kept), "HALO2_PORT_OWN_SHAPES": "0",
                                                         "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}))

    # (and one whose list has only one of the two forms its materials are drawn in)
    half = OUT / "levels-half.shapes"
    half.unlink(missing_ok=True)

    def other():
        first = one(("half", ["levels", 1, "whole"], {"HALO2_PORT_SHAPES": str(half), "HALO2_PORT_OWN_SHAPES": "0"}))
        return first, one(("halved", ["levels", 3], {"HALO2_PORT_SHAPES": str(half), "HALO2_PORT_OWN_SHAPES": "0",
                                                    "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}))

    # (round 379: and one whose list is longer than the room, with the level it begins with at the list's end)
    whole = OUT / "levels-whole.shapes"
    whole.unlink(missing_ok=True)

    def third():
        first = one(("filling", ["levels", 3], {"HALO2_PORT_SHAPES": str(whole), "HALO2_PORT_OWN_SHAPES": "0"}))
        return first, one(("behind", ["levels", 1, "small", 2], {
            "HALO2_PORT_SHAPES": str(whole), "HALO2_PORT_OWN_SHAPES": "0", "HALO2_PORT_SHAPES_WAIT": "1",
            "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}))

    # (a level half of which the list knows, with places for no more shapes than that half: twice each if its open ones
    # came before what the list does not know)
    known = OUT / "levels-known.shapes"
    known.unlink(missing_ok=True)

    def fourth():
        few = {"HALO2_PORT_SHAPES": str(known), "HALO2_PORT_OWN_SHAPES": "0", "HALO2_PORT_LEVEL_SHAPES_MOST": str(LEVELS_PLACES)}
        one(("knowing", ["part", LEVELS_PLACES // 2], few))
        got["known"], got["unknown"] = one(("known", ["part"], few)), one(("unknown", ["part"], dict(few, HALO2_PORT_SHAPES="0")))
        # (and what the list knows of a level is made past the most of its shapes: the run before drew all of it, and no
        # more than those few of the list are made at the start)
        return one(("filed", ["part"], dict(few, HALO2_PORT_LEVEL_SHAPES_MOST=str(LEVELS_FEW),
                                            HALO2_PORT_VULKAN_PIPELINES="%d,600" % LEVELS_FEW)))
    with concurrent.futures.ThreadPoolExecutor(len(LEVELS_RUNS) + 4) as pool:
        listed, halved, behind, parts = (pool.submit(f) for f in (second, other, third, fourth))
        got.update(zip([job[0] for job in LEVELS_RUNS], pool.map(one, LEVELS_RUNS)))
        got["listing"], got["listed"] = listed.result()
        got["half"], got["halved"] = halved.result()
        got["filling"], got["behind"] = behind.result()
        got["filed"] = parts.result()
    known.unlink(missing_ok=True)
    whole.unlink(missing_ok=True)
    kept.unlink(missing_ok=True)
    other_kind.unlink(missing_ok=True)
    half.unlink(missing_ok=True)
    wrong = []

    def check(good, what):
        if not good:
            wrong.append(what)
    for name, result in got.items():
        check(result["status"] == 0, "%s: ended with %s" % (name, result["status"]))
        wrong.extend("%s: %s" % (name, line) for line in result["lines"] if line.startswith("FAIL "))
    want = got["headless"]["hash"]
    check(len(want) == LEVELS + 1 and len(set(line.split()[2] for line in want)) == LEVELS, "the levels' pictures differ")
    if not any(line.startswith("backend vulkan") for line in got["ahead"]["lines"]):
        report.append("levels one after another (%s): the walk through a level's materials %s; the rest NOT RUN: no Vulkan "
                      "here" % (LEVELS_TEST, "FAILS" if wrong else "passes"))
        return 1 if wrong else 0
    for name in ("ahead", "short", "off", "young", "listed", "halved", "filling", "open", "settled"):
        have = got[name]["hash"]
        check(have and have[:-1] == want[:len(have) - 1], "%s: not the headless device's pictures" % name)
    # columns of "level": levels, passes told of, there already, put on the list, made, made in time, taken, made at a
    # draw, milliseconds waited, drawn with an open one at first, of them at the end, and after the first frames; of
    # "kept": given back drawn, given back undrawn, made again, there drawn, there ahead
    ahead, short, off, young = (got[name] for name in ("ahead", "short", "off", "young"))
    check(len(ahead["level"]) == LEVELS + 1 and all(
        l[1] == l[3] == l[4] == l[5] == LEVELS_SHAPES and l[6] == LEVELS_DRAWN and l[7] == 0 and l[9] >= LEVELS_OWN and
        l[10] == 0 for l in ahead["level"][:-1]),
          "ahead: a level's shapes not all made before its first frame, or not all its draws found one: %s" % ahead["level"])
    # (the first level come again: beside those, every shape its draws came to when it was there, each made before its draw)
    check([l[1:8] + l[9:11] for l in ahead["level"][-1:]] == [[LEVELS_SHAPES, 0] + [LEVELS_SHAPES + LEVELS_OWN] * 3 + [LEVELS_OWN, 0, 0, 0]],
          "ahead: a level come again without what it drew before: %s" % ahead["level"][-1:])
    check(ahead["kept"] and all(k[3] + k[4] <= LEVELS_ROOM + LEVELS_OWN for k in ahead["kept"]) and
          sum(ahead["kept"][-1][:2]) >= (LEVELS - 2) * (LEVELS_SHAPES + LEVELS_OWN) and ahead["kept"][-1][2] > 0,
          "ahead: the pipelines past the room of %d not given back, or none made again: %s" % (LEVELS_ROOM, ahead["kept"][-1:]))
    # (one pipeline for a material, whatever its bitmaps' states, and no second start of a draw with another)
    check(len(got["open"]["level"]) == LEVELS + 1 and all(
        l[1] == l[3] == l[4] == LEVELS_SHAPES and l[6] == LEVELS_DRAWN and l[7] == l[9] == l[10] == 0 for l in got["open"]["level"]),
          "open: more than one pipeline for a material, or one made at a draw: %s" % got["open"]["level"])
    settled = [line.split()[1:] for line in got["settled"]["lines"] if line.startswith("list ")]
    check(settled == [[str(LEVELS_OWN), "0"]], "settled: of a list of settled shapes (on it, made at the start) some were made "
          "though the open ones are alone: %s" % settled)
    # (not the last, which has twice the pipelines)
    grown = max(ahead["memory"][LEVELS_SETTLED:-1], default=9999) - (ahead["memory"] + [0] * 3)[LEVELS_SETTLED - 1]
    grown_off = off["memory"][LEVELS - 1] - off["memory"][LEVELS_SETTLED - 1] if len(off["memory"]) > LEVELS else 0
    check(grown <= LEVELS_GROWN, "ahead: %d MB more after the last levels than after level %d" % (grown, LEVELS_SETTLED))
    check(grown_off > 2 * LEVELS_GROWN, "off: only %d MB more, so the memory says nothing" % grown_off)
    check(len(got["listed"]["level"]) == LEVELS + 1 and all(l[7] == l[10] == 0 for l in got["listed"]["level"]),
          "listed: a shape of the list made at a draw: %s" % got["listed"]["level"])
    # (what the list knows of a level is made for it once more, so no draw needs an open one)
    check(len(got["listed"]["level"]) == LEVELS + 1 and got["listed"]["level"][-1][9] == 0,
          "listed: the level the list knows drawn with other shapes: %s" % got["listed"]["level"][-1:])
    # (and a form the list does not have finds the pass's open shape made)
    check(len(got["halved"]["level"]) == 4 and all(l[7] == l[10] == 0 for l in got["halved"]["level"]) and
          got["halved"]["level"][0][9] > 0,
          "halved: a form of a known pass that the list does not have made at a draw: %s" % got["halved"]["level"])
    # columns of "list": the shapes on the file's list, and those made at the start: the room's. The level drawn then has
    # all its shapes behind those: made when it comes, none at a draw and none stood in for
    behind = got["behind"]
    long_list = [[int(n) for n in line.split()[1:]] for line in behind["lines"] if line.startswith("list ")]
    check(long_list == [[3 * LEVELS_OWN, LEVELS_ROOM]], "behind: the list, or what the start made of it: %s" % long_list)
    check(len(behind["level"]) == 2 and all(l[7] == l[9] == l[10] == 0 for l in behind["level"]),
          "behind: shapes past the room on the list not made when their level came: %s" % behind["level"])
    check([line.split()[2:] for line in behind["hash"]] == [want[2].split()[2:]] * 2, "behind: not the headless device's pictures")
    check(short["level"] and any(l[5] < l[1] for l in short["level"]), "short: the time given was enough for every level")
    check(short["level"] and all(l[10] == 0 for l in short["level"]), "short: a draw's own pipeline never came")
    check(off["level"] and all(l[0] == l[4] == l[9] == 0 for l in off["level"]) and off["kept"][-1][:2] == [0, 0],
          "off: something made ahead or given back")
    check(young["kept"] and young["kept"][-1][:2] == [0, 0], "young: a pipeline given back before its time: %s" % young["kept"][-1:])
    # columns of "part": the shapes on the level's list, those it has no places for, pipelines made at the first frame's draws
    parts = [[[int(n) for n in line.split()[1:]] for line in got[name]["lines"] if line.startswith("part ")]
             for name in ("known", "unknown")]
    check(all(parts) and all(p[0][0] == LEVELS_PLACES for p in parts) and parts[0][0][2] <= parts[1][0][2],
          "known: more made at the draws of a level that the list half knows than with no list: %s, %s" % tuple(parts))
    # columns of "kept": the pipelines there once the room's rule had its say, made at the draws of what was drawn before
    for name in ("kept", "stayed"):
        again = [[int(n) for n in line.split()[1:]] for line in got[name]["lines"] if line.startswith("kept ")]
        check(again and again[0][0] <= LEVELS_KEPT and again[0][1] == 0,
              "%s: what the level drew before went for the room's sake, and shapes never drawn stayed: %s" % (name, again))
    filed = [[int(n) for n in line.split()[1:]] for line in got["filed"]["lines"] if line.startswith("part ")]
    check(filed and filed[0][0] > LEVELS_FEW and filed[0][2] == 0,
          "filed: what the list knows of a level made at its draws, past the most of its shapes: %s" % filed)
    # columns of "quiet": pipelines there before the presents alone, after them, given back in them, a state sent last
    # that names one of those
    quiet = [[int(n) for n in line.split()[1:]] for line in got["quiet"]["lines"] if line.startswith("quiet ")]
    check(len(quiet) == 2 and all(q[0] > 20 and q[1] <= 1 and q[3] == 0 for q in quiet),
          "quiet: the pipelines did not go, or the state sent last names one that did: %s" % quiet)
    # (what leaves a trail is no material, and is found among the level's tags all the same)
    trails = [line for line in got["trails"]["lines"] if line.startswith("trails ")]
    check(trails and trails[0].startswith("trails 0 made at a draw, ") and " 0 drawn" not in trails[0],
          "trails: a trail's shape not made before its draw: %s" % trails)
    check(len(got["trails"]["hash"]) == 2 and got["trails"]["hash"] == got["trails-headless"]["hash"],
          "trails: not the headless device's pictures: %s, %s" % (got["trails"]["hash"], got["trails-headless"]["hash"]))
    # columns of "few": made ahead for the level, of them there after presents alone with room for 20, and those though a
    # likelier one went
    few = [line.split()[1:] for line in got["few"]["lines"] if line.startswith("few ")]
    check(few == [[str(LEVELS_SHAPES), "20", "0"]], "few: not the least likely shapes given back: %s" % few)
    report.append("levels one after another (%s): %d runs, %d wrong; %d levels, each with %d shapes made before its first "
                  "frame; %d of them drawn, for %d shapes of the draws, none made at a draw; %d MB more from level %d to the "
                  "last with %d pipelines kept, %d MB with every one kept" % (
                      LEVELS_TEST, len(got), len(wrong), LEVELS, LEVELS_SHAPES, LEVELS_DRAWN, LEVELS_OWN, grown,
                      LEVELS_SETTLED, LEVELS_ROOM, grown_off))
    for line in wrong[:20]:
        report.append("  FAIL levels: %s" % line)
    return 1 if wrong else 0


def run_own_test(objs, log, report):
    """round 378: own_test.cpp in each of OWN_RUNS, at the same time, and two more with the list "seed" left. Returns 0
    when each of the game's own passes draws the software path's picture, with a pipeline made ahead and none made at its
    draw, also when a level comes after every pipeline was given back; and when a run that is told to make none makes them
    at the draws, so that the counts say something"""
    exe = build_test(OWN_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % OWN_TEST)
        return 1

    def one(job):
        tag, rank, settings = job[:3]
        env = test_settings.fresh()
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0")
        env.setdefault("LP_NUM_THREADS", "2")
        shapes = OUT / ("own-%s.shapes" % tag)
        if settings is not None:
            shapes.unlink(missing_ok=True)
            if len(job) > 3:
                shutil.copy(OUT / ("own-%s.shapes" % job[3]), shapes)
            env.update({"HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_SHAPES": str(shapes), "HALO2_PORT_SHAPES_WAIT": "1",
                        "HALO2_PORT_VULKAN_DEVICE": os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)}, **settings)
        try:
            p = subprocess.run([str(exe)] + str(rank).split(), cwd=ROOT, capture_output=True, text=True, errors="replace",
                               timeout=300, env=env)
            output, status = p.stdout, p.returncode
        except subprocess.TimeoutExpired:
            output, status = "", "timeout"
        (OUT / ("own-%s.out" % tag)).write_text(output)
        lines = output.splitlines()
        own = [[int(n) for n in line.split()[1:]] for line in lines if line.startswith("own ")]
        return {"status": status, "lines": lines, "own": own[0] if own else [0] * 5,
                "pictures": [line.split()[2] for line in lines if line.startswith("pass ")]}
    # (a list of other shapes, more than some runs below have room for: three levels of levels_test.cpp)
    filler, full = build_test(LEVELS_TEST, objs, log), OUT / "own-full.shapes"
    full.unlink(missing_ok=True)

    def fill():
        env = test_settings.fresh()
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_SHAPES=str(full),
                   HALO2_PORT_OWN_SHAPES="0", HALO2_PORT_VULKAN_OPEN_SHAPES="0", LP_NUM_THREADS="2",
                   HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE))
        subprocess.run([str(filler), "levels", "3"], cwd=ROOT, capture_output=True, timeout=300, env=env)
    with concurrent.futures.ThreadPoolExecutor(len(OWN_RUNS) + 1) as pool:
        filled = pool.submit(fill) if filler else None
        got = dict(zip([job[0] for job in OWN_RUNS], pool.map(one, OWN_RUNS)))
    if filled:
        filled.result()
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        jobs = [("later", 1, {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": str(3 * OWN_PASSES)}, "seed"),
                ("late", 1, {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES, "HALO2_PORT_OWN_SHAPES": "2"}, "seed")]
        if full.exists():
            jobs += [("behind", 1, {"HALO2_PORT_VULKAN_PIPELINES": "%d,600" % OWN_ROOM, "HALO2_PORT_OWN_SHAPES": "2",
                                    "HALO2_PORT_VULKAN_OPEN_SHAPES": "0"}, "full"),
                     ("turn", "1 turn", {"HALO2_PORT_VULKAN_PIPELINES": "0", "HALO2_PORT_OWN_SHAPES": "2",
                                         "HALO2_PORT_VULKAN_OPEN_SHAPES": "0",
                                         "HALO2_PORT_SHAPES_WAIT": "0"}, "full")]
        got.update(zip([job[0] for job in jobs], pool.map(one, jobs)))
    for tag in ("first", "every", "seed", "off", "alone", "check", "later", "late", "behind", "turn", "full"):
        (OUT / ("own-%s.shapes" % tag)).unlink(missing_ok=True)
    wrong = []

    def check(good, what):
        if not good:
            wrong.append(what)
    for name, result in got.items():
        check(result["status"] == 0, "%s: ended with %s" % (name, result["status"]))
        wrong.extend("%s: %s" % (name, line) for line in result["lines"] if line.startswith("FAIL "))
    want = got["headless"]["pictures"]
    check(len(want) == OWN_PASSES and len(set(want)) == OWN_PASSES, "headless: %d pictures, %d different, not %d" % (
        len(want), len(set(want)), OWN_PASSES))
    if not any(line.startswith("backend vulkan") for line in got["every"]["lines"]):
        report.append("the game's own passes (%s): the table %s; the rest NOT RUN: no Vulkan here" % (
            OWN_TEST, "FAILS" if wrong else "passes"))
        return 1 if wrong else 0
    for name, result in got.items():
        check(result["pictures"] == want[:len(result["pictures"])], "%s: not the headless device's pictures" % name)
    # columns of "own": passes, their shapes put on the list, made, taken by a draw, pipelines made at a draw
    check(got["first"]["own"] == [OWN_USUAL] * 4 + [0], "first: a usual pass's shape not made ahead: %s" % got["first"]["own"])
    check(got["every"]["own"] == [OWN_PASSES] * 4 + [0], "every: a pass's shape not made ahead: %s" % got["every"]["own"])
    # and of "again", drawn once more after a level has come: the passes a level has, pipelines given back before the first
    # draws and after them, pipelines made at the second draws: those of the menus' passes alone, and at the third: none.
    # "late" has them from the list "seed" left, which fills its room: those go before the first draws
    for name, passes in (("first", OWN_USUAL), ("every", OWN_PASSES), ("late", OWN_PASSES)):
        again = ([[int(n) for n in line.split()[1:]] for line in got[name]["lines"] if line.startswith("again ")] or [[0] * 5])[0]
        check((again[1] == 0) == (name != "late") and again[2] >= passes and 0 < again[0] and
              0 < again[3] <= passes - again[0] and again[4] == 0,
              "%s: the game's own given back before a draw, kept after it, or not made again for a level: %s" % (name, again))
    # ("still": what was there when a level came stays for the next seconds, but for the menus' passes)
    for name, passes in (("first", OWN_USUAL), ("every", OWN_PASSES)):
        levels = [int(line.split()[1]) for line in got[name]["lines"] if line.startswith("again ")]
        still = [int(line.split()[1]) for line in got[name]["lines"] if line.startswith("still ")]
        check(len(still) == 1 and levels and still[0] <= passes - levels[0],
              "%s: pipelines that were there when a level came went before its draws: %s" % (name, still))
    # (nothing given back: a level's arrival costs a draw nothing, also one whose own pipeline was just being made)
    for name in ("seed", "check", "later"):
        check(any(line.startswith("again ") and line.split()[4:] == ["0", "0"] for line in got[name]["lines"]),
              "%s: a pipeline made at a draw after a level came: %s" % (
                  name, [line for line in got[name]["lines"] if line.startswith("again ")]))
    check(got["check"]["own"][0] == OWN_PASSES and got["check"]["own"][4] == 0, "check: a pipeline made at a draw")
    check(got["off"]["own"] == [OWN_PASSES, 0, 0, 0, OWN_PASSES], "off: not every shape made at its draw: %s" % got["off"]["own"])
    check(got["alone"]["own"] == [OWN_PASSES] * 4 + [0], "alone: a pass's shape not made ahead as a level's are off: %s" %
          got["alone"]["own"])
    # (a file with more shapes than there is room for leaves the game's own their places, and their turn before its own)
    check("behind" in got and got["behind"]["own"] == [OWN_PASSES] * 4 + [0],
          "behind: a pass's shape not made ahead with a file that fills the room: %s" % got.get("behind", {}).get("own"))
    turn = [[int(n) for n in line.split()[1:]] for line in got["turn"]["lines"] if line.startswith("turn ")] if "turn" in got else []
    check(turn and turn[0][:3] == [OWN_PASSES, OWN_PASSES, OWN_FILED] and turn[0][3] < OWN_FILED // 2,
          "turn: the game's own passes made after the file's: %s" % turn)
    # (what the list has by its draw's own shape is not taken from the game's)
    check(got["later"]["own"][4] == 0 and got["later"]["own"][1] < OWN_PASSES, "later: a shape of the list made again: %s" %
          got["later"]["own"])
    report.append("the game's own passes (%s): %d runs, %d wrong; %d passes, each drawn as the software path draws it with a "
                  "pipeline made before its draw; %d of them made with the default on the processor" % (
                      OWN_TEST, len(got), len(wrong), OWN_PASSES, OWN_USUAL))
    for line in wrong[:20]:
        report.append("  FAIL own: %s" % line)
    return 1 if wrong else 0


def run_merge_test(objs, log, report):
    """merge_test.cpp in each of MERGE_MODES; returns 0 when its checks pass (and with the backend's check every
    presented frame was compared and none differed)"""
    status = 0
    exe = build_test(MERGE_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % MERGE_TEST)
        return 1
    clean = test_settings.fresh()
    clean.update(HALO2_PORT_RASTER_THREADS="4", HALO2_PORT_GRAPHICS="vulkan",
                 HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE), **ROOM_256)
    checked = dict(clean, HALO2_PORT_GRAPHICS_CHECK="1")
    envs = {"vulkan": clean, "vulkan-check": checked,
            "vulkan-check-floats": dict(checked, HALO2_PORT_VULKAN_TEXTURE_FOURS="0")}
    with concurrent.futures.ThreadPoolExecutor(len(MERGE_MODES)) as pool:
        results = list(pool.map(lambda mode: run_built(exe, log, envs[mode], mode),
                                MERGE_MODES))
    for mode, result in zip(MERGE_MODES, results):
        lines = result["output"].splitlines()
        # (a run stopped at the time limit has said nothing, not that there is no Vulkan)
        if result["status"] == "timeout":
            report.append("like draws made as one (%s, %s): FAIL: stopped at the time limit" % (MERGE_TEST, mode))
            status = 1
            continue
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if not backend.startswith("vulkan"):
            report.append("like draws made as one (%s, %s): NOT RUN: no Vulkan here" % (MERGE_TEST, mode))
            continue
        checks = result["calls"].get("merge", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        counts = [re.match(r"^merge \d: (\d+) draws in (\d+) commands", line) for line in lines]
        counts = [(int(m.group(1)), int(m.group(2))) for m in counts if m]
        compared = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines
                         if line.startswith("frames checked ")), [0, 0])
        held = compared[1] == 0 and (compared[0] >= 6 if mode != "vulkan" else True)
        fine = good == len(checks) == MERGE_CHECKS and held and result["status"] == 0 and result["done"]
        report.append("like draws made as one (%s, %s): %d draws in %d commands; %d checks pass, %d fail%s" % (
            MERGE_TEST, mode, sum(c[0] for c in counts), sum(c[1] for c in counts), good, len(checks) - good,
            "; frames compared %d, different %d" % tuple(compared) if mode != "vulkan" else ""))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL merge: %s" % what)
        if not fine:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (MERGE_TEST, result["status"]))
            elif len(checks) != MERGE_CHECKS:
                report.append("%s: %d checks, not the %d it has" % (MERGE_TEST, len(checks), MERGE_CHECKS))
    return status


def run_faults_test(objs, log, report):
    """faults_test.cpp, a run for each of FAULTS_PARTS; returns 0 when every check of every part passes"""
    exe = build_test(FAULTS_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % FAULTS_TEST)
        return 1

    def one(job):
        mode, part = job
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "8"
        if mode == "vulkan":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
            env.setdefault("LP_NUM_THREADS", "4")
        try:
            p = subprocess.run([str(exe), part], cwd=ROOT, capture_output=True, text=True, errors="replace",
                               timeout=120, env=env)
            output, status = p.stdout + "".join("stderr: " + line + "\n" for line in p.stderr.splitlines()), p.returncode
        except subprocess.TimeoutExpired as e:
            output = e.stdout.decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
            status = "timeout"
        (OUT / ("%s-%s-%s.out" % (exe.name, mode, part))).write_text(output)
        return output, status

    jobs = [(mode, part) for mode in FAULTS_PARTS for part in FAULTS_PARTS[mode]]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(jobs, pool.map(one, jobs)))
    failed = 0
    for mode in FAULTS_PARTS:
        lines, counts, bad = [], [0, 0], []
        backends = [next((line[len("backend "):] for line in got[mode, part][0].splitlines()
                          if line.startswith("backend ")), "none") for part in FAULTS_PARTS[mode]]
        if mode == "vulkan" and not any(b.startswith("vulkan") for b in backends):
            report.append("the software drawing's eleven faults (%s, vulkan): NOT RUN: no Vulkan here" % FAULTS_TEST)
            continue
        for part in FAULTS_PARTS[mode]:
            output, status = got[mode, part]
            checks = re.findall(r"^(PASS|FAIL) (.*)$", output, re.M)
            good = sum(1 for state, _ in checks if state == "PASS")
            counts[0] += good
            counts[1] += len(checks) - good
            lines += ["  FAIL %s" % what for state, what in checks if state != "PASS"]
            if status != 0 or "\ndone 0" not in output or not checks or good != len(checks):
                bad.append(part)
                if status == "timeout" or "\ndone " not in output:
                    lines.append("  %s: stopped early or failed (exit %s)" % (part, status))
        report.append("the software drawing's eleven faults (%s, %s): %d parts, %d checks pass, %d fail%s" % (
            FAULTS_TEST, mode, len(FAULTS_PARTS[mode]), counts[0], counts[1],
            "; parts failing: " + ", ".join(bad) if bad else ""))
        report += lines
        failed += len(bad)
    return 1 if failed else 0


# what the game sets and the device passes over (passed_test.cpp,
# graphics_passed.c): the scene with the count on, on the headless device
# and on the backend, each with the list in a file and on the standard
# error, and with the count off (unset, and "0"); the two must draw the same
# pixels. Then the program ended without its exit-time functions, as a run
# the port stops is: the list is in its file when it is written as the run
# goes, and (the control) not there when it is written at the end alone. And
# the rules the count goes by, held against the other files: a state a rule
# calls read is read from the tables by its name there, one it calls not
# read is not
PASSED_TEST = "passed_test.cpp"
PASSED_FILE = "graphics_passed.c"
PASSED_SETTING = "HALO2_PORT_PASSED_OVER"
PASSED_MODES = ("headless", "vulkan")
PASSED_NOT_READ = ("HOW_FIXED", "HOW_OWN", "HOW_UNUSED", "HOW_NEVER")
PASSED_ROWS = (("render state", "D3DRS_FILLMODE", "not read", "0x1b01: 2 sets, 5 draws"),
               ("render state", "D3DRS_SRCBLEND", "read, but not with this value", "0x309: 2 sets, 2 draws"),
               ("render state", "a state the game's source does not name", "not read", "0x7: 1 sets, 1 draws"),
               ("stage state 0", "D3DTSS_COLORKEYOP", "not read", "0x1: 2 sets, 3 draws"),
               ("stage state 0", "D3DTSS_ADDRESSU", "read, but not with this value", "0x7: 1 sets, 1 draws"),
               ("render state", "D3DRS_DEPTHCLIPCONTROL", "read before the game set it", "draws 2"))


def passed_rules():
    """graphics_passed.c's rules against the other files: (rules, the names that differ)"""
    text = (GRAPHICS / PASSED_FILE).read_text()
    others = "\n".join(path.read_text() for path in sorted(GRAPHICS.glob("graphics*.[ch]")) if path.name != PASSED_FILE)
    rules, differ = 0, []
    for table, read in (("render", r"D3D__RenderState\[%s\]"), ("stage", r"D3D__TextureState\[[^\]]*\]\[%s\]")):
        body = re.search(r"port_passed_%s_rules\[\] = \{(.*?)\n\};" % table, text, re.S)
        for name, how in re.findall(r"\{ (D3D[A-Z0-9_]+), (HOW_[A-Z]+),", body.group(1) if body else ""):
            if how == "HOW_PROGRAM":
                continue        # a word of the pixel program: the state's setter moves it there by its number
            rules += 1
            if bool(re.search(read % name, others)) != (how not in PASSED_NOT_READ):
                differ.append(name)
    return rules, differ


def run_passed_test(objs, log, report):
    """passed_test.cpp with the count on and off, and the rules' screen; returns 0 when all of it holds"""
    rules, differ = passed_rules()
    report.append("what the device passes over, its rules against the files that read the states (%s): %d rules, "
                  "differing: %s" % (PASSED_FILE, rules, ", ".join(differ) or "none"))
    failed = 1 if differ or rules < 40 else 0
    exe = build_test(PASSED_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % PASSED_TEST)
        return 1
    for mode in PASSED_MODES:
        runs = {}
        for name, word, setting, every in (("file", "on", str(OUT / ("passed-%s.txt" % mode)), None),
                                           ("error", "on", "1", None), ("unset", "off", None, None),
                                           ("zero", "off", "0", None),
                                           ("going", "stop", str(OUT / ("passed-%s-going.txt" % mode)), "1"),
                                           ("end", "stop", str(OUT / ("passed-%s-end.txt" % mode)), "0")):
            env = test_settings.fresh()
            if mode == "vulkan":
                env["HALO2_PORT_GRAPHICS"] = "vulkan"
                env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
                env.setdefault("LP_NUM_THREADS", "4")
            if setting is not None:
                env[PASSED_SETTING] = setting
            if every is not None:
                env[PASSED_SETTING + "_EVERY"] = every
            if setting not in (None, "0", "1"):
                for old in (pathlib.Path(setting), pathlib.Path(setting + ".part")):
                    old.unlink(missing_ok=True)
            try:
                p = subprocess.run([str(exe), word], cwd=ROOT, capture_output=True, text=True, errors="replace",
                                   timeout=120, env=env)
                runs[name] = (p.stdout, p.stderr, p.returncode)
            except subprocess.TimeoutExpired:
                runs[name] = ("", "", "timeout")
            (OUT / ("%s-%s-%s.out" % (exe.name, mode, name))).write_text(
                runs[name][0] + "".join("stderr: " + line + "\n" for line in runs[name][1].splitlines()))
        if mode == "vulkan" and not any("\nbackend vulkan" in "\n" + out for out, _, _ in runs.values()):
            report.append("what the device passes over (%s, vulkan): NOT RUN: no Vulkan here" % PASSED_TEST)
            continue
        lines, good, bad = [], 0, 0
        for name, (out, err, status) in runs.items():
            checks = re.findall(r"^(PASS|FAIL) (.*)$", out, re.M)
            good += sum(1 for state, _ in checks if state == "PASS")
            bad += sum(1 for state, _ in checks if state != "PASS")
            lines += ["  FAIL (%s) %s" % (name, what) for state, what in checks if state != "PASS"]
            if status != 0 or "\ndone 0" not in out or not checks:
                lines.append("  %s: stopped early or failed (exit %s)" % (name, status))
        # the list: whole in the file and on the standard error, each line marked, the scene's rows in it; none
        # with the count off
        listed = OUT / ("passed-%s.txt" % mode)
        in_file = listed.read_text().splitlines() if listed.exists() else []
        on_error = [line for line in runs["error"][1].splitlines() if line.startswith("passed over\t")]
        # a stopped program: the list written as it went is whole and has the scene's rows (every state was set
        # before the last draw); written at the end alone there is none, which is what the writes as it goes are for
        going, at_end = OUT / ("passed-%s-going.txt" % mode), OUT / ("passed-%s-end.txt" % mode)
        stopped = going.read_text().splitlines() if going.exists() else []
        if at_end.exists():
            lines.append("  control: a program stopped with the list written at its end alone left one all the same")
        if pathlib.Path(str(going) + ".part").exists():
            lines.append("  a stopped program left the half-written list beside its file")
        for where, got in (("the file", in_file), ("the standard error", on_error), ("a stopped program's file", stopped)):
            if (len(got) < 10 or not got[0].startswith("passed over\tthe list") or got[-1] != "passed over\tend of the list"
                    or any(not line.startswith("passed over\t") for line in got)):
                lines.append("  the list in %s is not whole (%d lines)" % (where, len(got)))
            for table, state, kind, counted in PASSED_ROWS:
                if not any(line.split("\t")[1:2] == [table] and state in line and kind in line and counted in line
                           for line in got):
                    lines.append("  the list in %s has no row: %s, %s, %s, %s" % (where, table, state, kind, counted))
        if in_file != on_error:
            lines.append("  the list in the file and on the standard error differ")
        for name in ("unset", "zero"):
            if "passed over\t" in runs[name][0] + runs[name][1]:
                lines.append("  %s: a list was written with the count off" % name)
        pixels = {name: re.findall(r"^note pixel (.*)$", out, re.M) for name, (out, _, _) in runs.items()}
        if not pixels["file"] or any(pixels[name] != pixels["file"] for name in pixels):
            lines.append("  the scene's pixels differ between the runs: %s" % pixels)
        report.append("what the device passes over (%s, %s): %d runs, %d checks pass, %d fail; the list's file and "
                      "its rows, the same pixels counted or not, the list of a stopped program: %s" % (
                          PASSED_TEST, mode, len(runs), good, bad, "FAIL" if lines else "fine"))
        report += lines
        if lines or bad:
            failed = 1
    return failed


def run_frames_test(objs, log, report):
    """frames_test.cpp in its ten runs (FRAMES_TEST above); returns 0 when its checks pass and each file left is
    the frame it should be"""
    status = 0
    if not write_game_program():
        return 1  # (run_frame_tests has said so)
    clean = test_settings.fresh()
    clean["HALO2_PORT_RASTER_THREADS"] = "4"
    title = "frames left out"
    exe = build_test(FRAMES_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % FRAMES_TEST)
        return 1
    runs = []
    for backend in ("headless", "vulkan", "vulkan-check"):
        for kind in {"headless": ("parts", "file", "number", "window"), "vulkan-check": ("parts",),
                     "vulkan": ("parts", "file", "behind", "number", "window")}[backend]:
            mode = "%s-%s" % (backend, kind)
            env = dict(clean)
            if backend != "headless":
                env["HALO2_PORT_GRAPHICS"] = "vulkan"
                env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
            if backend == "vulkan-check":
                env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
            frame_file = OUT / ("frames_test-%s.bmp" % mode)
            for leftover in (frame_file, pathlib.Path(str(frame_file) + ".txt")):
                if leftover.exists():
                    leftover.unlink()
            if kind != "parts":
                env["HALO2_PORT_DRAW_FRAMES"] = str(FRAMES_HEAVY if kind == "behind" else FRAMES_EVERY)
            if kind in ("file", "behind", "number"):
                env["HALO2_PORT_FRAME_FILE"] = str(frame_file)
                env["HALO2_PORT_FRAME_FILE_SECONDS"] = "0"
            if kind == "number":
                env["HALO2_PORT_FRAME_NUMBER"] = str(FRAMES_NUMBER)
            if kind == "window":
                runtime_dir = OUT / "window-runtime" / ("frames_test-" + mode)
                if runtime_dir.exists():
                    shutil.rmtree(runtime_dir)
                runtime_dir.mkdir(parents=True, mode=0o700)
                for name in WINDOW_CLEARED:
                    env.pop(name, None)
                env.update(HALO2_PORT_WINDOW="1", HALO2_PORT_WINDOW_DRIVER=WINDOW_DRIVER, SDL_VIDEODRIVER=WINDOW_DRIVER,
                           XDG_RUNTIME_DIR=str(runtime_dir), HALO2_PORT_GAMEPADS="0",
                           HALO2_PORT_WINDOW_FRAME_FILE=str(frame_file), HALO2_PORT_FRAME_NUMBER=str(FRAMES_WINDOW))
            runs.append((backend, kind, mode, frame_file, env))
    with concurrent.futures.ThreadPoolExecutor(FRAMES_AT_ONCE) as pool:
        results = list(pool.map(lambda r: run_built(exe, log, r[4], r[2]), runs))
    for (backend, kind, mode, frame_file, _), result in zip(runs, results):
        lines = result["output"].splitlines()
        name = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if backend != "headless" and not name.startswith("vulkan"):
            report.append("%s (%s, %s): NOT RUN: no Vulkan here" % (title, FRAMES_TEST, mode))
            continue
        if kind == "window" and any(line.startswith("stderr: port window") and "no window" in line for line in lines):
            report.append("%s (%s, %s): NOT RUN: no window here" % (title, FRAMES_TEST, mode))
            continue
        checks = result["calls"].get("frames", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        fine = good == len(checks) == (FRAMES_CHECKS if kind == "parts" else 1) and result["status"] == 0 and result["done"]
        if kind == "parts":
            said = "; ".join([next((line for line in lines if line.startswith("frames: ")), "no count")] +
                             [line for line in lines if line.startswith("visibility reads: ")])
            compared = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines
                             if line.startswith("frames checked ")), [0, 0])
            if backend == "vulkan-check":
                said += "; frames compared %d, different %d" % tuple(compared)
                fine = fine and compared[0] >= 30 and compared[1] == 0
        else:
            frames = dict((int(f[1]), (int(f[2]), int(f[3]), int(f[4], 16))) for f in (line.split() for line in lines
                          if re.match(r"^frame \d+ \d+ \d+ [0-9a-f]{8}$", line)))
            picture = picture_rows(frame_file)
            if kind in ("file", "behind"):
                held, number, how = frame_file_known(frame_file, picture, frames, {})
                held = held and number > 1 and number % (FRAMES_HEAVY if kind == "behind" else FRAMES_EVERY) == 1
            else:
                number, how = FRAMES_NUMBER if kind == "number" else FRAMES_WINDOW, ""
                held = picture is not None and number in frames and frames[number][:2] == picture[:2] and \
                    frames[number][2] == checksum(picture[2])
            fine = fine and held
            said = "%s frame %d, a drawn one, byte for byte" % (
                "the file left is" if kind != "window" else "the window got", number) if held else \
                how if how.startswith("FAILS") else "FAILS (frame %d, %s)" % (number, "no file" if picture is None
                                                                              else "%08x" % checksum(picture[2]))
        report.append("%s (%s, %s): %d checks pass, %d fail; %s" % (title, FRAMES_TEST, mode, good, len(checks) - good,
                                                                  said))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL frames: %s" % what)
        if not fine:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s (%s): stopped early or failed (exit %s)" % (FRAMES_TEST, mode, result["status"]))
            elif kind == "parts" and len(checks) != FRAMES_CHECKS:
                report.append("%s (%s): %d checks, not the %d it has" % (FRAMES_TEST, mode, len(checks), FRAMES_CHECKS))
        if frame_file.exists():
            frame_file.unlink()   # (its frame is compared; the game's pictures are not in it)
    return status


def run_behind_test(objs, log, report):
    """behind_test.cpp twice (BEHIND_TEST above); returns 0 when its checks pass and the file each run leaves is
    the frame it names, byte for byte"""
    status = 0
    if not write_game_program():
        return 1  # (run_frame_tests has said so)
    for mode in ("file", "window"):
        frame_file = OUT / ("behind_test-%s.bmp" % mode)
        for leftover in (frame_file, pathlib.Path(str(frame_file) + ".txt")):
            if leftover.exists():
                leftover.unlink()
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "1"
        if mode == "file":
            env["HALO2_PORT_FRAME_FILE"] = str(frame_file)
            env["HALO2_PORT_FRAME_FILE_SECONDS"] = "0"
        else:
            runtime_dir = OUT / "window-runtime" / "behind_test"
            if runtime_dir.exists():
                shutil.rmtree(runtime_dir)
            runtime_dir.mkdir(parents=True, mode=0o700)
            for name in WINDOW_CLEARED:
                env.pop(name, None)
            env.update(HALO2_PORT_WINDOW="1", HALO2_PORT_WINDOW_DRIVER=WINDOW_DRIVER, SDL_VIDEODRIVER=WINDOW_DRIVER,
                       XDG_RUNTIME_DIR=str(runtime_dir), HALO2_PORT_GAMEPADS="0",
                       HALO2_PORT_WINDOW_FRAME_FILE=str(frame_file),
                       HALO2_PORT_FRAME_NUMBER=str(BEHIND_WINDOW_FRAME))
        result = run_test(BEHIND_TEST, objs, log, env=env, tag=mode)
        if result is None:
            report.append("%s: did not build" % BEHIND_TEST)
            return 1
        lines = result["output"].splitlines()
        if mode == "window" and any(line.startswith("stderr: port window") and "no window" in line for line in lines):
            report.append("frames handed on while the drawing is behind (%s, window): NOT RUN: no window here" %
                          BEHIND_TEST)
            continue
        frames = dict((int(f[1]), (int(f[2]), int(f[3]), int(f[4], 16))) for f in (line.split() for line in lines
                      if re.match(r"^frame \d+ \d+ \d+ [0-9a-f]{8}$", line)))
        picture = picture_rows(frame_file)
        if mode == "file":
            held, number, how = frame_file_known(frame_file, picture, frames, {})
            held = held and number >= BEHIND_FIRST
        else:
            number = BEHIND_WINDOW_FRAME
            held = picture is not None and number in frames and frames[number][:2] == picture[:2] and \
                frames[number][2] == checksum(picture[2])
            how = "" if held else "FAILS (%s)" % ("no file" if picture is None else "%08x, its frame line %08x" % (
                checksum(picture[2]), frames.get(number, (0, 0, 0))[2]))
        checks = result["calls"].get("behind", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        waited = "; ".join([line for line in lines if re.match(r"^(behind \d|locks behind: )", line)] or ["no count"])
        fine = held and good == len(checks) == 5 and result["status"] == 0 and result["done"]
        report.append("frames handed on while the drawing is behind (%s, %s): %s; %d checks pass, %d fail (%s)" % (
            BEHIND_TEST, "the frame file" if mode == "file" else "the window",
            "the file left is frame %d, byte for byte" % number if held else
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


def frame_times_fine(path, mode, result):
    """round 349: the frame times' file (HALO2_PORT_GRAPHICS_TIMES) of a
    frame test's run: a header, then one row per presented frame numbered
    from 1, at least up to the frame the file was asked for; each row's
    parts add up to its time (within a microsecond each, the rounding);
    some time in the draws (the tests give no interval to wait for: the
    device's blank thread is not started); the backend's counts (render
    passes, framebuffer switches, barriers, copies) after the triangles,
    then the presenting thread's own processor time,
    with render passes on Vulkan where there are draws and none headless;
    on Vulkan the host device waited, by the parts that asked, and on the headless
    device it never did while the software rasteriser drew. Returns
    (passes, the report's words)."""
    try:
        lines = path.read_text().splitlines()
    except OSError:
        return False, "FAILS (no file)"
    header = lines[0].split("\t") if lines else []
    counted = ["waits", "draws", "triangles", "passes", "switches", "barriers", "copies", "cpu"]
    parts = header[2:-len(counted)]
    wanted = ["game", "push", "vertex", "draw", "record", "hash", "texture", "pipeline", "memory", "wait", "raster",
              "clear", "present", "check", "file", "pace"]
    if header[:2] != ["frame", "us"] or parts != wanted or header[-len(counted):] != counted:
        return False, "FAILS (header %r)" % header
    rows = []
    for line in lines[1:]:
        cells = line.split("\t")
        if len(cells) != len(header) or not all(c.isdigit() for c in cells):
            return False, "FAILS (row %r)" % line
        rows.append([int(c) for c in cells])
    numbers = [row[0] for row in rows]
    if not rows or numbers != list(range(1, len(rows) + 1)) or len(rows) < FRAME_FILE_NUMBER:
        return False, "FAILS (frames %r)" % numbers[:10]
    column = {name: i + 2 for i, name in enumerate(parts)}
    for row in rows:
        if abs(sum(row[2:2 + len(parts)]) - row[1]) > len(parts) + 1:
            return False, "FAILS (frame %d: parts %d us, frame %d us)" % (row[0], sum(row[2:2 + len(parts)]), row[1])
    total = lambda name: sum(row[column[name]] for row in rows)
    waits = sum(row[-8] for row in rows)
    draws = sum(row[-7] for row in rows)
    passes = sum(row[-5] for row in rows)
    drawing = total("draw") + total("record") + total("raster") + total("vertex")
    if mode == "vulkan":
        fine = waits > 0 and total("wait") > 0 and (draws == 0 or passes > 0)
    else:
        fine = waits == 0 and total("wait") == 0 and passes == 0 and (draws == 0 or total("raster") > 0)
    fine = fine and (draws == 0 or drawing > 0)
    words = "%d rows, one per presented frame; parts add up to each frame's time; %d draws, %d waits for the host " \
        "device, %d render passes; %s" % (len(rows), draws, waits, passes, ", ".join(
            "%s %.1f ms" % (name, total(name) / 1000.0) for name in parts if total(name)))
    return fine, words if fine else "FAILS (%s)" % words


def run_names(modes):
    """The other runs a frame is compared with, in words."""
    vulkan = ["with the check" if mode == "vulkan-check" else
              "with the check and the host device's blend" if mode == "vulkan-host-blend" else
              "with the window on (the frame the window got)" if mode == "vulkan-window" else
              "with a ring's part used up every few triangles" if mode == TURNS_MODE else
              "with the textures' hash at each draw (as before round 352)" if mode == HASH_MODE else
              "without the early depth test (as before round 355)" if mode == EARLY_OFF_MODE else
              "on the floating-point depth buffer" if mode == FLOAT_DEPTH_MODE else
              "with the textures compared at every draw and the epoch's check" if mode == EPOCH_CHECK_MODE else
              "with the levels of detail worked out both ways and compared" if mode == FLAT_LODS_CHECK_MODE else
              "with the shaders' whole numbers by the host device's conversion (as before round 359)"
              if mode == WHOLE_OFF_MODE else
              "with the textures' images of bytes" if mode == BYTES_MODE else
              "with the triangle's flat numbers from each lane (as before round 360)" if mode == LANES_MODE else
              "with the texel reads' state from the uniform buffer (as before round 372)" if mode == STATE_READ_MODE else
              "with the textures' images of four floats" if mode == FOURS_OFF_MODE else
              "with every busy test moving the whole memory's epoch (as before round 362)" if mode == BUSY_WHOLE_MODE
              else "with the vertex words' busy tests on their first page" if mode == BUSY_PAGE_MODE
              else "with the presents moving the memory's epoch (as before round 363)" if mode == PRESENT_MOVE_MODE
              else "with the texture table's hint checked against its search" if mode == HINT_CHECK_MODE
              else "with a descriptor set made and every state command recorded at every draw (as before round 365)" if mode == SETS_PER_DRAW_MODE
              else "with the record's planes made both ways and compared" if mode == RECORD_PLANES_CHECK_MODE
              else "with each triangle's record written both ways and compared" if mode == RECORD_WIDE_CHECK_MODE
              else "with each draw's places compared with its triangles written out" if mode == PLACES_CHECK_MODE
              else "plain"
              for mode in modes if mode.startswith("vulkan")]
    names = ["the Vulkan backend's (%s)" % " and ".join(vulkan)] if vulkan else []
    if "headless-one-thread" in modes:
        names.append("the headless device's with one drawing thread")
    if "headless-window" in modes:
        names.append("the headless device's with the window on (the frame the window got)")
    if STREAM_ROWS_CHECK_MODE in modes:
        names.append("the headless device's with the streams read into the rows and at the vertex and compared")
    if CODE_CHECK_MODE in modes:
        names.append("the headless device's with the vertex programs' code and the loops compared")
    if WAITS_MODE in modes:
        names.append("the headless device's with every clear, swizzled copy and visibility test's draw after a wait")
    if SWIZZLED_CHECK_MODE in modes:
        names.append("the headless device's with the swizzled copies made in the queue compared with its own")
    if SWIZZLED_OPEN_MODE in modes:
        names.append("the headless device's with the swizzled copies into rows in the queue and the copies back its own")
    if DELAY_MODE in modes:
        names.append("the headless device's with every band of a queued draw kept back")
    if "headless-vertex-words" in modes:
        names.append("the headless device's with the vertex stage as before round 352")
    if "headless-vertex-check" in modes:
        names.append("the headless device's with the vertex plan's check")
    return " and ".join(names)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--compat", default="port/compat",
                    help="the compiler layer's folder, relative to the root (default port/compat)")
    ap.add_argument("--require-vulkan", action="store_true",
                    help="fail when the host gives the frame test no Vulkan device")
    args = ap.parse_args()
    test_settings.own(OUT / "root", keep=KEPT_SETTINGS)
    global COMPAT
    COMPAT = args.compat.rstrip("/")
    OUT.mkdir(parents=True, exist_ok=True)
    # nothing here may read or write the player's own folder: a run that names none of its own finds none there. And
    # the driver keeps its finished code where it always does, in the one store of all of the computer's programs (a
    # word of the caller's on that store is enough for the device to leave it alone: graphics_code.c)
    os.environ["XDG_DATA_HOME"] = str(OUT / "home")
    os.environ.setdefault("MESA_SHADER_CACHE_MAX_SIZE", "1G")
    log = []
    ok, objs = build_device(log)
    if not ok:
        (OUT / "test.log").write_text("\n".join(log))
        print("device: build failed (build/port/graphics/test.log)")
        return 1
    exports, unused, mismatched = screen_exports(objs, log)
    runtime_objs = build_runtime_files(log)
    if runtime_objs is None:
        (OUT / "test.log").write_text("\n".join(log))
        print("runtime: the files the device calls did not build (build/port/graphics/test.log)")
        return 1
    window_archive = build_window_archive(log)
    if window_archive is None:
        (OUT / "test.log").write_text("\n".join(log))
        print("window: the window's files did not build (build/port/graphics/test.log)")
        return 1
    objs = objs + runtime_objs + [window_archive]
    watch_report = []
    WATCHED["folder"] = build_watch("watched", log, watch_report)
    report = ["graphics device: %d names defined for the game (%d calls, %d data)" % (
        len(exports), len([n for n in exports if n not in DATA_NAMES and "m_PushSegmentSize" not in n]),
        len([n for n in exports if n in DATA_NAMES or "m_PushSegmentSize" in n]))]
    report.append("  not used by the game's source: %s" % (", ".join(unused) or "none"))
    report.append("  symbol not what a game object references: %s" % (", ".join(mismatched) or "none"))
    status = 0 if not unused and not mismatched else 1
    passing, failing, checks_pass, checks_fail = set(), set(), 0, 0
    for test in TESTS:
        result = run_test(test, objs, log)
        if result is None:
            status = 1
            report.append("%s: did not build" % test)
            continue
        for call, checks in result["calls"].items():
            for state, _ in checks:
                if state == "PASS":
                    checks_pass += 1
                else:
                    checks_fail += 1
            if all(state == "PASS" for state, _ in checks):
                passing.add(call)
            else:
                failing.add(call)
        if result["status"] != 0 or not result["done"]:
            status = 1
            report.append("%s: stopped early or failed (exit %s)" % (test, result["status"]))
        for call in sorted(failing):
            for state, what in result["calls"].get(call, []):
                if state == "FAIL":
                    report.append("  FAIL %s: %s" % (call, what))
    passing -= failing
    untested = sorted(n for n in exports if n not in passing and n not in failing)
    unknown = sorted(n for n in passing | failing if n not in exports)
    if failing or untested or unknown:
        status = 1
    report.append("run order: %s" % ", ".join("%s %s" % (n, "passes" if n in passing else "FAILS") for n in RUN_ORDER))
    report.append("all names: %d defined, %d passing their checks, failing: %s; untested: %s" % (
        len(exports), len([n for n in exports if n in passing]), ", ".join(sorted(failing)) or "none",
        ", ".join(untested) or "none"))
    if unknown:
        report.append("checks of names the device does not define: %s" % ", ".join(unknown))
    report.append("checks: %d pass, %d fail" % (checks_pass, checks_fail))
    for test in RECORD_TESTS:
        result = run_test(test, objs, log)
        if result is None:
            status = 1
            report.append("%s: did not build" % test)
            continue
        checks = result["calls"].get("record", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        report.append("push record (%s): %d checks pass, %d fail" % (test, good, len(checks) - good))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL record: %s" % what)
        if good != len(checks) or not checks or result["status"] != 0 or not result["done"]:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (test, result["status"]))
    for test in HOST_TESTS:
        # round 358: the vertex stage on random programs; round 359: the
        # backend's levels of detail on random triangles; round 368: its
        # records of them in one pass
        kind, counted, title = HOST_TEST_LINES[test]
        result = run_host_test(test, objs, log)
        if result is None:
            status = 1
            report.append("%s: did not build" % test)
            continue
        checks = result["calls"].get(kind, [])
        good = sum(1 for state, _ in checks if state == "PASS")
        counts = [line for line in result["output"].splitlines() if line.startswith(counted)]
        report.append("%s (%s): %d checks pass, %d fail; %s" % (
            title, test, good, len(checks) - good, counts[0] if counts else "no counts"))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL %s: %s" % (kind, what))
        if good != len(checks) or not checks or result["status"] != 0 or not result["done"]:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (test, result["status"]))
    if run_windows_compile(log, report):
        status = 1
    if run_stops_tests(objs, log, report):
        status = 1
    if run_frame_tests(objs, log, report, args.require_vulkan):
        status = 1
    if run_behind_test(objs, log, report):
        status = 1
    if run_stipple_test(objs, log, report):
        status = 1
    if run_depth_test(objs, log, report):
        status = 1
    if run_sides_test(objs, log, report):
        status = 1
    if run_spread_test(objs, log, report):
        status = 1
    if run_combine_test(objs, log, report):
        status = 1
    if run_cardless_test(objs, log, report):
        status = 1
    if run_least_test(objs, log, report):
        status = 1
    if run_division_test(objs, log, report):
        status = 1
    if run_made_test(objs, log, report):
        status = 1
    if run_rules_test(log, report):
        status = 1
    if run_told_test(objs, log, report):
        status = 1
    if run_water_test(objs, log, report):
        status = 1
    if run_shapes_test(objs, log, report):
        status = 1
    if run_levels_test(objs, log, report):
        status = 1
    if run_own_test(objs, log, report):
        status = 1
    if run_room_test(objs, log, report):
        status = 1
    if run_watch_test(objs, log, report):
        status = 1
    if run_code_test(objs, log, report):
        status = 1
    if run_outside_test(objs, log, report):
        status = 1
    if run_merge_test(objs, log, report):
        status = 1
    if run_faults_test(objs, log, report):
        status = 1
    if run_passed_test(objs, log, report):
        status = 1
    if run_frames_test(objs, log, report):
        status = 1
    if run_layer_test(objs, log, report):
        status = 1
    for test, sources in GAME_TESTS.items():
        game_objs, error = build_game_sources(sources, log)
        if game_objs is None:
            report.append("%s: skipped, the compiler layer (%s) cannot compile the game's code: %s" % (
                test, COMPAT, error))
            continue
        result = run_test(test, game_objs + objs, log)
        if result is None:
            status = 1
            report.append("%s: did not build" % test)
            continue
        game_pass = sum(1 for checks in result["calls"].values() for state, _ in checks if state == "PASS")
        game_fail = sum(1 for checks in result["calls"].values() for state, _ in checks if state != "PASS")
        functions = sorted(result["calls"])
        report.append("%s (the game's %s on the device): %d checks pass, %d fail; functions: %s" % (
            test, " and ".join(sources), game_pass, game_fail, ", ".join(
                "%s %s" % (f, "passes" if all(st == "PASS" for st, _ in result["calls"][f]) else "FAILS")
                for f in functions)))
        for f in functions:
            for state, what in result["calls"][f]:
                if state != "PASS":
                    report.append("  FAIL %s: %s" % (f, what))
        if game_fail or result["status"] != 0 or not result["done"]:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (test, result["status"]))
    # what the stand-in reported in the runs that asked nothing else of it (run_built)
    report.extend(watch_report)
    report.append("the specification's rules in every other run on the Vulkan backend (%s): %d runs, %d reports" % (
        WATCH_FILE, WATCHED["runs"], len(WATCHED["faults"])))
    report.extend("  FAIL rules in a run: %s" % line for line in WATCHED["faults"][:60])
    if WATCHED["faults"] or WATCHED["folder"] is None:
        status = 1
    (OUT / "summary.txt").write_text("\n".join(report) + "\n")
    (OUT / "test.log").write_text("\n".join(log))
    print("\n".join(report))
    return status


if __name__ == "__main__":
    sys.exit(main())
