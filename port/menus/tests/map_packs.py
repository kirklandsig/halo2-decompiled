"""Check the map pack field offsets used by made_packs.py and port/runtime/map_pack_records.c
against the game's source. Also check the checksum of a generated patch.lvl.
The game computes CRC-32 with the checksum field set to zero. The calculation starts
with all 32 bits set and uses the reversed polynomial 0xedb88320. The game stores
the result without the final bit inversion."""
import os
import re
import struct

import made_packs as made
from runner import ROOT
from tests.common import check, hold_places, read_file

SOURCES = ["../src/multiplayer_map_packages.cpp", "map_tags_and_load_progress.h", "cache_copy_globals.h"]
PACKAGE, HEADER = "offsetof(s_map_package, %s)", "offsetof(s_cache_header, %s)"
COPY = "offsetof(s_copy_header_view, %s)"

# Each row gives a source expression and its constant names in made_packs and map_pack_records.c.
# None leaves the field to the other check alone.
MAP_PACK_PLACES = [
    ("sizeof(s_map_package)", "PATCH_BYTES", "PATCH_BYTES"),
    (PACKAGE % "header.checksum", "SUM_AT", "PATCH_SUM"),
    (PACKAGE % "kind", "KIND_AT", "PATCH_KIND"),
    (PACKAGE % "path", "PATH_AT", "PATCH_MAP_PATH"),
    ("sizeof(((s_map_package *)0)->path)", None, "PATCH_MAP_PATH_BYTES"),
    (PACKAGE % "map_id", "ID_AT", "PATCH_MAP_ID"),
    (PACKAGE % "names", "NAMES_AT", None),
    (PACKAGE % "descriptions", "TEXTS_AT", None),
    (PACKAGE % "display_order", "ORDER_AT", None),
    (PACKAGE % "flags", "FLAGS_AT", "PATCH_FLAGS"),
    (PACKAGE % "maximum_teams", "TEAMS_AT", None),
    (PACKAGE % "picture", "PICTURE_AT", None),
    ("sizeof(s_cache_header)", None, "MAP_HEADER_BYTES"),
    (HEADER % "version", "VERSION_AT", "MAP_VERSION"),
    (HEADER % "size", "LENGTH_AT", "MAP_LENGTH"),
    (HEADER % "build_version", "BUILD_AT", "MAP_BUILD"),
    (HEADER % "type", "TYPE_AT", None),
    (HEADER % "footer_signature", None, "MAP_FOOTER"),
    (COPY % "dependencies_required", None, "MAP_NEEDS"),
    (COPY % "source_time", "MADE_AT", "MAP_MADE"),
    (COPY % "dependency_times", "NEEDED_AT", "MAP_NEEDED"),
]


@check
def map_pack_places():
    places = [(expression, getattr(made, name)) for expression, name, _ in MAP_PACK_PLACES if name is not None]
    hold_places(SOURCES, places)


@check
def map_pack_places_in_the_runtime():
    text = read_file(os.path.join(ROOT, "port", "runtime", "map_pack_records.c"))
    number = {name: int(value, 0) for name, value in re.findall(r"^\t((?:PATCH|MAP)_\w+) = (\w+),", text, re.M)}
    places = [(expression, number[name]) for expression, _, name in MAP_PACK_PLACES if name is not None]
    hold_places(SOURCES, places)


@check
def map_pack_sum():
    patch = made.patch(70001, "made_up", "Made up", 5)
    total = 0xffffffff
    for at, byte in enumerate(patch):
        total ^= 0 if made.SUM_AT <= at < made.SUM_AT + 4 else byte
        for _ in range(8):
            total = total >> 1 ^ (0xedb88320 if total & 1 else 0)
    assert len(patch) == made.PATCH_BYTES and struct.unpack_from("<I", patch, made.SUM_AT)[0] == total
    assert patch != made.patch(70001, "made_up", "Made up", 5, good_sum=False)
