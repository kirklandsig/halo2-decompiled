"""Check the center-pixel report against the game's 32-bit render target table.

    python3 -B port/graphics/test_look_targets.py
"""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[2]
CLANG_32 = ["clang++", "-m32", "-std=c++11", "-fms-extensions", "-fsyntax-only", "-x", "c++", "-"]


def run_compiler(source, *options):
    return subprocess.run(CLANG_32 + list(options), cwd=ROOT, input=source, text=True, capture_output=True)


class LookTargetsTest(unittest.TestCase):
    def test_render_targets(self):
        if run_compiler("#include <string.h>\n").returncode != 0:
            self.skipTest("this system has no headers for 32-bit x86")
        # Compile both headers together. The host test itself has 64-bit pointers.
        source = """
#include "graphics_look.h"
#include "render_targets.h"

static_assert(LOOK_SCREEN_COPY == _render_target_screen_copy, "screen copy");
static_assert(LOOK_SECOND_SCREEN_COPY == _render_target_second_screen_copy, "second screen copy");
static_assert(LOOK_SKY_REFLECTION == _render_target_sky_reflection, "sky reflection");
static_assert(LOOK_WATER_REFRACTION == _render_target_water_refraction, "water refraction");
static_assert(LOOK_TARGET_COUNT == k_render_target_count, "target count");
static_assert(LOOK_TARGET_SIZE == sizeof(s_render_target), "target size");
static_assert(LOOK_TEXTURE_HEADER == offsetof(s_render_target, texture_header), "texture header");
"""
        result = run_compiler(source, "-Wno-ignored-attributes", "-Iport/platform", "-Iport/graphics", "-Iinclude/base",
                          "-Iinclude/rendering")
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
