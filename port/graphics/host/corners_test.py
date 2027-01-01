"""Compare the own, shared and chip methods of supplying triangle corners for lighter shading.
Check vertex results, depth, buffer limits and all 11 finished pictures, byte for byte, on 64-bit Linux
with llvmpipe and the Vulkan validation layer.

    python3 port/graphics/host/corners_test.py
"""

from pathlib import Path
import subprocess
import sys

GRAPHICS = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(GRAPHICS), str(GRAPHICS.parent)]

import card_tests
import test as graphics_tests
import test_settings

OUT = card_tests.OUT / "corners"
MODES = ("own", "shared", "chip")  # order of PORT_VK_OWN through PORT_VK_CHIP


def build():
    if not graphics_tests.write_game_program():
        sys.exit("Could not read the built-in vertex program")
    log = []
    programs, error = card_tests.build_layer_tests(log, tests=("pixel_test.cpp",), place=OUT.name,
                                                    more=("-DPORT_TEST_CORNERS",))
    if error:
        sys.exit("".join(line for line in log if "error:" in line) + error)
    # The test includes the backend so it can switch methods between draws in one pass.
    objects = sorted(o for o in (OUT / "obj").glob("*.o") if o.name != "graphics_graphics_vulkan.o")
    subprocess.run([*card_tests.LAYER_CC, "-I", OUT / "platform", GRAPHICS / "host/corners_test.c", *objects,
                    "-Wl,--wrap=port_shader_end,--wrap=port_spirv_head,--wrap=port_declare_corners",
                    "-no-pie", "-lm", "-ldl", "-lpthread", "-o", OUT / "corners_test"], check=True)
    watch = sorted((GRAPHICS / "host").glob("vulkan_watch*.c"))
    subprocess.run(["clang", "-std=gnu99", "-O1", "-shared", "-fPIC", *watch, "-ldl", "-lpthread",
                    "-o", OUT / "libvulkan.so.1"], check=True)
    return programs["pixel_test.cpp"]


def corner_environment(**settings):
    # Keep allocations below 4 GB so the game's 32-bit addresses still fit.
    return test_settings.fresh(MALLOC_ARENA_MAX="1", MALLOC_MMAP_MAX_="0", HALO2_PORT_RASTER_THREADS="2", **settings)


def run(program, mode, *args, watch=None, **settings):
    """Run the program in this corner mode with command-line arguments args. End the script on failure.
    watch names a simulated card whose loader checks the calls. Otherwise the validation layer checks them.
    With PORT_LAYER_WRONG, check only that the layer reports a deliberately invalid call.
    """
    env = corner_environment(HALO2_PORT_GRAPHICS="vulkan", LP_NUM_THREADS="2",
                             HALO2_PORT_VULKAN_DEVICE=card_tests.SOFTWARE_VULKAN_DEVICE,
                             HALO2_PORT_VERTEX_CODE="0", HALO2_PORT_PIXEL_CODE="0", HALO2_PORT_DRIVER_CODE="0",
                             HALO2_PORT_VULKAN_LIGHT="1", HALO2_PORT_VULKAN_CORNERS=mode, HALO2_PORT_SHAPES="0",
                             HALO2_PORT_VULKAN_RING_PARTS="0", **settings)
    if watch:
        path = card_tests.fresh_watch_log(OUT, program.name, watch)
        env.update(HALO2_PORT_VULKAN_DEVICE="watch", HALO2_PORT_VULKAN_RING_PARTS="1", WATCH_CARD=watch,
                   WATCH_LOG=str(path), WATCH_JOINS="1", WATCH_SMALL_CORNERS="1",
                   LD_LIBRARY_PATH=card_tests.watch_library_path(OUT, env))
    else:
        env.update(VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation", VK_KHRONOS_VALIDATION_VALIDATE_SYNC="1",
                   VK_LAYER_ENABLES="VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT")
    tag = "-".join([mode, *args, watch or "validation"])
    result = card_tests.run_built(program, [], env, tag, words=args)
    output = result["output"]
    if "PORT_LAYER_WRONG" in settings:
        if not card_tests.LAYER_MESSAGE.search(output):
            if result["status"] not in (0, card_tests.LAYER_NO_CARD):
                sys.exit(f"Validation probe exited with {result['status']} without a layer report")
            print("NOT RUN: no layer here that reports a wrong call")
            sys.exit(graphics_tests.NOT_RUN)
        print("PASS the validation layer detected the invalid call")
        return
    if watch and "TOTAL reports 0," not in path.read_text():
        sys.exit(path.read_text())
    passed, failures = card_tests.check_results(result)
    if failures or not passed or "graphics: corners: " + mode not in output or card_tests.LAYER_MESSAGE.search(output):
        sys.exit(output + "\n" + str(failures))
    print(f"PASS {program.name} {tag} ({passed})")
    if not args and program.name == "corners_test":
        print(output.split("stderr:")[0].strip())


def missing_picture_path(pixels):
    for tag, value in (("path-missing", None), ("path-empty", "")):
        env = corner_environment()
        env.pop("PIXEL_TEST_PICTURES", None)
        if value is not None:
            env["PIXEL_TEST_PICTURES"] = value
        result = card_tests.run_built(pixels, [], env, tag)
        failed = [line for line in result["output"].splitlines() if line.startswith("FAIL ")]
        if result["status"] != 1 or len(failed) != 1 or not failed[0].startswith("FAIL pixel PIXEL_TEST_PICTURES"):
            sys.exit(f"Expected one failed check for PIXEL_TEST_PICTURES={value!r}, exit {result['status']}: {failed}")
    print("PASS missing and empty picture paths reported")


def main():
    test_settings.own(OUT / "root")
    pixels = build()
    missing_picture_path(pixels)
    corners = OUT / "corners_test"
    run(corners, "chip", PORT_LAYER_WRONG="1")
    for mode in MODES:
        run(corners, mode)
    for depth in ("d32", "d24"):
        for first in MODES:
            for index, second in enumerate(MODES):
                run(corners, first, str(index), depth)
                print(f"  {first} then {second}, 4096 samples passed EQUAL")
    for card in ("mali-old", "adreno"):
        run(corners, "chip", "ring", watch=card)

    reference = None
    for mode in MODES:
        path = OUT / (mode + ".raw")
        path.unlink(missing_ok=True)
        run(pixels, mode, PIXEL_TEST_PICTURES=str(path))
        frames = path.read_bytes()
        if len(frames) != 11 * 640 * 480 * 4:
            sys.exit(f"{mode} did not save all 11 pictures")
        if reference is None:
            reference = frames
        elif frames != reference:
            at = next(i for i, (a, b) in enumerate(zip(reference, frames)) if a != b)
            sys.exit(f"{mode} differs from own at byte {at} of the 11 pictures")
    print("PASS all 11 pictures identical in own, shared and chip")


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    main()
