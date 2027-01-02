"""Test the Vulkan backend on simulated cards and a real driver without its card.
Start with run_least_test and run_made_test for picture comparisons. Their reference is
the headless device: the software path, which draws on the processor without Vulkan.
run_cardless_test checks that the real driver builds enough pipelines without
drawing. It records how long the slowest pipeline takes to build.
run_light_test draws the lighter way, on simulated phones too, and checks
which way the backend takes. run_told_test checks what the player sees when
Vulkan cannot start. run_layer_test compares look-key reports on the 64-bit
device and checks validation messages.
run_rules_test checks the rules that the stand-in for the Vulkan loader enforces.
The tables above the runners give the cases and expected results for each test."""

import concurrent.futures
from difflib import unified_diff
import os
import pathlib
import re
import shutil

import test_settings
from shape_tests import LEVELS_SHAPES, LEVELS_TEST, numeric_rows
from graphics_tools import (
    GRAPHICS, LINK, OUT, ROOT, RUNTIME_CC, SOFTWARE_VULKAN_DEVICE, WINDOW, build_test, build_watch,
    compile_and_link_test, game_cxx, headless_fallback, run, run_built, run_test_program, symbols)

# Build the tests in LAYER_RUNS for the 64-bit checking layer with 32-bit console words.
# Keep the game's pointers below 4 GB so that its addresses still fit.
# Each run gives its name, source file, command-line arguments and settings.
LOOK_TEST = "host/look_test.c"
LAYER_START = "host/layer_start.c"
LAYER_TARGET = ["--target=x86_64-linux-gnu", "-O1", "-g", "-w", "-fno-pic"]
LAYER_CC = ["clang", "-std=c99"] + LAYER_TARGET
LAYER_CXX = ["clang++", "-std=gnu++11", "-fms-extensions", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
             "-fshort-wchar", "-fno-builtin", "-DGAME_BUILD=1"] + LAYER_TARGET
LAYER_WORDS = {"DWORD": "unsigned int", "LONG": "int", "HRESULT": "int"}
# what the game's own C++ names are here
LAYER_NAMES = {"_ZN3D3D18MakeRequestedSpaceEjj": "?MakeRequestedSpace@D3D@@YGPCKKK@Z",
               "_ZN3D3D7CDevice17m_PushSegmentSizeE": "?m_PushSegmentSize@CDevice@D3D@@2KA",
               "_ZN3D3D8SetFenceEj": "?SetFence@D3D@@YGKK@Z",
               # The synthetic level must replace the three weak pointers that port_level_arrived checks.
               "g_tag_instances": "?g_tag_instances@@3PAUs_tag_instance@@A",
               "g_loaded_level_section": "?g_loaded_level_section@@3PAUs_structure_bsp_tag@@A",
               "g_scenario": "?g_scenario@@3PAUs_loaded_scenario@@A"}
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
              ("second-thread", "second_test.cpp", [], {"HALO2_PORT_SECOND_THREAD": "1"}),
              ("levels", LEVELS_TEST, ["levels", 2], {"HALO2_PORT_VULKAN_OPEN_SHAPES": "0",
                                                            "HALO2_PORT_VULKAN_PIPELINES": "96,0"}))
LAYER_MESSAGE = re.compile(r"^((?:VUID|SYNC|UNASSIGNED)-[\w-]+)", re.M)
LAYER_NO_CARD = 3  # host/layer_start.c
LAYER_AT_ONCE = 3

# Compare the same pictures with the headless device on both sets of simulated cards.
CARD_PICTURE_TESTS = ("draw_test.cpp", "pixel_test.cpp", "twosided_test.cpp", "water_test.cpp")

# The least card with the driver's queue families, a draw-only family then a combined one, or just draw-only.
# LEAST_TOLD has the line that pixel_test.cpp must print on each. "counts 1" means that the card
# gives exact pixel counts, and "computes 1" that the backend can run compute shaders there.
LEAST_TOLD = {"least": "card counts 0 computes 1", "families": "card counts 0 computes 1", "draws": "card counts 0 computes 0"}
LEAST_CARDS = {"least": {"WATCH_LEAST": "1"}, "families": {"WATCH_LEAST": "1", "WATCH_FAMILIES": "draws,both"},
               "draws": {"WATCH_LEAST": "1", "WATCH_FAMILIES": "draws"}}
# a real card's driver open without its card, for its shaders' compiler and what it promises (host/vulkan_watch.c's
# WATCH_NODRAW): the driver's file, the setting that opens it so, the generations of cards, and the tests whose shapes
# it makes (their pictures are nothing: only the making is looked at)
CARDLESS_DRIVER = ("radeon_icd*.json", "RADV_FORCE_FAMILY", ("polaris10", "vega10", "navi10", "navi21", "navi31", "gfx1201"))
CARDLESS_FOLDERS = ("/usr/share/vulkan/icd.d", "/etc/vulkan/icd.d", "/usr/local/share/vulkan/icd.d")
CARDLESS_TESTS = {"pixel_test.cpp": 100, "draw_test.cpp": 5, "water_test.cpp": 200}    # shapes at least

# made-up cards that answer as the usual ones of the three big makers do (host/vulkan_watch.c's WATCH_CARD), and
# one whose first kind of memory the processor sees is not coherent (WATCH_STALE): the same tests, the same pictures.
# LAYERS_AS_LAID keeps the game's own depths on the made-up Intel cards. There port_vk_depth_choose sets a minimum
# of one step nearer for the automatic adjustment of later layers. pixel_test.cpp expects the equal test to refuse
# a layer that is even one step nearer. layers_test.c checks the step itself
LAYERS_AS_LAID = {"HALO2_PORT_LAYERS_NEARER": "0"}
MADE_CARDS = {"green": {"WATCH_CARD": "green"}, "red": {"WATCH_CARD": "red"},
              "blue": dict(LAYERS_AS_LAID, WATCH_CARD="blue"),
              "stale": dict(LAYERS_AS_LAID, WATCH_CARD="blue", WATCH_STALE="1"),
              # and four phones' chips
              "power": {"WATCH_CARD": "power"}, "adreno": {"WATCH_CARD": "adreno"}, "mali": {"WATCH_CARD": "mali"},
              "mali-small": {"WATCH_CARD": "mali-small"}}
# the frame of every blend. A card with no ordered read blends by itself, and may round otherwise than the shaders
EVERY_BLEND = ("pixel_test.cpp", "10")
MADE_DEVICE = "watch"                        # prefix of every simulated card's name
# Simulate rounding errors in reciprocals and square roots and keep exact shading on for the picture comparisons.
MADE_CARD = {"HALO2_PORT_VULKAN_DIVISION": "reciprocal", "HALO2_PORT_VULKAN_LIGHT": "0"}

# LIGHT_RUNS requests lighter shading on the software driver and simulated phones. "own" and "mali-old" give each
# triangle corners of its own, "chip" runs use a vertex attribute, the rest an index buffer. HALF_RUNS draws HALF_TEST
# rounding eligible marked results to half precision in one run and only marked texture reads in the other.
# pixel_test.h gives the allowed differences.
# LIGHT_CHOICES checks which way the backend takes in a phone's build (PHONE_BUILD) and in a PC's, by its line for the app's
# report. Each entry gives the name of the case, whether the build is a phone's, the settings and the expected line.
# None means no line: a PC's build writes one only when the setting chooses the way. Without WATCH_LANES a card works on as
# many pixels at once as made_cards says, or else as the driver behind it does (host/vulkan_watch_card.c).
LIGHT_CHOICE_TEST = "twosided_test.cpp"
LIGHT_TESTS = ("pixel_test.cpp", "draw_test.cpp", "twosided_test.cpp", "frame_test.cpp")
LIGHT_RUNS = {"asked": {}, "power": {"WATCH_CARD": "power"}, "adreno": {"WATCH_CARD": "adreno"},
              "mali": {"WATCH_CARD": "mali"}, "mali-small": {"WATCH_CARD": "mali-small"},
              "own": {"HALO2_PORT_VULKAN_CORNERS": "own"},
              "mali-old": {"WATCH_CARD": "mali-old", "HALO2_PORT_VULKAN_CORNERS": "own"},
              "chip": {"HALO2_PORT_VULKAN_CORNERS": "chip", "WATCH_CARD": "mali-old"},
              "chip-adreno": {"HALO2_PORT_VULKAN_CORNERS": "chip", "WATCH_CARD": "adreno"}}
LIGHT_DEPTH_TEST = "depth_test.cpp"
LIGHT_WATER_TEST = "water_test.cpp"
HALF_TEST = "pixel_test.cpp"
HALF_RUNS = {"half": {"WATCH_HALF": "1"}, "half texels": {"WATCH_HALF": "texels"}}
PHONE_BUILD = ["-DPORT_VK_PHONE=1"]
LIGHT_NOTE = "graphics: the lighter way of shading, "
LIGHT_QUALCOMM = LIGHT_NOTE + "as the phone's chip is one of Qualcomm's"
LIGHT_FEW = LIGHT_NOTE + "as the phone's chip works on fewer than 64 pixels at once"
LIGHT_UNSAID = LIGHT_NOTE + "as the phone's driver does not say how many pixels its chip works on at once"
LIGHT_CHOSEN = LIGHT_NOTE + "as the player chose (HALO2_PORT_VULKAN_LIGHT=1)"
EXACT_NOTE = "graphics: the exact way of shading, "
EXACT_MANY = EXACT_NOTE + "as the phone's chip works on 64 or more pixels at once"
EXACT_CHOSEN = EXACT_NOTE + "as the player chose (HALO2_PORT_VULKAN_LIGHT=0)"
# "lacks": a loader without this call, by which a driver says how many pixels its chip works on at once
LIGHT_LACKS = "vkGetPhysicalDeviceProperties2"
SMALL_CHIP = {"WATCH_CARD": "power", "WATCH_LANES": "8"}
WIDE_CHIP = dict(SMALL_CHIP, WATCH_LANES="64")
QUALCOMM_CHIP = {"WATCH_CARD": "adreno", "WATCH_LANES": "64"}
LIGHT_CHOICES = (
    ("a phone's small chip, 8 pixels at once", True, SMALL_CHIP, LIGHT_FEW),
    ("the same with the setting at 0", True, dict(SMALL_CHIP, HALO2_PORT_VULKAN_LIGHT="0"), EXACT_CHOSEN),
    ("a phone's chip that works on 64 pixels at once", True, WIDE_CHIP, EXACT_MANY),
    ("one of another maker that works on 64 pixels at once", True, dict(WIDE_CHIP, WATCH_CARD="mali"), EXACT_MANY),
    ("one that works on 64 pixels at once, with the setting at 1", True, dict(WIDE_CHIP, HALO2_PORT_VULKAN_LIGHT="1"),
     LIGHT_CHOSEN),
    ("a phone's chip of Qualcomm's that works on 64 pixels at once", True, QUALCOMM_CHIP, LIGHT_QUALCOMM),
    ("a phone's chip of Qualcomm's that works on fewer", True, dict(QUALCOMM_CHIP, WATCH_LANES="8"), LIGHT_QUALCOMM),
    ("a phone's chip of Qualcomm's whose driver does not say", True, dict(QUALCOMM_CHIP, lacks=LIGHT_LACKS), LIGHT_QUALCOMM),
    ("a phone's chip of Qualcomm's, with the setting at 0", True, dict(QUALCOMM_CHIP, HALO2_PORT_VULKAN_LIGHT="0"),
     EXACT_CHOSEN),
    ("a PC with a chip of Qualcomm's", False, QUALCOMM_CHIP, None),
    ("a phone's chip that has 64-bit integers", True, {"WATCH_CARD": "mali", "WATCH_LANES": "8"}, LIGHT_FEW),
    ("a phone's chip of one core with a new driver", True, {"WATCH_CARD": "mali-small"}, LIGHT_FEW),
    ("a phone's chip that draws no tiles", True, {"WATCH_CARD": "red"}, LIGHT_FEW),
    ("a phone's chip whose driver does not say", True, dict(WIDE_CHIP, lacks=LIGHT_LACKS), LIGHT_UNSAID),
    ("a PC's card", False, {"WATCH_CARD": "green"}, None), ("the software driver", False, {}, None),
    ("a PC with a phone's small chip", False, SMALL_CHIP, None),
    ("the same with the setting at 1", False, dict(SMALL_CHIP, HALO2_PORT_VULKAN_LIGHT="1"), LIGHT_CHOSEN))
# how the shader gets a corner: the case, whether the build is a phone's, the settings and
# the answer in the log's line, or None where the exact way writes no such line
CORNER_CHOICES = (
    ("a Mali of an older design", True, {"WATCH_CARD": "mali-old"}, "own"),
    ("the same with the setting at own", True, {"WATCH_CARD": "mali-old", "HALO2_PORT_VULKAN_CORNERS": "own"}, "own"),
    ("a Mali of an older design finishing corners", True,
     {"WATCH_CARD": "mali-old", "HALO2_PORT_VULKAN_CORNERS": "chip"}, "chip"),
    ("a Mali of the ninth design", True, {"WATCH_CARD": "mali-small"}, "shared"),
    ("a Mali of the tenth design", True, {"WATCH_CARD": "mali", "WATCH_LANES": "8"}, "shared"),
    ("the same with the setting at own", True,
     {"WATCH_CARD": "mali", "WATCH_LANES": "8", "HALO2_PORT_VULKAN_CORNERS": "own"}, "own"),
    ("a phone's chip of Qualcomm's", True, QUALCOMM_CHIP, "own"),
    ("a phone's small chip of another maker", True, SMALL_CHIP, "own"),
    ("the same with the setting at shared", True, dict(SMALL_CHIP, HALO2_PORT_VULKAN_CORNERS="shared"), "shared"),
    ("a phone's chip in the exact way", True, WIDE_CHIP, None),
    ("a PC's card in the lighter way", False, {"WATCH_CARD": "blue", "HALO2_PORT_VULKAN_LIGHT": "1"}, "shared"),
    ("a PC's card", False, {"WATCH_CARD": "green"}, None))
# what a player is told when drawing cannot start as asked (TOLD_TEST behind the stand-in): the stand-in's and
# the port's settings, parts of the lines the log must have, and whether the test reports Vulkan at startup.
# "empty": the loader's file is there and is no library, as on a PC with no Vulkan at all; "lacks": the loader has no
# such call. WATCH_AGAIN covers a card lost while drawing.
# WATCH_FAIL gives the call name, first call to override, number of calls to override
# and result code, separated by colons. The first call is number 1.
TOLD_TEST = "draw_test.cpp"
TOLD_LACKS = "vkCreateDevice"
TOLD_LAYERS = "graphics: other programs' layers for Vulkan on this PC: "
TOLD_RUNS = (
    ("no loader", {"empty": "1"}, ("Vulkan backend off, the processor draws from here on, which is slow: the host "
      "has no Vulkan loader", "Install the graphics card's current driver"), 0),
    ("a loader without one of the calls", {"lacks": TOLD_LACKS},
     ("Vulkan backend off, the processor draws from here on, which is slow: the Vulkan loader lacks " + TOLD_LACKS,), 0),
    ("other programs' layers", {"WATCH_ADDED": "VK_LAYER_MESA_device_select,VK_LAYER_first_overlay,VK_LAYER_second"},
     (TOLD_LAYERS + "VK_LAYER_first_overlay, VK_LAYER_second (one that is on",
      "Vulkan backend on"), 1),
    ("the drivers' own layers alone", {"WATCH_ADDED": "VK_LAYER_MESA_device_select,VK_LAYER_NV_optimus"},
     ("Vulkan backend on",), 1),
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
# Each entry gives a case in host/rules_test.c, the card's settings and the expected result.
# A string must occur in a report. None means no reports. An integer is the test's printed result.
# A negative integer is a Vulkan result: -3 for a call the stand-in refuses, -7 for a missing extension,
# -8 for a missing feature, -11 for a missing format and -1000069000 for a pool with no room.
# Two entries for the same case and card can check both the report and the return value.
RULES_TEST = "host/rules_test.c"
RULES = (
    [("clean", card, None) for card in ({}, {"WATCH_CARD": "green"}, {"WATCH_CARD": "red"}, {"WATCH_CARD": "blue"},
                                        {"WATCH_LEAST": "1"}, {"WATCH_CARD": "green", "WATCH_STALE": "1"})] +
    [("stale_kept", {"WATCH_STALE": "1"}, None), ("stale_kept", {"WATCH_STALE": "1", "WATCH_CARD": "red"}, None),
     ("buffer_gone", {}, "a copy: a buffer that is gone"), ("image_gone", {}, "a barrier: an image that is gone"),
     ("memory_gone", {}, "a buffer used whose memory is gone"), ("no_memory", {}, "a buffer used that lies in no memory"),
     ("view_of_gone", {}, "a view made of an image that is gone"), ("fence_gone", {}, "a wait: a fence that is gone"),
     ("map_twice", {}, "memory mapped that is mapped already"), ("map_past", {}, "memory mapped past its end"),
     ("map_below", {}, "memory mapped past its end"),
     ("unmap_unmapped", {}, "memory unmapped that is not mapped"), ("put_twice", {}, "a buffer put into memory twice"),
     ("put_unasked", {}, "a buffer put into memory before its requirements were asked"),
     ("put_askew", {}, "a buffer at a place in its memory that its alignment does not allow"),
     ("put_short", {}, "a buffer that does not fit in its memory"),
     ("put_below", {}, "a buffer that does not fit in its memory"),
     ("kind_wrong", {"WATCH_CARD": "green"}, "an image in a kind of memory its requirements do not allow"),
     ("kind_protected", {"WATCH_CARD": "adreno"}, "an image that is not protected in memory for protected ones"),
     ("one_piece", {"WATCH_CARD": "green"}, "an image and a buffer in one piece of memory"),
     ("stale_unflushed", {"WATCH_STALE": "1"}, "what the processor wrote there was not flushed"),
     ("stale_unseen", {"WATCH_STALE": "1"}, "the processor never asked to see what was written"),
     ("read_unwritten", {}, "a copy out of an image that nothing was written to"),
     ("content_given_up", {}, "whose content a change of layout gave up"),
     ("part_alone", {}, "a barrier of one part alone of a depth and stencil image"),
     ("both_parts", {}, "a copy of both parts of a depth and stencil image at once"),
     ("part_of_levels", {}, "a barrier of a part of an image"),
     ("access_of_no_stage", {}, "a barrier's source names an access its stages never make"),
     ("stage_of_no_queue", {"WATCH_FAMILIES": "draws"},
      "a barrier's source names the compute shaders' stage on a queue that runs none"),
     ("stage_of_no_queue", {"WATCH_FAMILIES": "both"}, None),
     ("layout_not_made_for", {}, "a barrier to layout 5 of an image that was not made for it"),
     ("layout_of_its_own", {}, "a new image in a layout of its own"),
     ("copy_not_made_for", {}, "a copy from a buffer or into an image that was not made for it"),
     ("copy_wrong_layout", {}, "a copy into an image in a layout that is not for it"),
     ("image_copy_past", {}, "a copy past its image's edge"), ("byte_image", {}, None),
     ("byte_image_past", {}, "a copy past its buffer's end"), ("buffer_copy_below", {}, "a buffer copy past an end"),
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
     ("remainder", {}, "a shader's signed remainder, which a card may answer as it likes below 0 (instruction 139, stage 5)"),
     ("open_clamp", {}, "a shader's bound whose answer for no number a card may choose (instruction 43, stage 5)"),
     ("clamp", {}, None),
     ("sets", {"WATCH_LEAST": "1"}, "a pipeline layout of more sets than this card binds (5)"),
     ("pushed", {"WATCH_CARD": "red"}, "a pipeline layout of more bytes of push constants than this card takes (132)"),
     ("unbound", {}, "a dispatch with no pipeline bound"),
     ("empty_place", {}, "a set bound with a texture's place empty"),
     ("set_past", {}, "a set written with a part of a buffer past its end"),
     ("set_below", {}, "a set written with a part of a buffer past its end"),
     ("corners", {"WATCH_LEAST": "1"}, "a pipeline reads its corners past what this card takes (17 buffers of 16"),
     ("stale_askew", {"WATCH_STALE": "1"}, "memory flushed from a place or for a size that is no multiple of 256 bytes"),
     ("stale_part", {"WATCH_STALE": "1"}, "memory flushed to its end, which is not mapped and no multiple of 256 bytes"),
     ("pool_sets", {}, "a set asked of a pool that has no room for one more (made for 1)"), ("pool_sets", {}, -1000069000),
     ("pool_room", {}, "a set asked of a pool that has no room for its descriptors (made for 1 of that type)"),
     ("pool_room", {}, -1000069000), ("pool_kept", {}, None), ("pool_kept", {}, 0),
     ("pass_keeps_nothing", {}, "a pass keeps what an image in no layout holds"),
     ("pass_access", {}, "a pass's order with what is before names an access its stages never make"),
     ("area_below", {}, "a pass's area outside its framebuffer"),
     ("clear_below", {}, "a clear outside the pass's area or of no size"), ("pass_dropped", {}, None),
     ("commands_gone", {}, "a submission: a command buffer that is gone"), ("commands_gone", {}, -3),
     ("barrier_out", {"WATCH_LAZY": "1"}, "buffer destroyed while commands not finished use it"),
     ("threads", {"WATCH_NODRAW": "1"}, None),
     ("not_ended", {}, "a command buffer given that was not ended"), ("not_ended", {}, -3),
     ("not_begun", {}, "a command buffer ended that was not begun"),
     ("given_twice", {"WATCH_LAZY": "1"}, "a command buffer given while its last commands are out"),
     ("ahead_kept", {}, None), ("ahead_kept", {}, 0),
     ("ahead_used", {}, "commands that run before the frame's work on an image the frame's have used"),
     ("ahead_order", {}, "the command buffers of a submission in another order than they were made for"),
     ("ahead_order", {}, -3),
     # (four threads at once, 200,000 calls: each counted once)
     ("refused_at_once", {"WATCH_FAIL": "vkGetFenceStatus:1:199000:-2"}, 199000),
     ("reported_at_once", {"WATCH_CARD": "red"}, "REPORT 200000 x an image of a format this card has not (129)"),
     ("ended_inside", {}, "the backend's end was over with a thread in vkCreateInstance"),
     ("room_after_hang", dict(WATCH_LEAST="1", WATCH_KINDS="1", WATCH_SEEN="1", WATCH_HANG="1"), None),
     ("room_after_hang", dict(WATCH_LEAST="1", WATCH_KINDS="1", WATCH_SEEN="1", WATCH_HANG="1"), 0),
     ("second_device", {}, "a device opened while the one before is still there"), ("second_device", {}, 0),
     ("left_open", {}, "the program ends with its device open"),
     ("made_on_hung", {"WATCH_HANG": "1"}, "vkCreateFence on a device that hangs"),
     ("memory_asked", {"WATCH_SLOW": "vkAllocateMemory:20000"}, "the device goes while a thread asks it for memory"),
     ("end_late", {"WATCH_FAIL": "vkCreateGraphicsPipelines:1:1:-2"},
      "vkDestroyDevice in an exit-time function, after the library's own data is gone"),
     ("end_in_time", {"WATCH_FAIL": "vkCreateGraphicsPipelines:1:1:-2"}, None),
     ("feature_refused", {"WATCH_CARD": "blue"}, -8), ("extension_refused", {"WATCH_CARD": "green"}, -7)])


def watch_library_path(folder, env):
    """Put the test loader first and keep the caller's other library folders."""
    path = env.get("LD_LIBRARY_PATH")
    return str(folder) + (":" + path if path else "")


def watch_lines(path):
    """Read the watch log in order, or return no lines if the loader wrote no log."""
    return path.read_text(encoding="utf-8", errors="replace").splitlines() if path.exists() else []


def fresh_watch_log(folder, test, card):
    """Return the log path for this test and card after removing any previous run's log."""
    path = folder / ("%s-%s.log" % (test.split(".")[0], card))
    path.unlink(missing_ok=True)
    return path


def vulkan_line(output):
    """Return the first Vulkan backend line, or None if the test printed none."""
    return next((line for line in output.splitlines() if line.startswith("backend vulkan")), None)


def check_results(result, reports=(), missing=""):
    """Count passes and list failed checks, loader reports and an incomplete run, in that order.
    A missing requirement such as lighter shading also makes the run incomplete."""
    checks = [check for group in result["checks"].values() for check in group]
    failures = [what for state, what in checks if state != "PASS"]
    passed = len(checks) - len(failures)
    failures.extend(reports)
    if result["status"] != 0 or not result["done"] or not checks or missing:
        failures.append("ended with %s after %d checks%s" % (result["status"], len(checks), missing))
    return passed, failures


def watch_reports(path):
    """Return distinct reports in sorted order. The rules test keeps each report line in log order.
    The loader counts repeated occurrences on the same line."""
    return sorted({line for line in watch_lines(path) if line.startswith("REPORT ")})


def run_cardless_test(objs, log, report):
    """Run each test without drawing, once per card generation supported by CARDLESS_DRIVER.
    Return 0 if every test finishes, the driver builds at least the listed number of pipelines
    and the watch reports nothing. Also return 0 if no driver opens this way."""
    pattern, setting, cards = CARDLESS_DRIVER
    file = next((found for place in CARDLESS_FOLDERS for found in sorted(pathlib.Path(place).glob(pattern))), None)
    folder = build_watch("cardless", log, report)
    built = {test: build_test(test, objs, log) for test in CARDLESS_TESTS}
    if folder is None or None in built.values():
        report.append("a card's driver without its card: did not build")
        return 1

    def one(job):
        test, card = job
        kept = fresh_watch_log(folder, test, card)
        env = test_settings.fresh()
        env.update({"HALO2_PORT_RASTER_THREADS": "2", "HALO2_PORT_LEVEL_SHAPES": "0", "HALO2_PORT_SHAPES": "0",
                    "HALO2_PORT_GRAPHICS": "vulkan", "WATCH_NODRAW": "1",
                    "WATCH_LOG": str(kept), "VK_ICD_FILENAMES": str(file), setting: card, "MESA_SHADER_CACHE_DISABLE": "1",
                    "LD_LIBRARY_PATH": watch_library_path(folder, env)})
        env.pop("HALO2_PORT_VULKAN_DEVICE", None)
        result = run_built(built[test], log, env, "cardless-" + card)
        return dict(result, told=watch_lines(kept))
    jobs = [(test, card) for card in cards for test in CARDLESS_TESTS] if file else []
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(jobs, pool.map(one, jobs)))
    if not file or (got and all(headless_fallback(result) for result in got.values())):
        report.append("a card's driver without its card: NOT RUN: none here opens so")
        return 0
    wrong, shapes, longest = [], 0, 0.0
    for (test, card), result in got.items():
        made = next((re.match(r"DRIVER made (\d+) pipelines, [\d.]+ ms each, ([\d.]+)", line) for line in result["told"]
                     if line.startswith("DRIVER ")), None)
        wrong += ["%s, %s: %s" % (test, card, line) for line in result["told"] if line.startswith("REPORT ")]
        # WATCH_NODRAW can fail pixel comparisons. A crash is never an expected result.
        if not result["done"] or result["status"] not in (0, 1):
            wrong.append("%s, %s: incomplete or failed (exit %s)" % (test, card, result["status"]))
        if made is None or int(made.group(1)) < CARDLESS_TESTS[test]:
            wrong.append("%s, %s: the driver made %s shapes" % (test, card, made.group(1) if made else "no"))
        else:
            shapes, longest = shapes + int(made.group(1)), max(longest, float(made.group(2)))
    report.append("a card's driver without its card (%s as %d cards): %d runs, %d shapes made, the longest in %.0f ms, %d wrong" % (
        file.name, len(cards), len(got), shapes, longest, len(wrong)))
    report.extend("  FAIL card's driver: %s" % line for line in wrong)
    return 1 if wrong else 0


def blends_apart(pictures):
    """Return an empty list if the blend frame has one or two distinct results, or a list with one error otherwise.
    This frame need not match the headless device. The shaders can produce one result and
    the cards that blend on their own can produce another. Those cards share one driver."""
    frames = set()
    for (test, card), lines in pictures.items():
        if test == EVERY_BLEND[0]:
            blend = [line for line in lines if line.split()[1] == EVERY_BLEND[1]]
            if len(blend) != 1:
                return ["%s: expected one blend frame, got %d" % (card, len(blend))]
            frames.add(blend[0])
    return ["the frame of every blend: %s" % ", ".join(sorted(frames))] if not 1 <= len(frames) <= 2 else []


def run_card_pictures(objs, log, report, name, cards, check_card, title, summary=None):
    """Compare each card with a headless run of the same test. Skip if all cards fall back cleanly.
    Check the blend frame separately because some cards blend in hardware. Each card check
    adds its own diagnostics to the failures for that run."""
    folder = build_watch(name, log, report)
    built = {test: build_test(test, objs, log) for test in CARD_PICTURE_TESTS}
    if folder is None or None in built.values():
        report.append("%s: did not build: %s" % (title, ", ".join(t for t, exe in built.items() if exe is None)))
        return 1

    def one(job):
        test, card = job
        env = test_settings.fresh()
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_LEVEL_SHAPES="0")
        env.setdefault("LP_NUM_THREADS", "2")
        kept = fresh_watch_log(folder, test, card)
        if card != "headless":
            env.update(cards[card], HALO2_PORT_GRAPHICS="vulkan", WATCH_LOG=str(kept),
                       LD_LIBRARY_PATH=watch_library_path(folder, env))
        result = run_built(built[test], log, env, name + "-" + card)
        return dict(result, faults=watch_reports(kept))

    # pool.map returns the headless reference first for each test, regardless of completion order.
    jobs = [(test, card) for test in built for card in ["headless"] + list(cards)]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = list(pool.map(one, jobs))
    if all(headless_fallback(result) and not result["faults"] for result in results):
        report.append("%s: NOT RUN: no Vulkan here" % title)
        return 0
    wrong, good, compared, pictures = [], 0, 0, {}
    for (test, card), result in zip(jobs, results):
        lines = result["output"].splitlines()
        backend = vulkan_line(result["output"])
        passed, failures = check_results(result, result["faults"])
        good += passed
        if card != "headless":
            if backend is None:
                failures.append("no Vulkan backend (exit %s)" % result["status"])
            else:
                check_card(test, card, backend, lines, failures)
        wrong.extend("%s, %s: %s" % (test, card, failure) for failure in failures)

        frames = [line for line in lines if re.match(r"(frame|water|picture) \d+ .*[0-9a-f]{8}$", line)]
        pictures[test, card] = frames
        comparable = [line for line in frames if (test, line.split()[1]) != EVERY_BLEND]
        if card == "headless":
            reference = comparable
        else:
            if comparable != reference:
                wrong.append("%s, %s: not the headless device's pictures" % (test, card))
            compared += len(comparable)
    if not all(pictures[test, "headless"] for test in built if test != "twosided_test.cpp"):
        wrong.append("a test named no picture")
    wrong += blends_apart(pictures)
    report.append("%s: %d runs, %d checks pass, %d pictures compared, %d wrong" % (
        summary or title, len(jobs), good, compared, len(wrong)))
    report.extend("  FAIL %s card: %s" % (name, line) for line in wrong)
    return 1 if wrong else 0


def run_least_test(objs, log, report):
    """Check the pictures, queue selection and pixel counting on cards with only the required features."""
    def check_card(test, card, backend, lines, failures):
        if test == "pixel_test.cpp" and LEAST_TOLD[card] not in lines:
            failures.append("not the queue or the counts this card has")

    device = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
    cards = {name: dict(settings, HALO2_PORT_VULKAN_DEVICE=device) for name, settings in LEAST_CARDS.items()}
    return run_card_pictures(objs, log, report, "least", cards, check_card, "the least card",
                             "the least card the specification allows")


def run_made_test(objs, log, report):
    """Check the pictures on simulated GPUs and verify that the backend used the simulated device."""
    def check_card(test, card, backend, lines, failures):
        if MADE_DEVICE not in backend:
            failures.insert(0, "drawn by %s, not by the card" % backend)

    cards = {name: dict(settings, HALO2_PORT_VULKAN_DEVICE=MADE_DEVICE, **MADE_CARD)
             for name, settings in MADE_CARDS.items()}
    title = "made-up cards of the big makers and of phones, and one with memory that is not coherent"
    return run_card_pictures(objs, log, report, "made", cards, check_card, title)


def write_layer_headers(folder):
    """Write platform headers with 32-bit console words and the C declarations used by the 64-bit tests."""
    platform = folder / "platform"
    platform.mkdir(parents=True, exist_ok=True)
    for header in sorted((ROOT / "port" / "platform").glob("*.h")):
        text = header.read_text()
        if header.name == "system_types.h":
            for name, kind in LAYER_WORDS.items():
                text, count = re.subn(r"(?m)^typedef (?:unsigned )?long %s;" % name, "typedef %s %s;" % (kind, name), text)
                if count != 1:
                    raise ValueError(f"Expected one definition of {name} in port/platform/system_types.h")
        (platform / header.name).write_text(text)
    for words, text in (("words", LAYER_STRING), ("more", LAYER_STRING_MORE)):
        (folder / words).mkdir(exist_ok=True)
        (folder / words / "string.h").write_text(text)
        (folder / words / "stdlib.h").write_text("#pragma once\n")


LAYER_TESTS = tuple(sorted({test for _, test, _, _ in LAYER_RUNS}))


def build_layer_tests(log, tests=LAYER_TESTS, place="layer", more=()):
    """Build the device and these tests for 64 bits under OUT/PLACE, with MORE words for the compiler and the linker.
    Remove the platform and obj folders there first.
    Return ({test: executable}, "") on success or (None, reason) on failure."""
    folder = OUT / place
    platform, objdir = folder / "platform", folder / "obj"
    for made in (platform, objdir):
        shutil.rmtree(made, ignore_errors=True)
    objdir.mkdir(parents=True)
    try:
        write_layer_headers(folder)
    except ValueError as error:
        return None, str(error)
    sources = [src for where in (GRAPHICS, ROOT / "port" / "runtime", WINDOW) for src in sorted(where.glob("*.c"))
               if "_test" not in src.name] + [GRAPHICS / LAYER_START]

    def one(src):
        obj = objdir / ("%s_%s.o" % (src.parent.name, src.stem))
        p = run(LAYER_CC + [*more, "-I" + str(platform), "-c", src.relative_to(ROOT).as_posix(), "-o", str(obj)], log)
        return obj if p.returncode == 0 else None
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        objs = list(pool.map(one, sources))
    if None in objs:
        return None, "%s did not compile for 64 bits" % sources[objs.index(None)].relative_to(ROOT)
    # Match the test's names to the device's, including the console's _Name@16 calls.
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
            p = run(LAYER_CXX + [*more] + ["-I" + str(d) for d in (folder / words, platform, GRAPHICS, OUT)] +
                    ["-x", "c++", "-c", str((GRAPHICS / test).relative_to(ROOT)), "-o", str(obj)], log)
            if p.returncode == 0:
                break
        if p.returncode == 0:
            p = run([rename, "--redefine-syms=" + str(folder / "names.txt"), str(obj)], log)
        if p.returncode == 0:
            p = run(["clang", LAYER_TARGET[0], *more, "-no-pie", str(obj)] + [str(o) for o in objs] +
                    ["-lpthread", "-ldl", "-lm", "-o", str(exe)], log)
        return exe if p.returncode == 0 else None
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        programs = dict(zip(tests, pool.map(program, tests)))
    missing = [test for test, exe in programs.items() if exe is None]
    return (None, "%s did not build for 64 bits" % ", ".join(missing)) if missing else (programs, "")


def compare_look_reports(program, env, log, report):
    """A fresh device per thread setting. Only the look lines should agree, in full and in order."""
    captures = []
    for second in ("0", "1"):
        settings = dict(env, HALO2_PORT_LOOK_KEY="f9", HALO2_PORT_SECOND_THREAD=second)
        result = run_built(program, log, settings, "second-" + second)
        if result["status"] == 77 and not captures:
            report.append("look key: NOT RUN: no 64-bit Vulkan device")
            return 0
        lines = result["output"].splitlines()
        if result["status"] or f"queued {second}" not in lines:
            report.append(f"FAIL look key: expected queued {second}, exit {result['status']}, "
                          f"see {program.name}-second-{second}.out")
            return 1
        captures.append([line for line in lines if line.startswith("stderr: look: ")])

    direct, queued = captures
    # Header, draw, coordinates, four texture stages, combiners and constants.
    header = "frame 2 640x480 point=320,240 draws=1 covering=1 shown=1"
    if len(direct) != 9 or header not in direct[0] or "stage 0 mode=1 screen-copy" not in direct[3]:
        report.append("FAIL look key: expected one frame with one triangle reading the screen copy")
        return 1
    if direct != queued:
        report.append("FAIL look key: different reports with the second thread off and on")
        report.extend(unified_diff(direct, queued, "off", "on", lineterm=""))
        return 1
    report.append("PASS look key: identical screen copy reports with the second thread off and on")
    return 0


def run_layer_test(objs, log, report, look_only=False):
    """Compare look reports on the 64-bit device before testing under the optional checking layer.
    Skip validation if the layer misses a deliberately invalid call. Keep any failure of the look test."""
    probe = OUT / "layer-probe"
    if run(LAYER_CC + ["-x", "c", "-", "-o", str(probe)], log, input="#include <stdio.h>\nint main(void) { return 0; }\n").returncode:
        report.append("look key and checking layer: NOT RUN: this computer builds no 64-bit programs")
        return 0
    tests = (LOOK_TEST,) if look_only else (LOOK_TEST, *LAYER_TESTS)
    programs, why = build_layer_tests(log, tests, "look" if look_only else "layer")
    if programs is None:
        report.append("64-bit device: %s" % why)
        return 1
    clean = test_settings.fresh()
    # The 32-bit code writers stay out, as do the port's saved pipelines and shapes.
    # The driver can still use its own shared cache.
    clean.update(MALLOC_ARENA_MAX="1", MALLOC_MMAP_MAX_="0", HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_RASTER_THREADS="2",
                 HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE),
                 HALO2_PORT_VERTEX_CODE="0", HALO2_PORT_PIXEL_CODE="0", HALO2_PORT_DRIVER_CODE="0")
    clean.setdefault("LP_NUM_THREADS", "2")
    status = compare_look_reports(programs[LOOK_TEST], clean, log, report)
    if look_only:
        return status
    clean.update(VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation", VK_KHRONOS_VALIDATION_VALIDATE_SYNC="1",
                 VK_LAYER_ENABLES="VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT")
    # one call wrong on purpose to see whether the layer reports it
    wrong = run_built(programs["water_test.cpp"], log, dict(clean, PORT_LAYER_WRONG="1"), "layer-wrong")
    if not LAYER_MESSAGE.search(wrong["output"]):
        if wrong["status"] not in (0, LAYER_NO_CARD):
            report.append("FAIL validation probe exited with %s without a layer report" % wrong["status"])
            return 1
        report.append("the checking layer: NOT RUN: no layer here that reports a wrong call")
        return status

    def one(job):
        name, test, words, settings = job
        return run_built(programs[test], log, dict(clean, **settings), "layer-" + name, words=words)
    with concurrent.futures.ThreadPoolExecutor(LAYER_AT_ONCE) as pool:
        results = list(pool.map(one, LAYER_RUNS))
    checks_pass, told = 0, []
    for (name, test, words, _), result in zip(LAYER_RUNS, results):
        messages = LAYER_MESSAGE.findall(result["output"])
        states = [state for checks in result["checks"].values() for state, _ in checks]
        checks_pass += states.count("PASS")
        backend = vulkan_line(result["output"])
        if messages or "FAIL" in states or not states or result["status"] != 0 or not result["done"] or not backend:
            status = 1
            told.append("  FAIL layer %s (%s): %d messages%s; %d checks fail; exit %s%s" % (
                name, test, len(messages), " (%s)" % ", ".join(sorted(set(messages))[:6]) if messages else "",
                states.count("FAIL"), result["status"], "" if backend else "; not on the backend"))
        elif test == LEVELS_TEST:
            # Each visit, including the return to the first level, must find all the synthetic passes.
            visits = [row[:2] for row in numeric_rows(result["output"].splitlines(), "level", 2)]
            if visits != [[n, LEVELS_SHAPES] for n in range(1, words[1] + 2)]:
                status = 1
                told.append("  FAIL layer %s: levels loaded and passes on each visit: %s" % (name, visits))
    report.append("the checking layer over the backend's calls (%s, 64 bits): %d runs, %d checks pass, %d runs with something to "
                  "say; the wrong call made on purpose is reported" % (
                      ", ".join(sorted({test for _, test, _, _ in LAYER_RUNS})), len(LAYER_RUNS), checks_pass, len(told)))
    report.extend(told)
    return status


def run_with_light(exe, test, name, settings, folder, log):
    """Run one shading test and return the record from run_built with three extra fields.
    faults lists reports from the stand-in Vulkan loader. If WATCH_HALF is set,
    it also lists an error if the loader rounds nothing to half precision.
    way is the program's line on its way of shading, or None if it has none.
    corners is the method named in the log, or None."""
    name = re.sub(r"\W", "", name)
    kept = fresh_watch_log(folder, test, name)
    env = test_settings.fresh()
    env.setdefault("LP_NUM_THREADS", "2")
    env.update(settings, HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_LEVEL_SHAPES="0", HALO2_PORT_GRAPHICS="vulkan",
               HALO2_PORT_VULKAN_WAIT="120", WATCH_LOG=str(kept), WATCH_JOINS="1",
               HALO2_PORT_VULKAN_DEVICE=MADE_DEVICE if "WATCH_CARD" in settings else SOFTWARE_VULKAN_DEVICE,
               LD_LIBRARY_PATH=watch_library_path(folder, env))
    # Only the equality checks apply to both paths. The offset checks require exact per-pixel arithmetic.
    if test == LIGHT_DEPTH_TEST:
        result = run_built(exe, log, env, "light-" + name, words=("equal",))
    elif test == LIGHT_WATER_TEST:
        result = run_built(exe, log, env, "light-" + name, words=("ripples",))
    else:
        result = run_built(exe, log, env, "light-" + name)
    faults = watch_reports(kept)
    if "WATCH_HALF" in settings and not headless_fallback(result) and not any(
            re.match(r"HALF rounded [1-9]", line) for line in watch_lines(kept)):
        faults.append("nothing was rounded to half precision")
    way = re.search(r"graphics: the (?:lighter|exact) way of shading, .*", result["output"])
    corners = re.search(r"graphics: corners: (own|shared|chip)$", result["output"], re.M)
    return dict(result, faults=faults, way=way and way.group(), corners=corners and corners[1])


def build_phone_test(test, objs, log):
    """Build and link one test program over the backend as a phone's build has it. Return its path, or None."""
    backend = OUT / "phone_graphics_vulkan.o"
    if run(RUNTIME_CC + PHONE_BUILD + ["-c", str((GRAPHICS / "graphics_vulkan.c").relative_to(ROOT)), "-o", str(backend)],
           log).returncode:
        return None
    objs = [str(backend) if pathlib.Path(obj).name == "graphics_vulkan.o" else obj for obj in objs]
    return compile_and_link_test(test, objs, log, game_cxx() + ["-I", str(OUT)], "-phone")


def run_light_test(objs, log, report):
    """Test lighter shading and the backend's choice of shading with and without the player's setting.
    Run LIGHT_TESTS on each card in LIGHT_RUNS, HALF_TEST on each in HALF_RUNS and the depth and water parts once.
    These runs must use lighter shading, pass their checks and produce no watch reports.
    For LIGHT_CHOICES, check only the shading message and the exit status. For CORNER_CHOICES, check the line on
    corners, the exit status and the watch reports.
    Return 0 if all checks pass or if every run falls back cleanly."""
    title = "the lighter way of shading"
    folder = build_watch("light", log, report)
    lacking = build_watch("light-lacking", log, report, LIGHT_LACKS)
    built = {test: build_test(test, objs, log) for test in (*LIGHT_TESTS, LIGHT_DEPTH_TEST, LIGHT_WATER_TEST)}
    built["a phone's build"] = build_phone_test(LIGHT_CHOICE_TEST, objs, log)
    if None in (folder, lacking) or None in built.values():
        report.append("%s: did not build: %s" % (title, ", ".join(t for t, exe in built.items() if exe is None)))
        return 1
    runs = [(test, name, dict(settings, HALO2_PORT_VULKAN_LIGHT="1")) for test in LIGHT_TESTS
            for name, settings in LIGHT_RUNS.items()]
    runs += [(HALF_TEST, name, dict(settings, HALO2_PORT_VULKAN_LIGHT="1")) for name, settings in HALF_RUNS.items()]
    runs.append((LIGHT_DEPTH_TEST, "equal", {"HALO2_PORT_VULKAN_LIGHT": "1"}))
    runs.append((LIGHT_WATER_TEST, "least", {"HALO2_PORT_VULKAN_LIGHT": "1", "WATCH_LEAST": "1"}))
    jobs = [(built[test], test, name, settings, folder) for test, name, settings in runs]
    jobs += [(built["a phone's build" if phone else LIGHT_CHOICE_TEST], LIGHT_CHOICE_TEST, name,
              {key: value for key, value in settings.items() if key != "lacks"}, lacking if "lacks" in settings else folder)
             for name, phone, settings, _ in LIGHT_CHOICES]
    jobs += [(built["a phone's build" if phone else LIGHT_CHOICE_TEST], LIGHT_CHOICE_TEST, "corners %d %s" % (number, name),
              settings, folder) for number, (name, phone, settings, _) in enumerate(CORNER_CHOICES)]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = list(pool.map(lambda job: run_with_light(*job, log), jobs))
    if all(headless_fallback(result) and not result["faults"] for result in got):
        report.append("%s: NOT RUN: no Vulkan here" % title)
        return 0
    wrong, good = [], 0
    for (test, name, _), result in zip(runs, got):
        missing = "" if result["way"] == LIGHT_CHOSEN else ", not in the lighter way"
        passed, failures = check_results(result, result["faults"], missing)
        if test == LIGHT_DEPTH_TEST and passed != 4:
            failures.append("expected four equality checks on z, w, partial clears and memory writes")
        good += passed
        wrong.extend("%s, %s: %s" % (test, name, failure) for failure in failures)
    for (what, _, _, wanted), result in zip(LIGHT_CHOICES, got[len(runs):]):
        if result["way"] != wanted or result["status"] != 0:
            wrong.append("%s: exit %s, its line on the way of shading: %s" % (what, result["status"], result["way"]))
    for (what, _, _, wanted), result in zip(CORNER_CHOICES, got[len(runs) + len(LIGHT_CHOICES):]):
        if result["corners"] != wanted or result["status"] != 0 or result["faults"]:
            wrong.append("%s: exit %s, corners: %s, reports: %s" % (
                what, result["status"], result["corners"], result["faults"][:2]))
    report.append("%s: %d runs, %d checks pass; %d kinds of card choose their way and %d their corners; %d wrong" % (
        title, len(runs), good, len(LIGHT_CHOICES), len(CORNER_CHOICES), len(wrong)))
    report.extend("  FAIL the lighter way: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_told_test(objs, log, report):
    """Run TOLD_TEST in each of TOLD_RUNS. Return 0 when the log has each run's lines, the test's own checks pass and
    the backend reported at startup matches the table.
    Unexpected layer notices and loader reports also fail the test. Skip with 0 if every run falls back cleanly."""
    folder = build_watch("told", log, report)
    lacking = build_watch("told-lacking", log, report, TOLD_LACKS)
    exe = build_test(TOLD_TEST, objs, log)
    if None in (folder, lacking, exe):
        report.append("what a player is told (%s): did not build" % TOLD_TEST)
        return 1
    empty = OUT / "told-empty"
    empty.mkdir(parents=True, exist_ok=True)
    (empty / "libvulkan.so.1").write_bytes(b"")

    def one(job):
        name, settings = job[:2]
        env = test_settings.fresh()
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_GRAPHICS="vulkan", WATCH_ADDED="")
        env.setdefault("LP_NUM_THREADS", "2")
        first = empty if "empty" in settings else lacking if "lacks" in settings else folder
        kept = folder / (name.replace(" ", "-") + ".log")
        kept.unlink(missing_ok=True)
        env["LD_LIBRARY_PATH"] = watch_library_path(first, env)
        env["WATCH_LOG"] = str(kept)
        env.update((key, value) for key, value in settings.items() if key not in ("empty", "lacks"))
        result = run_built(exe, log, env, "told-" + name.replace(" ", "-"))
        return dict(result, faults=watch_reports(kept))
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = list(pool.map(one, TOLD_RUNS))
    if all(headless_fallback(result) and not result["faults"] for result in got):
        report.append("what a player is told (%s): NOT RUN: no Vulkan here" % TOLD_TEST)
        return 0
    wrong, good = [], 0
    for (name, _, told, draws), result in zip(TOLD_RUNS, got):
        lines = result["output"].splitlines()
        said = [line[len("stderr: "):] for line in lines if line.startswith("stderr: ")]
        passed, failures = check_results(result)
        good += passed
        wrong.extend("%s: %s" % (name, failure) for failure in failures)
        wrong += ["%s: the log has no line with '%s'" % (name, part) for part in told
                  if not any(part in line for line in said)]
        if any(TOLD_LAYERS in line for line in said) != any(TOLD_LAYERS in part for part in told):
            wrong.append("%s: the log names layers where none of another program's are" % name)
        wrong += ["%s: %s" % (name, line) for line in result["faults"]]
        if not any(line.startswith("backend vulkan" if draws else "backend headless") for line in lines):
            wrong.append("%s: %s" % (name, "no card drew" if draws else "the processor did not draw instead"))
    report.append("what a player is told when the drawing cannot start as asked (%s): %d runs, %d lines of the log "
                  "held, %d checks pass, %d wrong" % (TOLD_TEST, len(got), sum(len(run[2]) for run in TOLD_RUNS), good,
                                                     len(wrong)))
    report.extend("  FAIL told: %s" % line for line in wrong)
    return 1 if wrong else 0


def rule_key(rule, card):
    """Identify one run regardless of the order of the card settings or the result being checked."""
    return rule, tuple(sorted(card.items()))


def run_rules_test(_objs, log, report):
    """Check that the stand-in for the Vulkan loader reports broken rules and stays silent when all are kept.
    Run each distinct case and card in RULES once and check every expected report.
    Return 0 if the checks pass or Vulkan is unavailable."""
    folder = build_watch("rules", log, report)
    src = GRAPHICS / RULES_TEST
    exe = OUT / src.stem
    if folder is None:
        return 1
    obj = OUT / (src.stem + ".o")
    p = run(RUNTIME_CC + ["-c", src.relative_to(ROOT).as_posix(), "-o", str(obj)], log)
    if p.returncode == 0 and not p.stderr.strip():
        p = run(LINK + [str(obj), "-ldl", "-lpthread", "-o", str(exe)], log)
    if p.returncode != 0 or p.stderr.strip():
        report.append("%s: did not build cleanly: %s" % (RULES_TEST, p.stderr.strip()[-1500:]))
        return 1
    runs = sorted({rule_key(rule, card) for rule, card, _ in RULES})

    def one(job):
        rule, card = job
        env = test_settings.fresh()
        env.setdefault("LP_NUM_THREADS", "2")
        kept = folder / ("%s-%s.log" % (rule, "-".join(value for _, value in card) or "plain"))
        kept.unlink(missing_ok=True)
        env.update(dict(card), WATCH_LOG=str(kept),
                   LD_LIBRARY_PATH=watch_library_path(folder, env))
        output, errors, state = run_test_program([exe, rule], env)
        log.append("$ %s %s\n%s%s" % (exe, rule, output, errors))
        found = watch_lines(kept)
        return {"output": output, "status": state, "faults": [line for line in found if line.startswith("REPORT ")]}
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(runs, pool.map(one, runs)))
    unavailable = {"could not: no Vulkan loader", "could not: no instance", "could not: no card"}
    if got and all(result["status"] == 2 and unavailable.intersection(result["output"].splitlines())
                   for result in got.values()):
        report.append("the rules the stand-in holds (%s): NOT RUN: no Vulkan here" % RULES_TEST)
        return 0
    wrong = []
    for rule, card, told in RULES:
        key = rule_key(rule, card)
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
