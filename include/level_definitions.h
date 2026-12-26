/* The levels as the menus show them: the campaign's and the multiplayer maps of the globals tag. level_catalog.cpp
   finds them, and localized_definition_text.cpp gives their texts in the current language. */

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

struct s_multiplayer_level_entry
{
	long map_id; /* NONE in a free slot, which a map package can take */
	s_tag_reference picture;
	wchar_t names[k_language_count][k_level_name_length];
	wchar_t descriptions[k_language_count][k_level_description_length];
	char map_path[k_level_path_length];
	long display_order;
	byte flags; /* k_multiplayer_level_is_downloaded_flag */
	byte unknownc51[3];
	byte maximum_teams[k_level_game_type_limit]; /* that the map has room for, by e_match_engine */
};
CHECK_SIZE(s_multiplayer_level_entry, 0xc64);
CHECK_OFFSET(s_multiplayer_level_entry, names, 0xc);
CHECK_OFFSET(s_multiplayer_level_entry, descriptions, 0x24c);
CHECK_OFFSET(s_multiplayer_level_entry, map_path, 0xb4c);
CHECK_OFFSET(s_multiplayer_level_entry, display_order, 0xc4c);
CHECK_OFFSET(s_multiplayer_level_entry, flags, 0xc50);

enum { k_multiplayer_level_is_downloaded_flag = 1 << 0 };

/* An entry of the catalog's lists and of the lists that the menus make from them. The custom game menu hides
   downloaded maps until a player reaches the last level of the campaign. If the campaign has no levels, the menu
   shows all maps. */
struct s_level_datum
{
	short identifier;
	bool is_downloaded;
	byte unknown03;
	long map_id;
};

#endif
