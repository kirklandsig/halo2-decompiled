"""Check the map pack field offsets used by made_packs.py and port/runtime/map_pack_layout.h
against the game's source. Also check the checksum of a generated patch.lvl, and a map that gets another number.
The game computes CRC-32 with the checksum field set to zero. The calculation starts
with all 32 bits set and uses the reversed polynomial 0xedb88320. The game stores
the result without the final bit inversion."""
import os
import re
import struct
import tempfile

import made_packs as made
from runner import ROOT
from tests.common import check, hold_places, read_file

SOURCES = ["multiplayer_map_packages.cpp", "map_tags_and_load_progress.h", "cache_copy_globals.h", "globals.h",
           "cache_tag_instances.h", "level_definitions.h", "bitmap_sequences.h", "map_types.h"]
PACKAGE, HEADER = "offsetof(s_map_package, %s)", "offsetof(s_cache_header, %s)"
TAGS, TAG, ENTRY = "offsetof(s_cache_tags_header, %s)", "offsetof(s_cache_tag_instance, %s)", "offsetof(s_multiplayer_level_entry, %s)"
BITMAP = "offsetof(s_bitmap_element, %s)"
COPY = "offsetof(s_copy_header_view, %s)"

# Each row gives a source expression and its constant names in made_packs and map_pack_layout.h.
# None leaves the field to the other check alone.
MAP_PACK_PLACES = [
    ("sizeof(s_map_package)", "PATCH_BYTES", "PATCH_BYTES"),
    (PACKAGE % "header.checksum", "SUM_AT", "PATCH_SUM"),
    (PACKAGE % "kind", "KIND_AT", "PATCH_KIND"),
    (PACKAGE % "path", "PATH_AT", "PATCH_MAP_PATH"),
    ("sizeof(((s_map_package *)0)->path)", None, "PATCH_MAP_PATH_BYTES"),
    (PACKAGE % "map_id", "ID_AT", "PATCH_MAP_ID"),
    (PACKAGE % "names", "NAMES_AT", "PATCH_NAMES"),
    (PACKAGE % "descriptions", "TEXTS_AT", "PATCH_DESCRIPTIONS"),
    (PACKAGE % "display_order", "ORDER_AT", "PATCH_ORDER"),
    (PACKAGE % "flags", "FLAGS_AT", "PATCH_FLAGS"),
    (PACKAGE % "maximum_teams", "TEAMS_AT", "PATCH_TEAMS"),
    (PACKAGE % "picture", "PICTURE_AT", "PATCH_PICTURE"),
    ("k_language_count", "LANGUAGES", "PATCH_LANGUAGES"),
    ("sizeof(((s_map_package *)0)->names[0])", "NAME_BYTES", "PATCH_NAME_BYTES"),
    ("sizeof(((s_map_package *)0)->descriptions[0])", "TEXT_BYTES", "PATCH_DESCRIPTION_BYTES"),
    ("k_map_picture_row_count", "PICTURE_ROWS", "PATCH_ROWS"),
    ("k_map_picture_row_size", "PICTURE_ROW", "PATCH_ROW_BYTES"),
    ("k_map_package_type", "PATCH_TYPE", "PATCH_TYPE"),
    ("_map_package_multiplayer_map", "NEW_MAP", "PATCH_NEW_MAP"),
    ("sizeof(s_cache_header)", None, "MAP_HEADER_BYTES"),
    (HEADER % "version", "VERSION_AT", "MAP_VERSION"),
    (HEADER % "size", "LENGTH_AT", "MAP_LENGTH"),
    (HEADER % "build_version", "BUILD_AT", "MAP_BUILD"),
    (HEADER % "type", "TYPE_AT", None),
    (HEADER % "footer_signature", None, "MAP_FOOTER"),
    (HEADER % "tag_data_offset", "DATA_AT", "MAP_DATA_AT"),
    (HEADER % "tag_data_size", None, "MAP_DATA_FIRST"),
    (HEADER % "trailing_tag_size", None, "MAP_DATA_SECOND"),
    (HEADER % "tag_memory_size", None, "MAP_DATA_MEMORY"),
    (HEADER % "name", None, "MAP_SHORT_NAME"),
    ("sizeof(((s_cache_header *)0)->name)", None, "MAP_SHORT_NAME_BYTES"),
    (HEADER % "checksum", "TOTAL_AT", None),
    (COPY % "dependencies_required", None, "MAP_NEEDS"),
    (COPY % "source_time", "MADE_AT", "MAP_MADE"),
    (COPY % "dependency_times", "NEEDED_AT", "MAP_NEEDED"),
    ("sizeof(s_cache_tags_header)", None, "TAGS_BYTES"),
    (TAGS % "instances", "TAGS_LIST_AT", "TAGS_LIST"),
    (TAGS % "scenario_index", "TAGS_SCENARIO_AT", "TAGS_SCENARIO"),
    (TAGS % "instance_count", None, "TAGS_COUNT"),
    (TAGS % "signature" + " + 4", None, "TAGS_BYTES"),      # (the runtime reads the signature as the last four bytes)
    ("sizeof(s_cache_tag_instance)", "TAG_BYTES", "TAG_BYTES"),
    (TAG % "address", "TAG_ADDRESS_AT", "TAG_ADDRESS"),
    ("offsetof(s_loaded_scenario, type)", None, "SCENARIO_TYPE"),
    ("_map_type_multiplayer", "MULTIPLAYER", "SCENARIO_MULTIPLAYER"),
    ("sizeof(s_multiplayer_level_entry)", None, "ENTRY_BYTES"),
    (ENTRY % "map_id", None, "ENTRY_MAP_ID"),
    (ENTRY % "picture.tag_index", None, "ENTRY_PICTURE"),
    (ENTRY % "names", None, "ENTRY_NAMES"),
    (ENTRY % "display_order", "ENTRY_ORDER_AT", "ENTRY_ORDER"),
    ("offsetof(s_bitmap_tag, bitmap_count)", None, "BITMAP_LIST"),
    ("sizeof(s_bitmap_element)", None, "BITMAP_BYTES"),
    (BITMAP % "width", None, "BITMAP_WIDTH"),
    (BITMAP % "height", None, "BITMAP_HEIGHT"),
    (BITMAP % "depth", None, "BITMAP_DEPTH"),
    (BITMAP % "type", None, "BITMAP_TYPE"),
    (BITMAP % "format", None, "BITMAP_FORMAT"),
    ("_bitmap_format_alpha_8_color_8", None, "BITMAP_32_BITS"),
    (BITMAP % "data_locations", None, "BITMAP_PLACE"),
    (BITMAP % "level_sizes", None, "BITMAP_LENGTH"),
]
# Two parts that a map's entry for the menu and a record have alike, so that the runtime copies each whole: the names with the
# descriptions, and the order, the flags and the teams. Each row gives the part's length in the entry, and then the constants
# where the part ends and where it begins in a record.
SAME_PARTS = [
    ("sizeof(((s_multiplayer_level_entry *)0)->names) + sizeof(((s_multiplayer_level_entry *)0)->descriptions)",
     "PATCH_ORDER", "PATCH_NAMES"),
    ("sizeof(s_multiplayer_level_entry) - offsetof(s_multiplayer_level_entry, display_order)", "PATCH_PICTURE", "PATCH_ORDER")]


@check
def map_pack_places():
    places = [(expression, getattr(made, name)) for expression, name, _ in MAP_PACK_PLACES if name is not None]
    hold_places(SOURCES, places)


@check
def map_pack_places_in_the_runtime():
    text = read_file(os.path.join(ROOT, "port", "runtime", "map_pack_layout.h"))
    number = {name: int(value, 0) for name, value in re.findall(r"^\t([A-Z]+_[A-Z_0-9]+) = (\w+),?", text, re.M)}
    places = [(expression, number[name]) for expression, _, name in MAP_PACK_PLACES if name is not None]
    places += [(expression, number[end] - number[start]) for expression, end, start in SAME_PARTS]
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


@check
def map_pack_number():
    """Check that renumber changes only the map number, menu order and checksum.
    This map has an even number of complete eight-byte words after the header and no trailing bytes.
    Its checksum is the exclusive OR of their 32-bit halves, with no seed.
    The scenario index 0xe1740001 selects entry 1 in the tag list. The reader must ignore the high 16 bits."""
    first, second, memory = 0x100, 0x1100, 0x3000
    list_at = 0x20                                              # in the first block
    scenario_at, menu_at, entry_at = 0x10, 0x3c0, 0x3e0         # in the second

    def address(place):         # of a place in the second block
        return made.TAG_MEMORY + memory - second + place

    data = bytearray(made.HEADER_BYTES + first + second)
    struct.pack_into("<4I", data, made.DATA_AT, made.HEADER_BYTES, first, second, memory)
    tags, behind = made.HEADER_BYTES, made.HEADER_BYTES + first
    struct.pack_into("<2I", data, tags + made.TAGS_LIST_AT, made.TAG_MEMORY + list_at, 0xe1740001)
    struct.pack_into("<I", data, tags + list_at + made.TAG_BYTES + made.TAG_ADDRESS_AT, address(scenario_at))
    struct.pack_into("<2I", data, behind + scenario_at + made.SCENARIO_MENU_AT, 1, address(menu_at))
    struct.pack_into("<2I", data, behind + menu_at + made.MENU_MAPS_AT, 1, address(entry_at))
    struct.pack_into("<I", data, behind + entry_at, 80)
    struct.pack_into("<I", data, behind + entry_at + made.ENTRY_ORDER_AT, 20)

    def total(of):
        words = struct.unpack_from("<%dI" % ((len(of) - made.HEADER_BYTES) // 4), of, made.HEADER_BYTES)
        result = 0
        for one in words:
            result ^= one
        return result

    struct.pack_into("<I", data, made.TOTAL_AT, total(data))
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "a.map")
        made.write(path, bytes(data))
        made.renumber(path, 70001, -100)
        with open(path, "rb") as f:
            changed = f.read()
    struct.pack_into("<I", data, behind + entry_at, 70001)
    struct.pack_into("<i", data, behind + entry_at + made.ENTRY_ORDER_AT, -100)
    struct.pack_into("<I", data, made.TOTAL_AT, total(data))
    assert changed == bytes(data)


@check
def map_pack_reported_lengths():
    """Check that patch_v3.lvl and patch.lvl have the lengths a player reports for packs of two and five maps."""
    for count, length in ((2, 370696), (5, 926728)):
        with tempfile.TemporaryDirectory() as folder:
            made.write_reported(folder, [made.patch(70001 + i, "made_up_%d" % i, "Made up", 5) for i in range(count)])
            sizes = [os.path.getsize(os.path.join(folder, name)) for name in ("patch_v3.lvl", "patch.lvl")]
        assert sizes == [length, 185340]
