/* Describes the game's maps to the menus. Entries in the globals tag supply localized texts and optional pictures
   for campaign levels and multiplayer maps. A downloaded package can fill a free multiplayer slot or update an
   existing map. level_catalog.h has the functions that look the entries up. */

#ifndef LEVEL_DEFINITIONS_H
#define LEVEL_DEFINITIONS_H

#include "base_definitions.h"
#include "languages.h"
#include "tag_links.h"
#include "layout_checks.h"

enum
{
	k_level_name_length = 0x20,
	k_level_description_length = 0x80,
	k_level_path_length = 0x100,
	k_level_game_type_limit = 16
};

enum { k_multiplayer_level_is_downloaded_flag = 1 << 0 };

/* The campaign menu looks up this entry by map ID. The scenario path is in
   s_campaign_path_entry (level_catalog.h). */
struct s_campaign_level_entry
{
	long unknown00;
	long map_id;
	s_tag_reference picture;
	wchar_t names[k_language_count][k_level_name_length];
	wchar_t descriptions[k_language_count][k_level_description_length];
};
CHECK_SIZE(s_campaign_level_entry, 0xb50);
CHECK_OFFSET(s_campaign_level_entry, names, 0x10);
CHECK_OFFSET(s_campaign_level_entry, descriptions, 0x250);

/* The multiplayer menu uses this entry for the map preview, scenario path and team limits.
   A downloaded package keeps the slot's picture tag and replaces the pixels if it can lock the bitmap. */
struct s_multiplayer_level_entry
{
	long map_id; /* NONE in a free slot, which a map package can take */
	s_tag_reference picture;
	wchar_t names[k_language_count][k_level_name_length];
	wchar_t descriptions[k_language_count][k_level_description_length];
	char map_path[k_level_path_length];
	long display_order; /* Lower values come first in the menu. */
	byte flags; /* k_multiplayer_level_is_downloaded_flag */
	byte unknownc51[3];
	byte maximum_teams[k_level_game_type_limit]; /* Indexed by e_match_engine. The lobby treats zero as one. */
};
CHECK_SIZE(s_multiplayer_level_entry, 0xc64);
CHECK_OFFSET(s_multiplayer_level_entry, names, 0xc);
CHECK_OFFSET(s_multiplayer_level_entry, descriptions, 0x24c);
CHECK_OFFSET(s_multiplayer_level_entry, map_path, 0xb4c);
CHECK_OFFSET(s_multiplayer_level_entry, display_order, 0xc4c);
CHECK_OFFSET(s_multiplayer_level_entry, flags, 0xc50);

/* One map in a catalog or menu list. The custom game menu shows downloaded maps if a signed-in profile
   with a file index records a recognized map ID at least as high as the last main campaign map ID as its
   furthest level on any difficulty. An empty campaign also unlocks downloaded maps. */
struct s_level_datum
{
	short salt; /* Helps detect stale indices (data_array.h). Zero when free. Rebuilding the list resets the sequence. */
	bool is_downloaded; /* Copied from the multiplayer map flags when the list is built. */
	byte unknown03;
	long map_id;
};

#endif
