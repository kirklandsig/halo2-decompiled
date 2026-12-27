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


@check
def map_pack_places():
    hold_places(SOURCES, [
        ("sizeof(s_map_package)", made.PATCH_BYTES), (PACKAGE % "header.checksum", made.SUM_AT),
        (PACKAGE % "kind", made.KIND_AT), (PACKAGE % "path", made.PATH_AT), (PACKAGE % "map_id", made.ID_AT),
        (PACKAGE % "names", made.NAMES_AT), (PACKAGE % "descriptions", made.TEXTS_AT),
        (PACKAGE % "display_order", made.ORDER_AT), (PACKAGE % "flags", made.FLAGS_AT),
        (PACKAGE % "maximum_teams", made.TEAMS_AT), (PACKAGE % "picture", made.PICTURE_AT),
        (HEADER % "version", made.VERSION_AT), (HEADER % "size", made.LENGTH_AT),
        (HEADER % "build_version", made.BUILD_AT), (HEADER % "type", made.TYPE_AT),
        (COPY % "source_time", made.MADE_AT), (COPY % "dependency_times", made.NEEDED_AT)])


@check
def map_pack_places_in_the_runtime():
    text = read_file(os.path.join(ROOT, "port", "runtime", "map_pack_records.c"))
    number = {name: int(value, 0) for name, value in re.findall(r"^\t((?:PATCH|MAP)_\w+) = (\w+),", text, re.M)}
    hold_places(SOURCES, [
        ("sizeof(s_map_package)", number["PATCH_BYTES"]), (PACKAGE % "header.checksum", number["PATCH_SUM"]),
        (PACKAGE % "kind", number["PATCH_KIND"]), (PACKAGE % "path", number["PATCH_MAP_PATH"]),
        ("sizeof(((s_map_package *)0)->path)", number["PATCH_MAP_PATH_BYTES"]),
        (PACKAGE % "map_id", number["PATCH_MAP_ID"]), (PACKAGE % "flags", number["PATCH_FLAGS"]),
        ("sizeof(s_cache_header)", number["MAP_HEADER_BYTES"]), (HEADER % "version", number["MAP_VERSION"]),
        (HEADER % "size", number["MAP_LENGTH"]), (HEADER % "build_version", number["MAP_BUILD"]),
        (HEADER % "footer_signature", number["MAP_FOOTER"]), (COPY % "dependencies_required", number["MAP_NEEDS"]),
        (COPY % "source_time", number["MAP_MADE"]), (COPY % "dependency_times", number["MAP_NEEDED"])])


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
