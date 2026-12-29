/* The multiplayer globals are a tag, a set of values that the map file brings along. The universal block has
   the texts for player, team and game type names and the team colors. The runtime block has the weapons, items
   and announcements of a match. A map without it cannot start a match. */

#ifndef MULTIPLAYER_GLOBALS_H
#define MULTIPLAYER_GLOBALS_H

#include "tag_links.h"

struct color3f;
struct s_event_globals;
struct s_multiplayer_globals_data;

/* The universal block. */
struct s_multiplayer_globals_element
{
	s_tag_reference player_names;  /* names to pick from at random */
	s_tag_reference team_names;
	long team_color_count;
	color3f *team_colors;
	byte unknown18[4];
	long string_list_tag_index;  /* names of the game types and headings of the scoreboard */
};
CHECK_OFFSET(s_multiplayer_globals_element, player_names.tag_index, 0x4);
CHECK_OFFSET(s_multiplayer_globals_element, team_names.tag_index, 0xc);
CHECK_OFFSET(s_multiplayer_globals_element, team_color_count, 0x10);
CHECK_OFFSET(s_multiplayer_globals_element, team_colors, 0x14);
CHECK_OFFSET(s_multiplayer_globals_element, string_list_tag_index, 0x1c);

struct s_multiplayer_globals
{
	long universal_count;
	s_multiplayer_globals_element *universal;
	long runtime_count;
	/* Two views of the first runtime block. Item placement reads the lists in data, and announcements
	   read the event responses in globals. Teleporters and player spawning have their own views. */
	union
	{
		s_multiplayer_globals_data *data; /* multiplayer_starting_weapons.h */
		s_event_globals *globals; /* game_engine_event_responses.cpp */
	};
};
CHECK_OFFSET(s_multiplayer_globals, universal, 0x4);
CHECK_OFFSET(s_multiplayer_globals, globals, 0xc);

#endif
