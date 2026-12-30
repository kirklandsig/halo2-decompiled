"""Compare the model limits, passes and pixels with the original choices on 64-bit Linux.

    python3 -B port/graphics/host/model_detail_test.py
"""

from collections import namedtuple
import csv
from pathlib import Path
import subprocess
import sys

GRAPHICS = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(GRAPHICS), str(GRAPHICS.parent)]

import card_tests
import test_settings

OUT = card_tests.OUT / "model-detail"
# The fields printed by model_detail_test.cpp, in order. Keep the exact hexadecimal scales.
Rules = namedtuple("Rules", "model_limit material_scale object_scale share split shadows "
                            "before_lights after_lights glow placements")


def build():
    # This part of the renderer needs no 32-bit records. Compile the actual switch
    # with and without the port macros, both against the same 64-bit graphics device.
    source = (card_tests.ROOT / "src/rendering/render_lights_shadows_sky.cpp").read_text()
    scales = source.index("#define k_single_view_detail_scale")
    globals_start = source.index("long g_render_object_detail_level_limit;")
    end = source.index("\n}", source.index("void render_set_split_screen_detail(")) + 2
    scales_end = source.index("\n", source.index("real g_render_detail_scale =", scales))
    (OUT / "model_detail_rules.h").write_text(source[scales:scales_end] + "\n" + source[globals_start:end] + "\n")
    console = OUT / "console.cpp"
    console.write_text('#undef GAME_BUILD\n#include "host/model_detail_test.cpp"\n')
    port = GRAPHICS / "host/model_detail_test.cpp"
    log = []
    programs, error = card_tests.build_layer_tests(log, tests=(console, port), place=OUT.name,
                                                   more=("-I" + str(OUT), "-Iinclude/base", "-Iinclude/rendering"))
    if error:
        sys.exit("".join(line for line in log if "error:" in line) + error)
    return programs[console], programs[port]


def picture(program, views, detail=None, full_materials=False):
    frame, times = OUT / "frame.bmp", OUT / "times.tsv"
    frame.unlink(missing_ok=True)
    times.unlink(missing_ok=True)
    env = test_settings.fresh(HALO2_PORT_GRAPHICS="software", HALO2_PORT_RASTER_THREADS="1",
                              HALO2_PORT_VERTEX_CODE="0", HALO2_PORT_PIXEL_CODE="0",
                              HALO2_PORT_FRAME_FILE=str(frame), HALO2_PORT_GRAPHICS_TIMES=str(times))
    if detail is not None:
        env["HALO2_PORT_MODEL_DETAIL"] = detail
    if full_materials:
        env["HALO2_PORT_SPLIT_SCREEN_DETAIL"] = "1"
    state = subprocess.check_output([program, str(views)], env=env, text=True)
    with times.open() as rows:
        counts = next(csv.DictReader(rows, delimiter="\t"))
    return Rules(*state.split()), frame.read_bytes(), int(counts["triangles"]), int(counts["draws"])


def main():
    test_settings.own(OUT / "root")
    console, port = build()
    originals = {views: picture(console, views) for views in range(1, 5)}
    if len({pixels for _, pixels, _, _ in originals.values()}) != 3:
        sys.exit("The scene must distinguish all three levels of detail")
    # Each wheel or shadow takes one draw with one triangle per side. One view draws
    # 16 + 16 + 16 triangles. Without the shadow, two or three views draw 8 + 16 and four draw 4 + 16.
    for views, counts in enumerate([(48, 3), (24, 2), (24, 2), (20, 2)], start=1):
        if originals[views][2:] != counts:
            sys.exit(f"Unexpected triangle and draw counts for {views} views: {originals[views][2:]}")
    # Match a single view to the original rules for this many views. Two and three share a model limit.
    simpler = [("three", 2), ("four", 4)]
    for detail, reference_views_for_solo in [(None, 1), ("", 1), ("full", 1), ("fourth", 1), *simpler]:
        for views in originals:
            expected = originals[reference_views_for_solo if views == 1 else views]
            actual = picture(port, views, detail)
            if actual != expected:
                sys.exit(f"Mismatch for {detail!r} with {views} views, got {actual[0]}, expected {expected[0]}")
            if views == 1:
                print(f"{detail!r}: {actual[2]} triangles, {actual[3]} draws")
    print("PASS all limits, passes and pixels match the original choices for one to four views")

    # Full materials change only the scale. The wheels and shadows still follow the model rules.
    single_view = originals[1][0]
    for detail, reference_views_for_solo in simpler:
        for views in originals:
            state, pixels, triangles, draws = originals[reference_views_for_solo if views == 1 else views]
            expected = state._replace(material_scale=single_view.material_scale)
            actual = picture(port, views, detail, full_materials=True)
            if actual != (expected, pixels, triangles, draws):
                sys.exit(f"Mismatch for {detail!r} and full materials (views={views}), "
                         f"got {actual[0]}, expected {expected}")
    print("PASS simpler models keep full material detail when requested for one to four views")


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    main()
