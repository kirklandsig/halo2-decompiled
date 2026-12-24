#!/usr/bin/env python3
"""Runs the game's assembly blocks beside the calls of plain C bodies that
stand for them on a processor that is not an x86 (port/compat/x86_in_c.h), on
this machine's processor, and compares every answer bit for bit.

The blocks are read from the game's source and the calls from
port/compat/not_x86/source.py, so that what is compared is what the game runs:
BLOCKS names the file and the function each is in. x86_in_c_test_blocks.h has a
function around each block, with the variables it names. The calls that a line
of that program names and this test does not are the time stamp counter's
(port/runtime/time_stamp_test.cpp) and two products in plain C. A second
program does the same for the vector calls of the port's own C files
(port/compat/not_x86/emmintrin.h), beside the processor's instructions.

    python3 port/compat/x86_in_c_test.py [--inputs N] [--every] [--arm]

--inputs: how many inputs each body gets (default 1000000).
--every: also every one of the 2^32 floats, for the bodies that take one float
(some minutes on six threads).
--arm: also the same two programs built for 32-bit ARM, with the calls alone,
and run in an emulator; each call's answers are held against the PC's by a sum
over all inputs. It needs clang and a 32-bit C library, and no game data;
--arm also lld, qemu-arm and an ARM C library."""

import argparse
import concurrent.futures
import importlib.util
import platform
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
OUT = ROOT / "build" / "port" / "x86-in-c"
TEST = "port/compat/x86_in_c_test.cpp"
VECTORS = "port/compat/vectors_test.c"

# the name the test gives a block: the game's file, the function it is in, and
# which of the function's blocks (most have one; the blocks right behind it go with it)
BLOCKS = {
    "real_to_long": ("include/x87_round.h", "real_to_long", 0),
    "real_truncate": ("include/real_math_types.h", "real_truncate", 0),
    "floor_to_long": ("include/floor_to_long.h", "floor_to_long_inline", 0),
    "floor_016ae0": ("src/shader_pass_parameters.cpp", "real_floored_to_long", 0),
    "floor_texture": ("src/render_filters_and_visibility.cpp", "texture_floor", 0),
    "floor_180b60": ("src/decal_cluster_spread.cpp", "float_to_int_down", 0),
    "inverse_sqrt_02b400": ("src/view_projection_and_weather.cpp", "particle_inverse_sqrt", 0),
    "inverse_sqrt_249170": ("src/particle_spawn_parameters.cpp", "particle_inverse_sqrt", 0),
    "inverse_sqrt_13b390": ("src/tag_function.cpp", "square_root_ratio_approximate", 0),
    "highest_bit": ("src/bitset.cpp", "highest_set_bit", 0),
    "first_bit": ("src/render_visibility_lists.cpp", "first_set_bit", 0),
    "inverse_sqrt": ("include/reciprocal_normalize.h", "inverse_sqrt_2b96", 0),
    "pack_color4f": ("src/color_packing.cpp", "pack_color4f", 0),
    "pack_color3f": ("src/color_packing.cpp", "pack_color3f", 0),
    "pack_alpha3f": ("src/color_packing.cpp", "pack_alpha_and_color3f", 0),
    "pack_alpha": ("src/color_packing.cpp", "pack_alpha", 0),
    "ribbon_pixel": ("src/contrail_rendering.cpp", "ribbon_pixel", 0),
    "pixel32": ("src/tag_function.cpp", "pixel32_interpolate", 0),
    "checksum": ("src/checksum_mmx.cpp", "checksum_buffer_mmx", 0),
    "dot9": ("src/fullscreen_passes.cpp", "block_dot_product9", 0),
    "distance": ("src/collision_bsp_queries.cpp", "point3f_distance_squared", 0),
    "points": ("src/matrix_products.cpp", "matrix4x3_apply_to_point_array", 0),
    "product": ("src/matrix_products.cpp", "matrix4x3_concatenate", 0),
    "to_matrix": ("src/matrix4x3.cpp", "matrix4x3_to", 0),
    "between": ("src/animation_channel_decoders.cpp", "animation_codec_blend_screen_rotation_interpolate", 0),
    "load_first": ("src/animation_graph_lookups.cpp", "first_frame_rotation_unpack", 0),
    "load_node": ("src/animation_node_sampling.cpp", "quantized_transform_decompress", 0),
    "shorter": ("src/animation_node_sampling.cpp", "quaternion_blend", 0),
    "multiply": ("src/animation_node_sampling.cpp", "quaternion_multiply", 0),
}


# a program for 32-bit ARM Linux, as the port's own C files are built for it (port/compat/not_x86/README.md)
ARM_CC = ["--target=arm-linux-gnueabihf", "-fuse-ld=lld", "-mfpu=vfpv3", "-fsigned-char"]
ARM_ROOT = "/usr/arm-linux-gnueabihf"


def arm_run():
    """The words in front of an ARM program: none on an ARM PC, the emulator with the ARM C library on another."""
    if platform.machine().startswith(("arm", "aarch64")):
        return []
    emulator = shutil.which("qemu-arm") or shutil.which("qemu-arm-static")
    if not emulator or not Path(ARM_ROOT, "lib", "libc.so.6").exists():
        sys.exit("--arm: needs qemu-arm and the ARM C library in %s (Debian and Ubuntu: qemu-user, libc6-dev-armhf-cross, "
                 "libstdc++-13-dev-armhf-cross)" % ARM_ROOT)
    return [emulator, "-L", ARM_ROOT]


def without_comments(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", " ", text, flags=re.S)


def block(path, function, index):
    """The text between the braces of a function's assembly block. The
    function is found by its body: its name, its parameters and a brace."""
    text = without_comments((ROOT / path).read_text())
    start = re.search(r"\b%s\s*\([^;{}]*\)\s*\{" % re.escape(function), text)
    if not start:
        sys.exit("%s: no function %s with a body" % (path, function))
    found = re.compile(r"\b__asm\s*\{[^}]*\}(?:\s*__asm\s*\{[^}]*\})*").findall(text, start.end())
    if len(found) <= index:
        sys.exit("%s: %s has no assembly block" % (path, function))
    return found[index]


def source_program():
    spec = importlib.util.spec_from_file_location("not_x86_source", ROOT / "port" / "compat" / "not_x86" / "source.py")
    source = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(source)
    return source


def call(source, path, function, block):
    """What stands in the block's place in a build for another processor."""
    found = [new for file, _, pattern, new in source.WHOLE if file == path and function in pattern]
    if found:
        return found[0]
    text = source.short_form([" ".join(line.split()) for line in block[block.index("{") + 1:block.rindex("}")].split("\n")
                              if line.strip()])
    text = text or source.CALLS.get((path, function)) or source.CALLS.get((path, None))
    if not text:
        sys.exit("port/compat/not_x86/source.py has no call for %s, %s" % (path, function))
    return text


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--inputs", type=int, default=1000000)
    ap.add_argument("--every", action="store_true")
    ap.add_argument("--arm", action="store_true")
    args = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    source = source_program()
    for name, where in BLOCKS.items():
        text, about = block(*where), "/* %s, %s */\n" % where[:2]
        (OUT / (name + ".inc")).write_text(about + text + "\n")
        (OUT / (name + ".call")).write_text(about + call(source, where[0], where[1], text) + "\n")
    # the macros with the ones they are made of: every line for the preprocessor from the first of them to the last
    header = (ROOT / "include" / "animation_channel_decoders.h").read_text()
    lines = re.findall(r"^[ \t]*#.*(?:\\\n.*)*", without_comments(header), re.M)
    of = [i for i, line in enumerate(lines) if "QUANTIZED_ROTATION" in line or "RECIPROCAL" in line]
    if not of or not lines[of[0] - 1].startswith("#if") or not lines[of[-1] + 1].startswith("#endif"):
        sys.exit("include/animation_channel_decoders.h: the macros are not where this test looks for them")
    lines = lines[of[0] - 1:of[-1] + 2]
    calls = [new for file, _, _, new in source.WHOLE if new.startswith("#define ")]
    (OUT / "macros.inc").write_text("\n".join(lines) + "\n")
    (OUT / "macros.call").write_text("\n".join(calls) + "\n")

    arm = arm_run() if args.arm else None

    def build_and_run(kind, level, processor):
        """One program: (its exit code, its lines, its answers' sums). kind: the bodies' or the vector calls'."""
        program = OUT / ("%s-%s-O%s" % (kind, processor, level))
        cmd = ["clang++", "-std=gnu++11", "-fms-extensions", "-fms-compatibility", "-fno-strict-aliasing", "-fwrapv",
               "-U__OPTIMIZE__", "-iquote", str(OUT), TEST, "-lpthread"] if kind == "bodies" else \
            ["clang", "-std=gnu99", "-frounding-math", VECTORS]
        cmd += ["-O" + level, "-ffp-contract=off", "-w", "-lm", "-o", str(program)]
        cmd += ARM_CC if processor == "arm" else ["--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-mstackrealign"] + \
            (["-fasm-blocks"] if kind == "bodies" else ["-mssse3"])
        built = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        if built.returncode:
            return built.returncode, built.stderr.splitlines(), []
        more = ["sums"] if kind == "vectors" else ["every"] * (args.every and level == "2" and processor == "pc")
        ran = subprocess.run((arm if processor == "arm" else []) + [str(program), str(args.inputs)] + more,
                             capture_output=True, text=True)
        lines = (ran.stdout + ran.stderr).splitlines()
        return ran.returncode, [x for x in lines if not x.startswith("  sum ")], [x for x in lines if x.startswith("  sum ")]

    failed = False
    names = {"bodies": "every body answers as its block", "vectors": "every vector call as its instruction"}
    jobs = [(kind, level, processor) for kind in names for level in ("0", "2") for processor in ["pc"] + ["arm"] * args.arm]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        ended = dict(zip(jobs, pool.map(lambda job: build_and_run(*job), jobs)))
    for (kind, level, processor), (code, lines, sums) in ended.items():
        if processor == "pc":
            print("-O%s: %s" % (level, names[kind] if code == 0 else "FAILED (status %d)" % code))
            print("\n".join(lines))
            failed |= code != 0
            continue
        pc = [x for x in ended[kind, level, "pc"][2] if x.split()[1] != "xmmintrin.h"]
        other = [x for x, y in zip(sums, pc) if x != y]
        good = code == 0 and pc and len(sums) == len(pc) and not other
        print("-O%s on ARM: %s" % (level, "%d of %d sums are the PC's (%s)" % (len(pc), len(pc), kind) if good else
                                   "FAILED (status %d, %d sums of %d)" % (code, len(sums), len(pc))))
        if not good:
            print("\n".join(lines[:30] + other))
            failed = True
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
