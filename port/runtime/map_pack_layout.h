/* port/runtime/map_pack_layout.h: where things stand in the files of a map pack: in a record of patch.lvl, and in a map's
   file, whose scenario has an entry with the same words. The numbers are the game's.
   port/menus/tests/map_packs.py checks the offsets, sizes and values in MAP_PACK_PLACES against the game's source.
   MAP_NUMBER_MOST, PATCH_HIDDEN, MAP_BUILD_BYTES, MAP_TIME_BYTES, MAP_THIS_VERSION and BITMAP_FLAT
   are not in that table, so a wrong value there goes unnoticed by it.
   The source has no name for the two that lead from the scenario to the entry (SCENARIO_MENU,
   MENU_MAPS), as the game never follows them. The disc's own maps show them: each of the twelve has its entry there, with
   the number and the words that the main menu has for it. Eleven have the menu's picture too, and one has another of its
   own (port/docs/map_packs.md). */
#ifndef PORT_RUNTIME_MAP_PACK_LAYOUT_H
#define PORT_RUNTIME_MAP_PACK_LAYOUT_H

enum
{
	/* a record: patch.lvl (s_map_package, src/maps/multiplayer_map_packages.cpp) */
	PATCH_BYTES = 0x2d3fc,
	PATCH_SUM = 0x4,
	PATCH_KIND = 0x8,
	PATCH_MAP_PATH = 0xc,
	PATCH_MAP_PATH_BYTES = 0x100,
	PATCH_MAP_ID = 0x10c,
	PATCH_NAMES = 0x114, /* one name per language, then one description per language, all in 16-bit characters */
	PATCH_DESCRIPTIONS = 0x354,
	PATCH_ORDER = 0xc54, /* the value the menu sorts the maps by */
	PATCH_FLAGS = 0xc58,
	PATCH_TEAMS = 0xc5c, /* the most teams for each type of game */
	PATCH_PICTURE = 0xc6c,
	PATCH_LANGUAGES = 9,
	PATCH_NAME_BYTES = 0x40,
	PATCH_DESCRIPTION_BYTES = 0x100,
	PATCH_ROWS = 207, /* the picture's */
	PATCH_ROW_BYTES = 0x370,
	PATCH_TYPE = 2,    /* the value of a record's first number, not a place: the type of file that the game takes for one */
	PATCH_NEW_MAP = 1, /* the one kind of package it knows */
	MAP_NUMBER_MOST = 0x7fffffff, /* the largest positive map number that fits in the game's signed long */
	PATCH_HIDDEN = 1,  /* the flag of a map that the menu can hide (c_custom_game_maps_list, profile_and_variant_screens.cpp) */

	/* a map's header (map_tags_and_load_progress.h and s_copy_header_view, cache_copy_globals.h) */
	MAP_HEADER_BYTES = 0x800,
	MAP_VERSION = 0x4,
	MAP_LENGTH = 0x8,
	MAP_DATA_AT = 0x10,     /* header offset of the field holding the first data block's file offset */
	MAP_DATA_FIRST = 0x14,  /* their lengths. The game reads the first to the start of the memory for them */
	MAP_DATA_SECOND = 0x18, /* and the second to its end */
	MAP_DATA_MEMORY = 0x1c, /* that memory's length */
	MAP_BUILD = 0x120,
	MAP_BUILD_BYTES = 0x20,
	MAP_NEEDS = 0x174,  /* a byte for each shared file: whether the map goes with it */
	MAP_MADE = 0x178,   /* when the map was made */
	MAP_NEEDED = 0x180, /* when each of the shared files was made that it goes with */
	MAP_TIME_BYTES = 8,
	MAP_SHORT_NAME = 0x198, /* its file's name without .map */
	MAP_SHORT_NAME_BYTES = 0x20,
	MAP_FOOTER = 0x7fc,
	MAP_THIS_VERSION = 8,

	/* The start of its data: a header of TAGS_BYTES. It has the address of the list of tags, the scenario's tag and the
	   number of tags, and its last four bytes are the letters "sgat". A tag is one piece of the data, such as the scenario
	   or a picture, and has TAG_BYTES in the list (s_cache_tags_header, s_cache_tag_instance) */
	TAGS_BYTES = 0x20,
	TAGS_LIST = 0x8,
	TAGS_SCENARIO = 0xc,
	TAGS_COUNT = 0x18,
	TAG_BYTES = 0x10,
	TAG_ADDRESS = 0x8,

	/* the scenario (s_loaded_scenario, globals.h): what kind of map it is, and a list of one for the menu, in
	   which stands the list with the map's entry. A list is its length and its address */
	SCENARIO_TYPE = 0x10,
	SCENARIO_MULTIPLAYER = 1,
	SCENARIO_MENU = 0x398,
	MENU_MAPS = 0x10,

	/* the entry, as the main menu has one for each map (s_multiplayer_level_entry, include/maps/level_definitions.h) */
	ENTRY_BYTES = 0xc64,
	ENTRY_MAP_ID = 0x0,
	ENTRY_PICTURE = 0x8, /* the tag of the picture */
	ENTRY_NAMES = 0xc,
	ENTRY_ORDER = 0xc4c, /* the order, the flags and the teams, as in a record */

	/* a picture's tag, and one picture of its list (s_bitmap_tag, s_bitmap_element, bitmap_sequences.h) */
	BITMAP_LIST = 0x44,
	BITMAP_BYTES = 0x74,
	BITMAP_WIDTH = 0x4,
	BITMAP_HEIGHT = 0x6,
	BITMAP_DEPTH = 0x8,
	BITMAP_TYPE = 0xa,
	BITMAP_FORMAT = 0xc,
	BITMAP_FLAT = 0,     /* the type of a plain picture (_bitmap_type_flat) */
	BITMAP_32_BITS = 11, /* the format of the menu's pictures: a byte each for blue, green, red and the alpha */
	BITMAP_PLACE = 0x1c, /* where its points stand: a file in the upper two bits, and the place in it */
	BITMAP_LENGTH = 0x34
};

#endif
