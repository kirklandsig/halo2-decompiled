#!/usr/bin/env python3
"""port/compat/not_x86/source.py: the game's source as a processor that is not an x86 can compile it.

    python3 port/compat/not_x86/source.py OUT [--list]

The game's source holds some 130 blocks of x86 assembly, and it is kept as it was written. A compiler for another
processor refuses each block. So this program reads src/ and include/, puts in the place of each block the call of the C
body that does the same (port/compat/x86_in_c.h, which x86_in_c_test.py holds against the blocks), and writes the files
that changed to OUT. The compiler is told by OUT/overlay.yaml (clang's -ivfsoverlay) to read those in the place of the
source's own: every #include finds them, and messages and __FILE__ name the source's file. Lines keep their numbers.

port/probe.py does this by itself for its ARM targets, so port/link.py's command has it too.

How a block finds its call:
- the short forms by their instructions (short_form): rounding, the breakpoint, the lowest set bit, the counter;
- the others by the function they stand in (CALLS), one line for each;
- a function or a macro that is all assembly by its own text (WHOLE).
A block that none of these knows is an error that names its file and line: a new block in the source is never left out
silently, and a line here that no longer finds its block is an error too.

VOLATILE is the second list: members that another thread writes and that the game reads as plain memory. An x86 shows
one thread's writes to another in their order. ARM does so for a volatile member alone (with -fms-volatile, which
port/probe.py gives), so there the member is declared volatile, or read as one where the source hands out its address.

KINDS is the third: a call through a class whose declaration is not the function's, in a way that only an x86 lets
pass. It hands floats and whole numbers over on the stack alike; ARM has registers for each kind, and the function would
find other values in its own. And a function that returns a small class writes it where a hidden pointer says, which an
x86 function also returns as a number; ARM's does not. A record by value lies on the stack in an x86 whether its class
has a constructor for copies or not; on ARM the one goes as an address and the other in registers, so a caller and a
function whose classes differ in that do not understand each other.

--list prints every place, with what stands there instead. The exit status is 0 when every block has its call."""

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]

# (file, function): the call, for one block. No function: the file's only block that has no short form
CALLS = {
    ("include/real_math_types.h", "real_truncate"): "return x86_cvttss2si(x);",
    ("include/floor_to_long.h", "floor_to_long_inline"): "return x86_floor(value, g_math_real_zero);",
    ("src/shader_pass_parameters.cpp", "real_floored_to_long"): "return x86_floor(value, g_math_real_zero);",
    ("src/render_filters_and_visibility.cpp", "texture_floor"): "return x86_floor(value, g_math_real_zero);",
    ("src/decal_cluster_spread.cpp", None): "return x86_floor(value, g_math_real_zero);",
    ("src/bitset.cpp", "highest_set_bit"): "result = x86_bsr(value, result);",
    ("src/render_visibility_lists.cpp", "first_set_bit"): "result = x86_bsf(mask, -1);",
    ("include/reciprocal_normalize.h", "inverse_sqrt_2b96"): "inverse = x86_rsqrtss(squared);",
    ("src/view_projection_and_weather.cpp", "particle_inverse_sqrt"): "result = x86_rsqrtss(magnitude);",
    ("src/particle_spawn_parameters.cpp", "particle_inverse_sqrt"): "inverse = x86_rsqrtss(squared);",
    ("src/tag_function.cpp", "square_root_ratio_approximate"): "reciprocal = x86_rsqrtss(denominator);",
    ("src/tag_function.cpp", "pixel32_interpolate"): "return x86_pixel32_interpolate(t, second, first, g_tag_function_color_blend_scale);",
    ("src/contrail_rendering.cpp", "ribbon_pixel"): "pixel = x86_pack_color4f(&color->alpha, scale);",
    ("src/color_packing.cpp", "pack_color4f"): "pixel = x86_pack_color4f(&color->alpha, scale);",
    ("src/color_packing.cpp", "pack_color3f"): "pixel = x86_pack_color3f(&color->red, scale);",
    ("src/color_packing.cpp", "pack_alpha_and_color3f"):
        "pixel = x86_pack_color3f(&color->red, scale) | x86_pack_alpha(alpha, scale);",
    ("src/color_packing.cpp", "pack_alpha"): "pixel = x86_pack_alpha(alpha, scale);",
    ("src/checksum_mmx.cpp", "checksum_buffer_mmx"): "return x86_checksum(buffer, buffer_size);",
    ("src/fullscreen_passes.cpp", "block_dot_product9"): "result = x86_dot9(a, b);",
    ("src/collision_bsp_queries.cpp", "point3f_distance_squared"): "distance_squared = x86_distance_squared(&first_point->x, &second_point->x);",
    ("src/matrix4x3.cpp", "matrix4x3_to"):
        "x86_orientation_to_matrix(orientation->rotation.n, epsilon, g_math_real_one, &out->scale);",
    ("src/animation_channel_decoders.cpp", "animation_codec_blend_screen_rotation_interpolate"):
        "x86_rotation_between(a->n, b->n, t, result->n);",
    ("src/animation_graph_lookups.cpp", "first_frame_rotation_unpack"): "x86_rotation_load(a, (real *)transform);",
    ("src/animation_node_sampling.cpp", "quantized_transform_decompress"): "x86_rotation_load(a, (real *)result);",
    ("src/animation_node_sampling.cpp", "quaternion_blend"): "x86_rotation_blend_shorter(destination->n, source->n, fraction);",
    ("src/animation_node_sampling.cpp", "quaternion_multiply"): "x86_rotation_product(a->n, b->n, result->n);",
    ("src/matrix_products.cpp", "matrix4x3_apply_to_point_array"):
        "x86_transform_points(&matrix->scale, count, &source->x, &destination->x);"
        " return (long)((byte *)destination - (byte *)source);",
    # writes the processor's caches back for a graphics chip that reads memory by itself: nothing here to do
    ("src/render_pass_states.cpp", None): ";",
    # the console build's side of two functions that the port has in C already
    ("src/sound_dsp_fixed_point.cpp", "sound_dsp_scale_negative_fraction"): "return (double)fraction * g_sound_dsp_fixed24_negative_scale;",
    ("src/sound_dsp_fixed_point.cpp", "sound_dsp_scale_positive_fraction"): "return (double)fraction * g_sound_dsp_fixed24_positive_scale;",
    ("include/havok_timer_marks.h", None): "time = (unsigned long)x86_rdtsc();",
    ("include/texture_cache_allocation_retry.h", None): "return x86_rdtsc();",
    ("src/pending_message_requests.cpp", None): "return x86_rdtsc();",
    ("src/timing_counters_and_fixups.cpp", None): "return x86_rdtsc();",
    ("src/havok_processor_clock.cpp", None): "ticks = x86_rdtsc();",
}

# (file, how often it is there, a pattern of the whole text, what stands there instead)
WHOLE = [
    ("include/animation_channel_decoders.h", 1, r"^#define QUANTIZED_ROTATION_BLEND\(.*(?:\\\n.*)*$",
     "#define QUANTIZED_ROTATION_BLEND(a, b, t0, t1, result) x86_rotation_blend((a), (b), (t0), (t1), (real *)(result))"),
    ("include/animation_channel_decoders.h", 1, r"^#define QUANTIZED_ROTATION_LOAD\(.*(?:\\\n.*)*$",
     "#define QUANTIZED_ROTATION_LOAD(a, result) x86_rotation_load((a), (real *)(result))"),
    ("include/animation_channel_decoders.h", 2, r"^#define RECIPROCAL\(.*(?:\\\n.*)*$",
     "#define RECIPROCAL(r, x) (r) = x86_rcpss(x)"),
    # a function without a frame of its own: its two pointers come in registers
    ("src/matrix_products.cpp", 1, r"^__declspec\(naked\) int __fastcall matrix4x3_concatenate\([^{]*\{\n(?:[^}\n].*\n|\n)*\}$",
     "int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result)"
     " { x86_transform_product(&a->scale, &b->scale, &result->scale); return (long)result; }"),
]

# (file, the text as it stands, the same with the member read as volatile)
VOLATILE = [
    # the copying of a map: the file thread sets it once the size and the bytes are there
    ("include/cache_copy_globals.h", "\tbool done;\n", "\tvolatile bool done;\n"),
    # a music decoder's packets: the sound's thread sets each when its bytes are there
    ("src/sound_stream_codecs.cpp", "if (m_packet_status[index] != XMEDIAPACKET_STATUS_PENDING)",
     "if (((volatile dword *)m_packet_status)[index] != XMEDIAPACKET_STATUS_PENDING)"),
]

# (file, the text as it stands, the same as the called function has it)
KINDS = [
    # the shape under a placed one: its tolerance is a float in every class that has the function
    ("src/havok_transform_shape_bounds.cpp",
     "\tvirtual void slot6(s_extent_transform const *transform, long tolerance, long bounds) = 0;\n",
     "\tvirtual void slot6(s_extent_transform const *transform, float tolerance, long bounds) = 0;\n"),
    ("src/havok_transform_shape_bounds.cpp", "\ttarget->slot6(&combined, tolerance, bounds);\n",
     "\ttarget->slot6(&combined, *(float const *)&tolerance, bounds);\n"),
    # the collision filter's answer is a small class, which the function writes where the first argument points
    ("src/havok_tree_overlap.cpp", "if (((s_flag_byte *)((s_havok_penetration_query_input const *)input)->filter->allowed("
     "&allowed, input, a, b, container, *key))->is_set())",
     "if (((s_flag_byte *)(((s_havok_penetration_query_input const *)input)->filter->allowed("
     "&allowed, input, a, b, container, *key), &allowed))->is_set())"),
    # a record of one byte by value: two files give its class a copying constructor, and the compiler then hands over the
    # address of a copy. The files with the functions have none, and take the value itself
    ("src/havok_world_creation.cpp",
     " s_havok_world_option(s_havok_world_option const &other) : is_enabled(other.is_enabled) {}\n", "\n"),
    ("src/havok_world_object_dispatch.cpp",
     "\ts_havok_world_option(s_havok_world_option const &other) : is_enabled(other.is_enabled) {}\n", "\n"),
]

SKIPPED = re.compile(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/', re.S)


def without_comments(text):
    """the text with its comments blanked, every character in its place"""
    return SKIPPED.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)) if m.group(0)[0] == "/" else m.group(0), text)


def blocks(code):
    """(start, end, [instructions]) of each run of assembly statements with nothing between them"""
    out, at, word, brace = [], 0, re.compile(r"\b_?_asm\b"), re.compile(r"\s*\{")
    while True:
        m = word.search(code, at)
        if not m:
            return out
        k = brace.match(code, m.end())
        if k:
            end = code.index("}", k.end())
            body = code[k.end():end]
            end += 1
        else:
            end = code.index("\n", m.end())
            other = word.search(code, m.end(), end)
            if other:
                end = other.start()
            body = code[m.end():end]
        lines = [" ".join(line.split()) for line in re.split(r"[\n;]|\\\n", body)]
        found = [line.rstrip("\\ ") for line in lines if line.rstrip("\\ ") and not line.startswith("#")]
        if out and not code[out[-1][1]:m.start()].strip(" \t\n\\"):
            out[-1] = (out[-1][0], end, out[-1][2] + found)
        else:
            out.append((m.start(), end, found))
        at = end


def function_around(code, at):
    """the name of the last function whose body begins before AT"""
    name = None
    for m in re.finditer(r"([~\w]+)\s*\([^;{}()]*(?:\([^()]*\)[^;{}()]*)*\)\s*(?:const\s*)?\{", code[:at]):
        if m.group(1) not in ("if", "while", "for", "switch"):
            name = m.group(1)
    return name


def short_form(instructions):
    """the call for a short run of instructions, or None"""
    split = [re.match(r"(\w+)\s*(.*)$", line) for line in instructions]
    if not all(split):
        return None
    words = [m.group(1).lower() for m in split]
    args = [re.sub(r"^[dq]word\s+ptr\s+", "", m.group(2).strip()) for m in split]
    if words == ["int"] and args == ["3"]:
        return "__debugbreak();"
    if words == ["fld", "fistp"]:
        return "x87_fistp(&(%s), %s);" % (args[1], args[0])
    if words == ["fld", "fld", "fmulp", "fistp", "shl"] and args[4].replace(" ", "") == args[3] + ",24":
        return "%s = x86_pack_alpha(%s, %s);" % (args[3], args[0], args[1])
    if words == ["bsf", "mov"] and args[0].startswith("ecx,") and args[1].endswith(", ecx"):
        return "%s = x86_bsf(%s, 0);" % (args[1].split(",")[0], args[0].split(",")[1].strip())
    if words == ["rdtsc", "mov"] and args[1].endswith(", eax"):
        return "%s = (unsigned long)x86_rdtsc();" % args[1].split(",")[0]
    return None


class Unknown(Exception):
    """what this program has no call for, one line for each place"""


def changed(name, text, places=None):
    """the text of the source file NAME without assembly. places: a list that gets (file, line, function, call)"""
    left, used, places = [], set(), [] if places is None else places

    def note(at, what, function=None):
        places.append((name, text.count("\n", 0, at) + 1, function, what))

    def same_lines(new, old):
        return new + "\n" * (old.count("\n") - new.count("\n"))

    for file, times, pattern, new in WHOLE:
        if file != name:
            continue
        found = list(re.finditer(pattern, text, re.M))
        if len(found) != times:
            left.append("%s: found %d times, not %d: %s" % (name, len(found), times, pattern))
            continue
        for m in found:
            note(m.start(), new)
        for m in reversed(found):
            text = text[:m.start()] + same_lines(new, m.group(0)) + text[m.end():]
    for file, old, new in VOLATILE + KINDS:
        if file != name:
            continue
        if text.count(old) != 1:
            left.append("%s: found %d times, not once: %s" % (name, text.count(old), old.strip()))
            continue
        note(text.index(old), new.strip())
        text = text.replace(old, new)
    code, edits = without_comments(text), []
    for start, end, instructions in blocks(code):
        function = function_around(code, start)
        key = (name, function) if (name, function) in CALLS else (name, None)
        call = short_form(instructions) or CALLS.get(key)
        if call is None:
            left.append("%s:%d: no call for this block, in %s: %s" % (
                name, text.count("\n", 0, start) + 1, function, " ; ".join(instructions)[:100]))
            continue
        if key in CALLS and call == CALLS[key]:
            if key in used:
                left.append("%s:%d: a second block for the one line of CALLS, in %s" % (
                    name, text.count("\n", 0, start) + 1, function))
                continue
            used.add(key)
        note(start, call, function)
        # in a macro each line but the last ends with a stroke, and the call stands on the first
        old = text[start:end]
        edits.append((start, end, call + "".join(" \\\n" if line.endswith("\\") else "\n"
                                                 for line in old.split("\n")[:-1])))
    for start, end, new in reversed(edits):
        text = text[:start] + new + text[end:]
    left += ["%s: no block left in %s for its line in CALLS" % (name, function or "it")
             for file, function in CALLS if file == name and (file, function) not in used]
    if left:
        raise Unknown("\n".join(left))
    return text


def write(out, root=ROOT, places=None):
    """the changed files and overlay.yaml in OUT, and the compiler's options that name them. Files that are right
    already are not touched, so that a build that looks at their dates makes nothing again"""
    root, out = Path(root), Path(out)
    names = {file for file, _ in CALLS} | {row[0] for row in WHOLE + VOLATILE + KINDS}
    left, roots = [], []

    def put(path, text):
        if not path.exists() or path.read_text(errors="surrogateescape") != text:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, errors="surrogateescape")

    for path in sorted([*root.glob("src/**/*.cpp"), *root.glob("src/**/*.h"), *root.glob("include/**/*.h")]):
        name, text = path.relative_to(root).as_posix(), path.read_text(errors="surrogateescape")
        names.discard(name)
        try:
            new = changed(name, text, places)
        except Unknown as unknown:
            left.append(str(unknown))
            continue
        if new != text:
            put(out / name, new)
            roots.append({"type": "file", "name": str(path), "external-contents": str((out / name).resolve())})
    left += ["%s: this program has a line for it, and it is not there" % name for name in sorted(names)]
    if left:
        raise Unknown("\n".join(left))
    put(out / "overlay.yaml", json.dumps({"version": 0, "use-external-names": False, "roots": roots}, indent=1) + "\n")
    return ["-ivfsoverlay", str((out / "overlay.yaml").resolve())]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out", help="the folder the changed files go to")
    ap.add_argument("--list", action="store_true", help="print every place and what stands there instead")
    args = ap.parse_args()
    places = []
    try:
        options = write(args.out, places=places)
    except Unknown as unknown:
        print(unknown)
        return 1
    if args.list:
        for file, line, function, call in places:
            print("%s:%d\t%s\t%s" % (file, line, function or "-", call))
    print("%d places in %d files; the compiler's options: %s" % (
        len(places), len({place[0] for place in places}), " ".join(options)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
