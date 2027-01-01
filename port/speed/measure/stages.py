"""Which part of the port, the game or the host a piece of code belongs to: its stage, and the stage's owner."""
import os
import re

from measure.folders import ROOT

# the software drawing's files in port/graphics (graphics_NAME), by its three stages
DRAWING_STAGES = [
    ("software pixel stage",
     "pixel.c samplers.c texel_reads.c pixel_colors.c plan.c plan_color.c plan_levels.c plan_unchanged.c "
     "wide.c combiners.c combiners_eight.c kept.c texels.c plan.h combiners.h lod.h lanes.h halves.h neon.h"),
    ("software raster stage", "triangles.c triangles_cut.c triangles_named.c triangles_internal.h planes.c raster.c "
     "raster_plain.c raster_list.c raster_hidden.c raster_internal.h stages.h"),
    ("software drawing's queue", "queue.c queue_triangles.c queue_state.c queue_rows.c queue_visibility.c "
     "queue_internal.h queue.h bands.c meets.c threads.c census.c"),
]
# A source file takes the first matching row. A port/ prefix can also follow any slash in the path.
FILE_STAGES = [("port/graphics/graphics_" + name, "%s (graphics_%s)" % (stage, name))
               for stage, names in DRAWING_STAGES for name in names.split()] + [
    # Group related files under a common name, even when compiled separately.
    ("port/graphics/graphics_pixel_lanes", "software pixel stage (graphics_wide.c)"),
    ("port/graphics/graphics_wide_", "software pixel stage (graphics_wide.c)"),
    ("port/graphics/graphics_combiners_eight_", "software pixel stage (graphics_combiners_eight.c)"),
    ("port/graphics/graphics_raster_lanes", "software raster stage (graphics_raster.c)"),
    ("port/graphics/graphics_shader_", "shader words (graphics_shader_*.c)"),
    ("port/graphics/graphics_program", "vertex stage (graphics_program.c)"),
    ("port/graphics/vertex_code_", "vertex stage (graphics_program.c)"),
    ("port/graphics/graphics_vulkan.c", "Vulkan backend (graphics_vulkan.c)"),
    ("port/graphics/", "graphics device, other files"),
    ("port/sound/", "sound (port/sound)"),
    ("port/runtime/", "runtime (port/runtime)"),
    ("port/library/", "library (port/library)"),
    ("port/online/", "online (port/online)"),
    ("port/link/", "link's files (port/link)"),
    ("port/", "port, other folders"),
    ("src/", "game code (src)"),
    ("include/", "game code (include)"),
]
LIBRARY_STAGES = [
    (re.compile(r"libvulkan_lvp|lvp_icd|libgallium"), "host Vulkan device (llvmpipe)"),
    (re.compile(r"libLLVM"), "host device's shader compiler (LLVM)"),
    (re.compile(r"libvulkan\.so"), "Vulkan loader"),
    (re.compile(r"libm[.-]"), "host maths library"),
    (re.compile(r"libc[.-]|libpthread|ld-linux"), "host C library"),
    (re.compile(r"libstdc\+\+|libgcc"), "host C++ library"),
    (re.compile(r"sampler\.so"), "the sampler itself"),
]

# code that is in no file. The port names its machine code mappings where the host allows it.
# Count unrecognized mappings as the host graphics device's compiled shaders.
JIT = "host device's compiled shaders (anonymous code)"
SYSTEM = "system calls (the host's kernel entry)"
PIXEL_CODE = "software pixel stage's machine code (graphics_combiners.c's programs)"
VERTEX_CODE = "vertex stage's machine code (graphics_program.c's programs)"
PIXEL_CODE_MAP, VERTEX_CODE_MAP = "[anon:port pixel code]", "[anon:port vertex code]"
NAMED_MAPS = {"[vdso]": (SYSTEM, "[vdso]"), PIXEL_CODE_MAP: (PIXEL_CODE, "the combiners' machine code"),
              VERTEX_CODE_MAP: (VERTEX_CODE, "the vertex programs' machine code")}

# an owner, and how its stages' names begin
OWNERS = [
    ("port, the drawing (the raster and the pixel stage)",
     "software pixel stage", "software raster stage", "software drawing's queue"),
    ("port, the graphics device (port/graphics, other files)",
     "vertex stage", "Vulkan backend", "shader words", "graphics device"),
    ("port, sound (port/sound)", "sound"),
    ("port, the runtime (port/runtime)", "runtime"),
    ("port, the library (port/library)", "library"),
    ("port, online (port/online)", "online"),
    ("port, the link's files (port/link)", "link's files"),
    ("port, other folders", "port, other"),
    ("the game (src/, include/)", "game code", "image, no source line"),
    ("host: the Vulkan device (llvmpipe)",
     "host Vulkan device", "host device's shader compiler", "host device's compiled shaders", "Vulkan loader"),
    ("host: the C and maths libraries", "host maths library", "host C"),
    ("host: the kernel (system calls)", "system calls"),
]


def stage_of_file(source):
    """The stage of a source file, or None. The port's folders are found anywhere in the path, as a scratch copy of the
    tree keeps them; the game's src/ and include/ only in this tree or in a relative path."""
    path = source.replace("\\", "/")
    if path.startswith(ROOT + "/"):
        path = path[len(ROOT) + 1:]
    for begins, stage in FILE_STAGES:
        if path.startswith(begins) or (begins.startswith("port/") and "/" + begins in path):
            return stage
    return None


def stage_of_library(path):
    name = os.path.basename(path)
    for pattern, stage in LIBRARY_STAGES:
        if pattern.search(name):
            return stage
    return "host library %s" % name if name else JIT


def stage_of_map(path):
    """(stage, function) of code in a mapping that is no file: PATH is its name, or empty."""
    return NAMED_MAPS.get(path) or (JIT, path or "(anonymous)")


def owner_of(stage):
    for owner, *begins in OWNERS:
        if stage.startswith(tuple(begins)):
            return owner
    return "other (%s)" % stage
